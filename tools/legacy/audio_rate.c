#include "ngpc.h"
#include <stdio.h>
#include <stdlib.h>
static uint8_t *load(const char *p, size_t *n){FILE*f=fopen(p,"rb");fseek(f,0,SEEK_END);*n=ftell(f);fseek(f,0,SEEK_SET);uint8_t*b=malloc(*n);fread(b,1,*n,f);fclose(f);return b;}
int main(int c,char**v){size_t nb,nr;uint8_t*b=load(v[1],&nb),*r=load(v[2],&nr);ngpc_init(b,nb,r,nr);size_t tot=0;static int16_t buf[4096];
 int N=atoi(v[3]);for(int f=0;f<N;f++){ngpc_set_buttons(0,f>=3&&f<43);for(int s=0;s<LINES_TOTAL;s++)ngpc_run(LINE_FC);size_t a=ngpc_audio_available();while(a){size_t k=a>2048?2048:a;ngpc_audio_read(buf,k);tot+=k;a-=k;}}
 printf("frames %d samples %zu = %.2f per frame; at 59.95 Hz = %.1f Hz sample rate\n",N,tot,(double)tot/N,(double)tot/N*FC_HZ/(double)FRAME_FC);}
