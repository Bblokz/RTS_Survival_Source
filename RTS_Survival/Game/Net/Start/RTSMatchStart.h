#pragma once

#include "RTS_Survival/Game/Players/RTSSlotSession.h"
#include "../Vision/RTSVisionBindings.h"
#include "../Resume/RTSResumeSession.h"
#include "Containers/Ticker.h"
#include "Engine/EngineBaseTypes.h"
#include "Engine/EngineTypes.h"
#include "RTSCustomCoopMatch.h"
#include "RTSMapInventory.h"
#include "RTSFrameTrace.h"
#include "RTSPlayerPause.h"
#include "RTS_Survival/Game/Net/State/RTSNetSendBudget.h"
#include "RTS_Survival/Game/Net/Smoke/M3/RTSStartSmoke.h"

class URTSNetMatchBootstrap;
class ARTSNetStateChannel;

/** @brief Owned by the bootstrap for one exact world. All work runs on the game thread. */
struct FRTSMatchStart : TSharedFromThis<FRTSMatchStart>
{
	TWeakObjectPtr<UWorld> World;
	TWeakObjectPtr<ARTSMatchLink> Link;
	TWeakObjectPtr<ARTSNetStateChannel> Channel;
	TSharedPtr<struct FRTSOrderSession> Orders;
	TSharedPtr<struct FRTSOwnerSession> Owner;
	TUniquePtr<FRTSVisionBindings> Vision;
	friend struct FRTSResumeSession;
	TSharedPtr<FRTSResumeSession> Resume;
	friend struct FCoopMatchContext;
	TSharedPtr<struct FCoopMatchContext> Coop;
	// Set instead of Coop for a match on a player-made map or in Paris.
	TSharedPtr<FRTSCustomCoopMatch> CustomCoop;
	/** @return Whether two players fight together here, on Berlin or on a player-made map. */
	bool GetIsCoopMatch() const { return Coop.IsValid() || CustomCoop.IsValid(); }
	/** Guest of a match without FCoopMatchContext: asks the host to skip the running film. */
	void SendFilmVote(uint32 Instance);
	bool ReleaseCoop();
	bool CoopBlocked() const;
	FRTSPlayerPause PlayerPause;
	/** @return Whether a pause stops orders and their results. A player's own pause does not, as in single player. */
	bool HeldByPause() const { return FRTSPauseRules::HoldsOrders(FRTSPlayerPause::Facts(*this)); }
	/** Drops the link and writes the reason to the log, so a lost guest can be explained afterwards. */
	void CloseOrderEndpoint(const TCHAR* Reason, int32 Detail = 0);
	TArray<TFunction<void()>> Deferred;
	FRTSStartBarrier Barrier;
	FRTSSlotSession Slots;
	FRTSStartSmoke Smoke;
#if RTS_WITH_MAP_TESTS
	TSharedPtr<FRTSFrameTrace> FrameTrace;
	double OwnerApplySeconds = 0;
	struct FFrameCosts
	{
		static constexpr int32 Window = 120;
		TArray<double, TInlineAllocator<Window>> Owner;
		TArray<double, TInlineAllocator<Window>> Vision;
		int64 Dirty = 0;
		double OwnerSum = 0;
		double VisionSum = 0;
		int32 OwnerOver = 0;
		int32 VisionOver = 0;
		TArray<double, TInlineAllocator<Window>> Paint;
		double PaintSum = 0;
		int32 PaintOver = 0;
	};
	FFrameCosts Costs;
	const TCHAR* CostTransition = nullptr;
	double PreviousFrame = 0;
	TArray<double, TInlineAllocator<FFrameCosts::Window>> FrameIntervals;
	TArray<double, TInlineAllocator<FFrameCosts::Window>> CoopSamples[7];
	void RecordCosts(double OwnerSeconds, double VisionSeconds);
#endif
	bool bHost = false;
	// The M2 regression stages P2 as friendly and then switches teams at its attack stamp.
	bool bLegacyFight = false;
	bool bReleased = false;
	double Origin = 0;
	uint32 MovementMs = 0, RateMilli = 0, HostTick = 0;
	uint64 SimulationMs = 0;
	void Install(UWorld& InWorld);
	void Shutdown();
	void Login(APlayerController& Guest, ARTSNetStateChannel& Stream);
	/** @brief Keep stale connection and round messages out of a replacement barrier.
	 * @param Sender Owning endpoint for the current world.
	 * @param Packet Bounded RPC bytes.
	 * @param bReliable Selects the ordered stream or replaceable samples.
	 */
	void Receive(ARTSMatchLink& Sender, const FRTSControlPacket& Packet, bool bReliable);
	void Fail(const FRTSStartFailure& Reason, bool bNotify = true);
	static bool AcceptLiveControl(const ERTSControl Kind, const bool bReliable, const bool bIsHost)
	{
		return (not bIsHost && not bReliable && Kind == ERTSControl::Anchor)
			|| FRTSVisionBindings::Accept(Kind, bReliable, bIsHost);
	}
	bool Failed() const { return M_Failure.Failed(); }
	int64 HostTime() const { return bHost || Barrier.Proposal.Attempt ? RTSStart::Now() + M_Offset : -1; }
	uint32 SimulationTick() const { return M_Tick; }
	static FRTSMatchStart* Find(const UWorld* InWorld);
private:
	FRTSStartFailure M_Failure;
	FRTSControlHeader M_Header;
	FRTSMapInventory M_Inventory;
	FRTSReadyReport M_Local, M_Remote;
	FRTSMatchClock M_Clock;
	FRTSNetSendBudget M_ClientBudget;
	TArray<FRTSControlPacket> M_Queue;
	uint32 M_InReliable = 0, M_InSample = 0, M_OutReliable = 0, M_OutSample = 0;
	uint32 M_ProbeId = 0, M_Tick = 0;
	TMap<uint32, int64> M_Probes;
	uint32 M_PreparedSeed = 0;
	uint8 M_Balance = 0;
	bool InstallBalance();
	int64 M_GuestLoaded = 0;
	int64 M_Started = 0, M_Loaded = 0, M_LastProbe = 0, M_LastEcho = 0, M_LastAnchor = 0;
	int64 M_Offset = 0;
	float M_LastRate = -1;
	bool bM_Prepared = false, bM_GuestReady = false, bM_LocalReady = false;
	int32 M_NextClass = 0, M_PartCount = 0;
	FString M_ManifestHash;
	FRTSStartWire M_Manifest;
	FTSTicker::FDelegateHandle M_Pump;
	FDelegateHandle M_Cleanup, M_TickStart, M_PostTick, M_PreSpawn;
	struct FDeferredPossession
	{
		EAutoPossessAI Policy;
		bool bPlaced;
	};
	TMap<TWeakObjectPtr<APawn>, FDeferredPossession> M_Pawns;

