/* Block dispatcher: address -> generated block; interpreter for addresses without a block. */
#include "t900_rt.h"
#include <stdlib.h>
#include <string.h>

uint32_t rt_dummy;
void (*rt_poll)(t900_cpu *c);
uint64_t rt_stat_blocks, rt_stat_interp;

static rt_block *tab;          /* open-addressing hash, power-of-two size */
static size_t cap, cnt;

static size_t hash(uint32_t a) { return (size_t)((a * 2654435761u) >> 8); }

static void grow(void) {
  size_t ncap = cap ? cap * 2 : 4096;
  rt_block *nt = calloc(ncap, sizeof *nt);
  for (size_t i = 0; i < cap; i++) if (tab[i].fn) {
    size_t h = hash(tab[i].addr) & (ncap - 1);
    while (nt[h].fn) h = (h + 1) & (ncap - 1);
    nt[h] = tab[i];
  }
  free(tab); tab = nt; cap = ncap;
}

void rt_clear(void) { free(tab); tab = NULL; cap = cnt = 0; }

void rt_register(const rt_block *b, size_t n) {
  for (size_t k = 0; k < n; k++) {
    if ((cnt + 1) * 2 > cap) grow();
    size_t h = hash(b[k].addr) & (cap - 1);
    while (tab[h].fn && tab[h].addr != b[k].addr) h = (h + 1) & (cap - 1);
    if (!tab[h].fn) cnt++;
    tab[h] = b[k];
  }
}

rt_block_fn rt_lookup(uint32_t pc) {
  if (!cap) return NULL;
  size_t h = hash(pc) & (cap - 1);
  while (tab[h].fn) { if (tab[h].addr == pc) return tab[h].fn; h = (h + 1) & (cap - 1); }
  return NULL;
}

void rt_run(t900_cpu *c, uint64_t until) {
  while (c->cycles < until) {
    if (rt_poll) rt_poll(c);
    rt_block_fn fn = c->halted ? NULL : rt_lookup(c->pc);
    if (fn) { c->pc = fn(c); rt_stat_blocks++; }
    else    { t900_step(c);  rt_stat_interp++; }
  }
}
