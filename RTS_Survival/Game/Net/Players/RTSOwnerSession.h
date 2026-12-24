#pragma once

#include "RTSControllerBinding.h"
#include "RTS_Survival/Game/Net/Smoke/M3/RTSOwnerSmoke.h"
#include "RTSOwnerLoadout.h"
#include "RTSOwnerMirror.h"
#include "RTSOwnerPublisher.h"
#include "RTS_Survival/GameUI/Coop/RTSOwnerView.h"

struct FRTSOrderIntent;
struct FRTSOrderReceipt;

/** @brief Owned by S1 per admitted generation. S4 keeps the permanent seat when this object is discarded. */
struct FRTSOwnerSession : TSharedFromThis<FRTSOwnerSession>
{
	FRTSOwnerLoadout Loadouts[FRTSMatchSlots::Guest + 1];
	FRTSOwnerSmoke Smoke;
	FRTSControllerBinding Local;
	FRTSControllerBinding Remote;
	FRTSOwnerView View;
	FRTSOwnerMirror Mirror;
	FRTSOwnerPublisher Publisher;
	static FRTSOwnerSession* Find(const UWorld* World);
	FRTSControllerBinding* Binding(const AActor* Controller);
	bool Attach(FRTSMatchStart& Start);
	void Detach();
	void WatchAmmo(class UWeaponState& Weapon, const FOwnerKey& Key);
	bool Tick(FRTSMatchStart& Start);
	bool CaptureDue(double Now, uint32 Serial);
	uint32 RequireRevision();
	bool QueueNotice(FOwnerNotice Notice);
	/** @brief Keep a refused packet until S1 admits it to the shared budget.
	 * @param Start Exact admitted connection.
	 * @param Send Returns true only for an accepted reliable packet.
	 */
	void Pump(FRTSMatchStart& Start, TFunctionRef<bool(ERTSControl, const FRTSStartWire&)> Send);
	/** @brief Called after S1 verifies nonce, generation, round, reliable order and direction.
	 * @param Start Exact admitted connection.
	 * @param Kind S5 reliable message.
	 * @param Body Bounded reader positioned just after the header.
	 * @return False for malformed traffic.
	 */
	bool Receive(FRTSMatchStart& Start, ERTSControl Kind, FRTSStartWire Body);
private:
	friend struct FRTSResumeBindings;
	static void PlaySupply(UWorld& World, uint16 Key);
	struct FAmmoWatch
	{
		TWeakObjectPtr<UWeaponState> Weapon;
		FDelegateHandle Handle;
		FDelegateHandle ReloadHandle;
	};
	TMap<FOwnerKey, FAmmoWatch> M_Magazines;
	TSet<FOwnerKey> M_ChangedAmmo;
	// Started and ended reloads. Rare, so these may capture the whole unit again.
	TSet<FOwnerKey> M_ChangedReloads;
	void ApplyAmmoChanges(FRTSMatchStart& Start);
	void RetireMagazines();
	FDelegateHandle M_Feedback;
	TOptional<FOwnerPacket> M_Waiting;
	TArray<FOwnerPacket> M_Notices;
	uint32 M_LastNotice = 0;
	static constexpr double DisplayInterval = 0.05;
	double M_NextDisplay = 0;
	double M_NextCapture = 0;
	double M_Reconcile = 0;
	uint32 M_CapturedSerial = 0;
	bool bM_Force = false;
	bool bM_Initialized = false;
	void Feedback(UWorld& World, const FRTSOrderIntent& Intent, const FRTSOrderReceipt& Result);
};
