"""Erzeugt eine eigene, kurze Startmusik im West-Coast-Stil (selbst komponiert, frei verwendbar).

    pip install numpy
    python firmware/tools/make_demo_music.py start.wav

Langsamer Beat mit Bass, Akkordflaeche und einer gleitenden Synth-Pfeife, 4 Takte in c-Moll,
24 kHz, 16 Bit, mono. Auf die SD-Karte als /start.wav kopieren.
"""
import sys
import wave

import numpy as np

RATE = 24000
BPM = 92
BEAT = 60 / BPM
BARS = 4
LEN = BARS * 4 * BEAT + 1.2
N = int(LEN * RATE)
t = np.arange(N) / RATE
mix = np.zeros(N)


def note(name):
    names = {"C": 0, "Db": 1, "D": 2, "Eb": 3, "E": 4, "F": 5, "Gb": 6, "G": 7, "Ab": 8, "A": 9, "Bb": 10, "B": 11}
    base, octave = name[:-1], int(name[-1])
    return 440.0 * 2 ** ((names[base] + 12 * (octave + 1) - 69) / 12)


def place(sig, start):
    i = int(start * RATE)
    j = min(N, i + len(sig))
    mix[i:j] += sig[: j - i]


def env(n, a=0.005, r=0.2):
    e = np.ones(n)
    na, nr = int(a * RATE), int(r * RATE)
    e[:na] = np.linspace(0, 1, na)
    e[-nr:] *= np.linspace(1, 0, nr)
    return e


def swing(step):  # Achtel mit etwas Swing
    beat, half = divmod(step, 2)
    return (beat + (0.58 if half else 0)) * BEAT


# Schlagzeug
for bar in range(BARS):
    b0 = bar * 4 * BEAT
    for k in (0, 1.75, 2.5):  # Bassdrum
        n = int(0.35 * RATE)
        tt = np.arange(n) / RATE
        f = 50 + 90 * np.exp(-tt * 30)
        place(np.sin(2 * np.pi * np.cumsum(f) / RATE) * np.exp(-tt * 9) * 0.9, b0 + k * BEAT)
    for k in (1, 3):  # Snare mit Klatschen
        n = int(0.3 * RATE)
        tt = np.arange(n) / RATE
        noise = np.random.default_rng(bar * 10 + k).standard_normal(n)
        place((noise * 0.45 + np.sin(2 * np.pi * 190 * tt) * 0.4) * np.exp(-tt * 16) * 0.6, b0 + k * BEAT)
    for s in range(8):  # Hi-Hat
        n = int(0.05 * RATE)
        noise = np.random.default_rng(bar * 100 + s).standard_normal(n)
        hp = noise - np.convolve(noise, np.ones(6) / 6, "same")
        place(hp * np.exp(-np.arange(n) / RATE * 70) * (0.22 if s % 2 else 0.3), b0 + swing(s))

# Bass: weicher Sinus mit etwas Saettigung
bassline = [("C2", 0, 0.9), ("C2", 1.5, 0.4), ("Eb2", 2.0, 0.5), ("F2", 2.5, 0.9), ("G2", 3.5, 0.45),
            ("Ab1", 4, 0.9), ("Ab1", 5.5, 0.4), ("C2", 6.0, 0.5), ("Bb1", 6.5, 0.9), ("G1", 7.5, 0.45)]
for rep in range(2):
    for name, beat, dur in bassline:
        n = int(dur * BEAT * RATE)
        tt = np.arange(n) / RATE
        f = note(name)
        sig = np.tanh(2.2 * np.sin(2 * np.pi * f * tt)) * 0.33 * env(n, 0.01, 0.08)
        place(sig, (rep * 8 + beat) * BEAT)

# Akkordflaeche: leicht verstimmte Saegezaehne, weich gefiltert
chords = [["C4", "Eb4", "G4", "Bb4"], ["Ab3", "C4", "Eb4", "G4"]]
for bar in range(BARS):
    n = int(4 * BEAT * RATE)
    tt = np.arange(n) / RATE
    sig = np.zeros(n)
    for name in chords[bar % 2]:
        for det in (-0.25, 0.25):
            ph = (note(name) + det) * tt
            sig += 2 * (ph - np.floor(ph + 0.5))
    sig = np.convolve(sig, np.ones(14) / 14, "same")
    place(sig * 0.035 * env(n, 0.25, 0.4), bar * 4 * BEAT)

# Synth-Pfeife: Sinus mit Gleiten und Vibrato
melody = [("G5", 0.0, 1.5), ("F5", 1.5, 0.5), ("Eb5", 2.0, 1.0), ("C5", 3.0, 1.0),
          ("Eb5", 4.0, 1.0), ("F5", 5.0, 0.5), ("G5", 5.5, 1.0), ("Bb5", 6.5, 1.5),
          ("C6", 8.0, 1.5), ("Bb5", 9.5, 0.5), ("G5", 10.0, 1.0), ("F5", 11.0, 1.0),
          ("Eb5", 12.0, 1.0), ("F5", 13.0, 0.5), ("Eb5", 13.5, 0.5), ("C5", 14.0, 2.0)]
freq = np.zeros(N)
amp = np.zeros(N)
for name, beat, dur in melody:
    i, j = int(beat * BEAT * RATE), int((beat + dur) * BEAT * RATE)
    freq[i:j] = note(name)
    amp[i:j] = 1
freq = np.where(freq == 0, np.maximum.accumulate(np.where(freq > 0, freq, 0)), freq)
glide = int(0.06 * RATE)
freq = np.convolve(freq, np.ones(glide) / glide, "same")  # Gleiten zwischen den Toenen
amp = np.convolve(amp, np.ones(int(0.03 * RATE)) / int(0.03 * RATE), "same")
vib = 1 + 0.008 * np.sin(2 * np.pi * 5.5 * t) * np.clip((t - 0.3) / 0.5, 0, 1)
phase = 2 * np.pi * np.cumsum(freq * vib) / RATE
mix += (np.sin(phase) + 0.12 * np.sin(2 * phase)) * amp * 0.16

# Ende ausblenden, normalisieren, schreiben
fade = int(1.0 * RATE)
mix[-fade:] *= np.linspace(1, 0, fade)
mix = np.tanh(mix / np.max(np.abs(mix)) * 1.2) * 0.85
pcm = (mix * 32767).astype("<i2")
out = sys.argv[1] if len(sys.argv) > 1 else "start.wav"
with wave.open(out, "wb") as w:
    w.setnchannels(1)
    w.setsampwidth(2)
    w.setframerate(RATE)
    w.writeframes(pcm.tobytes())
print(out, f"{LEN:.1f} s, {RATE} Hz")
