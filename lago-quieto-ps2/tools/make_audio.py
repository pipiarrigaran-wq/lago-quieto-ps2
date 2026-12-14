#!/usr/bin/env python3
"""
Sintetiza la musica en bucle y los efectos de "Lago Quieto" (PCM 16 bit mono, 22050 Hz).
Mismos acordes y arpegios que la version web. Escribe assets/audio.bin y assets/audio_index.h
"""
import os
import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, 'assets')
SR = 22050
rng = np.random.default_rng(7)

MUS = {
    's1': [([50, 57, 61], [62, 66, 69, 73, 69, 66]), ([47, 54, 57], [59, 62, 66, 69, 66, 62]), ([43, 50, 54], [55, 59, 62, 66, 62, 59]), ([45, 52, 56], [57, 61, 64, 69, 64, 61])],
    's2': [([38, 45, 53], [62, 65, 69, 74, 69, 65]), ([46, 53, 58], [58, 62, 65, 70, 65, 62]), ([41, 48, 57], [60, 65, 69, 72, 69, 65]), ([48, 52, 55], [60, 64, 67, 72, 67, 64])],
    's3': [([45, 52, 57], [57, 60, 64, 69, 64, 60]), ([41, 48, 53], [53, 57, 60, 65, 60, 57]), ([48, 55, 60], [60, 64, 67, 72, 67, 64]), ([43, 50, 55], [55, 59, 62, 67, 62, 59])],
    's4': [([41, 48, 53], [65, 69, 72, 76, 72, 69]), ([38, 45, 50], [62, 65, 69, 72, 69, 65]), ([46, 53, 58], [58, 62, 65, 69, 65, 62]), ([48, 55, 60], [60, 64, 67, 72, 67, 64])],
    'good': [([48, 55, 60], [60, 64, 67, 72, 76, 72]), ([41, 48, 53], [65, 69, 72, 76, 72, 69]), ([43, 50, 55], [67, 71, 74, 79, 74, 71]), ([48, 55, 60], [60, 64, 67, 72, 67, 64])],
    'sad': [([45, 52, 57], [57, 60, 64, 69]), ([41, 48, 53], [53, 56, 60, 65]), ([36, 43, 48], [48, 52, 55, 60]), ([40, 47, 52], [52, 55, 59, 64])],
}
STEPS_PER_CHORD = 8


def midi(n):
    return 440.0 * 2 ** ((n - 69) / 12.0)


def add_wrap(buf, start, sig):
    n = len(buf)
    start = int(start) % n
    end = start + len(sig)
    if end <= n:
        buf[start:end] += sig
    else:
        k = n - start
        buf[start:] += sig[:k]
        rest = sig[k:]
        while len(rest):
            m = min(len(rest), n)
            buf[:m] += rest[:m]
            rest = rest[m:]


def lowpass(x, fc):
    a = np.exp(-2 * np.pi * fc / SR)
    # filtro de un polo, vectorizado por bloques con scipy-less recursion
    y = np.empty_like(x)
    prev = 0.0
    b = 1 - a
    for i in range(len(x)):
        prev = b * x[i] + a * prev
        y[i] = prev
    return y


def pluck(freq, vol):
    t = np.arange(int(1.8 * SR)) / SR
    env = np.minimum(1.0, t / 0.006) * (0.0001 / vol) ** (np.maximum(0, t - 0.006) / 1.8) * vol
    tri = 2 / np.pi * np.arcsin(np.sin(2 * np.pi * freq * t))
    sig = tri + 0.7 * np.sin(2 * np.pi * freq * 2 * t)
    return sig * env * 0.8


def pad_note(freq, dur):
    n = int(dur * SR)
    t = np.arange(n) / SR
    env = np.minimum(t / 2.2, 1.0) * 0.05
    env *= np.clip((dur - t) / max(0.001, dur - 2.2), 0, 1)
    det = 2 ** ((rng.random() - 0.5) * 8 / 1200)
    return np.sin(2 * np.pi * freq * det * t) * env


def reverb_ir(seconds=2.6):
    n = int(seconds * SR)
    x = (rng.random(n) * 2 - 1) * (1 - np.arange(n) / n) ** 2.6
    return x * 0.05


def make_track(name, step):
    chords = MUS[name]
    nsteps = STEPS_PER_CHORD * len(chords)
    total = int(round(nsteps * step * SR))
    dry = np.zeros(total)
    wet = np.zeros(total)
    for ci, (pad, arp) in enumerate(chords):
        base = ci * STEPS_PER_CHORD * step * SR
        for n in pad:
            p = pad_note(midi(n), STEPS_PER_CHORD * step + 1.2)
            add_wrap(dry, base, p)
            add_wrap(wet, base, p)
        for s in range(STEPS_PER_CHORD):
            idx = (ci * STEPS_PER_CHORD + s) % 6 if len(arp) == 6 else s % len(arp)
            if rng.random() > 0.2:
                vol = 0.07 + (0.03 if idx == 0 else 0)
                note = arp[idx % len(arp)]
                pl = pluck(midi(note), vol)
                add_wrap(dry, base + s * step * SR, pl)
                add_wrap(wet, base + s * step * SR, pl * 0.7)
            if idx == 3 and rng.random() < 0.3:
                pl = pluck(midi(arp[0] + 12), 0.035)
                add_wrap(dry, base + (s + 0.5) * step * SR, pl)
                add_wrap(wet, base + (s + 0.5) * step * SR, pl * 0.7)
    ir = reverb_ir()
    n = total
    ir_wrap = np.zeros(n)
    add_wrap(ir_wrap, 0, ir)
    conv = np.real(np.fft.ifft(np.fft.fft(wet) * np.fft.fft(ir_wrap)))
    out = dry + 0.55 * conv * 0.9
    out = out / (np.max(np.abs(out)) + 1e-9) * 0.55
    return out


