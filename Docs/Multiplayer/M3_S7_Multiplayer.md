# M3 S7 | Frozen return and delegated control

> This stage report records the original handoff. See [the merged implementation and remaining checks](M3_S4toS7_Integration_Multiplayer.md) for current interfaces and versions.

## Status

This is the S7 scratch implementation against the S1-S3 baseline. It requires the S4, S5 and S6 patches and the shared edits listed in Saved/Multiplayer/codex/m3/integrate_S7.md. It has not been built or run in Unreal. The Python checks exercise the binary model and comparator with synthetic logs. They do not establish that a paused UE connection can resolve a pawn or that a full match resumes.

## What was built

* Game/Net/Resume/RTSReconnectCoordinator, RTSResumeSession and RTSResumeProtocol own loss detection, one deadline per incident, fresh connection state, S1 clock sampling, two ready reports and release. A half-second sample carries the last received counter. Five seconds without an advancing echo ends live play. Logout and liveness converge on the same generation check. Before initial release S2 and S1 still own failures.
* RTSFreezeGuard pauses the world at the next tick boundary. It retains simulation time, movement time, tick and the last accepted S4 guest request. Unapplied command feedback and pending packets are discarded. RTSResumeJobs wraps target search, strategic AI, resource and drop-off callbacks. Only results for the same weak manager and match token can drain. A paused pump forces replication in slices of 128 actors and explicitly services paused apply work.
* The lobby issues a separate 32-byte secret and reservation with the S2 travel grant. RTSReturnSeat validates the canonical challenge-bound proof and the same pending connection before admission. Only one attempt is pending. Three failed proofs consume a ten-second allowance. The Null backend retains its private route. Retry delays are 1, 2, 4 and then 8 seconds. RTSReturnStorage protects the guest restart record with Windows user DPAPI. The native browser offers Rejoin. An unpaused Slate strip offers countdown, progress, End Wait, Leave, focus, Open Return Window and guest Back as applicable.
* RTSSnapshotWriter and RTSSnapshotReader transfer six ordered sections over S1. Each part belongs to a snapshot, section and repair pass. The sender limits unacknowledged chunks to 16. The bulk pump stops at four queued S1 packets. The serialized rows have an aggregate 8 MiB limit. The reader validates framing and digest, installs rows, resolves dependencies and re-encodes observations in place. A missing part, ten-second stall or mismatch requests one replacement. Repeated failure discards that guest attempt. Duplicate roster and W packets already installed in a verified section are skipped during the replacement pass to protect generation counters and spawned copies.
* RTSResumeStream, RTSResumeReplica and RTSResumeUnits adapt the existing roster, runtime ledger, W records, M2 state polling and movement timelines. The host retains active shell identities through channel loss. The guest restores a current shell visual without replaying the launch. One-shot event notes skip serialization when there is no reader. Persistent facet writes continue through the existing match registry.
* RTSResumeBindings connects S4 actor bindings, S5 publisher and mirror, S6 history and vision pages, and the empty or populated W mission record. RTSControlGrant keeps control separate from economic ownership. Delegation uses local resolver keys while disconnected, partitions mixed selections by resolved owner and records focus for requests without a source. The S4 executor must still validate each request. Handback switches the S3 binding before reopening order intake.

## Decisions

| Decision | Why | Rejected |
|---|---|---|
| Keep the host world and its jobs resident | Timers, physics and queued purchases have a single authoritative cut | Saving a host world to disk or restarting BeginPlay |
| Derive the next credential from the current secret, challenge and accepted attempt | Both endpoints can derive it locally and the guest can protect both candidates before release | A reusable lobby grant, display name or plaintext restart key |
| Rotate on host release and retire the guest's old candidate on Rights | A process loss between presentation and confirmation must allow either server outcome | Retiring the old candidate at guest presentation |
| Bind S1 Ready and Arm to the manifest digest, tick and epoch | A valid inventory alone says nothing about applied state | Treating a network acknowledgement as readiness |
| Keep two economic owners and replace the connection-local address space | Delegated actions must survive handback and old requests must fail | Merging wallets or holding the disconnected controller |
| End Wait wins until the host accepts Seen | One game-thread decision prevents both delegation and handback winning the same cut | Starting another 180 seconds for each failed attempt |

## Evidence and outstanding work

The eight RTS.Net.Resume automation tests cover the deadline race, retry and echo clocks, proof mutation and replay, snapshot round trip and repair, hostile receipts and report framing, partitioning and weak continuations. They require a merged editor build. Tools/Multiplayer/resume_model.py verifies little-endian vectors in resume_vectors.txt, malformed manifests and altered proof bytes. test_net_smoke_resume.py exercises positive fixtures and negative mutations for all seven cases. Both Python commands passed in the scratch tree.

The following work is still open. Treat these as acceptance blockers.

* Shared startup, login, channel, version, launcher and comparator hooks are deliberately external. The parallel stage interfaces were read from their scratch headers. Recheck them at merge, especially S4's nullable Build stream, S5 remote reattachment and focused HUD, and S6 visibility while delegated. Native S7 requires no asset changes.
* The map smoke driver announces loss on the authenticated link and injects disconnects, transfer faults and a stale S4 request and samples actual pawn transforms, simulation time, S5 timers and S4 revision. The gameplay setup, takeover transactions, independent post-release job/effect counts and cleanup observations still need a shared map fixture. The comparator fails when those rows are absent. No live clean, loss, repair, timeout, restart, repeated or scale run has been made.
* Paused replication and client initialization need a real pawn GUID round trip first. Verify idle state coverage and re-encoding for every registered M2 reader. Generic shell restoration does not cover all specialized bomb, rocket and ICBM visual paths. Some applied facts are verified through installed versions or retained values, including object facet bodies, pool start time and pose velocity. They lack independent component readback. The absent mission provider is explicit. Berlin content belongs to S8.
* The staging bound measures canonical payloads. Allocator slack, decoded maps and provider scratch have no combined resident-memory proof. Some existing ledger, visibility and actor enumeration calls still scan a whole collection. A retry regenerates rows for the new channel from the same paused world. Verify the budget and pause latency at 300 soldiers plus 60 vehicles.
* The four worker handoffs are covered. Blueprint latent work, arbitrary async asset completions, core tickers, pause shortcuts and every wall-clock conversion still require a merged audit. Verify accepted and discarded orders, frozen remainders and exactly-once completion in the gameplay fixture.
* Null does not protect the initial secret exchange against LAN observation. Only Windows protected storage is implemented. An unavailable host can be indistinguishable from a partition until the retry window expires. There is no host migration. Confirm restart recovery and cleanup with separate user profiles.
