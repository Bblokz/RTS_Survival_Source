# Keubel sprung wheels

The VW Type 82 Kübelwagen steered at the front and drove the rear wheels. The layout lists the
rear `W_L2`/`W_R2` as `Road`, then the front `W_L1`/`W_R1` as `Steered`. [U.S. War Department TM E9-803, German Volkswagen](https://djvu.online/file/bITvAhqRC0ZkS)

Verified the only fleet body, `Body_Ger_ArmoredCar_Keubel`, at mesh scale 1. The exported centres
are X +131.05 front and −116.93 rear, Y ±75.78, Z 36.80 cm. Tread radii measure 37.368–37.372 cm.
The 37.37 cm radius gives ground Z −0.57 cm through a full roll. The faceted reference tread
rests at Z 0.00 cm. The sweep uses the draft’s 71.3 cm wheel-arch boundary.

Use ±30° (0.5235987756 rad), matching the old driving and reversing clips. The old stationary
clips reached ±45°. The factory wheel angle at the steering stops is unverified. Travel is
+5 cm compression and 8 cm droop. That gives the short-wheelbase car visible wheel movement with
modest extension on a crest. The springs scale with mass, so the Puma tuning is retained.

`check_wheels.py Keubel` passed all four wheels. The front outboard overlap peaks at 8.8 cm left
and 9.3 cm right, below 10.3 cm on either side in the old clips. Rear overlap is unchanged at
6.2 cm left and 6.8 cm right. The worst points are near hub height in the exported hull.
The side preview shows a small arch gap at droop. In the top view the front tyre shoulders
emerge past the mudguards at lock, while the rear wheels stay straight. [Side](side.png) · [Top](top.png)

In game, watch the front mudguard edges during a tight turn over a one-wheel bump, then reverse.
Check that the short chassis settles after a crest and the rear tyres remain planted.
