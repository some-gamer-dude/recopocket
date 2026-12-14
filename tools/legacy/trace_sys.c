#include "ngpc.h"
#include "t900_rt.h"
#include <stdio.h>
#include <stdlib.h>
static uint8_t *load(const char *p, size_t *n){FILE*f=fopen(p,"rb");fseek(f,0,SEEK_END);*n=ftell(f);fseek(f,0,SEEK_SET);uint8_t*b=malloc(*n);fread(b,1,*n,f);fclose(f);return b;}
int main(int argc,char**argv){ size_t nb,nr; uint8_t*bios=load(argv[1],&nb),*rom=load(argv[2],&nr); ngpc_init(bios,nb,rom,nr); ngpc_use_blocks(0);
 t900_cpu*c=ngpc_cpu(); static uint32_t ring[256]; unsigned n=0; long limit=argc>3?atol(argv[3]):400000;
 int phase=0; unsigned long hold=0; for(long i=0;i<limit;i++){ if(c->halted){ if(phase==0){ phase=1; ngpc_set_buttons(0,1); n=0; hold=i; } else if(phase==2) break; }
   if(phase==1 && i-hold>2000){ ngpc_set_buttons(0,0); phase=2; }
   ring[n++&255]=c->pc; ngpc_run(1);} 
 { uint8_t*io=ngpc_io(); { uint8_t*r=ngpc_ram(); printf("6FCC=%02X%02X%02X%02X 6440=%02X%02X%02X%02X 6F85=%02X 6F86=%02X 6F83=%02X B3? \n", r[(0x6FCF) - 0x4000],r[(0x6FCE) - 0x4000],r[(0x6FCD) - 0x4000],r[(0x6FCC) - 0x4000], r[(0x6443) - 0x4000],r[(0x6442) - 0x4000],r[(0x6441) - 0x4000],r[(0x6440) - 0x4000], r[(0x6F85) - 0x4000], r[(0x6F86) - 0x4000], r[(0x6F83) - 0x4000]); } printf("vcounts: INT0=%u INT4=%u INT5=%u T0=%u T1=%u T2=%u T3=%u AD=%u\n",ngpc_vector_count(V_INT0),ngpc_vector_count(V_INT4),ngpc_vector_count(V_INT5),ngpc_vector_count(V_INTT0),ngpc_vector_count(V_INTT1),ngpc_vector_count(V_INTT2),ngpc_vector_count(V_INTT3),ngpc_vector_count(V_INTAD)); printf("IO70-7A:"); for(int r=0x70;r<=0x7A;r++) printf(" %02X",io[r]); printf("  8000=%02X iff=%d irq=%llu frames=%llu 64E6=%02X 6F82=%02X 6C59=%02X 6C5B=%02X 6C5C=%02X\n",ngpc_vram()[0],c->iff,(unsigned long long)ngpc_stat(1),(unsigned long long)ngpc_stat(3),ngpc_ram()[0x64E6-0x4000],ngpc_ram()[0x6F82-0x4000],ngpc_ram()[0x6C59-0x4000],ngpc_ram()[0x6C5B-0x4000],ngpc_ram()[0x6C5C-0x4000]); }
 printf("halted=%d pc=%06X after %u units\n",c->halted,c->pc,n);
 for(unsigned k=n>80?n-80:0;k<n;k++){ t900_insn in; char s[96]="?"; if(t900_decode(ring[k&255],&in)) t900_disasm(&in,s,sizeof s); printf("%06X: %s\n",ring[k&255],s);} return 0;}
