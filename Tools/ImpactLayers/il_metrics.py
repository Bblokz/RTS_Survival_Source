"""Quick objective check of the directions vs the current cue (no listening): level, limiter, tail/attack/whomp."""
import numpy as np
import il_render as M
import lr_dsp as D


def win(x, a, b):
    return x[int(a * M.R):int(b * M.R)]


rng = np.random.default_rng(11)
for g in M.GROUPS:
    sz = M.SIZE[g['size']]
    for s in g['surfaces']:
        rolls = [M.render_take(s, sz, i, rng)[2] for i in range(4)]
        cur_kw = np.mean([D.kweight_st(r['body']) for r in rolls])
        line = f"{g['id']:5s} {s['id']:6s}"
        for vk in 'ABC':
            m = M.match_variant(rolls, vk, cur_kw, M.CEILING)
            d1, d2, d3, kw, gr = [], [], [], [], []
            for r in rolls:
                fin, mix, g_ = M.finish(M.variant_parts(r, vk), m, M.CEILING)
                cur = r['body']
                kw.append(D.kweight_st(mix))
                gr.append(g_)
                n = max(len(mix), len(cur))
                mix, cur = np.pad(mix, (0, n - len(mix))), np.pad(cur, (0, n - len(cur)))
                d1.append(M.band_db(win(mix, 0.4, 2.5), 1500, 8000) - M.band_db(win(cur, 0.4, 2.5), 1500, 8000))
                d2.append(M.band_db(win(mix, 0, 0.06), 2000, 10000) - M.band_db(win(cur, 0, 0.06), 2000, 10000))
                if 'whomp' in fin:
                    t = sz['whomp']
                    # whomp contrast: lows at the whomp peak vs lows in the dip just before it
                    d3.append(M.band_db(win(mix, t - 0.01, t + 0.06), 20, 150) -
                              M.band_db(win(mix, t - 0.07, t - 0.02), 20, 150))
            line += (f" | {vk} kw{np.mean(kw) - cur_kw:+4.1f} gr{max(gr):3.1f} tail{np.mean(d1):+5.1f} "
                     f"att{np.mean(d2):+5.1f}" + (f" whC{np.mean(d3):+4.1f}" if d3 else ""))
        print(line, flush=True)
