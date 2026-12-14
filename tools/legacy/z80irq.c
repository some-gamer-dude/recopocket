#include "ngpc.h"
#include "z80.h"
#include <stdio.h>
#include <stdlib.h>
static uint8_t *load(const char *p, size_t *n){FILE*f=fopen(p,"rb");fseek(f,0,SEEK_END);*n=ftell(f);fseek(f,0,SEEK_SET);uint8_t*b=malloc(*n);fread(b,1,*n,f);fclose(f);return b;}
static long irqs; static void hk(z80_cpu *z){ if (z->pc == 0x0038) irqs++; }
int main(int c,char**v){size_t nb,nr;uint8_t*b=load(v[1],&nb),*r=load(v[2],&nr);ngpc_init(b,nb,r,nr);ngpc_set_z80_hook(hk);
 int N=atoi(v[3]);for(int f=0;f<N;f++){ngpc_set_buttons(0,f>=3&&f<43);for(int s=0;s<LINES_TOTAL;s++)ngpc_run(LINE_FC);}
 printf("frames %d, Z80 IRQ entries %ld = %.1f Hz\n",N,irqs,irqs/(N*102485.0/6144000.0));}
