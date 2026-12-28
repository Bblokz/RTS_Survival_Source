# BTR-152A wheel gear

The BTR-152A uses the BTR-152's 6×6 chassis with a selectable front drive axle
and front-only steering. The related BTR-152V service manual (p. 177) lists
28–29° at the inside front wheel and 25°30′ at the outside wheel. The 28.5° cap
uses that as a proxy for the A variant's unverified lock.
[BTR-152 family history](https://btvt.info/1inservice/btr-152.htm) and [BTR-152V service manual](https://ru.djvu.online/file/FnUJlbAlyNYP4).

- `W_L1/W_R1` steers ±28.5° (0.4974188368 rad). The middle and rear axles are
  `Road`. The old clips use ±30° on the move and ±45° on the spot at the front.
- Exported centres match the draft. All tyres have a 53.30 cm rolled radius and
  meet mesh ground Z 0. The single Blueprint user is at scale 1.
- Travel is +5/−12 cm in mesh space with Puma tuning and the 77 cm inboard boundary.
  The horizontal underside over the two rear axles is at Z 108 cm. The original
  +6 cm setting gave 4.60 cm of outboard overlap on all four rear tyres. At +5 cm
  the overlap is 3.60 cm, 0.40 cm under the 4 cm limit. The finer surface sweep agreed.

## Hand-back

`check_wheels.py BTR152A` passed all six wheels without exceptions. The front
measured 4.1 cm deeper than rest behind the skin, versus 7.2 cm in the old clips,
and had zero outboard overlap. Reviewed `side.png` and `top.png` at rest, bump and
droop. In game, inspect both rear arches from a low side view over a short crest
and check the front guards while turning over a bump in both directions.
