"""Look presets for skycube.py"""


def cov(seed, beta=3.2, lo=16.0, **kw):
    d = dict(beta=beta, seed=seed, lo=lo)
    d.update(kw)
    return d


def hills(a, b, c):
    return [
        dict(dist_m=30000, amp=900, base=60, beta=2.3, lo=4.0, pow=1.6, ridged=True, albedo=a, base_haze=0.6),
        dict(dist_m=14000, amp=380, base=30, beta=2.2, lo=6.0, pow=1.8, ridged=True, albedo=b, base_haze=0.5),
        dict(dist_m=6000, amp=110, base=10, beta=2.1, lo=10.0, pow=2.0, albedo=c, base_haze=0.35),
    ]


PRESETS = {}

# Low red sun through high dust, dark smoke-laden cumulus against a glowing sky.
PRESETS['BloodDusk'] = dict(
    seed=11, cam_h=0.03, sun_el=2.0, sun_az=0.0, sun_color=(1.0, 0.97, 0.92), target=0.06, peak=9.0, disc_scale=1.6,
    atmos=dict(rayleigh=1.0, haze=2.0, haze_g=0.78, haze_h=1.2, haze_albedo=(0.92, 0.88, 0.82), ozone=1.0,
               dust_ext=0.07, dust_ext_tint=(0.6, 1.2, 2.2), dust_albedo=(0.93, 0.70, 0.45), dust_h=5.0, dust_g=0.65),
    ground=dict(albA=(0.08, 0.06, 0.05), albB=(0.13, 0.095, 0.07)),
    layers=[
        dict(type='vol', h0=1.1, h1=2.8, coverage=0.42, soft=0.2, sigma=16.0, cov_km=420.0, cov=cov(21, lo=22.0, hi=160.0),
             shape_km=6.0, warp_km=1.2, detail_km=1.5, erode=0.75, detail=0.45, taper=0.7, steps=128,
             albedo=(0.62, 0.56, 0.54), amb_up=0.7),
        dict(type='vol', h0=3.6, h1=4.3, coverage=0.55, soft=0.25, sigma=6.0, cov_km=420.0, cov=cov(22, lo=45.0, beta=3.0, hi=300.0),
             shape_km=3.0, warp_km=0.6, detail_km=0.9, erode=0.7, detail=0.4, taper=0.3, steps=48, casts_shadow=False),
        dict(type='sheet', h=9.5, coverage=0.5, soft=0.6, tau=0.2, cov_km=600.0, cov=cov(23, lo=8.0, beta=3.0, aniso=4.0, ang=0.5),
             detail_km=90.0, detail=0.6),
    ],
    ridges=hills((0.10, 0.075, 0.06), (0.09, 0.065, 0.05), (0.08, 0.06, 0.045)),
)

# Nuclear-winter overcast: heavy ash-grey deck, ragged dark scud, flat cold light.
PRESETS['Ashfall'] = dict(
    seed=23, cam_h=0.03, sun_el=38.0, sun_az=0.0, sun_color=(1.0, 0.99, 0.97), target=0.11, peak=7.0, disc_scale=1.6,
    atmos=dict(rayleigh=1.0, haze=6.0, haze_g=0.72, haze_h=1.5, haze_albedo=(0.80, 0.79, 0.77), ozone=1.0,
               dust_ext=0.04, dust_ext_tint=(1.0, 1.0, 1.1), dust_albedo=(0.74, 0.70, 0.64), dust_h=3.0, dust_g=0.6),
    ground=dict(albA=(0.15, 0.148, 0.145), albB=(0.21, 0.205, 0.195)),
    layers=[
        dict(type='vol', h0=0.45, h1=1.0, coverage=0.34, soft=0.25, sigma=6.0, cov_km=300.0, cov=cov(31, lo=30.0, hi=220.0),
             shape_km=3.0, warp_km=0.8, detail_km=0.8, erode=0.8, detail=0.5, taper=0.5, steps=64,
             albedo=(0.42, 0.41, 0.40), amb_up=0.25, sun_gain=0.4, casts_shadow=False),
        dict(type='vol', h0=1.1, h1=2.7, coverage=1.1, soft=0.4, sigma=6.5, cov_km=420.0, cov=cov(32, lo=18.0, hi=160.0),
             shape_km=7.0, warp_km=1.5, detail_km=1.8, erode=0.52, detail=0.35, taper=0.0, base_soft=0.4, top_soft=0.8,
             steps=128, ms_oct=6, ms_a=0.62, albedo=(0.80, 0.785, 0.76), amb_up=0.2, sun_gain=1.6),
        dict(type='sheet', h=5.5, coverage=1.0, soft=0.2, tau=2.6, cov_km=500.0, cov=cov(33, lo=6.0, beta=3.0),
             detail_km=60.0, detail=0.35, albedo=(0.80, 0.79, 0.77), diffuse=0.2, amb=0.2, sun_gain=1.0),
    ],
    ridges=hills((0.14, 0.14, 0.14), (0.12, 0.12, 0.12), (0.10, 0.10, 0.10)),
)

