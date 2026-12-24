// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "BxpTeamBandTestSubsystem.generated.h"

class ACameraActor;
class UMaterialInterface;
class UStaticMeshComponent;

UENUM()
enum class EBxpTeamBandTestStage : uint8
{
	WaitingForStart,
	SpawningNext,
	WaitingForBuilt,
	PicturingBuilt,
	WaitingAfterHit,
	PicturingDamaged,
	WaitingAfterRepair,
	Finished
};

/** @brief One line of the subject list: a Blueprint and the materials its slots must show. */
struct FBxpTeamBandSubject
{
	FString ClassPath;
	// "Component:Slot" -> material name once the expansion is built.
	TMap<FString, FString> BuiltMaterials;
	// Building mesh slot -> material name after a shell opened a hole.
	TMap<int32, FString> DamagedMaterials;
	// Pictures only: "Component:Slot" -> object path of the material without a band.
	TMap<FString, FString> OriginalMaterials;
};

/**
 * @brief -BxpTeamBandTest=<list file>: the team colour band on the Soviet buildings, checked on the materials that are
 * really shown instead of on the colour alone. Every listed expansion is spawned for the player with Red picked, goes
 * through its construction mesh and is finished; its slots must then show the listed band materials and its meshes the
 * colour. A shell hit must swap in the listed damaged materials, a full repair must bring the first ones back, another
 * owner must clear the colour. A nomadic truck in the list (the HQ) starts as a building and is checked on its listed
 * components only; it takes its colour once, at BeginPlay, like every vehicle. Works with -nullrhi.
 * List lines: <class path>|<Component:Slot=Material,...>|<Slot=DamagedMaterial,...>[|<Component:Slot=original path,...>].
 * -BxpBandPictures=<folder> (needs a graphics card) also saves each building in Camo, red and blue, and red with shell
 * holes, from a fixed high camera (-BxpBandPictureYaw=<degrees>); with originals in the list also in those, between two Camo pictures. Log lines RTS_BXPBAND_TEST; not in shipping.
 */
UCLASS()
class UBxpTeamBandTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	EBxpTeamBandTestStage M_Stage = EBxpTeamBandTestStage::WaitingForStart;
	float M_StageSeconds = 0.f;
	float M_BootSeconds = -1.f;
	int32 M_PassedCheckCount = 0;
	int32 M_FailedCheckCount = 0;
	int32 M_SubjectIndex = -1;
	FVector M_Anchor = FVector::ZeroVector;
	TArray<FBxpTeamBandSubject> M_Subjects;
	// Empty: no pictures.
	FString M_PictureFolder;
	int32 M_PictureLookIndex = 0;
	bool bM_IsPictureRequested = false;

	UPROPERTY()
	TObjectPtr<ACameraActor> M_Camera;

	// The band materials taken off while the originals are shown, by "Component:Slot".
	UPROPERTY()
	TMap<FString, TObjectPtr<UMaterialInterface>> M_BandMaterials;

	UPROPERTY()
	TWeakObjectPtr<AActor> M_Building;

	void TickWaitingForStart();
	void TickSpawningNext();
	void TickWaitingForBuilt();
	void TickPicturingBuilt();
	void TickPicturingDamaged();
	void TickWaitingAfterHit();
	void TickWaitingAfterRepair();

	bool LoadSubjects();
	AActor* SpawnBuilding(UClass* BuildingClass) const;
	/** @return True once this look has been on screen long enough and its picture was requested. */
	bool TickPictureAndGetIsDone(const FLinearColor& TeamColor, const FString& Look);
	void AimCamera(const AActor& Building) const;
	void DamageAndWait();
	float GetWaitFactor() const;
	void ClearSmokeOfPreviousBuilding(const AActor& Building) const;
	void ShowOriginalMaterials(const AActor& Building, bool bShowOriginals);
	void RepairFully(const AActor& Building) const;
	void CheckBuiltMaterials(const AActor& Building, const FBxpTeamBandSubject& Subject, const FString& Moment);
	void FireTestHits(AActor& Building, const FBxpTeamBandSubject& Subject);
	void CheckDamagedMaterials(const AActor& Building, const FBxpTeamBandSubject& Subject);
	void CheckColorFollowsOwner(AActor& Building);
	void CheckColor(const AActor& Building, const FLinearColor& Expected, const FString& Moment);
	UStaticMeshComponent* GetDamagedMesh(const AActor& Building) const;

	FString GetCurrentName() const;
	void Check(bool bCondition, const FString& Description, const FString& Details = FString());
	void EnterStage(EBxpTeamBandTestStage NewStage);
	float GetNow() const;
	float GetStageElapsed() const;
	bool StartGameAndGetIsReady() const;
	void Finish();
};
