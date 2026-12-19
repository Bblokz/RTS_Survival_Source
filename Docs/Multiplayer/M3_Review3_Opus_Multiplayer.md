# M3 review 3 (Opus, medium effort) at ca6085aa

No single-player regression confirmed: every gameplay-file change examined is gated (match roles, start gate, vision bindings or net mode) and equivalent in solo. Earlier review fixes verified present. No new exports.

Findings, most severe first:
1. MEDIUM, verified: the guest's global-ability unit requirements are judged against the HOST's units. GlobalAbilitiesManager.cpp:1222-1249 -> GameUnitManager.cpp:1521-1534: CheckDoesPlayerHave{Squad,Tank,Nomadic,BuildingExpansion,Aircraft} call GetHasPlayer*OfType with HumanPlayer (1); only the turret case uses M_OwningPlayer. The owner mirror copies the same wrong answer, so no comparison catches it. Fix: the ForPlayer(M_OwningPlayer) variants. Related, unverified: MissionManager.cpp:1613-1619 counts only P1 units for "lost all units".
2. MEDIUM, hook verified, cost unverified: process-global team-colour hooks (RTSMatchRegistration.cpp:66-71, FRTS_TeamColor.cpp RefreshMatchPrimitive) run on every mesh render-state change in a match: subsystem lookup, owner resolve with a parent walk, custom primitive data write; no changed-value guard; possible feedback loop. Fix: refresh on owner change / spawn / child creation only, match world only, early-out when unchanged.
3. MEDIUM-LOW, mechanism verified: a guest sending more than 8 cheap order parts per host frame makes receipts outgrow the drain (RTSOrderSession.cpp:95-110, 476-487): at 768 pending the endpoint closes -> forced pause/reconnect, or without a resume session the HOST's own order session is reset. Fix: coalesce/drop receipts for parts refused before execution; close only the guest endpoint; never reset the host's local session.
4. LOW: TrainerComponent.cpp:431-436 AddToQueue cannot report a match refusal distinctly (false also means "queued, not first"); held options removed before the capacity check.
5. LOW: RTSMatchStart.cpp:540-544 start failures during a return are only stored for the resume pump; lost if the pump has stopped.
6. LOW: new BlueprintCallable URTSCoopLauncher::OpenCoop (documented exception; owner to accept).
7. LOW: match-only branches downgrade errors to warnings (PlayerAudioController empty voice lines; FAmmoHpBarTrackerState.cpp:221-237 silent rebind): hides late or missing guest data.
8. LOW: error budgets derived from the runs they judge; the Harvester OnUnitTrained allowance was hand-injected.
9. LOW: compare_net_smoke_runtime.py:317-321 the arrival check can vanish with no "not judged" line.
10. LOW, unverified: guest input may stay disabled after a reconnect (RTSResumeSession Finish releases the world with bHost=false).
11. INFO, unverified: FRTSResumeAim::Observe accepts any value of the right size for non-actor goals unless a digest is compared later.

Not covered: the lobby in depth; about 145 remaining player-1 lookups outside Net (GetRTSController, GetPlayerResourceManager, GetHasPlayer*OfType...) of which only two files were checked; owner capture field by field; guest HUD paths; vision per-frame cost with many units; training and build branches of the order executor.
