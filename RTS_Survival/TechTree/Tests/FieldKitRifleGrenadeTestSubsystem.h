// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "FieldKitRifleGrenadeTestSubsystem.generated.h"

class ABuildingExpansion;
class AGrenadeActor;
class ASceneCapture2D;
class ASquadController;
class ASquadUnit;
class URifleGrenadeComponent;
class UTextureRenderTarget2D;

UENUM()
enum class EFieldKitRifleGrenadeTestPhase : uint8
{
	WaitingForStart,
	WaitingForSquads,
	WaitingForTechMap,
	AfterResearch,
	Volleys,
	Finished
};

/** One volley: when it is ordered, at which squad, and what its grenades did. */
struct FRifleGrenadeVolleyRecord
{
	int32 OrderFrame = 0;
	int32 TargetSquadIndex = 0;
	FVector TargetLocation = FVector::ZeroVector;
	bool bOrdered = false;
	bool bSawRelease = false;
	// Highest rifle pitch (muzzle socket) seen while the soldiers fire.
	float MaxRiflePitchDegrees = -90.f;
	// Highest grenade above the ground and the lowest grenade height while it crosses the wall line.
	float MaxGrenadeHeight = 0.f;
	float MinHeightOverWall = TNumericLimits<float>::Max();
	TSet<TWeakObjectPtr<AGrenadeActor>> GrenadesSeen;
	bool bAnyAimedBehindWall = false;
	// Riflemen seen at the pose log, and how many of them played the high-angle fire clip.
	int32 RiflemenAtPoseLog = 0;
	int32 RiflemenOnFireClip = 0;
	int32 EnemySoldiersBefore = 0;
	float EnemyHealthBefore = 0.f;
};

/**
 * @brief -FieldKitRifleGrenadeValidate on RTS_ToCopySmall: two Resistance Jager-Trupps and two Mosin squads behind a Soviet
 * wall. Checks that the Schiessbecher kit research gives the Jager-Trupps the volley card and their Kar98ks the cup,
 * that the wall blocks direct fire, and that each volley is fired with the rifle raised high, arcs over the wall and
 * hurts the Mosins. With -FieldKitRifleGrenadeVideo=<dir> it also films 20 s (600 frames at -fps=30) from three
 * cameras to <dir>/frame_NNNN.png. Logs RTS_RIFLEGRENADE; not in shipping.
 */
UCLASS()
class RTS_SURVIVAL_API UFieldKitRifleGrenadeTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	EFieldKitRifleGrenadeTestPhase M_Phase = EFieldKitRifleGrenadeTestPhase::WaitingForStart;
	float M_PhaseStartSeconds = -1.f;
	int32 M_FailedCheckCount = 0;
	int32 M_PassedCheckCount = 0;
	FVector M_Anchor = FVector::ZeroVector;
	double M_TechMapWaitStartRealSeconds = -1.0;
	// Frames since the volleys began; with -fps=30 one frame is 1/30 s of game time.
	int32 M_VolleyFrame = 0;
	int32 M_MosinsAtFirstVolley = 0;
	float M_WallTopZ = 0.f;
	// Lowest and highest world Y the wall pieces cover.
	FVector2D M_WallSpanY = FVector2D::ZeroVector;
	float M_WallLineX = 0.f;
	FString M_VideoDirectory;
	TArray<FRifleGrenadeVolleyRecord> M_Volleys;

	// The Jager-Trupps that fire the volleys (MG 34 gunner plus three Kar98k riflemen each).
	UPROPERTY()
	TArray<TWeakObjectPtr<ASquadController>> M_RifleSquads;

	UPROPERTY()
	TArray<TWeakObjectPtr<ASquadController>> M_MosinSquads;

	UPROPERTY()
	TArray<TWeakObjectPtr<ABuildingExpansion>> M_Walls;

	UPROPERTY()
	TWeakObjectPtr<ABuildingExpansion> M_SniperLoft;

	UPROPERTY()
	TObjectPtr<ASceneCapture2D> M_VideoCamera;

	UPROPERTY()
	TObjectPtr<UTextureRenderTarget2D> M_VideoTarget;

	void Check(const bool bCondition, const FString& Description, const FString& Details = FString());
	float GetNow() const;
	void EnterPhase(EFieldKitRifleGrenadeTestPhase NewPhase);
	void Finish();

	void TickWaitingForStart();
	void TickWaitingForSquads();
	void TickWaitingForTechMap();
	void TickAfterResearch();
	void TickVolleys();

	void SpawnScene();
	ABuildingExpansion* SpawnWall(const FVector& Location, float Yaw);
	void SpawnWalls();
	void SpawnSniperLoft();
	void CheckBeforeResearch();
	void CheckAfterResearch();
	void CheckWallBlocksDirectFire();
	void ResearchKit();

	URifleGrenadeComponent* GetVolleyComponent(int32 SquadIndex) const;
	FVector GetRifleSquadsCentre() const;
	void CheckRifleSquadBeforeResearch(ASquadController& Squad);
	void CheckRifleSquadAfterResearch(ASquadController& Squad, int32 SquadIndex);
	void OrderVolley(FRifleGrenadeVolleyRecord& Volley);
	void TrackVolley(FRifleGrenadeVolleyRecord& Volley);
	void TrackRiflePitch(FRifleGrenadeVolleyRecord& Volley) const;
	void KeepSoldiersAnimating() const;
	void HoldMosinFire() const;
	static void HoldSoldierFire(const ASquadUnit& Soldier);
	static void KeepSoldierAnimating(ASquadUnit& Soldier);
	// Diagnostics: where each grenade's arc goes and where it explodes, and whether the riflemen play the fire clip.
	void WatchGrenade(AGrenadeActor& Grenade);
	void OnWatchedGrenadeExploded(AGrenadeActor* Grenade, const FVector& Location);
	void LogRiflemanPose(FRifleGrenadeVolleyRecord& Volley) const;
	void CheckVolley(const FRifleGrenadeVolleyRecord& Volley, int32 VolleyIndex);
	void ReadyNextVolley(int32 SquadIndex) const;
	void GetEnemyState(int32 SquadIndex, int32& OutSoldiers, float& OutHealth) const;
	FVector GetSquadCentre(const ASquadController* Squad) const;

	// Pooled grenades are reused between volleys: each one is bound to the explosion log once.
	TSet<TWeakObjectPtr<AGrenadeActor>> M_WatchedGrenades;

	void OnDamageReported(const struct FMapTestDamageReport& Report) const;
	FDelegateHandle M_DamageReportHandle;

	bool GetIsFilming() const { return not M_VideoDirectory.IsEmpty(); }
	void SetupVideoCamera();
	void AimVideoCamera();
	void SaveVideoFrame();

	bool GetGroundAt(const FVector2D& Location2D, FVector& OutGround) const;
};
