/* run BIOS+ROM, count how often the pc lands on each address listed in a file */
#include "ngpc.h"
#include "t900_rt.h"
#include <stdio.h>
#include <stdlib.h>
static uint8_t *load(const char *p, size_t *n){FILE*f=fopen(p,"rb");if(!f){perror(p);exit(2);}fseek(f,0,SEEK_END);*n=(size_t)ftell(f);fseek(f,0,SEEK_SET);uint8_t*b=malloc(*n);if(fread(b,1,*n,f)!=*n)exit(2);fclose(f);return b;}
static uint32_t cnt[1<<24>>0 ? 1 : 1];
int main(int argc,char**argv){
  size_t nb,nr; uint8_t*bios=load(argv[1],&nb),*rom=load(argv[2],&nr); int frames=atoi(argv[3]);
  uint8_t *mark=calloc(1<<24,1); uint32_t *hit=calloc(1<<24,4); int nm=0;
  FILE*f=fopen(argv[4],"r"); unsigned a; while(fscanf(f,"%x",&a)==1){mark[a&0xFFFFFF]=1;nm++;} fclose(f);
  ngpc_init(bios,nb,rom,nr); ngpc_use_blocks(0); t900_cpu*c=ngpc_cpu();
  int cart=-1; unsigned long long total=0, uniq=0;
  for(int fr=0;fr<frames;fr++) for(int s=0;s<(int)LINES_TOTAL;s++){
    ngpc_set_buttons(fr>150&&fr%30<6?BTN_A:0, fr==3&&s==0);
    uint64_t end=LINE_FC; /* advance one line in single steps */
    uint64_t start=ngpc_fc();
    while(ngpc_fc()-start<end){ uint32_t pc=c->pc&0xFFFFFF; if(mark[pc]){ if(!hit[pc])uniq++; hit[pc]++; total++; } ngpc_run(1); }
  }
  printf("flagged=%d executed_addrs=%llu executions=%llu frames=%llu\n",nm,uniq,total,(unsigned long long)ngpc_stat(3));
  return 0;}
