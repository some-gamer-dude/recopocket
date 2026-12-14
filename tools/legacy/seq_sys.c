#include "ngpc.h"
#include "t900.h"
#include <stdio.h>
#include <stdlib.h>
static uint8_t *load(const char *p, size_t *n){FILE*f=fopen(p,"rb");fseek(f,0,SEEK_END);*n=ftell(f);fseek(f,0,SEEK_SET);uint8_t*b=malloc(*n);fread(b,1,*n,f);fclose(f);return b;}
int main(int argc,char**argv){ size_t nb,nr; uint8_t*bios=load(argv[1],&nb),*rom=load(argv[2],&nr); ngpc_init(bios,nb,rom,nr); ngpc_use_blocks(0);
 int n=atoi(argv[3]); int cnt=atoi(argv[4]); t900_cpu*c=ngpc_cpu(); int in=0, printed=0; uint32_t last=0;
 for(int f=0;f<n && printed<cnt;f++){ for(int l=0;l<199 && printed<cnt;l++){ ngpc_set_buttons((f>150&&(f%30)<6)?BTN_A:0,f==3&&l==0);
   for(int k=0;k<515/2 && printed<cnt;k++){ ngpc_run(2); uint32_t pc=c->pc; if(!in && pc>=0x200000 && pc<0x400000) in=1; if(in && pc!=last){ int bios_pc=pc>=0xFF0000; static int lastb=-1; if(bios_pc!=lastb){ printf("f%d l%d %06X %s\n",f,l,pc,bios_pc?"->BIOS":"->CART"); lastb=bios_pc; printed++; } last=pc; } } } }
 return 0;}