# Chemical smog: sickly yellow-green air, pale glare for a sun, olive ground.
PRESETS['ToxicHaze'] = dict(
    seed=37, cam_h=0.03, sun_el=24.0, sun_az=0.0, sun_color=(1.0, 1.0, 0.95), target=0.16, peak=8.0, disc_scale=1.8,
    atmos=dict(rayleigh=0.8, haze=2.0, haze_g=0.76, haze_h=1.4, haze_albedo=(0.85, 0.92, 0.60), haze_tint=(0.9, 1.0, 0.6), ozone=0.5,
               dust_ext=0.10, dust_ext_tint=(1.25, 0.8, 1.9), dust_albedo=(0.80, 0.95, 0.40), dust_h=2.5, dust_g=0.7),
    ground=dict(albA=(0.10, 0.11, 0.05), albB=(0.16, 0.15, 0.07)),
    layers=[
        dict(type='vol', h0=0.9, h1=3.0, coverage=0.24, soft=0.2, sigma=13.0, cov_km=420.0, cov=cov(41, lo=20.0, hi=160.0),
             shape_km=6.0, warp_km=1.2, detail_km=1.5, erode=0.75, detail=0.45, taper=0.65, steps=128,
             albedo=(0.80, 0.82, 0.70), amb_up=0.8),
        dict(type='sheet', h=6.5, coverage=0.6, soft=0.7, tau=0.35, cov_km=500.0, cov=cov(42, lo=10.0, beta=3.0, aniso=3.0, ang=0.15),
             detail_km=70.0, detail=0.6, albedo=(0.9, 0.95, 0.75)),
    ],
    ridges=hills((0.10, 0.11, 0.06), (0.09, 0.10, 0.05), (0.07, 0.08, 0.04)),
)

# Burning city at night: moonlit smoke pall lit orange from below, fire glows on the horizon, ruin skyline.
PRESETS['FirestormNight'] = dict(
    seed=53, cam_h=0.03, sun_el=28.0, sun_az=150.0, sun_color=(0.60, 0.72, 1.0), sun_intensity=0.06, target=0.03, peak=6.0, sat=0.9,
    disc_scale=1.7, disc_gain=0.1, sky_floor=(0.0004, 0.0005, 0.0009), preview_key=0.10,
    atmos=dict(rayleigh=1.0, haze=2.5, haze_g=0.74, haze_h=1.2, haze_albedo=(0.72, 0.66, 0.60), ozone=1.0,
               dust_ext=0.05, dust_ext_tint=(0.85, 1.0, 1.3), dust_albedo=(0.62, 0.52, 0.42), dust_h=2.0, dust_g=0.6),
    ground=dict(albA=(0.05, 0.05, 0.05), albB=(0.09, 0.085, 0.08)),
    fires=[
        dict(az_deg=15.0, dist=8.0, w_deg=17.0, hgt_deg=6.0, r=2.4, col=(1.0, 0.30, 0.045), glow=0.30, cloud=0.30, ground=0.25),
        dict(az_deg=82.0, dist=12.0, w_deg=9.0, hgt_deg=3.5, r=2.2, col=(1.0, 0.34, 0.06), glow=0.12, cloud=0.20, ground=0.05),
        dict(az_deg=205.0, dist=10.0, w_deg=12.0, hgt_deg=5.0, r=2.4, col=(1.0, 0.28, 0.04), glow=0.20, cloud=0.26, ground=0.10),
        dict(az_deg=290.0, dist=16.0, w_deg=22.0, hgt_deg=2.5, r=3.0, col=(1.0, 0.33, 0.06), glow=0.09, cloud=0.16, ground=0.03),
        dict(az_deg=335.0, dist=25.0, w_deg=8.0, hgt_deg=2.0, r=3.5, col=(1.0, 0.36, 0.07), glow=0.07, cloud=0.14, ground=0.0),
    ],
    layers=[
        dict(type='vol', h0=0.7, h1=2.4, coverage=0.40, soft=0.22, sigma=10.0, cov_km=300.0, cov=cov(61, lo=18.0, hi=130.0),
             shape_km=5.0, warp_km=1.4, detail_km=1.3, erode=0.75, detail=0.45, taper=0.6, steps=128,
             albedo=(0.42, 0.42, 0.43), amb_up=0.8, amb_dn=0.04),
        dict(type='sheet', h=8.0, coverage=0.45, soft=0.6, tau=0.25, cov_km=600.0, cov=cov(62, lo=8.0, beta=3.0, aniso=3.5, ang=2.4),
             detail_km=80.0, detail=0.6, amb=0.3),
    ],
    ridges=[
        dict(dist_m=16000, amp=300, base=20, beta=2.2, lo=6.0, pow=1.8, albedo=(0.05, 0.05, 0.05), base_haze=0.5),
        dict(dist_m=6500, amp=40, base=4, beta=2.2, lo=8.0, pow=1.5, albedo=(0.04, 0.04, 0.04), base_haze=0.4,
             city=dict(w=(25, 90), h=(18, 60), gap=0.3, ruin=0.6, spire=0.04)),
        dict(dist_m=2600, amp=10, base=2, beta=2.2, lo=10.0, pow=1.5, albedo=(0.03, 0.03, 0.03), base_haze=0.25,
             city=dict(w=(14, 55), h=(8, 34), gap=0.35, ruin=0.75, spire=0.03)),
    ],
)

