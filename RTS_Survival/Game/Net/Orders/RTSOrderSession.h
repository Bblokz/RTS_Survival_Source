#pragma once

#include "RTSOrderInbox.h"
#include "RTSOrderSmoke.h"
#include "RTSOrderResolver.h"
#include "../Players/RTSPauseNotice.h"

class ACPPController;
struct FRTSMatchStart;

struct FRTSOrderFeedback
{
	double Sent = 0;
	double QueryAt = 0;
	FRTSOrderIntent Intent;
	TWeakObjectPtr<ACPPController> Issuer;
	DECLARE_MULTICAST_DELEGATE_ThreeParams(FNotice, UWorld&, const FRTSOrderIntent&, const FRTSOrderReceipt&);
	// A zero tick and no result is the immediate pending notification.
	static FNotice Notice;
	// Local validation precedes wire sequence allocation. A refusal here has id zero and no pending entry.
	static void RejectLocal(UWorld& World, const FRTSOrderIntent& Intent, ERTSOrderReason Reason);
	static FText Show(ACPPController* Issuer, const FRTSOrderReceipt& Result);
};

/** @brief Owned by S1 per generation. Discarding it clears mappings, partial packets and feedback together. */
struct FRTSOrderSession : TSharedFromThis<FRTSOrderSession>
{
	struct FPacket
	{
		ERTSControl Kind;
		FRTSStartWire Wire;
	};
#if RTS_WITH_MAP_TESTS
	// Catch even rejected or synchronous submissions during the local selection probe.
	inline static bool bCheckingSelection = false;
	inline static uint64 RouterCalls = 0;
	FRTSOrderSmoke Smoke;
	uint32 TrainingRefusals[2] = {};
	TArray<TArray<uint8>> Scripted;
	bool SendFixture(FRTSMatchStart& Start, const FRTSOrderIntent& Intent);
	bool ConsumeFixture(const FRTSOrderIntent& Intent);
	static bool DriveMovement(ACPPController& Controller, FRTSPlayerCommand& Command, int32 Player);
#endif
	FRTSOrderInbox Local;
	FRTSOrderInbox Remote;
	FRTSOrderResolver Resolver;
	TMap<uint32, FRTSOrderFeedback> Pending;
	TArray<FPacket> Outgoing;
	uint32 PreviewId = 0;
	uint8 PreviewMode = 0;
	static void DetachPreview(ACPPController& Issuer);
	/** @return Whether the shown preview was confirmed and its order still waits for the host's answer. */
	static bool HasPendingPlacement(const ACPPController& Issuer);
	uint32 SubmitGroup(FRTSMatchStart& Start, ACPPController& Issuer, const FRTSPlayerCommand& Command);
	uint32 NextId = 1;
	uint32 Revision = 0;
	double LastWarning = -1;
	double Refilled = 0;
	double SendCredit = FRTSOrderQuota::BytesPerSecond * FRTSOrderQuota::BurstSeconds;
	FDelegateHandle Spawn;
	FDelegateHandle DrawHandle;
	FRTSPauseNotice PauseNotice;
	FText Refusal;
	double RefusalUntil = 0;
	TArray<TWeakObjectPtr<AActor>> RefusedUnits;
	void DrawFeedback(class AHUD* Hud, class UCanvas* Canvas);
	void RememberRefusal(const FRTSOrderFeedback& Feedback, const FRTSOrderReceipt& Result, const FText& Message);
	bool bOpen = true;
	bool bRemoteClosed = false;

	static bool Route(ACPPController& Issuer, const FRTSPlayerCommand& Command, FRTSPlayerCommandResult& Result);
	static bool Handles(ERTSControl Kind, bool bHost);
	static uint32 SubmitIntent(ACPPController& Issuer, const FRTSPlayerCommand& Command);
	void Install(UWorld& World, bool bHost);
	void TrackActor(AActor* Actor);
	void Clear(UWorld& World);
	void Boundary(FRTSMatchStart& Start);
	/** @brief Leave unsent packets queued until the shared reliable budget admits them.
	 * @param Start Current generation and clock.
	 * @param Send Returns true only after successful transmission.
	 */
	void Pump(FRTSMatchStart& Start, TFunctionRef<bool(ERTSControl, const FRTSStartWire&)> Send);
	/** @brief Accept only post-barrier payloads after S1 verifies the envelope.
	 * @param Start Exact admitted endpoint.
	 * @param Kind Direction checked by the link.
	 * @param Body Reader positioned just past the header.
	 * @return False when the connection must close.
	 */
	bool Receive(FRTSMatchStart& Start, ERTSControl Kind, FRTSStartWire Body);
	uint32 Enqueue(FRTSMatchStart& Start, const FRTSOrderIntent& Intent, ACPPController* Issuer);
	void Finish(UWorld& World, const FRTSOrderReceipt& Result);
	/**
	 * @brief Single player speaks at the click. A match speaks once the host has accepted the order.
	 * @param Feedback Intent and issuer of the order.
	 * @param bHadPreview Whether the order placed what the live preview still shows; a rebuilt packed expansion is silent.
	 */
	static void Announce(const FRTSOrderFeedback& Feedback, bool bHadPreview);
	void Respond(const FRTSOrderReceipt& Result, bool bImmediate = false);
	void Queue(ERTSControl Kind, FRTSStartWire Wire);
};
