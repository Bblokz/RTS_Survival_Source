# M3 S2 | LAN lobby and co-op setup

## Combined integration

The shared entry points now use protocol 15 and world format 6. The LAN destination verifies its reservation, derives slots from the frozen choices and acknowledges the slot table before Ready. Direct fixtures use test choices. Only the direct M2 fight regression keeps its original mutable teams behind the S1 barrier. The original stage handoff below records the pre-merge status. See [editor and cook steps](M3_EditorSteps_Multiplayer.md). See [review decisions and current verification scope](M3_Review1_Fixes_Multiplayer.md).

## Scope and status

Source work lives in RTS_Survival/Game/Net/Lobby. The shared writer's exact changes and the editor checklist are in Saved/Multiplayer/codex/m3/integrate_S2.md relative to the project. Compilation, automation and two-process acceptance of the merged step remain pending. No changes were made to the skirmish, solo mission, match startup or player controller files.

## Flow

URTSCoopLauncher opens UW_CoopBrowser. The game-instance subsystem has no solo initialization work. COOP installs its operation pump and failure listeners and obtains the Null session interface. Refresh returns compatible open listings with anonymous callsigns, a map label, latency, seat count and an opaque key. The adapter retains the search data and resolves travel. Cancellation, timeout and completion invalidate operation tickets. A stale completion cannot update a later screen.

The host first opens the listen map. The local lobby controller enters after host seat assignment. The adapter then creates a two-person LAN advertisement, with one public place available in the lobby metadata. PreLogin checks the content, protocol, schema and public lobby identifier. Login rechecks the seat before controller creation. PostLogin assigns player state and updates the lobby view. A departure before travel revokes the round, resets votes and republishes availability. Ending the session clears it and routes back to the menu browser.

UW_CoopLobby builds the glass panel, map preview, two player rows, host marker, selectors and action buttons in native Slate inside UUserWidget. It rebuilds the rows when the observed state changes. The controller handles reliable commands from the owning player. A single replicated snapshot carries the current lobby nonce, revision, lock, presence, names, ordered choices and ready bits. The host is always the first row. No game profile is consulted.

A successful Start closes the listing before freeze. Both sides resolve the map, commander configuration, training cards and unit variant locally. They cache the same setup, canonical bytes and SHA-256 digest. The server counts two acknowledgements, then issues private single-use grants and waits for both receipts before StartSession and non-seamless ServerTravel. S1 receives the same match nonce and a setup digest incorporating the frozen bytes. S3 reads the original seat choices, start IDs and enemy palette through Frozen. The lobby pump ends at release.

## Decisions

| Decision | Why | Rejected |
|---|---|---|
| Create the session only once the listen lobby is accepting | UE 5.5 Null starts LAN discovery during CreateSession. UpdateSession only copies settings. | Creating an invisible session in the menu and expecting UpdateSession to start its beacon |
| Keep search results and connection routing inside IRTSSessionBackend | UI and simulation can keep their existing responsibilities if the provider changes. | Direct-address joining or a second discovery protocol |
| Use public generated callsigns | Players can distinguish simultaneous hosts without exposing local accounts. | Advertising the platform nickname |
| Use one owner-validated co-op catalogue | Each player can independently select the same faction or commander without profile unlock claims. | Mirroring host choices, consulting local saves or trusting arbitrary asset names |
| Freeze ordered keys and hash explicit little-endian fields | Equivalent edits produce the same bytes independent of edit order. Names and credentials never enter the setup. | Hashing struct memory or serializing widgets |
| Prove the private grant using HMAC-SHA256 of setup hash and UE login challenge | UE logs login options. A connection-specific response keeps the reusable secret out of the URL. Login checks the actual connection and consumes the reservation. | Putting a bearer grant in the travel URL or trusting the smoke run ID in a real match |
| Browser and lobby smoke modes use the engine Entry package | Two headless processes can exercise the real session adapter before a custom lobby asset exists. | A solo mission as the test map or a direct fallback when discovery fails |

## Catalogue and assumptions

The initial catalogue admits the three German faction choices exposed by faction selection and all twelve named commanders. Two training-card presets pair the Pz 38(t) with Scavengers or Jager Kar98. Base, VariantA and VariantB are available for this tank. The exact presets and faction coverage are implementation choices pending the authored Berlin catalogue. The owner selected independent choices from a shared catalogue. The host validates enum keys and both sides check the selected rows during freeze. The content key includes the network build checksum and a catalogue revision. Update the catalogue revision when changing its data. S1 still checks the map and class inventory.

Berlin is the only production map. A missing map disables Start and reports missing content. The test map is offered only to explicitly tagged development smoke processes. It stays out of normal discovery. Campaign unlocks, Berlin start-force quantities, mission behavior and application of the selected cards to gameplay are outside this stage.

## Evidence and remaining work

* RTS.Net.Lobby.Backend covers reversed callbacks, double cancellation, timeout, challenge separation and invalidation. Palette exhausts the picker triples and checks out-of-range values. Edits, Freeze and View cover atomic refusals, ready changes, equal setup ordering, compatibility, duplicate acknowledgements, grant replay, disconnect, bounded view decoding, host row and exact tooltip.
* Tools/Multiplayer/compare_net_smoke_lobby.py validates both sides. Running python -B Tools/Multiplayer/test_net_smoke_lobby.py passed the synthetic positive and bad-hash cases and the missing, duplicate, corrupt and boundary checks.
* Lobby and LobbyBadHash run clean and under loss5. The host measures an upper bound on convergence from accepting each edit to receiving a guest ready for that revision. The drive waits for the guest to observe both votes before each edit. A bad digest must unlock both peers with no travel. The positive path continues through S1 and S3. These runs have not been performed by the S2 author.
* The merged module declares the OSS dependencies. The multiplayer build profile needs Null enabled and a configured RTSLanLocalPlayer. StartGameUI still needs its button binding. Binary inspection found the skirmish button and launcher names. Editor graph behavior, the lobby map, Berlin preview, cook contents and rendered controls need verification.
* Null LAN provides discovery on a trusted network. The private controller RPC is owner-directed but does not encrypt the transport. Same-machine broadcast delivery, challenge availability across non-seamless travel, host exit handling, menu return and solo performance need live verification. S7 owns rotating reconnect credentials and pause recovery.
