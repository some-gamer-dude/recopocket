#include "ngpc.h"
#include "psg.h"
#include <stdio.h>
#include <stdlib.h>
static uint8_t *load(const char *p, size_t *n){FILE*f=fopen(p,"rb");fseek(f,0,SEEK_END);*n=ftell(f);fseek(f,0,SEEK_SET);uint8_t*b=malloc(*n);fread(b,1,*n,f);fclose(f);return b;}
static int cur; static int nw;
static void tr(int port, uint8_t v){ if (nw++ < 400000) printf("frame %4d port %d val %02X\n", cur, port, v); }
int main(int c,char**v){size_t nb,nr;uint8_t*b=load(v[1],&nb),*r=load(v[2],&nr);ngpc_init(b,nb,r,nr);psg_set_trace(tr);
 int N=atoi(v[3]);for(cur=0;cur<N;cur++){ngpc_set_buttons(0,cur>=3&&cur<43);for(int s=0;s<LINES_TOTAL;s++)ngpc_run(LINE_FC);}
 printf("psg writes total %d\n",nw);}
