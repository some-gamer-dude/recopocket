#include <string.h>
#include "ngpc.h"
#include "t900_rt.h"
#include <stdio.h>
#include <stdlib.h>
uint8_t bus_r8(uint32_t a);
static uint8_t *load(const char *p,size_t*n){FILE*f=fopen(p,"rb");fseek(f,0,SEEK_END);*n=(size_t)ftell(f);fseek(f,0,SEEK_SET);uint8_t*b=malloc(*n);fread(b,1,*n,f);fclose(f);return b;}
#define R(a) bus_r8(0x8000+(a))
int main(int argc,char**argv){size_t nb,nr;uint8_t*bios=load(argv[1],&nb),*rom=load(argv[2],&nr);int fe=atoi(argv[3]);
 ngpc_init(bios,nb,rom,nr);ngpc_use_blocks(0);
 static unsigned seen[4096][4];int ns=0;
 for(int f=0;f<=fe;f++){for(int s=0;s<(int)LINES_TOTAL;s++){ngpc_set_buttons(f>150&&f%30<6?BTN_A:0,f>=3&&f<43);ngpc_run(LINE_FC);
   if(f>=1500&&s==160){unsigned v[4]={R(2),R(3),R(4),R(5)};int k;for(k=0;k<ns;k++)if(!memcmp(seen[k],v,sizeof v))break;if(k==ns&&ns<4096){memcpy(seen[ns++],v,sizeof v);}}}}
 for(int k=0;k<ns;k++)printf("X=%u Y=%u W=%u H=%u\n",seen[k][0],seen[k][1],seen[k][2],seen[k][3]);return 0;}
