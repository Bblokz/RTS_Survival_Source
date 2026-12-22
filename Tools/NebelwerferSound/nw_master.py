"""python nw_master.py C  (A/B/C/D). Rebuilds the audition page as well."""
import sys
import json
import nw_lab as L
from nw_lab import np, SR, IMPORT, OUT, read, write, band, db


def kw(x):
    """lr_dsp.kweight_st, 400 ms, via the bilinear filter responses."""
    s, f = L.spectrum(x)
    w = 1j*np.tan(np.pi*f/SR)
    a = w/np.tan(np.pi*60/SR)
    y = np.fft.irfft(s*a*a/(1+np.sqrt(2)*a+a*a)*(1+.58*w/(w+np.tan(np.pi*1500/SR))))[:len(x)]
    c = np.r_[0, np.cumsum(y*y)]
    return float(10*np.log10((c[19200:]-c[:-19200]).max()/19200))


def distance(x, i):
    rng = np.random.default_rng(411+i)
    t = np.arange(4*SR)/SR
    dry = np.pad(x, (0, len(t)-len(x)))
    # Shorten the attack's reach, retain the travelling ridge through the distance filter.
    y = band(dry, 65, 1380)*np.interp(t, [0, .08, .27], [.49, .55, 1.25])
    roll = band(rng.standard_normal(len(t)), 52, 149)
    roll *= .054/L.rms(roll)*(1-np.exp(-21*t))*np.exp(-1.95*t)
    y += roll
    for lag, gain, cutoff in [(.16, .37, 1150), (.42, .24, 900), (.84, .16, 750), (1.51, .08, 470)]:
        n = int((lag+rng.uniform(-.03, .03))*SR)
        y[n:] += gain*band(dry, 55, cutoff)[:-n]
    return y*np.interp(t, [0, .008, 3.35, 3.99], [0, 1, 1, 0])


def main(key):
    import nw_page
    if key not in L.DESIGNS:
        raise SystemExit('Choose A, B, C or D')
    IMPORT.mkdir(exist_ok=True)
    count = 8 if key == L.PICK else 4
    names = [f'S_NbW_Launch_{n+1}' for n in range(count)]
    far_names = [f'SW_Far_NbW_Launch_{n+1}' for n in range(4)]
    near = [write(IMPORT/(name+'.wav'), read(OUT/f'{key}_{n+1}.wav')[0]) for n, name in enumerate(names)]
    # Retire only old generated masters listed in our manifest when swapping to a shorter bank.
    manifest = IMPORT/'import.json'
    if count == 4 and manifest.exists():
        previous = json.loads(manifest.read_text())['near']['waves']
        for n in range(5, 9):
            old = IMPORT/f'S_NbW_Launch_{n}.wav'
            if old.stem in previous and old.exists():
                old.replace(OUT/old.name)
    shots = [L.shot(x*.8*1.025) for x in near]
    mono = [x.mean(axis=1) for x in near]
    far = [distance(x, i) for i, x in enumerate(mono[:4])]
    far = [x*10**(-kw(x)/20) for x in far]
    scale = 10**(-1/20)/max(abs(x).max() for x in far)
    far = [write(IMPORT/(name+'.wav'), x*scale)[:, 0] for name, x in zip(far_names, far)]
    nk = np.mean([kw(x*.82) for x in mono])
    fk = np.mean([kw(x) for x in far])
    far_gain = round(float(10**((nk-1.5-fk)/20)), 3)
    info = dict(near=dict(gain_db=0., shot_levels=np.round(shots, 2).tolist(),
                          measured_shot_level_db=round(float(10*np.log10(np.mean(10**(np.array(shots)/10)))), 2),
                          cue_volume=.8, node_gain=1.025, waves=names),
                far=dict(recipe='Receding jet, 1380 Hz low-pass, diffuse roll and four terrain returns',
                         far_gain=far_gain, near_kw_db=round(float(nk), 2), far_kw_db=round(float(fk), 2),
                         low_pct=round(float(np.mean([L.shares(x)[0] for x in far])), 1),
                         length_s=4., waves=far_names))
    manifest.write_text(json.dumps(info, indent=2))
    report = json.loads((OUT/'report.json').read_text())
    report['mastered'] = key
    report['far_bands_pct'] = [L.shares(x) for x in far]
    # Worst possible phase alignment at maximum node gain and minimum playback speed.
    bound = sum(max(abs(x[int(j*.48*.95*SR):]).max(initial=0) for x in near) for j in range(6))*.84
    report['near_sum_bound_dbfs'] = round(db(bound), 3)
    assert bound < 1
    (OUT/'report.json').write_text(json.dumps(report, indent=2))
    L.png(OUT/'far.png', far[0][:, None])
    print(info, 'Worst-case bound', db(bound))
    nw_page.main()


if __name__ == '__main__':
    main(sys.argv[1].upper() if len(sys.argv)>1 else L.PICK)
