#include "ngpc.h"
#include <stdio.h>
#include <stdlib.h>
static uint8_t *load(const char *p, size_t *n){FILE*f=fopen(p,"rb");fseek(f,0,SEEK_END);*n=ftell(f);fseek(f,0,SEEK_SET);uint8_t*b=malloc(*n);fread(b,1,*n,f);fclose(f);return b;}
int main(int argc,char**argv){ size_t nb,nr; uint8_t*bios=load(argv[1],&nb),*rom=load(argv[2],&nr); ngpc_init(bios,nb,rom,nr); ngpc_use_blocks(0);
 int n=atoi(argv[3]); uint64_t lastwd=0; t900_cpu*c=ngpc_cpu();
 for(int f=0;f<n;f++){ for(int l=0;l<199;l++){ ngpc_set_buttons((f>150&&(f%30)<6)?BTN_A:0,f==3&&l==0); ngpc_run(515); if(ngpc_stat(4)!=lastwd){ lastwd=ngpc_stat(4); printf("wd expiry #%llu frame %d line %d pc=%06X WDMOD=%02X\n",(unsigned long long)lastwd,f,l,c->pc,ngpc_io()[0x6E]); } } }
 return 0;}
