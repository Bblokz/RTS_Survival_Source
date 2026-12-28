# Sd.Kfz. 221 sprung wheels

The Sd.Kfz. 221 had four-wheel drive and could engage rear steering for low-speed turns, below
20 km/h. Both axles are `Steered`, with `W_L1`/`W_R1` first and `W_L2`/`W_R2` second so the
wheels countersteer about the midpoint. This models the low-speed mode throughout. The layout
has no speed-based rear disengagement. [Tank Encyclopedia, Sd.Kfz. 221](https://tanks-encyclopedia.com/ww2/germany/sdkfz221)

Verified `Body_Ger_ArmoredCar_Sdkfz_221_Feldspaeher`, the only fleet body, at mesh scale 1.
Exported wheel centres are X +142.00 front and −142.00 rear, Y ±80.00, Z 43.40 cm. All four
tread radii measure 43.484 cm, rounding to 43.48 cm. Rest tread and ground Z are both −0.08 cm.
The sweep uses the draft’s 72.2 cm wheel-arch boundary.

Use ±20° (0.3490658504 rad) on both axles as a layout cap. The exact factory lock is unverified.
The old clips use ±18° when driving or reversing and ±22° when stationary, at the front only.
Travel is +5 cm compression and 8 cm droop for visible movement with modest extension on a crest.
The springs scale with mass, so the Puma tuning is retained.

`check_wheels.py Sdkfz221` passed all four wheels. The sweep found 2.2 cm of additional peak
overlap per wheel and no outboard contact. The standard side and top panels show both axles at
the same yaw. The per-wheel sweep includes both yaw signs. Separate previews show the intended
opposite rear yaw and how both tyre shoulders sit under their guards at lock.
[Side with countersteer](../../../../../Saved/WheelFleet/codex/f_small/Sdkfz221/side_countersteer.png) · [Top with countersteer](../../../../../Saved/WheelFleet/codex/f_small/Sdkfz221/top_countersteer.png)

In game, watch the rear wheels countersteer on a slow figure eight and during the change to
reverse. Check the rear mudguards on a one-wheel bump at lock and watch rear yaw in faster bends.
