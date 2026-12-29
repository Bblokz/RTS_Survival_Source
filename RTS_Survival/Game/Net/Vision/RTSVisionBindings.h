// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "RTSMineKnowledge.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "UObject/Object.h"
#include "RTS_Survival/Game/Players/Visibility/RTSVisibilityGrid.h"

class AFowManager;
class UFowComp;
class AFieldMine;
class USceneComponent;
class FPrimitiveComponentId;
struct FCollisionQueryParams;
struct FHitResult;

/** @brief One game-thread instance per opted-in start. Bind identities only after S4 resolves a live actor. */
struct FRTSVisionBindings
{
	using FActor = TWeakObjectPtr<AActor>;
	static inline int32 Matches = 0;
#if RTS_WITH_MAP_TESTS
	// Overlapping system timer remains authoritative. Break it down only in map tests.
	uint64 SourceSamples = 0;
	uint64 ActorSamples = 0;
	double CollectSeconds = 0.;
	double CoverageSeconds = 0.;
	double ViewSeconds = 0.;
	struct FFrameDetail
	{
		double Collect = 0.;
		double Coverage = 0.;
		double Visibility = 0.;
		double Decals = 0.;
		double Icons = 0.;
		double Texture = 0.;
		int32 Checks = 0;
		int32 Transitions = 0;
		int32 Hides = 0;
		SIZE_T StorageBefore = 0;
	};
	void ReportFrame(uint32 Tick, double TotalUs, uint64 Cycles) const;
#endif
	// Resolved at Berlin release. Presentation only, never consulted by TargetMask or exploration.
	TWeakObjectPtr<class UCoopFilmPresenter> FilmPresenter;
	static FRTSVisionBindings* Find(const UWorld* World);
	static FORCEINLINE bool Enabled(const UObject& Context)
	{
		return Matches && Find(Context.GetWorld());
	}
	static FORCEINLINE bool Eligible(const AActor* Actor)
	{
		return not Matches || EligibleInMatch(Actor);
	}
	static bool EligibleInMatch(const AActor* Actor);
	// Detached effects need positive sight of their source, even before its first binding.
	bool IsTrackedAndShown(AActor& Actor) const
	{
		const auto* Entry = M_Entries.Find(&Actor);
		return bM_Picture && Entry && Entry->bShown;
	}
	static bool CanTarget(const AActor& Actor, uint8 Viewer);
	/**
	 * @brief Orders may also name what the fog never hides, such as crystals and wrecks: the player clicks them on a
	 * screen that shows them, and single player asks for no sight either. Weapons keep using CanTarget.
	 * @param Actor Target of the order.
	 * @param Viewer Seat that gives the order.
	 * @return Whether that player's screen shows the actor.
	 */
	static bool CanOrder(const AActor& Actor, uint8 Viewer);
	uint8 TargetMask(const AActor& Actor) const;
	static bool Accept(ERTSControl Kind, bool bReliable, bool bHost);
	void Install(UWorld& World, bool bHost);
	void Shutdown();
	void Track(AActor& Actor);
	void Participate(UFowComp& Component, bool bActive);
	/** @brief Keep a replacement puppet dark until its own first draw.
	 * @param Actor Live actor in this world.
	 * @param Address S4 identity on this connection.
	 * @param Incarnation S4 lifetime within the address.
	 * @param bSampled Static copy ready or first movement sample drawn.
	 * @return False on a binding conflict.
	 */
	bool Bind(AActor& Actor, FRTSNetAddress Address, uint32 Incarnation, bool bSampled);
	void Sample(AActor& Actor, bool bReady);
	void Unbind(FRTSVisionKey Key);
	void Retire(AActor& Actor);
	/**
	 * @brief Give only the detecting seat the scripted knowledge, independent of ordinary sight.
	 * @param Mine Current live mine.
	 * @param Viewer Entitled human seat.
	 * @param ExpiresAtMs Exclusive host simulation deadline or zero for a permanent grant.
	 * @return False for a client, stale mine or invalid grant.
	 */
	bool Reveal(AFieldMine& Mine, uint8 Viewer, uint64 ExpiresAtMs);
	/** @brief Keep the shared targeting and draw picture aligned at the simulation boundary.
	 * @param World Participating world.
	 * @param SimulationMs Host simulation time of this picture.
	 * @param bSnapshot Drain deferred coverage and resample all metadata before the host cut.
	 */
	void Refresh(UWorld& World, uint64 SimulationMs, bool bSnapshot = false);
	void AppendHost(TArray<FRTSVisionSource>& Sources) const;
	/**
	 * @brief Add every primitive of the hidden actors and of all that hangs on them. Reads the live components on every
	 * call and keeps nothing: a list from an earlier frame would show a turret or mesh that was added after it.
	 * @param Hidden Primitives this view must not draw. Existing ids stay.
	 */
	void HidePrimitives(TSet<FPrimitiveComponentId>& Hidden) const;
	void IgnoreHidden(FCollisionQueryParams& Query) const;
	/**
	 * @brief Trace past hidden actors. Only the few that really lie on the ray are looked up and ignored.
	 * @param Query Receives the ignored actors.
	 * @param OutHit First blocking hit on something that is not hidden.
	 * @param Trace Runs one trace with the given query.
	 * @return Whether the last trace hit.
	 */
	bool TraceShown(FCollisionQueryParams& Query, FHitResult& OutHit,
		TFunctionRef<bool(const FCollisionQueryParams&, FHitResult&)> Trace) const;
	bool Visible(const FVector2D& Location) const;
	bool Explored(const FVector2D& Location) const;
	bool Receive(ERTSControl Kind, FRTSStartWire& Body);
	void NoteTrigger(const bool bPlayback)
	{
		if (bPlayback == Host())
		{
			bM_Failed = true;
		}
		++M_Triggers;
	}
	int32 TriggerCount() const
	{
		return M_Triggers;
	}
	void Pump(TFunctionRef<bool(ERTSControl, const FRTSStartWire&)> Send);
	/**
	 * @brief Apply metadata on the simulation frame corresponding to the movement being shown.
	 * @param AnchorMs Simulation clock at the last anchor.
	 * @param MovementMs Movement clock at the same instant.
	 * @param RateMilli Simulation rate in thousandths.
	 * @param DrawSeconds Interpolated M1 draw time.
	 * @return Simulation milliseconds at presentation, clamped to match start.
	 */
	static uint64 DrawTime(uint64 AnchorMs, uint32 MovementMs, uint32 RateMilli, double DrawSeconds);
	void ResetConnection();
	bool Snapshot(FRTSStartWire& Body) const;
	/**
	 * @brief Install a single consistent knowledge and exploration cut behind the resume overlay.
	 * @param World Guest world with the new generation.
	 * @param Body Reassembled private vision image.
	 * @param FrozenMs Authoritative simulation cut.
	 * @return True when the image is valid and the local grid has been rebuilt.
	 */
	bool Restore(UWorld& World, FRTSStartWire& Body, uint64 FrozenMs);
	bool Healthy() const
	{
		return not bM_Failed;
	}
	static bool CanSee(bool bPicture, uint8 Bits, uint8 Friendly, bool bKnown)
	{
		return bPicture && bKnown && (Bits & Friendly) != 0;
	}
	static bool Participating(bool bRegistered, bool bHidden, bool bRetired, bool bSampled)
	{
		return bRegistered && not bHidden && not bRetired && bSampled;
	}
	const TArray<FRTSVisionSource>& Sources() const
	{
		return M_Sources;
	}
	int32 DirtyCells() const
	{
		return M_DirtyCells.Num();
	}
private:
	// A binding can arrive before its actor or fog row. Keep retrying until both are present.
	bool bM_NeedsSync = true;
	TArray<uint64> M_LateActors;
	uint32 M_BindingSerial = 0;
	uint32 M_LayoutRevision = 0;
	int32 M_BindingCount = 0;
	struct FEntry
	{
		bool bDirty = true;
		bool bNeedsView = true;
		bool bHidden = false;
		bool bAlwaysVisible = false;
		bool bCheckGrid = false;
		bool bRemoteActive = false;
		bool bRetired = false;
		bool bShown = false;
		bool bMine = false;
		bool bTemporary = false;
		bool bCheckedVisibility = false;
		bool bActive = false;
		bool bSampled = false;
		bool bHoldDeath = false;
		bool bIconValid = false;
		uint64 RemoteExpiry = 0;
		FRTSVisionSource Cached;
		FRTSVisionKey Key;
		int32 VisionOwner = 0;
		TWeakObjectPtr<UFowComp> Component;
		TWeakObjectPtr<class UCargoSquad> Cargo;
		FVector2D IconUV = FVector2D::ZeroVector;
		FLinearColor IconTint = FLinearColor::White;
		float IconSize = 0.f;
		FRTSVisionRow Published;
		uint32 Reveal = 0;
		FRTSMineKnowledge Knowledge;
	};
	struct FFeed
	{
		TMap<FRTSVisionKey, FRTSVisionRow> Latest;
		TSet<FRTSVisionKey> Dirty;
		bool Update(FRTSVisionRow Row, uint64 Now);
		void Remove(FRTSVisionKey Key, uint64 Now);
		bool Pack(FRTSStartWire& Body);
	};
#if RTS_WITH_MAP_TESTS
	FFrameDetail M_Detail;
	SIZE_T WorkingBytes() const;
#endif
	bool EligibleHere(const AActor* Actor) const;
	bool HitHidden(const FHitResult& Hit) const;
	TMap<FActor, FEntry> M_Entries;
	TWeakObjectPtr<AFowManager> M_Manager;
	int32 M_ScanStart = 0;
	struct FEdge
	{
		int32 First;
		int32 End;
		int32 Owner;
		int32 Delta;
	};
	TArray<FEdge> M_Edges;
	int32 M_ReadEdge = 0;
	int32 M_CellBudget = 0;
	void ApplyEdges();
	void StampEdge(FEdge Edge);
	TMap<FRTSVisionKey, FActor> M_Actors;
	TSet<TWeakObjectPtr<USceneComponent>> M_Muted;
	TArray<TWeakObjectPtr<USceneComponent>> M_MutedQueue;
	int32 M_MutedCursor = 0;
	FFeed M_Changes, M_Private;
	// Never advance the reliable sequence or replace a packet after a budget refusal.
	FRTSStartWire M_Deferred;
	ERTSControl M_Kind = RTSVision::Change;
	bool Take(ERTSControl& Kind, FRTSStartWire& Body);
	FRTSVisionStream M_Remote, M_Known;
	TArray<FRTSVisionSource> M_Sources;
	TArray<FRTSVisionSource> M_PreviousSources;
	TArray<FRTSVisionKey> M_SourceKeys;
	TArray<FRTSVisionKey> M_PreviousKeys;
	void AlignSources();
	TArray<int32> M_Coverage;
	TArray<int32> M_DirtyCells;
	double M_NextDraw = 0;
	TArray<int32> M_HistoryUpload;
	TArray<FActor> M_DecalQueue;
	int32 M_NextDecal = 0;
	void UpdateCoverage();
	void Adjust(const FRTSVisionSource* Before, const FRTSVisionSource* After);
	friend class FRTSVisionCoverageTest;
	FRTSVisibilityGrid M_Grid;
	FVector2D M_Centre = FVector2D::ZeroVector;
	float M_Extent = 0;
	TArray<uint8> M_Exploration;
	int32 M_Triggers = 0;
	uint64 M_Now = 0;
	uint32 M_NextReveal = 0;
	uint8 M_Viewer = 0;
	bool bM_Picture = false;
	bool bM_Failed = false;

