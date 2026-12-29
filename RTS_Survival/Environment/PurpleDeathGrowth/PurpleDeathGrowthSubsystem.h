// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "PurpleDeathCensus.h"
#include "PurpleDeathDevour.h"
#include "PurpleDeathField.h"
#include "PurpleDeathSoundSet.h"
#include "PurpleDeathSpine.h"
#include "PurpleDeathSpineHost.h"
#include "PurpleDeathTerrainProbe.h"
#include "PurpleDeathTuning.h"
#include "PurpleDeathTypes.h"
#include "PurpleDeathUnitDamage.h"
#include "Subsystems/WorldSubsystem.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "PurpleDeathGrowthSubsystem.generated.h"

enum class ERTSGameDifficulty : uint8;
class APurpleDeathGround;
class APurpleDeathSpeaker;
class APurpleDeathSpineView;
class UMaterialInstanceDynamic;
struct FStreamableHandle;

/** Host only: a nest, artery or heart died. KillerPlayer is the player slot of the last hit, or -1 when the mission did it. */
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnPurpleDeathKilled, FName /*Id*/, int32 /*KillerPlayer*/);
/** Host only: a small row of bytes that every guest has to pass to ApplyHostEvent, in the same order. */
DECLARE_MULTICAST_DELEGATE_OneParam(FOnPurpleDeathHostEvent, TConstArrayView<uint8> /*Row*/);

/**
 * @brief The mission opens and kills growths here by id; the growth code decides how they look, spread, hurt and die.
 * Ids: Nest_Arc, Nest_Invalides, Nest_Tower, Heart, Artery_Arc, Artery_Invalides, Artery_Tower.
 * The signatures are fixed in Docs/Campaign/ParisCoopBuild.md section 8. A map that opens nothing pays nothing.
 */
UCLASS()
class RTS_SURVIVAL_API UPurpleDeathGrowthSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

	// Its half of the decisions; split off only for its size.
	friend class FPurpleDeathSpineHost;

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickable() const override;
	virtual bool IsTickableInEditor() const override { return false; }

	// ---- Host only ----

	// Shaking ground and purple light; the burst itself is a separate OpenNest call.
	void WarnNest(FName Id, const FVector& Location, float Seconds);

	/**
	 * @brief Bursts a nest open; its growth starts to creep at once.
	 * @param Id Nest id; a second call for a living nest is refused.
	 * @param Location Centre of the nest, on the ground.
	 * @param ReachCm Furthest the growth of this nest gets.
	 * @param FrontCmPerSecond Speed of the front over open ground.
	 * @return True when the nest lives now.
	 */
	bool OpenNest(FName Id, const FVector& Location, float ReachCm, float FrontCmPerSecond);

	/**
	 * @brief Raises an artery above the ground along a path.
	 * @param Id Artery id. Killing the nest with the same ending (Nest_Arc and Artery_Arc) kills it too.
	 * @param Spine Path from the nest to the heart, at least two points.
	 * @param WeakSpot Where it can be shot; snapped onto the spine.
	 * @return True when the artery lives now.
	 */
	bool OpenArtery(FName Id, const TArray<FVector>& Spine, const FVector& WeakSpot);

	/**
	 * @brief Opens the mother nest. It cannot be hurt until SetHeartVulnerable.
	 * @param Id Heart id.
	 * @param Location Centre of the heart, on the ground.
	 * @param ReachCm Reach before the first surge.
	 * @param SurgeStepCm Every surge pushes the reach this much further.
	 * @param SurgeCapCm The reach never passes this.
	 * @param SurgeSeconds Time between two surges.
	 * @return True when the heart lives now.
	 */
	bool OpenHeart(FName Id, const FVector& Location, float ReachCm, float SurgeStepCm, float SurgeCapCm,
	               float SurgeSeconds);
	void SetHeartVulnerable(FName Id, bool bVulnerable);
	// Kills a nest, artery or heart without a player; growth that nothing feeds any more withers.
	void KillGrowth(FName Id);

	/**
	 * @brief The one switch for spines, eaten houses, taken vehicles and the wet look. Off until a mission calls this;
	 * call it before the first nest. Goes to the guests as a row and is in the rejoin state.
	 */
	void SetDangerous(bool bDangerous);
	// Bytes for FPurpleDeathDevour::ApplyRow on every PC, at most 1024.
	void SendDevourRow(TConstArrayView<uint8> Payload);
	// The ground here changed, as when a ruin fell: the growth looks at it again.
	void ReopenGround(const FVector& Location, float RadiusCm);
	/** @brief See APurpleDeathGround::GetFieldMaterial. @return Null while there is no cover; ask again, the cover can be made anew. */
	UMaterialInstanceDynamic* GetFieldMaterial(const TCHAR* Name) const;
	/** @brief Gives health back, never above the present maximum. @param ShareOfOwnHealth Of its health without roots. */
	bool HealBody(FName Id, float ShareOfOwnHealth);
	float GetUnitDamageMlt();

	FOnPurpleDeathKilled OnKilled;
	FOnPurpleDeathHostEvent OnHostEvent;

	// Health left from 0 to 1, or -1 when nothing with that id lives.
	float GetHealthShare(FName Id) const;
	// -1 when no surge is due.
	float GetSecondsToSurge(FName Id) const;
	int32 GetSurgeCount(FName Id) const;
	// Also true when the hit did no damage, as on the closed mother nest.
	bool GetHasBeenHit(FName Id) const;
	// Soldiers of this player that the growth killed.
	int32 GetInfantryLost(int32 Player) const;
	// Seconds in which the growth damaged at least one vehicle of this player.
	float GetVehicleDamageSeconds(int32 Player) const;

	// ---- Host and guest ----

	/**
	 * @brief A map with its own balance calls this on every PC of the match, before the first nest. The values are copied, so a
	 * change of the asset counts from the next match on. Without a call the project settings count.
	 * @param Tuning Null is an error in the log, and the project settings count.
	 */
	void SetTuning(const UPurpleDeathTuning* Tuning);
	/** @return Every number of the balance; nothing reads the project settings for them. */
	const FPurpleDeathBalance& GetBalance() const { return M_Balance; }

	bool GetIsDangerous() const { return bM_IsDangerous; }
	// The nest or heart that feeds this source of the field, NAME_None when unknown.
	FName FindBodyOfSource(int32 Source) const;
	// On the whole map, at most two seconds old. Only counted while the growth is dangerous.
	float GetCoveredSquareMetres() const { return M_Census.GetSquareMetres(); }
	const FPurpleDeathSpineSet& GetSpines() const { return M_Spines; }
	const FPurpleDeathSpineHost& GetSpineHost() const { return M_SpineHost; }
	/** @return Whether wounds of this target are seen and heard on this PC. */
	bool GetIsWatched(const APurpleDeathTarget& Target) const;
