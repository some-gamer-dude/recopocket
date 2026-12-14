#include <string.h>
#include "ngpc.h"
#include <stdio.h>
#include <stdlib.h>
static uint8_t *load(const char *p, size_t *n){FILE*f=fopen(p,"rb");if(!f)return 0;fseek(f,0,SEEK_END);*n=ftell(f);fseek(f,0,SEEK_SET);uint8_t*b=malloc(*n);fread(b,1,*n,f);fclose(f);return b;}
int main(int c,char**v){size_t nb,nr;uint8_t*b=load(v[1],&nb),*r=load(v[2],&nr);uint8_t*o=malloc(nr);memcpy(o,r,nr);ngpc_init(b,nb,r,nr);
 int N=atoi(v[3]);for(int f=0;f<N;f++){ngpc_set_buttons((f>150&&f%30<6)?0x10:0,f>=3&&f<43);for(int s=0;s<LINES_TOTAL;s++)ngpc_run(LINE_FC);}
 size_t n;uint8_t*img=ngpc_cart_image(&n);size_t d=0;if(img&&n==nr)for(size_t i=0;i<n;i++)d+=img[i]!=o[i];
 printf("%s dirty=%d changed_bytes=%zu\n",v[2],ngpc_cart_dirty(),d);}
