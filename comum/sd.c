/* sd.c - cartao SD. Cada passo segue o driver do MDI da Tectoy, que roda na
 * RAM (enderecos dele):
 *   preparar_hardware  L_FF03C2
 *   sd_clock           SD_PedirBarramento (FF04DC)
 *   esperar_feito      L_FF0534
 *   enviar             SD_EnviarComando   (FF063A)
 *   iniciar_cartao     L_FF0F86 + L_FF0CC0 (CMD7) + SD_IniciarCartao
 *   ler_setor          SD_LerParaMemoria  (FF190E)
 *   escrever_setor     L_FF12F6 + SD_EscreverDados
 * Tudo roda da RAM, como na Tectoy: o driver mexe no mapeamento. */
#include "sd.h"
#include "rk2500.h"
#include "md.h"
#include "util.h"
#include "jogo.h"

#define SDR(off) REG16(0xB00000UL + (off))

#define F_FEITO   0x0004   /* $244 */
#define F_TIMEOUT 0x0700
#define F_ERRO    0xB8C2
#define ST_LIVRE  0x0004   /* $248: cabe mais na FIFO (escrita) */
#define ST_DADO   0x0008   /* $248: ha dados na FIFO (leitura) */
#define ST_OCUP   0x0200   /* $248: cartao ocupado */

#define LIMITE    60000UL

SdInfo sd_info;
volatile u16 sd_quadros;
static u16 resp[8];
static u8  modelo_antigo;   /* RK_MODEL_ID <= $20; o console do usuario le $0000 */
static u8  vb_ant;
static u16 setor_teste[256];

/* A Tectoy liga o modo SD (JUMP_CTRL bit 5) so durante cada operacao
 * (L_FF0170 com 2 e com 1, em volta de SD_Operacao1/2). Deixado ligado,
 * depois de uma gravacao o 68K perde o acesso a ROM e o console congela. */
NA_RAM static void entrar(RkRapido *c)
{
    rk_rapido_entrar(c);
    RK_JUMP_CTRL |= 0x0020;
    if (modelo_antigo)
        REG16(0xA10006) |= 0x0400;
}

/* -- diagnostico do teste de gravacao (desligado no uso normal).
 * Diario: cada evento vira "NN C VVVV TTT" nas linhas 5-25 (duas colunas),
 * com o tempo em quadros desde o primeiro; "<" marca o mais recente. */
u8  sd_rastro_linha;
u8  sd_diario;
u32 sd_rom_sdram, sd_rom_copia;
u16 sd_consertados;     /* blocos do programa consertados depois de gravar */
SdEstrago sd_estragos[SD_MAX_ESTRAGOS];
u8  sd_n_estragos;

#define DIARIO_Y0     5
#define DIARIO_LINHAS 21
#define ROM_BLOCOS    124            /* 124 KB do MDI.BIN, blocos de 1 KB */

static u8  diario_n, diario_xa, diario_ya;
static u16 diario_t0;
static u8  houve_escrita;
static u32 rom_somas[ROM_BLOCOS];
static u16 bloco_tmp[512];

NA_RAM static void vdp_xy(u8 x, u8 y)
{
    u16 end = (u16)(PLANO_A + ((u16)y * PLANO_LARG + x) * 2);
    VDP_CTRL32 = 0x40000000UL | ((u32)(end & 0x3FFF) << 16) | (end >> 14);
}

NA_RAM static void car(u8 c)
{
    VDP_DATA16 = (u16)((AMARELO << 13) | (TEXTO_TILE0 + c - 32));
}

NA_RAM static void hex(u16 v, u8 digitos)
{
    s8 i;
    for (i = (s8)((digitos - 1) * 4); i >= 0; i -= 4) {
        u8 n = (u8)((v >> i) & 0xF);
        car((u8)(n < 10 ? '0' + n : 'A' - 10 + n));
    }
}

NA_RAM void sd_marco(u8 codigo, u16 valor)
{
    u8 slot, x, y;
    if (!sd_diario) return;
    sd_poll_quadro();
    if (!diario_n) {
        diario_t0 = sd_quadros;
    } else {
        vdp_xy((u8)(diario_xa + 13), diario_ya);
        car(' ');
    }
    slot = (u8)(diario_n % (DIARIO_LINHAS * 2));
    x = slot < DIARIO_LINHAS ? 0 : 20;
    y = (u8)(DIARIO_Y0 + (slot < DIARIO_LINHAS ? slot : slot - DIARIO_LINHAS));
    vdp_xy(x, y);
    hex(diario_n, 2);
    car(' ');
    car(codigo);
    car(' ');
    hex(valor, 4);
    car(' ');
    hex((u16)(sd_quadros - diario_t0), 3);
    car('<');
    diario_xa = x;
    diario_ya = y;
    diario_n++;
}

