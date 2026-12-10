"""SK_Domruine wind breach: seamless loop of the Strong Gale wave + its gust envelope.

The source fades in over ~1 s and out over its last ~2 s, so a plain loop dips to silence every 105 s. This keeps
2.0 s .. 98.5 s and crossfades the 4 s after 98.5 s (equal power) into the head, so the end runs into the start.
Writes the loop wav and a gust envelope (0..1, every 0.1 s, loudness of the loop) for the dust gusts.

    python dom_wind_loop.py <source.wav> <out_dir>
"""
import json
import sys
import wave

import numpy as np

S0, S1, FADE = 2.0, 98.5, 4.0
ENV_STEP = 0.1


def main(src, out_dir):
    w = wave.open(src)
    sr, sw, ch, n = w.getframerate(), w.getsampwidth(), w.getnchannels(), w.getnframes()
    assert sw == 2, "16-bit expected"
    x = np.frombuffer(w.readframes(n), dtype=np.int16).reshape(-1, ch).astype(np.float64) / 32768.0
    a, b, f = int(S0 * sr), int(S1 * sr), int(FADE * sr)
    seg = x[a:b + f]
    length = b - a
    out = seg[:length].copy()
    t = np.linspace(0.0, 1.0, f)[:, None]
    out[:f] = seg[:f] * np.sin(t * np.pi / 2) + seg[length:length + f] * np.cos(t * np.pi / 2)
    pcm = np.clip(out * 32767.0, -32768, 32767).astype(np.int16)
    o = wave.open(out_dir + "/S_DOM_WindBreach_Loop.wav", "wb")
    o.setnchannels(ch)
    o.setsampwidth(2)
    o.setframerate(sr)
    o.writeframes(pcm.tobytes())
    o.close()
    mono = out.mean(1)
    step = int(ENV_STEP * sr)
    win = int(0.4 * sr)
    db = []
    for s in range(0, length, step):
        idx = np.arange(s - win // 2, s + win // 2) % length          # wraps round the loop
        db.append(20 * np.log10(np.sqrt((mono[idx] ** 2).mean()) + 1e-9))
    db = np.array(db)
    lo, hi = np.percentile(db, 5), np.percentile(db, 98)
    env = np.clip((db - lo) / (hi - lo), 0.0, 1.0)
    json.dump({"step": ENV_STEP, "duration": length / sr, "db_lo": lo, "db_hi": hi,
               "env": [round(float(v), 3) for v in env]}, open(out_dir + "/S_DOM_WindBreach_Loop_env.json", "w"))
    seam = [20 * np.log10(np.sqrt((mono[i:i + int(0.25 * sr)] ** 2).mean()) + 1e-9) for i in (0, length - int(0.25 * sr))]
    print("loop %.2f s, head %.1f dB, tail %.1f dB, env %d points, gust range %.1f..%.1f dB"
          % (length / sr, seam[0], seam[1], len(env), lo, hi))


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
