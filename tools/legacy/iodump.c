#include "ngpc.h"
#include "t900_rt.h"
#include <stdio.h>
#include <stdlib.h>
static uint8_t *load(const char *p,size_t*n){FILE*f=fopen(p,"rb");fseek(f,0,SEEK_END);*n=(size_t)ftell(f);fseek(f,0,SEEK_SET);uint8_t*b=malloc(*n);fread(b,1,*n,f);fclose(f);return b;}
int main(int argc,char**argv){size_t nb,nr;uint8_t*bios=load(argv[1],&nb),*rom=load(argv[2],&nr);int frames=atoi(argv[3]);
 ngpc_init(bios,nb,rom,nr);ngpc_use_blocks(0);uint8_t*io=ngpc_io();
 for(int f=0;f<frames;f++)for(int s=0;s<(int)LINES_TOTAL;s++){ngpc_set_buttons(f>150&&f%30<6?BTN_A:0,f>=3&&f<43);ngpc_run(LINE_FC);}
 for(int a=0x20;a<0x60;a+=16){printf("%02X:",a);for(int i=0;i<16;i++)printf(" %02X",io[a+i]);printf("\n");}
 printf("serial regs raw io 50..57:");for(int i=0x50;i<0x58;i++)printf(" %02X",io[i]);printf("\n");return 0;}