/* registradores do SD e do mapeamento */
NA_RAM void sd_marcar_regs(void)
{
    sd_marco('0', REG16(0xB00200));
    sd_marco('2', REG16(0xB00202));
    sd_marco('4', REG16(0xB00244));
    sd_marco('6', REG16(0xB00246));
    sd_marco('8', REG16(0xB00248));
    sd_marco('J', RK_JUMP_CTRL);
    sd_marco('M', REG16(0xB01036));
}

/* registradores que o driver usa, lidos dentro do modo SD (diagnostico) */
static u16 regs_sd[SD_N_REGS] = {
    0x200, 0x202, 0x204, 0x206, 0x208, 0x210, 0x212, 0x214, 0x216, 0x218, 0x21A, 0x21C,
    0x220, 0x228, 0x22A, 0x22C, 0x22E, 0x244, 0x246, 0x248, 0x24C, 0x24E, 0x264, 0x266,
};

NA_RAM static void sair(const RkRapido *c);

NA_RAM void sd_ler_regs(u16 *dst)
{
    RkRapido c;
    u8 i;
    entrar(&c);
    for (i = 0; i < SD_N_REGS; i++) dst[i] = SDR(regs_sd[i]);
    sair(&c);
}

/* soma de um bloco de 1 KB do programa: ler a ROM funciona no clock
 * rapido, so executar nao */
NA_RAM static u32 soma_rom(u16 b)
{
    const volatile u16 *p = (const volatile u16 *)((u32)b << 10);
    u32 soma = 0;
    u16 n = 512;
    while (n--) soma += *p++;
    return soma;
}

NA_RAM static void rom_fotografar(void)
{
    u16 b;
    for (b = 0; b < ROM_BLOCOS; b++) rom_somas[b] = soma_rom(b);
    sd_marco('F', ROM_BLOCOS);
}

/* guarda onde o bloco b ficou diferente da copia (que esta em bloco_tmp) */
NA_RAM static void anotar_estrago(u16 b)
{
    const volatile u16 *p = (const volatile u16 *)((u32)b << 10);
    SdEstrago *e;
    u16 i, k;
    if (sd_n_estragos >= SD_MAX_ESTRAGOS) return;
    e = &sd_estragos[sd_n_estragos++];
    e->bloco = b;
    e->n = 0;
    e->pos = 0xFFFF;
    for (i = 0; i < 512; i++) {
        if (p[i] == bloco_tmp[i]) continue;
        if (e->pos == 0xFFFF) e->pos = i;
        e->n++;
    }
    for (k = 0; k < 8; k++) {
        i = (u16)(e->pos + k);
        e->ruim[k] = i < 512 ? p[i] : 0;
        e->bom[k] = i < 512 ? bloco_tmp[i] : 0;
    }
}

/* U blocos estragados, R estragados depois do conserto */
NA_RAM static void rom_conferir(void)
{
    u16 b, ruins = 0;
    for (b = 0; b < ROM_BLOCOS; b++) {
        if (soma_rom(b) == rom_somas[b]) continue;
        sdram_ler(sd_rom_copia + ((u32)b << 10), bloco_tmp, 1024);
        anotar_estrago(b);
        ruins++;
    }
    sd_marco('U', ruins);
    sd_consertados += ruins;
    if (!ruins || !sd_rom_copia) return;
    for (b = 0; b < ROM_BLOCOS; b++) {
        if (soma_rom(b) == rom_somas[b]) continue;
        sdram_ler(sd_rom_copia + ((u32)b << 10), bloco_tmp, 1024);
        escrever_ram(sd_rom_sdram + ((u32)b << 10), bloco_tmp, 1024);
    }
    for (b = 0, ruins = 0; b < ROM_BLOCOS; b++)
        if (soma_rom(b) != rom_somas[b]) ruins++;
    sd_marco('R', ruins);
}

NA_RAM static void rastro(u8 passo, u16 valor);

/* Depois de uma gravacao: confere o programa na SDRAM e conserta o que
 * estragou antes de voltar para ele (D1-D3 no diario). */
