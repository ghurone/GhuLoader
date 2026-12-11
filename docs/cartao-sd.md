# O controlador do cartão SD

O RK2500 tem um controlador SD em hardware, parecido com um host SD/SDHC: o 68000 escreve o comando em registradores e lê os dados de uma FIFO. Os registradores ficam em `$B00200-$B003FF` e só existem no modo `$17`. O driver da Tectoy roda da RAM, porque durante as operações ele liga o modo SD no `JumpCtrl` (bit 5) e sobe o 68000 para o clock 2, e nesse estado o código da SDRAM não roda.

## Registradores

| Registrador | Uso |
|---|---|
| `$B00200-$B00216`, `$24C`, `$24E`, `$264`, `$266` | configuração inicial: `200 = 3`, `202 = $100`, `204 = 1`, `206 = 0`, `210 = 1`, `212 = 0`, `214 = $FFF0`, `216 = $FFAB`, `24C = 4`, `24E = 3`, `264 = $FF00`, `266 = $AB` |
| `$B00202` | o bit 8 liga e desliga o acesso à FIFO durante a leitura |
| `$B00208`, `$B00218` | divisor do clock do cartão: `$24` na inicialização |
| `$B0021C` | tamanho do bloco (`$200`) |
| `$B00220` | total de bytes da transferência |
| `$B00228`, `$B0022A` | argumento do comando, word baixa e alta |
| `$B0022C` | comando: bits 0-5 são o índice; `$40` e `$2000` sempre ligados; `$80` resposta longa (R2); `$100` confere o CRC da resposta; `$200` tem dados; `$400` escrita |
| `$B0022E` | `$8000` dispara o comando (`$8020` na troca de clock) |
| `$B00230…` | resposta: 3 words, ou 8 na resposta longa |
| `$B00244` | flags: bit 2 comando concluído, `$0700` timeout, `$B8C2` erros. Gravar `$FFFF` limpa |
| `$B00248` | status: bit 3 há dados na FIFO, bit 9 ocupado |
| `$B00300` | FIFO de dados, em words com os bytes trocados (é preciso girar cada word 8 bits) |

## Inicialização

1. Configuração inicial e clock lento (`$24`).
2. CMD0.
3. CMD8 com argumento `$1AA`, que detecta cartão versão 2.
4. CMD55 + ACMD41 com argumento `$40FF0000`, sem conferir CRC, repetidos até o bit 31 do OCR ligar. O bit 30 (CCS) indica SDHC, que endereça por setor; os outros cartões endereçam por byte.
5. CMD2, CMD3 (RCA) e CMD9 (CSD).

## Ler um setor

1. `228/22A` = endereço, `22C = $2351` (CMD17 com dados e CRC), `22E = $8000`.
2. Espera o bit 2 do `$244`. Um bit de `$B8C2` ou `$0700` é erro.
3. Grava `202 = $100` e lê 16 rajadas de 16 words, esperando o bit 3 do `$248` antes de cada uma.
4. Grava `202 = 0`, espera o bit 9 do `$248` apagar e grava `244 = $FFFF`.

O driver da Tectoy também tem leitura de vários setores (CMD18 + CMD12), mas o menu nunca usa: toda leitura é de um setor. Testar variações desse caminho desligou o console. A leitura de um setor com a cópia em assembly mediu 387 KB/s.

## Gravar

O caminho de escrita da Tectoy (CMD24) grava os dados certos, conferidos lendo o cartão no PC. Em volta dele valem estas regras:

- O modo SD (bit 5 do `JumpCtrl`) fica ligado só durante cada operação, como a Tectoy faz.
- `$B00202 = $0100` durante a entrega dos dados não grava e deixa o cartão sem responder até desligar.
- Depois dos dados, o `$B00244` não liga o bit 2: fica em `$0018`.
- Um setor por sessão. Depois de gravar, o cartão só volta a responder se for reiniciado.
- Gravar estraga parte do programa na SDRAM: cerca de um bloco de 1 KB do programa por setor gravado, em endereço ainda não identificado. Quem grava precisa guardar uma cópia do próprio código e consertar os blocos alterados antes de voltar a executá-los.

O controlador não cria arquivos: o lançador só reescreve setores de arquivos que já existem no cartão.
