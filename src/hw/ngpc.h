/* System layer: memory map, internal I/O, interrupt controller, timers, micro DMA, watchdog,
   RTC, A/D, input, video timing. One system instance. */
#ifndef NGPC_H
#define NGPC_H
#include "t900.h"
#include "z80.h"
#include <stdint.h>
#include <stddef.h>

/* ---- timing constants (fc ticks; one CPU state = 1<<gear fc ticks) ---- */
#define FC_HZ            6144000u
#define LINE_FC          515u            /* fc ticks per video line */
#define LINES_TOTAL      199u            /* 0x8006 reset value 0xC6 = last line index 198 */
#define LINES_VISIBLE    152u
#define FRAME_FC         (LINE_FC * LINES_TOTAL)

/* ---- interrupt vector values V (Table 3.3(1)) ---- */
enum {
  V_NMI = 0x20, V_INTWD = 0x24,
  V_INT0 = 0x28, V_INT4 = 0x2C, V_INT5 = 0x30, V_INT6 = 0x34, V_INT7 = 0x38,
  V_INTT0 = 0x40, V_INTT1 = 0x44, V_INTT2 = 0x48, V_INTT3 = 0x4C,
  V_INTTR4 = 0x50, V_INTTR5 = 0x54, V_INTTR6 = 0x58, V_INTTR7 = 0x5C,
  V_INTRX0 = 0x60, V_INTTX0 = 0x64, V_INTRX1 = 0x68, V_INTTX1 = 0x6C,
  V_INTAD = 0x70, V_INTTC0 = 0x74, V_INTTC1 = 0x78, V_INTTC2 = 0x7C, V_INTTC3 = 0x80
};

/* ---- buttons (0xB0) ---- */
enum { BTN_UP = 1, BTN_DOWN = 2, BTN_LEFT = 4, BTN_RIGHT = 8, BTN_A = 0x10, BTN_B = 0x20, BTN_OPTION = 0x40 };

/* ---- lifecycle ---- */
int  ngpc_init(const uint8_t *bios, size_t nbios, const uint8_t *rom, size_t nrom);   /* copies images */
void ngpc_reset(void);
t900_cpu *ngpc_cpu(void);

/* ---- execution ---- */
void ngpc_use_blocks(int on);                         /* 1: run registered recompiled blocks; 0: interpreter only */
void ngpc_run(uint64_t fc_ticks);                     /* advance the machine by at least fc_ticks */
uint64_t ngpc_fc(void);

/* ---- inputs ---- */
void ngpc_set_buttons(uint8_t mask, int power);       /* power: edge raises NMI */

/* ---- inspection ---- */
uint8_t *ngpc_ram(void);                              /* 0x4000..0x6FFF */
uint8_t *ngpc_vram(void);                             /* 0x8000..0xBFFF */
uint8_t *ngpc_z80ram(void);
z80_cpu *ngpc_z80(void);                              /* sound CPU state (inspection) */                           /* 0x7000..0x7FFF */
uint8_t *ngpc_io(void);
const uint32_t *ngpc_framebuffer(void);               /* 160x152, 0x00RRGGBB, updated per scanline */
uint32_t ngpc_fb_digest(void);
void     ngpc_set_prescale_unit(uint32_t unit);       /* multiplier on the datasheet prescaler ratios (0 = default: fc = 384 kHz per the developer reference, i.e. 16; 1 = datasheet ratios at 6.144 MHz) */
uint8_t *ngpc_cart_image(size_t *n);                  /* current cartridge contents (flash writes applied) */
int      ngpc_cart_dirty(void);                       /* flash contents changed since init */                               /* 0x00..0xFF latched values */
uint32_t ngpc_video_line(void);
size_t   ngpc_audio_read(int16_t *lr, size_t frames);   /* 48 kHz interleaved stereo, pops up to `frames` frames */
size_t   ngpc_audio_available(void);
void     ngpc_audio_set_gain(float g);
void     ngpc_mailbox_block(int on);                      /* sound test: ignore the main CPU's writes to 0x00BA / 0x00BC */
void     ngpc_mailbox_send(uint8_t cmd);                  /* sound test: put a command in the mailbox and raise the Z80 NMI */                   /* host mix gain, 1.0 default */
uint64_t ngpc_stat(int id);                           /* 0 microDMA transfers, 1 interrupts taken, 2 NMI, 3 frames, 4 watchdog expiries, 5 recompiled blocks executed */
uint32_t ngpc_vector_count(int v);                   /* maskable interrupts accepted per vector value */
int      ngpc_tff(int n);                             /* timer flip-flop 1 or 3 */
uint32_t ngpc_digest(void);                           /* FNV-1a over machine state */

/* ---- link (serial channel 0, EXT port) ---- */
void ngpc_link_attach(void (*tx)(uint8_t byte), void (*rts)(int asserted));   /* connect a peer: tx = byte leaves the transmitter, rts = our /RTS changed (NULL tx = no peer) */
int  ngpc_link_rx(uint8_t byte);                 /* a byte arrives from the peer; returns 1 if admitted to the host staging queue, 0 if the staging queue is full (the byte is declined; the overflow is counted, not the guest UART overrun) */
void ngpc_link_peer_rts(int asserted);                /* the peer's /RTS (our /CTS) changed */
int  ngpc_link_rts(void);                             /* our /RTS asserted */
uint64_t ngpc_link_stat(int id);                      /* 0 = staging bytes admitted, 1 = staging overflows (declined bytes) */

/* ---- test access ---- */
void ngpc_irq_raise(int vector);                      /* set the request flip-flop of an interrupt source */
void ngpc_set_read_hook(void (*h)(uint32_t addr, int size));  /* inspection: data reads by the main CPU (NULL = off) */
void ngpc_set_exec_hook(void (*h)(uint32_t pc));              /* inspection: before every interpreted instruction (NULL = off) */
void ngpc_set_z80_hook(void (*h)(z80_cpu *));         /* inspection: called after every sound CPU instruction (NULL = off) */
void ngpc_advance_fc(uint64_t ticks);                 /* advance peripherals only */
int  ngpc_irq_poll(void);                             /* micro DMA + interrupt acceptance; returns 1 if CPU entered a handler */
#endif