#if RTS_WITH_MAP_TESTS
	void SetShootersForTest(const TArray<FPurpleDeathSpineHost::FShooter>& Shooters) { M_SpineHost.SetShootersForTest(Shooters); }
	/** @brief As if so many units attacked every nest; INDEX_NONE counts the real ones again. */
	void SetNumAttackersForTest(const int32 NumUnits) { M_SpineHost.SetNumAttackersForTest(NumUnits); }
	void SetVictimsForTest(const TArray<AActor*>& Units, int32 OnlyAttacker) { M_SpineHost.SetVictimsForTest(Units, OnlyAttacker); }
	void GrowSpineForTest(int32 Kind, const FVector& Place) { M_SpineHost.GrowForTest(*this, EPurpleDeathSpineKind(Kind), Place); }
#endif
	const FPurpleDeathDevour& GetDevour() const { return M_Devour; }
	/** @brief Plays a sound on this PC in the next tick. @param Time Growth time it belongs to; old ones stay silent. */
	void NoteCue(EPurpleDeathCue Cue, const FVector& Street, float Time, float Volume = 1.f);
	// A target began play on this PC.
	void NoteTarget(APurpleDeathTarget& Target);
	void OnSpineTargetDied(uint16 Id);
	bool IsCovered(const FVector& Location) const;
	// Share of the circle under growth, 0 to 1. Cheap enough for a few circles a few times per second.
	float GetCoveredFraction(const FVector& Centre, float RadiusCm) const;
	// 0 when covered, PurpleDeath::Never when the growth does not get there. One lookup, made for the unit AI.
	float GetSecondsUntilCovered(const FVector& Location) const;
	bool IsCoveredSoon(const FVector& Location, float WithinSeconds) const;

	// ---- Guest ----

	// False when the row is damaged or of another version; the guest then needs a fresh state.
	bool ApplyHostEvent(TConstArrayView<uint8> Row);

	// ---- Rejoin ----

	void CaptureState(TArray<uint8>& Out) const;
	bool ApplyState(TConstArrayView<uint8> State);

	// ---- Weapons: each call is one test on a map without growth ----

	/** @brief A shell went off: tears a hole and counts as a hit on what it touches. */
	static void NoteExplosion(const UObject* WorldContext, const FVector& Location, float CalibreMm);
	static void NoteBomb(const UObject* WorldContext, const FVector& Location, float TntGrams);
	static void NoteFlame(const UObject* WorldContext, const FVector& Start, const FVector& Direction, float RangeCm);

	/** @return Player slot of the growth: its own seat 4 when the match has it, else the seat of the enemy. */
	int32 GetGrowthOwner() const { return M_GrowthOwner; }
	const FPurpleDeathField& GetField() const { return M_Field; }
	float GetGrowthTime() const { return M_Time; }
	const FPurpleDeathBody* FindBody(FName Id) const;
	int32 GetNumBoils() const { return M_Boils.Num(); }
	// Game thread time of the last tick, for the measuring script.
	float GetLastTickMs() const { return M_LastTickMs; }
	// Null until the sounds are loaded, and again when everything is dead and dry.
	const APurpleDeathSpeaker* GetSpeaker() const;

