/* Dumps decodability of opcode bytes per prefix class: "<prefix> <op> <len>" for defined entries. */
#include <stdio.h>
#include <string.h>
#include "t900.h"
static uint8_t m[16];
uint8_t bus_r8(uint32_t a){return 0;} uint16_t bus_r16(uint32_t a){return 0;} uint32_t bus_r32(uint32_t a){return 0;}
void bus_w8(uint32_t a,uint8_t v){} void bus_w16(uint32_t a,uint16_t v){} void bus_w32(uint32_t a,uint32_t v){}
uint8_t bus_fetch8(uint32_t a){ return a<16 ? m[a] : 0; }
void (*t900_swi1_hook)(t900_cpu*); void t900_on_halt(t900_cpu*c){}
int main(void){
  static const uint8_t pre[] = {0x83,0x93,0xA3,0xB3,0xB0,0xC8,0xD8,0xE8,0xC7,0xD7,0xE7};
  for (int op=0; op<256; op++){ memset(m,0,16); m[0]=op; t900_insn i; printf("-- %02X %d\n",op,t900_decode(0,&i)); }
  for (unsigned p=0;p<sizeof pre;p++) for (int op=0; op<256; op++){
    memset(m,0,16); m[0]=pre[p]; int k=1;
    if(pre[p]==0xC7||pre[p]==0xD7||pre[p]==0xE7) m[k++]=0xE0;
    m[k]=op; t900_insn i; printf("%02X %02X %d\n",pre[p],op,t900_decode(0,&i));
  }
}