NA_RAM static void sair(const RkRapido *c)
{
    u8 marcar = houve_escrita;
    if (houve_escrita && sd_rom_copia) {
        rom_conferir();
        sd_marcar_regs();
    }
    if (marcar) sd_marco('D', 1);
    if (modelo_antigo)
        REG16(0xA10006) &= 0xFBFF;
    RK_JUMP_CTRL &= ~0x0020;
    if (marcar) sd_marco('D', 2);
    rk_rapido_sair(c);
    if (marcar) sd_marco('D', 3);
    houve_escrita = 0;
}

NA_RAM static void atraso(u16 n)
{
    while (n--) __asm__ volatile ("nop");
}

NA_RAM static void preparar_hardware(void)
{
    modelo_antigo = RK_MODEL_ID <= 0x20;
    REG16(0xB0001C) = 0x0002;
    RK_SYS_0010 |= 0x0080;
    REG16(0xA1010E) &= 0xFFE7;
    RK_JUMP_CTRL |= 0x0020;
    RK_REGION_A &= 0xBFFF;
    if (!modelo_antigo) {
        REG16(0xA10108) &= 0xF3FF;
        REG16(0xA1010A) &= 0xF3FF;
        REG16(0xA10110) |= 0x0200;
    } else {
        REG16(0xA1010A) &= 0xFBFF;
        REG16(0xA1000C) |= 0x0400;
        REG16(0xA10006) |= 0x0400;
    }
    SDR(0x200) = 0x0003;
    SDR(0x202) = 0x0100;
    SDR(0x204) = 0x0001;
    SDR(0x206) = 0x0000;
    SDR(0x244) = 0xFFFF;
    SDR(0x246) = 0xFFFF;
    SDR(0x214) = 0xFFF0;
    SDR(0x216) = 0xFFAB;
    SDR(0x264) = 0xFF00;
    SDR(0x266) = 0x00AB;
    SDR(0x24C) = 0x0004;
    SDR(0x24E) = 0x0003;
    SDR(0x210) = 0x0001;
    SDR(0x212) = 0x0000;
}

/* divisor: $24 lento, 1 rapido. largura: 0 = 1 bit, 1 = 4 bits */
NA_RAM static void sd_clock(u16 divisor, u16 largura)
{
    SDR(0x202) &= 0xFEFF;
    SDR(0x218) = largura;
    SDR(0x21A) = 0;
    SDR(0x208) = divisor;
    SDR(0x22C) = 0x0003;
    SDR(0x22E) = 0x8020;
    atraso(200);
}

/* -- comandos */
NA_RAM static u8 falhou(u16 flag)
{
    sd_info.ultimo_flag = flag;
    SDR(0x244) = 0xFFFF;
    return 1;
}

/* 0 = ok (sem limpar $244), 1 = erro, 2 = timeout do cartao, 3 = sem resposta */
NA_RAM static u8 esperar_feito(void)
{
    u32 t = LIMITE;
    u16 f;
    u8 r;
    for (;;) {
        f = SDR(0x244);
        if (f & F_FEITO) {
            if (!(f & F_ERRO)) return 0;
            r = 1;
            break;
        }
        if (f & F_TIMEOUT) { r = 2; break; }
        if (f & F_ERRO)    { r = 1; break; }
        if (--t == 0)      { r = 3; break; }
    }
    falhou(f);
    return r;
}

NA_RAM static u8 enviar(u8 indice, u32 arg, u16 cmd, u8 resp_longa)
{
    u8 i, r;
    sd_info.ultimo_cmd = indice;
    SDR(0x228) = (u16)arg;
    SDR(0x22A) = (u16)(arg >> 16);
    SDR(0x22C) = cmd;
    SDR(0x22E) = 0x8000;
    r = esperar_feito();
    if (r) return r;
    for (i = 0; i < (resp_longa ? 8 : 3); i++)
        resp[i] = SDR(0x230 + 2 * i);
    SDR(0x244) = 0xFFFF;
    return 0;
}

#define R1 0   /* R1/R6/R7, com CRC */
#define R2 1   /* longa (CID/CSD) */
#define R3 2   /* OCR, sem CRC */

NA_RAM static u8 sd_cmd(u8 indice, u32 arg, u8 tipo)
{
    u16 c = (u16)((indice & 0x3F) | 0x2040);
    if (tipo == R2)      c |= 0x0180;
    else if (tipo == R1) c |= 0x0100;
    return enviar(indice, arg, c, tipo == R2);
}

