# Opel Blitz

The 3.6-36 S is the rear-drive 4×2 with front steering, a rigid rear axle and leaf springs. The model's single front tyres and wider twin rear tyres fit that layout. [Opel model data, p. 75](https://historisk-opelklub.dk/wp-content/uploads/2012/06/Opel-Data-Leif__LKW_1899-1996.pdf#page=75) · [DISG vehicle collection](https://www.disg-ev.de/fahrzeugsammlung/opel-blitz)

- Measured in mesh space. Rear `FL/RL` at X −156.16 cm, front `FR/RR` at X +230.32 cm. All four centres are at Z 47.08 cm, with tyre radius 47.27 cm and tread at Z −0.19 cm. All nine fleet users are at scale 1.
- Front lock is ±30° (0.523599 rad), matching the old driving turns. The stationary clips reach ±45°. The factory lock angle is unverified.
- Travel is +4.5 cm compression and −14 cm droop. The Rus HQ net limits compression. The Puma tuning and measured 67.2 cm inboard boundary are retained.
- `check_wheels.py Opel` passed for all nine bodies. Front outer peaks are 4.8 and 5.5 cm, below the old clips' 8.3 and 8.8 cm.
- Both accepted contacts are with Rus HQ's `HQ_CamoNetHall` (`SM_Rus_CamoNetLong_Net`). It crosses the rear tyre envelopes at rest. Peak outer overlap increases by 0.27 cm on `FL` and 1.38 cm on `RL`. The shared checker accepts any nonempty reason. A finer 0.75 cm surface sweep measured increases of 0.27 and 1.40 cm, both within the guide's 1.5 cm allowance.
- Reviewed `side.png` and `top.png` at both travel stops and both locks. The checker draws the first body only. The task folder's additional Rus HQ views show the net crossing the tyres even at rest.

In game, check front fender clearance at full lock and the Rus HQ net while the rear axle compresses. On a slope, deploy, cancel and redeploy a truck. Watch all three fences fold and the wheels continue to follow the ground. Pack up and confirm the fences return to the truck pose.