private:
	UPROPERTY()
	TArray<FPurpleDeathBody> M_Bodies;

	UPROPERTY()
	TWeakObjectPtr<APurpleDeathGround> M_Ground;

	struct FBoil
	{
		TWeakObjectPtr<APurpleDeathTarget> Target;
		FName BodyId;
	};
	TArray<FBoil> M_Boils;
	TArray<FPurpleDeathCut> M_PendingCuts;

	FPurpleDeathTerrainProbe M_Terrain;
	FPurpleDeathField M_Field;
	FPurpleDeathUnitDamage M_UnitDamage;

	// Seconds the growth has lived; the guest follows the times in the host's rows.
	float M_Time = 0.f;
	float M_NextClockTime = 0.f;
	float M_NextCutTime = 0.f;
	float M_NextBoilCheckTime = 0.f;
	float M_LastTickMs = 0.f;

	/** @brief Milliseconds of each part in this frame; a slow frame names them in the log of a test build. */
	struct FTickParts
	{
		double Field = 0.0;
		double Shared = 0.0;
		double Devour = 0.0;
		double Spines = 0.0;
		double Units = 0.0;
		double Picture = 0.0;
		double Sounds = 0.0;
	};

	FTickParts M_Parts;
	void NoteSlowTick() const;
	int32 M_GrowthOwner = INDEX_NONE;
	TOptional<ERTSGameDifficulty> M_Difficulty;
	FPurpleDeathBalance M_Balance;
	bool bM_HasTuning = false;
	// Without a tuning asset the project settings may change at any time, as in the editor and in tests.
	void FollowSettings();
	// Whoever took a row or a state from a host decides nothing itself.
	bool bM_FollowsHost = false;
	FRandomStream M_Random;

	FPurpleDeathBody* FindBodyMutable(FName Id);
	bool GetIsHost() const;
	bool GetCanOpen(FName Id) const;
	void PrepareWorld();
	void ChooseGrowthOwner();
	// Asked once, when the growth first shows: it does not change in a match and the question is not cheap.
	const FPurpleDeathDifficulty& GetDifficulty();

	// One way for both sides: the host sends a row and applies the same bytes.
	void SendOp(FPurpleDeathOp& Op);
	void ApplyOp(const FPurpleDeathOp& Op);
	void ApplyOpToBody(const FPurpleDeathOp& Op);
	void ApplyOpen(const FPurpleDeathOp& Op, EPurpleDeathBodyKind Kind);
	void ApplyKill(FPurpleDeathBody& Body, float Time);
	void FollowHostClock(float HostTime);
	void SpawnOrganism(FPurpleDeathBody& Body);
	TArray<FVector> GetGroundOnSpine(const FPurpleDeathBody& Body) const;
	// Keeps the dust in memory while the growth lives, so no burst or surge waits for the disk.
	TSharedPtr<FStreamableHandle> M_DustLoad;
	void LoadDust();
	void PlayDust(const FVector& Location, float Scale) const;

	UPROPERTY()
	TWeakObjectPtr<APurpleDeathSpeaker> M_Speaker;

	// Sounds of the rows applied since the last tick. They are played in the tick, when the clock of a guest has
	// caught up, so a row that comes long after its time stays silent.
	struct FPendingCue
	{
		EPurpleDeathCue Cue;
		FVector Street;
		float Time;
		float Volume;
	};
	TArray<FPendingCue> M_PendingCues;
	TSharedPtr<FStreamableHandle> M_SoundLoad;
	void LoadSounds();
	// Held from the moment the growth is dangerous, so that the first nest finds dust and sounds in memory.
	TSharedPtr<FStreamableHandle> M_DangerSoundLoad;
	void LoadDangerSounds();
	void NoteDeathCue(const FPurpleDeathBody& Body, float Time);
	void TickSounds();

	void ShakeGround(const FVector& Location, int32 CalibreMm) const;
	void TickWarnings(float DeltaTime) const;
	void TickGround();
	void MakeGround();
	// True when everything that ever opened is dead and dry; then nothing ticks or draws any more.
	bool GetIsAsleep() const;

	void TickHost();
	void TickSurges();
	void TickBoils();
	bool SpawnBoil(FPurpleDeathBody& Body);
	bool GetIsBoilSpot(int32 Cell, const FPurpleDeathBody& Body) const;
	int32 CountBoils(FName BodyId);
	void OnBoilDied(FVector Location, FName BodyId);
	void SendPendingCuts();
	void AddCut(const FVector& Location, float RadiusCm);
	void NoteHitOnBodies(const FVector& Location, float RadiusCm);
	static UPurpleDeathGrowthSubsystem* FindGrowing(const UObject* WorldContext);

	void SpawnBodyTarget(FPurpleDeathBody& Body);
	void RemoveBodyTarget(FPurpleDeathBody& Body);
	APurpleDeathTarget* SpawnTarget(EPurpleDeathTargetKind Kind, const FVector& Ground, float Hits, float ShareLeft) const;
	void OnBodyTargetDied(FName Id);
	void KillBody(FName Id, int32 Killer);

	// ---- Only when dangerous: PurpleDeathGrowthDanger.cpp ----

	struct FWatchedTarget
	{
		TWeakObjectPtr<APurpleDeathTarget> Target;
		float Health = 0.f;
		float Most = 0.f;
		// Only for the picture of a nest: how many of the shares of health at which it clenches it has passed, and when.
		int32 Wounds = 0;
		float WoundTime = PurpleDeath::Never;
	};

	/** @brief The last hit on a nest that this PC saw, for the picture. */
	struct FNestHit
	{
		FName Nest;
		float Time = 0.f;
		bool bWasShielded = false;
	};

	bool bM_IsDangerous = false;
	FPurpleDeathCensus M_Census;
	TArray<FNestHit> M_NestHits;
	TSharedPtr<struct FStreamableHandle> M_DangerLooks;
	FPurpleDeathSpineSet M_Spines;
	FPurpleDeathSpineHost M_SpineHost;
	FPurpleDeathDevour M_Devour;
	TArray<FWatchedTarget> M_WatchedTargets;

	UPROPERTY()
	TWeakObjectPtr<APurpleDeathSpineView> M_SpineView;
	bool bM_ViewShowsSpines = false;

	const FPurpleDeathBody* FindNestOf(const APurpleDeathTarget& Target) const;
	void NoteNestHit(const APurpleDeathTarget& Nest);
	void NoteNestHealth(FWatchedTarget& Nest);
	void ShowNest(const FPurpleDeathBody& Nest, float HitStrength) const;
	void TickNestHits();
	// When a hit on the nest of this root last ran into the cords, PurpleDeath::Never when none did.
	float GetLastShieldedHit(const FPurpleDeathSpine& Root) const;
	void ApplyDangerOp(const FPurpleDeathOp& Op);
	void ApplyDanger(bool bDangerous);
	void ApplySpineHit(const FPurpleDeathOp& Op);
	void ApplySpineDeath(const FPurpleDeathOp& Op);
	void KillSpinesOf(const FPurpleDeathBody& Body, float Time);
	void TickDanger();
	void TickSpineCues();
	void TickTargetHealth();
	void TickSpineView();
	void MakeSpineView();
	// Makes cover and spine view before the first nest needs them, one part per frame.
	void PrepareLooks();
	void ClearSpines();
	void SetSoundScene() const;
	TArray<FVector> GetCordPath(const FPurpleDeathSpine& Spine) const;
	// Guest: the sounds that it has played already stay played.
	void TakeSpines(FPurpleDeathSpineSet&& Spines);
};
