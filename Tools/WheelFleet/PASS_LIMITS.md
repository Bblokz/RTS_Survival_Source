# Puma comparison pass limits

Set before the first run. Compare the regular Puma and the SprungWheels Puma on UT_RunningGear with the same build, map, orders and fixed 1/30 s step.

## Course

Use the [RunningGear course limits](../RunningGear/PASS_LIMITS.md) with the regular Puma as the baseline. Each of the 16 vehicles drives its own 300 m lane out and back. Evaluate each leg separately.

- All 16 vehicles go idle within 150 s on each leg. Both variants must meet this limit.
- The trial's mean arrival time is within 10% of the regular Puma's.
- The trial's mean path error is at most the regular Puma's plus the larger of 25% or 15 cm.
- The trial's mean goal distance is at most 50 cm above the regular Puma's. Its mean absolute goal yaw error is at most 3° above the regular Puma's.
- Maximum tilt stays below 45° for both variants.

Use both legs for the wheel measurements. The following limits apply to the trial.

- While driving faster than 50 cm/s, the mean absolute tyre-to-ground error is below 2 cm and at least 95% of the samples are strictly below 6 cm. Pool the samples from every wheel. Measure the error along the local landscape normal, including penetration.
- Across consecutive 1/30 s poses, each wheel's height changes by at most 8 cm relative to the chassis. Each steered wheel changes angle by at most 25°.
- On straight stretches, the accumulated signed rolled distance of each wheel is within 3% of the driven distance. Use at least 10 m per wheel from moving samples with a heading change of at most 0.1° per frame and a ground-plane velocity within 3° of the forward heading.
- Every steered wheel points into sustained driving curves. A turn is eligible when the hull is moving faster than 50 cm/s and the steering geometry calls for at least 3° of steer in the same direction for 0.33 s or longer. Check the sign of the measured steer for each eligible wheel. Use the longitudinal offset from the steering pivot and the direction of travel so rear axles and reversing are scored correctly. Require eligible samples for each steered wheel on the course.

Both Pumas must provide fresh poses, ground hits and wheel height measurements. The regular Puma's fixed clips provide the baseline for posed clearance and height. The trial supplies accumulated rolling and steering telemetry.

## Evasion

Use the [RunningGear evasion limits](../RunningGear/PASS_LIMITS.md). Run 12 vehicles at each of the same six sites, with five phases per site.

- Both variants complete all phases. The trial has no more blocked or unfinished orders than the regular Puma.
- For each phase, total time and contact/overlap measures across the six matched sites are at most 15% above the regular Puma's. Use the reported overlapping pair-seconds and deepest overlap.

## Performance

Run 512 vehicles per variant, with the machine reserved for the benchmark. In both overview and battle views, the trial's mean frame time across three paired rounds is at most 105% of the regular Puma's. Each measured view must have all 512 vehicles alive.

## Network and video

The network smoke must pass on both peers for each variant. The host must spawn six test vehicles, and both peers must record driving samples. Report host and guest telemetry alongside each other for inspection.

Record 360 frames per variant at 1920×1080 and 30 fps. Show the trial first and then the regular Puma on the same outbound drive and from the same low side camera.

Missing or incomplete measurements are a miss. Keep the limits after seeing the results.

## Running the comparison

From the project root, run `bash Source/Tools/WheelFleet/course.sh puma` and use the same label for `evasion.sh`, `perf.sh`, `net.sh` and `video.sh`. Each launcher calls the project slot manager. Course, evasion and network take a Development slot, video also takes the GPU, and perf reserves the machine. Use a new label to repeat a test. Logs and video are under `Saved/WheelFleet/runs/<label>/`. Run `python Source/Tools/WheelFleet/summarize.py <label>` to print all five tables.