/* comando com bloco de dados: 0 = aceito */
NA_RAM static u8 cmd_dados(u8 indice, u16 cmd, u32 lba)
{
    u32 end = sd_info.alta_cap ? lba : (lba << 9);
    SDR(0x21C) = 0x0200;
    SDR(0x220) = 0x0200;
    if (enviar(indice, end, cmd, 0)) return 1;
    return 0;
}

/* -- quadros */
NA_RAM void sd_poll_quadro(void)
{
    u8 vb = (VDP_CTRL16 & VDP_ST_VBLANK) ? 1 : 0;
    if (vb && !vb_ant) sd_quadros++;
    vb_ant = vb;
}

/* -- leitura e escrita de 1 setor.
 * So CMD17/CMD24: o CMD18 da Tectoy nunca e usado e, testado aqui,
 * desligou o console (12/2026). */

/* 256 words da FIFO em 16 rajadas, com os bytes trocados */
NA_RAM static u8 copiar_bloco(u16 *dst)
{
    u8 rajada;
    for (rajada = 0; rajada < 16; rajada++) {
        u32 t = LIMITE;
        while (!(SDR(0x248) & ST_DADO))
            if (--t == 0) return 1;
        __asm__ volatile (
            ".rept 16\n\t"
            "move.w (%1),%%d0\n\t"
            "ror.w #8,%%d0\n\t"
            "move.w %%d0,(%0)+\n\t"
            ".endr"
            : "+a"(dst)
            : "a"((volatile u16 *)0xB00300)
            : "d0", "memory");
        sd_poll_quadro();
    }
    return 0;
}

NA_RAM static void rastro(u8 passo, u16 valor);

/* rastro: passo A, valor 0017 comando, 0100 dados, 0200 ocupado */
NA_RAM static u8 ler_setor(u32 lba, u16 *dst)
{
    u32 t = LIMITE;
    u8 r;
    rastro(0xA, 0x0017);
    if (cmd_dados(17, 0x2351, lba)) return 1;
    rastro(0xA, 0x0100);
    SDR(0x202) = 0x0100;
    r = copiar_bloco(dst);
    SDR(0x202) = 0x0000;
    if (r) return falhou(SDR(0x244));
    rastro(0xA, 0x0200);
    while ((SDR(0x248) & ST_OCUP) && --t) ;
    SDR(0x244) = 0xFFFF;
    return 0;
}

/* Prazo em quadros de video, que nao depende do clock do 68K. O teto de
 * voltas cobre a tela desligada (o bit de vblank fica sempre em 1). */
typedef struct { u16 q0; u32 voltas; } Prazo;

NA_RAM static void prazo_iniciar(Prazo *p)
{
    p->q0 = sd_quadros;
    p->voltas = 0;
}

NA_RAM static u8 prazo_acabou(Prazo *p, u16 quadros)
{
    sd_poll_quadro();
    return (u16)(sd_quadros - p->q0) >= quadros || ++p->voltas > 400000UL;
}

/* Diagnostico: o driver escreve o passo na tela sozinho, direto no VDP.
 * Nada da ROM pode rodar aqui: com o 68K no clock rapido, codigo da ROM
 * quebra (address error). */
NA_RAM static void rastro_car(u8 c)
{
    VDP_DATA16 = (u16)((AMARELO << 13) | (TEXTO_TILE0 + c - 32));
}

NA_RAM static void rastro(u8 passo, u16 valor)
{
    u16 end;
    s8 i;
    sd_info.passo = passo;
    if (!sd_rastro_linha) return;
    end = (u16)(PLANO_A + ((u16)sd_rastro_linha * PLANO_LARG + 14) * 2);
    VDP_CTRL32 = 0x40000000UL | ((u32)(end & 0x3FFF) << 16) | (end >> 14);
    rastro_car((u8)(passo < 10 ? '0' + passo : 'A' - 10 + passo));
    rastro_car(' ');
    for (i = 12; i >= 0; i -= 4) {
        u8 n = (u8)((valor >> i) & 0xF);
        rastro_car((u8)(n < 10 ? '0' + n : 'A' - 10 + n));
    }
}

/* espera o estado "tran" (4) por CMD13, como L_FF07C6 + L_FF0774:
 * 10 falhas seguidas do comando desistem. No erro, ultimo_flag = status.
 * Rastro: tentativa no byte alto; $AA = enviando, senao o estado. */