# Frozen wasteland before sunrise: deep teal zenith, thin ice cloud, a cold peach rim on one horizon.
PRESETS['FrostDawn'] = dict(
    seed=71, cam_h=0.03, sun_el=-2.0, sun_az=0.0, sun_color=(1.0, 0.98, 0.95), target=0.05, peak=7.0, disc_scale=1.5,
    sat=0.40, tint=(0.84, 1.0, 1.0),
    atmos=dict(rayleigh=1.2, haze=0.5, haze_g=0.78, haze_h=1.2, haze_albedo=(0.92, 0.92, 0.92), ozone=2.0,
               ozone_rgb=(3.5e-3, 2.6e-3, 0.15e-3),
               dust_ext=0.004, dust_ext_tint=(1.0, 1.0, 1.0), dust_albedo=(0.9, 0.9, 0.9), dust_h=2.0, dust_g=0.6),
    ground=dict(albA=(0.55, 0.58, 0.62), albB=(0.68, 0.70, 0.74)),
    layers=[
        dict(type='vol', h0=2.4, h1=3.1, coverage=0.34, soft=0.3, sigma=7.0, cov_km=420.0,
             cov=cov(81, lo=14.0, hi=200.0, aniso=3.5, ang=0.0),
             shape_km=4.0, warp_km=0.5, detail_km=1.0, erode=0.6, detail=0.35, taper=0.3, steps=64, casts_shadow=False,
             sun_gain=0.15, albedo=(0.58, 0.62, 0.72)),
        dict(type='vol', h0=4.6, h1=5.0, coverage=0.42, soft=0.3, sigma=3.5, cov_km=420.0, cov=cov(84, lo=70.0, beta=3.0, hi=320.0),
             shape_km=2.4, warp_km=0.4, detail_km=0.8, erode=0.6, detail=0.3, taper=0.2, steps=32, casts_shadow=False,
             sun_gain=0.3, albedo=(0.72, 0.76, 0.85)),
        dict(type='sheet', h=9.0, coverage=0.35, soft=0.6, tau=0.14, cov_km=600.0, cov=cov(82, lo=8.0, beta=3.0, aniso=5.0, ang=0.1),
             detail_km=85.0, detail=0.6, sun_gain=0.9),
    ],
    ridges=[
        dict(dist_m=42000, amp=1500, base=120, beta=2.2, lo=4.0, pow=1.5, ridged=True, albedo=(0.50, 0.53, 0.58), base_haze=0.6),
        dict(dist_m=18000, amp=520, base=40, beta=2.2, lo=6.0, pow=1.7, ridged=True, albedo=(0.42, 0.45, 0.50), base_haze=0.5),
        dict(dist_m=6000, amp=90, base=8, beta=2.1, lo=10.0, pow=2.0, albedo=(0.36, 0.39, 0.44), base_haze=0.35),
    ],
)

# Sandstorm daylight: sun smothered by tan dust, rolling dust billows overhead, bleached warm light.
PRESETS['Sandstorm'] = dict(
    seed=89, cam_h=0.03, sun_el=46.0, sun_az=0.0, sun_color=(1.0, 0.98, 0.94), target=0.22, peak=8.0, disc_scale=1.8,
    atmos=dict(rayleigh=1.0, haze=3.0, haze_g=0.76, haze_h=1.5, haze_albedo=(0.93, 0.88, 0.78), ozone=1.0,
               dust_ext=0.22, dust_ext_tint=(0.85, 1.0, 1.35), dust_albedo=(0.95, 0.84, 0.62), dust_h=1.8, dust_g=0.7),
    ground=dict(albA=(0.30, 0.23, 0.15), albB=(0.42, 0.33, 0.22)),
    layers=[
        dict(type='vol', h0=0.25, h1=1.7, coverage=0.55, soft=0.3, sigma=2.2, cov_km=260.0, cov=cov(91, lo=14.0, hi=110.0),
             shape_km=4.5, warp_km=1.2, detail_km=1.2, erode=0.7, detail=0.4, taper=0.5, steps=96,
             albedo=(0.86, 0.72, 0.50), amb_up=1.0, base_soft=0.3),
        dict(type='sheet', h=7.5, coverage=0.4, soft=0.6, tau=0.2, cov_km=600.0, cov=cov(92, lo=8.0, beta=3.0, aniso=3.0, ang=0.9),
             detail_km=80.0, detail=0.6),
    ],
    ridges=hills((0.30, 0.24, 0.16), (0.27, 0.21, 0.14), (0.24, 0.18, 0.12)),
)
