/* T6W28 sound generator (3 tones + noise, left/right attenuation) and the two DAC outputs, rendered to 48 kHz
   interleaved stereo. Driven by fc ticks (6.144 MHz). Register decode follows the developer reference's audio chapter and the
   SN76489AN datasheet; constants not given by any provided document are listed in the ASSUMED block in psg.c. */
#ifndef PSG_H
#define PSG_H
#include <stdint.h>
#include <stddef.h>

#define PSG_RATE 48000u

void   psg_reset(void);
void   psg_write(int port, uint8_t v);          /* port 0 = Z80 0x4000 / main 0x00A0, port 1 = Z80 0x4001 / main 0x00A1 */
void   psg_set_trace(void (*f)(int port, uint8_t v));   /* inspection: called for every register write (NULL = off) */
void   psg_dac(int side, uint8_t v);            /* side 0 = 0x00A2 (left), 1 = 0x00A3 (right) */
void   psg_enable(int on);                      /* 0x00B9: 0x55 on, 0xAA off */
void   psg_advance(uint64_t fc_ticks);
size_t psg_read(int16_t *lr, size_t frames);    /* pops up to `frames` stereo frames; returns the number written */
size_t psg_available(void);
void   psg_set_gain(float g);                   /* host mix gain (enhancement option), default 1.0 */

/* inspection for tests */
unsigned psg_tone_div(int ch);
unsigned psg_att(int side, int ch);             /* ch 0-2 tones, 3 noise */
unsigned psg_noise_ctrl(void);
unsigned psg_noise_div(void);
#endif
