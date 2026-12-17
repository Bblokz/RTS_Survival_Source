# Decisions taken while the owner was away (from 2026-12-17 evening)

The owner asked me to take the design decisions myself and to brief him on each one afterwards. One entry per decision: what was decided, why, what the alternative was, and how to undo it.

Standing instructions for this period:
- No single-player performance tests (Berlin, Marder baselines): other agents use the GPU for video renders, so timings would be unreliable. The comparison against the baselines is owed when the owner says to continue.
- Continue the multiplayer phases, with unit tests, the two-process test and adversarial reviews in between.

| # | Date | Decision | Why | Alternative not taken | Undo |
|---|---|---|---|---|---|
| A1 | 2026-12-17 | Functional single-player mission checks are run one at a time, only for a change that touches a gameplay class, and only when the GPU has free memory. The full set of 21 in parallel is not run. | They are load-sensitive (three flaked under parallel load today) and other agents hold the GPU. Unit tests and the two-process test need no GPU rendering and stay the main safety net. | Run all 21 after every slice. | Run `run_sp_mission_checks.ps1 -Parallel 3` when the GPU is free. |
