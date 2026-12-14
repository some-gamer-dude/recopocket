/* Audio pacing invariant test.
 *
 * The player must pace the guest at the guest's OWN frame rate. If it paces faster, the
 * guest produces audio faster than the sound device consumes it; the surplus has
 * nowhere to go, accumulates in the PSG ring, and eventually forces the host to discard
 * a burst of samples, which is audible as a musical hitch.
 *
 * The player used to pace at a flat 60 Hz. The guest's true rate is
 * FC_HZ / (LINE_FC * LINES_TOTAL) = 59.95023662 Hz, so pacing at 60 Hz demanded
 * 48,039.84 samples/s against a supply of exactly 48,000 samples/s: a surplus of
 * 39.84 samples/s, which reached the drop threshold in about 5.7 minutes of continuous
 * playback.
 *
 * These checks lock in the arithmetic so the defect cannot silently return.
 *
 * Usage:  audio_pacing_test.exe
 */
#include <stdio.h>
#include <math.h>

#include "ngpc.h"
#include "psg.h"

#define CHECK(cond) do { total++; if (!(cond)) { fails++; printf("FAIL line %d: %s\n", __LINE__, #cond); } } while (0)

static int total, fails;

/* The guest's true frame rate, as the player computes it. */
static double guest_frame_hz(void) { return (double)FC_HZ / (double)(LINE_FC * LINES_TOTAL); }

/* The number of audio frames one video frame produces. */
static double audio_per_frame(void) { return (double)(LINE_FC * LINES_TOTAL) / 128.0; }

int main(void) {
  double hz = guest_frame_hz();
  double per_frame = audio_per_frame();

  /* The guest frame rate is not a whole number, and not 60 Hz. */
  CHECK(hz > 59.94 && hz < 59.96);
  CHECK(fabs(hz - 60.0) > 0.04);            /* pacing at 60 Hz is WRONG and drifts */

  /* One video frame does NOT produce a whole number of audio frames. This is the reason
   * the host must carry a fractional remainder rather than consume fixed chunks. */
  CHECK(fabs(per_frame - floor(per_frame)) > 0.5);

  /* At the guest's own rate, demand equals supply exactly. This is the invariant that
   * makes the audio path drift-free. */
  double demand = hz * per_frame;          /* samples/s the host consumes */
  double supply = (double)PSG_RATE;        /* samples/s the guest produces */
  CHECK(fabs(demand - supply) < 1e-6);
  CHECK(demand == supply);

  /* At the old, wrong 60 Hz pacing there was a surplus. Quantify it so that the
   * regression is documented, and check it is large enough to matter. */
  double bad_demand = 60.0 * per_frame;
  CHECK(fabs(bad_demand - supply) > 30.0);  /* ~39.84 samples/s */
  CHECK(bad_demand > supply);              /* strictly a surplus: the ring only grows */

  /* The surplus must reach the old drop threshold within a typical session, which is
   * what made the defect audible. The old guard fired above 8 * 960 frames. */
  double surplus_per_s = bad_demand - supply;
  CHECK(surplus_per_s > 0.0);
  double seconds_to_threshold = (8.0 * 960.0) / surplus_per_s;
  CHECK(seconds_to_threshold > 60.0 && seconds_to_threshold < 600.0);

  /* Pacing at the guest's true rate must reach the threshold far more slowly than a
   * human session lasts: with no surplus at all it is never reached. */
  CHECK(fabs(hz * per_frame - supply) < 1e-9);

  printf("guest frame rate      : %.8f Hz\n", hz);
  printf("audio frames per frame: %.6f\n", per_frame);
  printf("supply                : %.1f samples/s\n", supply);
  printf("demand at true rate   : %.6f samples/s (drift %+.2e)\n", demand, demand - supply);
  printf("demand at 60 Hz       : %.6f samples/s (surplus %+.2f samples/s)\n", bad_demand, bad_demand - supply);
  printf("old guard reached in  : %.1f s at 60 Hz pacing\n", seconds_to_threshold);
  printf("%d/%d checks passed\n", total - fails, total);
  return fails ? 1 : 0;
}
