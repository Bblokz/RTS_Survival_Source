# Pass limits for the live-track Tiger H1 (written 2026-12-26, before the first comparison run)

Baseline: the regular Tiger H1 in the same lanes / formation on UT_RunningGear, same build, same fixed time step.

Path following (`-RGMode=course`, 16 tanks, one lane each, 300 m out over hills and craters and back):
- Every tank arrives (goes idle) on both legs, none later than 150 s.
- Mean arrival time within 10 % of the regular Tiger.
- Mean distance from the path at most 25 % or 15 cm (whichever is larger) above the regular Tiger.
- Mean distance from the goal at most 50 cm above the regular Tiger; mean yaw error at the goal at most 3 degrees above it.
- No tank rolls over (tilt stays under 45 degrees).

Evasion (`-VehicleAvoidanceMeasure -VehicleAvoidanceDrive`, same formation for both):
- Every phase finishes, no more stuck or unfinished tanks than the regular Tiger.
- Overlap / contact numbers and phase times within 15 % of the regular Tiger, or better.

A miss is reported as a miss; limits are not changed after seeing the numbers.