def tone(f1, dur, vol, kind='sine', f2=None):
    n = int(dur * SR)
    t = np.arange(n) / SR
    f = f1 if f2 is None else f1 * (f2 / f1) ** (t / dur)
    ph = 2 * np.pi * np.cumsum(f) / SR
    if kind == 'sine':
        s = np.sin(ph)
    elif kind == 'tri':
        s = 2 / np.pi * np.arcsin(np.sin(ph))
    else:
        s = 2 * ((ph / (2 * np.pi)) % 1) - 1
    env = np.minimum(t / 0.01, 1) * (0.0001 / vol) ** (t / dur) * vol
    return s * env


def noise_loop(seconds, kind):
    n = int(seconds * SR)
    x = rng.random(n) * 2 - 1
    if kind == 'wind':
        y = lowpass(x, 700) - lowpass(x, 150)
        t = np.arange(n) / SR
        y *= 0.6 + 0.4 * np.sin(2 * np.pi * t / seconds * 2)
    else:
        y = lowpass(x, 520)
        t = np.arange(n) / SR
        y *= 0.7 + 0.3 * np.sin(2 * np.pi * t / seconds * 3)
    # cruce suave en el bucle
    f = int(0.25 * SR)
    ramp = np.linspace(0, 1, f)
    y[:f] = y[:f] * ramp + y[-f:] * (1 - ramp)
    y = y[:-f]
    return y / (np.max(np.abs(y)) + 1e-9) * 0.5


def thump(wood):
    n = int(0.14 * SR)
    t = np.arange(n) / SR
    f = (160 if wood else 90) * (40 / (160 if wood else 90)) ** (t / 0.1)
    s = np.sin(2 * np.pi * np.cumsum(f) / SR) * np.exp(-t * 30)
    return lowpass(s, 700 if wood else 300) * 0.5


def layer(a, b, delay):
    n = max(len(a), len(b) + int(delay * SR))
    out = np.zeros(n)
    out[:len(a)] += a
    out[int(delay * SR):int(delay * SR) + len(b)] += b
    return out


def to_s16(x, gain=1.0):
    return (np.clip(x * gain, -1, 1) * 32767).astype('<i2')


def main():
    items = []  # (name, int16 array, loop)
    for name, step in [('s1', 0.58), ('s2', 0.58), ('s3', 0.58), ('s4', 0.58), ('good', 0.58), ('sad', 0.9)]:
        print('pista', name)
        items.append(('mus_' + name, to_s16(make_track(name, step)), 1))
    items.append(('amb_wind', to_s16(noise_loop(6.0, 'wind')), 1))
    items.append(('amb_water', to_s16(noise_loop(6.0, 'water')), 1))
    sfx = {
        'pick': tone(720, 0.12, 0.35, 'tri'),
        'note': layer(tone(880, 0.5, 0.3), tone(1320, 0.5, 0.2), 0.09),
        'ripple': layer(tone(196, 1.6, 0.4), tone(294, 1.4, 0.2), 0.16),
        'engine': lowpass(tone(70, 4.0, 0.6, 'saw', 130), 260) * 3.0,
        'lantern': layer(tone(523, 1.2, 0.3, 'tri'), tone(784, 1.6, 0.25, 'tri'), 0.12),
        'step_grass': thump(False),
        'step_wood': thump(True),
        'click': tone(1500, 0.04, 0.2),
    }
    for k, v in sfx.items():
        m = np.max(np.abs(v)) + 1e-9
        items.append(('sfx_' + k, to_s16(v / m * 0.8), 0))

    blob = bytearray()
    lines = ['/* Generado por tools/make_audio.py. No editar a mano. */', '#ifndef AUDIO_INDEX_H', '#define AUDIO_INDEX_H',
             'typedef struct { unsigned off; unsigned samples; int loop; } AudioClip;', 'enum {']
    table = []
    for i, (name, arr, loop) in enumerate(items):
        lines.append('  AU_%s = %d,' % (name.upper(), i))
        table.append('  { %d, %d, %d }, /* %s */' % (len(blob), len(arr), loop, name))
        blob.extend(arr.tobytes())
        while len(blob) % 16:
            blob.append(0)
    lines.append('  AU__COUNT\n};')
    lines.append('static const AudioClip AUDIO_TABLE[%d] = {' % len(items))
    lines.extend(table)
    lines.append('};')
    lines.append('#define AUDIO_RATE %d' % SR)
    lines.append('#endif')
    open(os.path.join(OUT, 'audio.bin'), 'wb').write(bytes(blob))
    open(os.path.join(OUT, 'audio_index.h'), 'w').write('\n'.join(lines) + '\n')
    print('audio.bin', len(blob) // 1024, 'KB')


if __name__ == '__main__':
    main()
