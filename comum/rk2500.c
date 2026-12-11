/* rk2500.c - rotinas do SoC que rodam da RAM */
#include "rk2500.h"
#include "md.h"

NA_RAM void rk_rapido_entrar(RkRapido *c)
{
    u16 t = 1000;
    __asm__ volatile ("move.w %%sr,%0" : "=d"(c->sr));
    __asm__ volatile ("move.w #0x2700,%%sr" ::: "memory");
    /* so devolve o barramento no fim se o Z80 estava com ele */
    c->z80_rodava = (Z80_BUSREQ & 0x0100) ? 1 : 0;
    Z80_BUSREQ = 0x0100;
    while ((Z80_BUSREQ & 0x0100) && --t) ;
    c->clk = RK_M68K_CLK;
    RK_M68K_CLK = 0x0002;
}

NA_RAM void rk_rapido_sair(const RkRapido *c)
{
    RK_M68K_CLK = c->clk;
    if (c->z80_rodava)
        Z80_BUSREQ = 0x0000;
    __asm__ volatile ("move.w %0,%%sr" : : "d"(c->sr) : "memory");
}