	bool ActivateSeats(UWorld& InWorld) const;
	void HoldPawn(AActor* Actor);
	void BeforeTick(UWorld* InWorld, ELevelTick, float);
	void AfterTick(UWorld* InWorld, ELevelTick, float);
	/** @brief Both players see the results of orders they give during a pause; everything simulated stays still. */
	void StepPlayerPause(UWorld& InWorld);
	void BeginPlayerPause(UWorld& InWorld);
	void Cleanup(UWorld* InWorld, bool, bool);
	bool Pump(float);
	void Advance(UWorld& InWorld, int64 Now);
	void SendGuestPresentation();
	bool UsesOwnerSession() const;
	bool InstallSessions(UWorld& InWorld);
	void ShutdownSessions();
	void PumpOrders();
	bool LiveKind(ERTSControl Kind, bool bReliable) const;
	void DispatchLive(ERTSControl Kind, FRTSStartWire& Body, bool bReliable, int64 Now);
	void Release(UWorld& InWorld);
	void RestoreStartup();
	void Send(ERTSControl Kind, const FRTSStartWire& Body, bool bReliable = true);
	bool Transmit(const FRTSControlPacket& Packet, bool bReliable, bool bBulk = false);
	void Flush();
	void Prepare();
	void Probe(int64 Now);
	void Anchor(UWorld& InWorld, int64 Now);
	bool CheckPrerequisites() const;
	void Ready(int64 Now);
	void Compare(int64 Now);
	void Offer(int64 Now);
	void Proposal(ERTSControl Kind);
	bool Control(ERTSControl Kind, FRTSStartWire& Body, int64 Now);
	bool Sample(ERTSControl Kind, FRTSStartWire& Body, int64 Now);
	bool ReceiveProposal(ERTSControl Kind, FRTSStartWire& Body, int64 Now);
	bool ReceiveManifest(ERTSControl Kind, FRTSStartWire& Body);
};
