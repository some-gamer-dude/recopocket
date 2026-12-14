/* Recursive-descent decode coverage scan: reports undefined opcodes reachable from the entry points. */
#include "../src/core/t900.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint8_t *img; /* 16 MiB */
static uint8_t *cov; static uint32_t rom_lo, rom_n, rom_hi_n;
static int inmap(uint32_t a){ a&=0xFFFFFF; return a>=0xFF0000 || (a>=0x200000 && a<0x200000+rom_n) || (a>=0x800000 && a<0x800000+rom_hi_n); }
uint8_t bus_fetch8(uint32_t a) { return img[a & 0xFFFFFF]; }
uint8_t bus_r8(uint32_t a){return img[a&0xFFFFFF];} uint16_t bus_r16(uint32_t a){return bus_r8(a)|bus_r8(a+1)<<8;}
uint32_t bus_r32(uint32_t a){return bus_r16(a)|(uint32_t)bus_r16(a+2)<<16;}
void bus_w8(uint32_t a,uint8_t v){} void bus_w16(uint32_t a,uint16_t v){} void bus_w32(uint32_t a,uint32_t v){}
void (*t900_swi1_hook)(t900_cpu*c); void t900_on_halt(t900_cpu*c){}

static uint32_t *wl; static size_t nwl, cap;
static void push_wl(uint32_t a){ a&=0xFFFFFF; if(cov[a])return; if(nwl==cap){cap=cap?cap*2:1024;wl=realloc(wl,cap*4);} wl[nwl++]=a; }

static uint8_t *load(const char*p,size_t*n){FILE*f=fopen(p,"rb");if(!f)return 0;fseek(f,0,SEEK_END);*n=ftell(f);fseek(f,0,SEEK_SET);uint8_t*b=malloc(*n);fread(b,1,*n,f);fclose(f);return b;}

int main(int argc,char**argv){
  img=calloc(1,1<<24); cov=calloc(1,1<<24);
  size_t n; uint8_t*b=load(argv[1],&n); memcpy(img+0xFF0000,b,n>65536?65536:n); free(b);
  size_t rn=0;
  if(argc>2){ b=load(argv[2],&rn); if(rn>0x200000){ memcpy(img+0x200000,b,0x200000); memcpy(img+0x800000,b+0x200000,rn-0x200000); rom_n=0x200000; rom_hi_n=rn-0x200000;} else {memcpy(img+0x200000,b,rn); rom_n=rn;} free(b);}
  push_wl(bus_r32(0xFFFF00));
  for(uint32_t a=0xFFFF04;a<0xFFFF80;a+=4){uint32_t t=bus_r32(a)&0xFFFFFF; if(t>=0xFF0000) push_wl(t);}
  for(uint32_t a=0xFFFE00;a<0xFFFF00;a+=4){uint32_t t=bus_r32(a)&0xFFFFFF; if(t>=0xFF0000) push_wl(t);}
  if(argc>2) push_wl(bus_r32(0x20001C));
  int verbose = argc>3;
  size_t ninsn=0,nundef=0;
  while(nwl){
    uint32_t pc=wl[--nwl];
    for(;;){
      pc&=0xFFFFFF; if(cov[pc])break; if(!inmap(pc)){ if(verbose) printf("OUT @%06X\n",pc); break; }
      t900_insn in;
      bool ok=t900_decode(pc,&in);
      if(!ok){ nundef++; if(verbose||nundef<=10){ printf("UNDEF @%06X: %02X %02X %02X %02X %02X %02X\n",pc,img[pc],img[pc+1],img[pc+2],img[pc+3],img[pc+4],img[pc+5]); } break; }
      for(int k=0;k<in.len;k++) cov[(pc+k)&0xFFFFFF]=1;
      ninsn++;
      if(verbose){ char s[96]; t900_disasm(&in,s,sizeof s); printf("%06X: %s\n",pc,s); }
      uint32_t nx=pc+in.len;
      switch(in.op){
        case OP_JP: case OP_JR: case OP_JRL: case OP_CALL: case OP_CALR:
          if(in.a.kind==K_IMM) push_wl(in.a.val);
          if((in.op==OP_JP||in.op==OP_JR||in.op==OP_JRL)&&in.cc==8) goto done;
          if(in.op==OP_JP&&in.a.kind!=K_IMM&&in.cc==8) goto done;
          break;
        case OP_DJNZ: push_wl(nx+in.b.val); break;
        case OP_RET: if(in.cc==8) goto done; break;
        case OP_RETD: case OP_RETI: goto done;
        default: break;
      }
      pc=nx;
    }
    done:;
  }
  printf("%zu insns, %zu undefined\n",ninsn,nundef);
  return nundef!=0;
}
