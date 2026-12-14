#include "ngpc.h"
#include "t900_rt.h"
#include <stdio.h>
#include <stdlib.h>
extern const rt_block bios_blocks[]; extern const size_t bios_nblocks; extern const rt_block rom_blocks[]; extern const size_t rom_nblocks;
static uint8_t *load(const char *p, size_t *n){FILE*f=fopen(p,"rb");fseek(f,0,SEEK_END);*n=ftell(f);fseek(f,0,SEEK_SET);uint8_t*b=malloc(*n);fread(b,1,*n,f);fclose(f);return b;}
int main(int argc,char**argv){ size_t nb,nr; uint8_t*bios=load(argv[1],&nb),*rom=load(argv[2],&nr); int F=atoi(argv[3]),L=atoi(argv[4]);
 for(int mode=0;mode<2;mode++){ ngpc_init(bios,nb,rom,nr); rt_clear(); rt_register(bios_blocks,bios_nblocks); rt_register(rom_blocks,rom_nblocks); ngpc_use_blocks(mode); t900_cpu*c=ngpc_cpu();
  printf("mode %d\n",mode);
  for(int f=0;f<=F;f++) for(int l=0;l<199;l++){ ngpc_set_buttons((f>150&&(f%30)<6)?BTN_A:0,f==3&&l==0);
   if(f==F && l==L){ uint64_t t=ngpc_fc()+515; while(ngpc_fc()<t){ uint32_t pc=c->pc; uint64_t cy=c->cycles; ngpc_run(1); printf("  %06X cyc+%llu -> %06X fc=%llu\n",pc,(unsigned long long)(c->cycles-cy),c->pc,(unsigned long long)ngpc_fc()); } }
   else ngpc_run(515); } }
 return 0;}