NA_RAM static u8 esperar_tran(u8 passo, u16 quadros)
{
    Prazo p;
    u8 falhas = 0, tentativas = 0;
    prazo_iniciar(&p);
    for (;;) {
        u8 r;
        rastro(passo, (u16)((++tentativas << 8) | 0xAA));
        r = sd_cmd(13, (u32)sd_info.rca << 16, R1);
        rastro(passo, (u16)((tentativas << 8) | (r ? 0xEE : (resp[0] >> 9) & 0xF)));
        if (r == 0) {
            falhas = 0;
            if (((resp[0] >> 9) & 0xF) == 4) return 0;
            sd_info.ultimo_flag = resp[0];
        } else if (++falhas >= 10) {
            return 1;
        }
        if (prazo_acabou(&p, quadros)) return 1;
    }
}

NA_RAM static u8 esperar_livre(u16 quadros)
{
    Prazo p;
    prazo_iniciar(&p);
    while (SDR(0x248) & ST_OCUP) {
        rastro(5, SDR(0x248));
        if (prazo_acabou(&p, quadros)) return falhou(SDR(0x248));
    }
    return 0;
}

/* Saindo da sessao logo depois de gravar, o console as vezes trava. Com um
 * comando que da timeout antes de sair (CMD13 de descarte), ele sempre volta
 * e o sd_iniciar seguinte funciona. Sem folga, o setor grava em ~2 quadros. */
u16 sd_folga = 0;
u8  sd_descarte = 1;

NA_RAM static void folga(void)
{
    Prazo p;
    prazo_iniciar(&p);
    while (!prazo_acabou(&p, sd_folga)) rastro(9, (u16)(sd_quadros - p.q0));
}

/* Caminho da Tectoy (L_FF12F6): tran, CMD24, 16 rajadas de 16 words,
 * de novo tran (o cartao sai de "prg"), ocupado. Grava certo: conferido
 * lendo o cartao no PC. */
NA_RAM static u8 escrever_setor(u32 lba, const u16 *src)
{
    u8 rajada, k;
    rastro(1, 0);
    sd_marco('W', (u16)lba);
    if (esperar_tran(1, 60)) return 1;
    sd_marco('T', resp[0]);
    rastro(2, 0);
    if (cmd_dados(24, 0x2758, lba)) return 1;
    sd_marco('C', SDR(0x248));
    for (rajada = 0; rajada < 16; rajada++) {
        u32 t = LIMITE;
        rastro(3, rajada);
        while (!(SDR(0x248) & ST_LIVRE))
            if (--t == 0) return falhou(SDR(0x244));
        for (k = 0; k < 16; k++) {
            u16 w = *src++;
            SDR(0x300) = (u16)((w << 8) | (w >> 8));
        }
    }
    sd_marco('4', SDR(0x244));
    sd_marco('8', SDR(0x248));
    SDR(0x244) = 0xFFFF;
    if (esperar_tran(4, 120)) return 1;
    sd_marco('T', resp[0]);
    if (esperar_livre(60)) return 1;
    sd_marco('8', SDR(0x248));
    if (sd_folga) folga();
    if (sd_descarte) sd_marco('X', esperar_tran(0xE, 60) ? 0xEEEE : resp[0]);
    rastro(0, 0);
    return 0;
}

/* -- inicializacao */
NA_RAM static u8 iniciar_cartao(u8 quatro_bits)
{
    u16 tent;
    u32 arg41;
    u32 rca;

    depuracao_etapa = "SD: CMD0";
    rastro(0xB, 0x0000);
    sd_marco('B', 0);
    sd_clock(0x24, 0);
    rastro(0xB, 0x0001);
    sd_marco('B', 1);
    SDR(0x21C) = 0x0200;
    if (enviar(0, 0, 0x8000, 0)) return SD_ERRO_CMD0;
    rastro(0xB, 0x0002);
    sd_marco('B', 2);
    atraso(2000);

    depuracao_etapa = "SD: ACMD41";
    arg41 = sd_cmd(8, 0x000001AA, R1) == 0 ? 0x40FF0000UL : 0x00FF0000UL;  /* v2: pede SDHC */
    rastro(0xB, 0x0003);
    sd_marco('B', 3);
    for (tent = 0; tent < 1000; tent++) {
        rastro(0xB, (u16)(0x1000 | tent));
        if (sd_cmd(55, 0, R1) || sd_cmd(41, arg41, R3)) return SD_ERRO_ACMD41;
        if (resp[1] & 0x8000) break;           /* OCR bit 31: pronto */
        atraso(500);
    }
    if (tent >= 1000) return SD_ERRO_ACMD41;
    sd_info.ocr = ((u32)resp[1] << 16) | resp[0];
    sd_info.alta_cap = (resp[1] & 0x4000) ? 1 : 0;

    depuracao_etapa = "SD: CMD2/3/9/7";
    rastro(0xB, 0x2000);
    sd_marco('B', 4);
    if (sd_cmd(2, 0, R2)) return SD_ERRO_CMD2;
    if (sd_cmd(3, 0, R1)) return SD_ERRO_CMD3;
    sd_info.rca = resp[1];
    rca = (u32)sd_info.rca << 16;
    sd_cmd(9, rca, R2);                         /* CSD: a Tectoy le e nao usa */
    if (sd_cmd(7, rca, R1)) return SD_ERRO_CMD7;

    sd_info.quatro_bits = 0;
    if (quatro_bits) {
        /* SD_IniciarCartao(1,1,0): clock rapido, ACMD42(0), ACMD6(2) */
        depuracao_etapa = "SD: 4 BITS";
        rastro(0xB, 0x3000);
        sd_marco('B', 5);
        sd_clock(1, 1);
        if (sd_cmd(55, rca, R1) || sd_cmd(42, 0, R1) ||
            sd_cmd(55, rca, R1) || sd_cmd(6, 2, R1))
            return SD_ERRO_4BITS;
        sd_info.quatro_bits = 1;
    }
    return SD_OK;
}

