"""Chip diff: PSG register stream written by a cartridge's sound driver (z80_trace log) versus the audio the chip produced (audio_dump WAV).
Windows where exactly one tone voice is audible on the left side are measured (frequency by FFT peak, level by RMS) and compared with the
documented relations  f = 3,072,000 / (32 n)  and  2 dB per attenuation step.
usage: psg_audio_diff.py trace.txt audio.wav [first_fc]"""
import sys, wave, math
import numpy as np

trace, wav = sys.argv[1], sys.argv[2]
first = int(sys.argv[3]) if len(sys.argv) > 3 else 0
w = wave.open(wav)
a = np.frombuffer(w.readframes(w.getnframes()), dtype='<i2').reshape(-1, 2).astype(float) / 32768
L = a[:, 0]
# register stream (port 1 = left side, tones and attenuations)
div = [0, 0, 0, 0]
att = [15, 15, 15, 15]
latch = None
tone_seen = [False] * 3
changes = []                       # (sample index, state tuple)
for ln in open(trace):
    p = ln.split()
    if p[1] != 'P' or p[2] != '1':
        continue
    fc, v = int(p[0]), int(p[3], 16)
    t = fc // 128
    if v & 0x80:
        latch = v
        reg = v >> 4 & 7
        if reg in (1, 3, 5, 7):
            att[reg // 2] = v & 15
        elif reg in (0, 2, 4):
            div[reg // 2] = div[reg // 2] & ~15 | v & 15
            tone_seen[reg // 2] = True
    elif latch is not None:
        reg = latch >> 4 & 7
        if reg in (0, 2, 4):
            div[reg // 2] = (v & 63) << 4 | div[reg // 2] & 15
    changes.append((t, tuple(div), tuple(att), fc))
def peak(x, exp):
    N = 1 << int(math.ceil(math.log2(len(x) * 8)))
    win = np.hanning(len(x))
    sp = np.abs(np.fft.rfft(x * win, N))
    fr = np.fft.rfftfreq(N, 1 / 48000)
    med = np.median(sp[(fr > 50) & (fr < 6000)]) + 1e-12
    msk = (fr > exp * 0.97) & (fr < exp * 1.03)
    j = int(np.argmax(np.where(msk, sp, 0)))
    if sp[j] < 20 * med:
        return None
    return fr[j], 2 * sp[j] / win.sum()


cents, byatt = [], {}
for k in range(3):
    # runs of constant divider (pitch) and of constant divider + attenuation (level)
    for kind in ('pitch', 'level'):
        run0 = 0
        for i in range(1, len(changes) + 1):
            same = i < len(changes) and changes[i][1][k] == changes[run0][1][k] and (kind == 'pitch' or changes[i][2][k] == changes[run0][2][k])
            if same:
                continue
            t0, t1 = changes[run0][0], changes[i][0] if i < len(changes) else changes[-1][0]
            d, at = changes[run0][1][k], changes[run0][2][k]
            run0 = i
            need = 0.080 if kind == 'pitch' else 0.025
            if changes[max(i - 1, 0)][3] < first or t1 - t0 < 48000 * need or at >= 15 and kind == 'level':
                continue
            n = d or 1
            exp = 96000.0 / n
            if exp > 6000 or exp < 80:
                continue
            x = L[t0 + 240:t1 - 240]
            if len(x) < 800:
                continue
            r = peak(x, exp)
            if r is None:
                continue
            if kind == 'pitch':
                cents.append(1200 * math.log2(r[0] / exp))
            else:
                byatt.setdefault(at, []).append(20 * math.log10(r[1]))
c = np.array(cents)
print('pitch runs measured: %d' % len(c))
print('pitch error (cents): mean %.2f  median %.2f  max |err| %.2f  95%% |err| %.2f' % (c.mean(), np.median(c), np.abs(c).max(), np.percentile(np.abs(c), 95)))
ks = sorted(byatt)
print('fundamental level by attenuation (median dBFS):', ', '.join('%d:%.1f(n=%d)' % (k, np.median(byatt[k]), len(byatt[k])) for k in ks))
xs = np.array([k for k in ks if len(byatt[k]) >= 3], float)
ys = np.array([np.median(byatt[int(k)]) for k in xs])
if len(xs) >= 3:
    sl = np.polyfit(xs, ys, 1)
    print('slope %.2f dB per attenuation step (documented -2.00), residual max %.2f dB over %d attenuation values' % (sl[0], np.abs(ys - np.polyval(sl, xs)).max(), len(xs)))
