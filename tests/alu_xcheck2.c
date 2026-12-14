/* Independent models for shifts/rotates, logic flags, INC/DEC and the DAA table (Appendix A CPU900H-68). */
#include <stdio.h>
#include <stdint.h>
#include "t900_alu.h"
static uint64_t s = 1234567890123ull;
static uint32_t rnd(void){ s ^= s<<13; s ^= s>>7; s ^= s<<17; return (uint32_t)(s>>16); }
static int par(uint32_t v){ int p=0; while(v){p^=v&1;v>>=1;} return !p; }
int main(void){
  long n=0,bad=0;
  for (int sz=1; sz<=4; sz<<=1) {
    int B=sz*8; uint64_t M = B==32?0xFFFFFFFFull:((1ull<<B)-1);
    for (long it=0; it<200000; it++) {
      uint32_t v=rnd()&M; int cin=rnd()&1; int cnt=1+rnd()%16; if (it<64) { v = it&1?M:0; }
      for (int k=0;k<8;k++) {
        uint64_t r; int C;
        switch(k){
          case 0: { int m=cnt%B; r = m? ((v<<m)|(v>>(B-m)))&M : v; C = r&1; break; }
          case 1: { int m=cnt%B; r = m? ((v>>m)|((uint64_t)v<<(B-m)))&M : v; C = (r>>(B-1))&1; break; }
          case 2: { int W=B+1; uint64_t x=((uint64_t)cin<<B)|v, WM=(1ull<<W)-1; int m=cnt%W;
                    x = m? ((x<<m)|(x>>(W-m)))&WM : x; r=x&M; C=(x>>B)&1; break; }
          case 3: { int W=B+1; uint64_t x=((uint64_t)cin<<B)|v, WM=(1ull<<W)-1; int m=cnt%W;
                    x = m? ((x>>m)|(x<<(W-m)))&WM : x; r=x&M; C=(x>>B)&1; break; }
          case 4: case 6: r = cnt>=B?0:(((uint64_t)v<<cnt)&M); C = cnt>B?0:(cnt==0?cin:(int)((v>>(B-cnt))&1)); break;
          case 5: { int64_t sv = B==32?(int32_t)v:((v>>(B-1))&1? (int64_t)v-(int64_t)(1ull<<B):(int64_t)v);
                    int sh = cnt>=B?B-1:cnt; r=(uint64_t)(sv>>sh)&M; C = cnt>B? (int)((v>>(B-1))&1) : (int)((v>>(cnt-1))&1); break; }
          default: r = cnt>=B?0:(v>>cnt); C = cnt>B?0:(int)((v>>(cnt-1))&1); break;
        }
        uint8_t f = cin?FL_C:0; uint32_t got = t9_shift(&f,sz,k,v,cnt);
        uint8_t e = (r&(1ull<<(B-1))?FL_S:0)|(r==0?FL_Z:0)|(par((uint32_t)r)?FL_V:0)|(C?FL_C:0);
        n++; if (got!=(uint32_t)r || f!=e){ if(bad++<10) printf("shift k=%d sz=%d v=%X cnt=%d cin=%d exp %X/%02X got %X/%02X\n",k,sz,v,cnt,cin,(uint32_t)r,e,got,f); }
      }
      uint32_t a=rnd()&M,b=rnd()&M;
      for (int k=0;k<3;k++){
        uint32_t r = k==0?a&b:k==1?a|b:a^b; uint8_t f=0xFF; uint32_t got = k==0?t9_and(&f,sz,a,b):k==1?t9_or(&f,sz,a,b):t9_xor(&f,sz,a,b);
        uint8_t e=(r&(1u<<(B-1))?FL_S:0)|(r==0?FL_Z:0)|(k==0?FL_H:0)|(par(r)?FL_V:0);
        n++; if(got!=r||f!=e){ if(bad++<10) printf("logic k=%d\n",k); }
      }
      if (sz<4) { /* INC/DEC #3 : C preserved, N=0/1 */
        uint32_t d=1+rnd()%8; uint8_t f=rnd()&FL_C, c0=f; uint32_t got=t9_inc(&f,sz,a,d); uint8_t t; uint32_t er=t9_add(&t,sz,a,d,0);
        uint8_t e=(t&~FL_C)|c0; n++; if(got!=er||f!=e){ if(bad++<10) printf("inc\n"); }
        f=c0; got=t9_dec(&f,sz,a,d); er=t9_sub(&t,sz,a,d,0); e=(t&~FL_C)|c0; n++; if(got!=er||f!=e||!(f&FL_N)){ if(bad++<10) printf("dec\n"); }
      }
    }
  }
  /* DAA table, every defined row, every upper/lower nibble in range */
  struct { int N,C,H,u0,u1,l0,l1,add,c; } T[] = {
    {0,0,0,0,9,0,9,0x00,0},{0,0,0,0,8,0xA,0xF,0x06,0},{0,0,1,0,9,0,3,0x06,0},{0,0,0,0xA,0xF,0,9,0x60,1},
    {0,0,0,9,0xF,0xA,0xF,0x66,1},{0,0,1,0xA,0xF,0,3,0x66,1},{0,1,0,0,2,0,9,0x60,1},{0,1,0,0,2,0xA,0xF,0x66,1},{0,1,1,0,3,0,3,0x66,1},
    {1,0,0,0,9,0,9,0x00,0},{1,0,1,0,8,6,0xF,0xFA,0},{1,1,0,7,0xF,0,9,0xA0,1},{1,1,1,6,0xF,6,0xF,0x9A,1} };
  for (unsigned t=0;t<sizeof T/sizeof T[0];t++) for(int u=T[t].u0;u<=T[t].u1;u++) for(int l=T[t].l0;l<=T[t].l1;l++){
    uint8_t a=(u<<4)|l, f=(T[t].N?FL_N:0)|(T[t].C?FL_C:0)|(T[t].H?FL_H:0);
    uint8_t got=t9_daa(&f,a), er=(uint8_t)(a+T[t].add); n++;
    if(got!=er || ((f&FL_C)!=0)!=T[t].c || ((f&FL_N)!=0)!=T[t].N){ if(bad++<10) printf("daa row %u a=%02X exp %02X c%d got %02X f=%02X\n",t,a,er,T[t].c,got,f); }
  }
  printf("%ld checks, %ld mismatches\n",n,bad); return bad!=0;
}