NA_RAM static u8 transferir(u32 lba, u16 n, u16 *p, u8 escrita)
{
    RkRapido c;
    u8 r = 0;
    entrar(&c);
    if (escrita && sd_rom_copia) {
        houve_escrita = 1;
        rom_fotografar();
    }
    for (; n && !r; n--, lba++, p += 256) {
        if (escrita) {
            /* sem segunda tentativa: um CMD0 no meio de uma gravacao e pior */
            if (escrever_setor(lba, p)) r = SD_ERRO_ESCRITA;
            continue;
        }
        if (ler_setor(lba, p) == 0) continue;
        /* leitura falhou no meio: reinicia o cartao e tenta mais uma vez */
        iniciar_cartao(sd_info.quatro_bits);
        if (ler_setor(lba, p)) r = SD_ERRO_LEITURA;
    }
    sair(&c);
    return r;
}

NA_RAM u8 sd_ler(u32 lba, u16 n, void *buf)
{
    depuracao_etapa = "SD: LER";
    return transferir(lba, n, (u16 *)buf, 0);
}

/* Gravar no cartao estraga parte do programa na SDRAM (12/2026: o console
 * travava ao voltar ao programa; conferindo e consertando a partir de uma
 * copia, gravou e voltou). Chamar antes da primeira gravacao. */
void sd_proteger_programa(u32 end_programa, u32 end_copia)
{
    sdram_escrever(end_copia, (const void *)0, ROM_BLOCOS * 1024UL);
    sd_rom_sdram = end_programa;
    sd_rom_copia = end_copia;
}

/* depois de gravar, o cartao so volta a responder reiniciado */
u8 sd_voltar(void)
{
    return sd_iniciar();
}

/* Um setor por sessao: o comando seguinte a uma gravacao nao e atendido,
 * entao o cartao e reiniciado antes de cada setor. */
u8 sd_escrever_lista(const u32 *lba, const u16 *const *buf, u16 n)
{
    u16 i;
    for (i = 0; i < n; i++) {
        if (i && sd_voltar()) return SD_ERRO_ESCRITA;
        if (sd_escrever(lba[i], 1, buf[i])) return SD_ERRO_ESCRITA;
    }
    return SD_OK;
}

NA_RAM u8 sd_escrever(u32 lba, u16 n, const void *buf)
{
    depuracao_etapa = "SD: ESCREVER";
    return transferir(lba, n, (u16 *)buf, 1);
}

/* tenta 4 bits; se o setor 0 nao vier certo, cai para 1 bit */
NA_RAM u8 sd_iniciar(void)
{
    RkRapido c;
    u8 r;
    memset(&sd_info, 0, sizeof(sd_info));
    entrar(&c);
    depuracao_etapa = "SD: PREPARAR HARDWARE";
    preparar_hardware();
    r = iniciar_cartao(1);
    if (r == SD_OK && (ler_setor(0, setor_teste) || setor_teste[255] != 0x55AA)) {
        r = iniciar_cartao(0);
        if (r == SD_OK && ler_setor(0, setor_teste))
            r = SD_ERRO_LEITURA;
    }
    sair(&c);
    return r;
}
