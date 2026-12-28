# BA-11 and BA-14 wheel gear

The BA-11 was a 6×4 with two driven rear axles. The ZiS-6K chassis and its reported
front-axle steering loads support front-only steering, consistent with the old clips.
[Karpenko, BA-11 specifications](https://tech.wikireading.ru/7330) and [Kolomiets, BA-11 chassis and trials](https://djvu.online/file/Et7xVR4eDq7PP).

- Front `W_L1/W_R1` steers ±30° (0.5235987756 rad). Exact historical lock is unverified.
  The old clips use ±30° on the move and ±45° on the spot. The other axles are `Road`.
- Exported bone centres match the draft. Tread radii are 47.37, 47.37 and 47.38 cm
  front to rear. Rolled ground Z is −1.33 cm. All four Blueprint users are at scale 1.
- Travel is +5/−12 cm with Puma tuning and the 70.5 cm inboard boundary.
- The left middle tyre (`W_L2`) already overlaps the axle housing by 10.62 cm at rest.
  At full bump the inner wheel-well wall gives a 10.89 cm peak at about
  X −93.9, Y −75.4, Z 87.1 cm in the finer 0.75 cm surface sweep. The 0.27 cm
  increase is within the guide's 1.5 cm allowance. The sweep at +6 cm gave 11.17 cm.
- The BA-14 pair has identical wheel-area triangles to the corresponding BA-11 pair.
  Each of the four Blueprint bodies has its own `W_L2` acceptance entry.

## Hand-back

`check_wheels.py BA11` passed with those four exceptions. Both front tyres measured
9.6 cm outside the mask against 10.6 cm in the old clips. Reviewed `side.png` and
`top.png` at rest, bump and droop, and a cross-section at the left middle wheel.
In game, use a low left-side view over a one-wheel bump to inspect the inner twin tyre
at the middle axle, then check the front fender at full lock in forward and reverse.