	bool Host() const
	{
		return M_Viewer == RTSVision::Host;
	}
	void Collect();
	void GatherActors();
	void RefreshSource(AActor& Actor, FEntry& Entry);
	void CollectHost(AActor& Actor, FEntry& Entry);
	void PrepareReveal(AActor& Actor, FEntry& Entry, FRTSVisionRow& Row);
	void CollectRemote();
	void Publish(FRTSVisionRow Row, bool bMine);
	void PublishKnowledge(FEntry& Entry, uint8 Owner);
	void Remove(FEntry& Entry);
	void AddSource(const FRTSVisionRow& Row, FVector2D Location);
	void UpdateView(AFowManager& Manager);
	void UpdateDecals(bool bRevealed);
	void MuteAttachments(AActor& Actor);
	void RefreshIcons(AFowManager& Manager);
#if RTS_WITH_MAP_TESTS
	/** @brief Logs now and then why shown units have no dot on the minimap. */
	void TraceIcons(const AFowManager& Manager);
	double M_NextIconTrace = 0.;
#endif
	void UpdateIcon(AFowManager& Manager, AActor& Actor, FEntry& Entry);
	void RefreshFogTexture(AFowManager& Manager);
	void PushHistory(AFowManager& Manager);
	bool bM_HistoryDirty = true;
	bool bM_Restoring = false;
	bool bM_Snapshot = false;
	bool Show(const AActor& Actor, const FEntry& Entry) const;
	bool Known(const FEntry& Entry, uint8 Viewer) const;
	void Explore();
	bool Fit(const AFowManager& Manager);
	friend class FRTSVisionSnapshotTest;
	friend class FRTSVisionHideTest;
	friend class FRTSVisionCursorTest;
	friend struct FRTSVisionOrders;
	friend struct FRTSVisionResume;
	bool EncodeState(FRTSStartWire& Body) const;
	bool ReadSnapshot(FRTSStartWire& Body, uint64 FrozenMs);
};
