// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Buildings/BuildingExpansion/B4HowitzerPit/Tests/B4HowitzerCaptureRig.h"
#include "Subsystems/WorldSubsystem.h"
#include "NomadicHolesTestSubsystem.generated.h"

class ANomadicVehicle;
class UStaticMeshComponent;
class UWallHoleDamageComponent;

UENUM()
enum class ENomadicHolesTestStage : uint8
{
	WaitingForStart,
	SpawningNext,
	WaitingForBuilt,
	WaitingAfterRepair,
	WaitingAfterDeath,
	Finished
};

/**
 * @brief -NomadicHolesValidate: procedural shell holes on nomadic buildings, through AActor::TakeDamage as a shell does it.
 * Each class is spawned with a yaw of 90 and must: take a hit before it stands without getting a hole, become a building
 * with its mesh, attachments and yaw right, get holes and hole materials from hits, close them when healed and when cleared
 * for packing up, and collapse into pieces when it dies.
 * -NomadicHolesClasses=<class path,class path>, -NomadicHolesAnchorX= / Y=, -NomadicHolesAttachments=<count,count>.
 * -NomadicHolesCapture=<folder> (with a graphics card) saves pictures: no colour, red, blue, red with holes. Log lines RTS_NOMADHOLES_TEST; not in shipping.
 */
UCLASS()
class UNomadicHolesTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	ENomadicHolesTestStage M_Stage = ENomadicHolesTestStage::WaitingForStart;
	float M_StageSeconds = 0.f;
	float M_BootSeconds = -1.f;
	int32 M_PassedCheckCount = 0;
	int32 M_FailedCheckCount = 0;
	int32 M_ClassIndex = -1;
	FVector M_Anchor = FVector::ZeroVector;
	TArray<FString> M_ClassPaths;

	UPROPERTY()
	TWeakObjectPtr<ANomadicVehicle> M_Building;

	UPROPERTY()
	TWeakObjectPtr<UWallHoleDamageComponent> M_Holes;

	FB4HowitzerCaptureRig M_CaptureRig;

	void TickWaitingForStart();
	void TickSpawningNext();
	void TickWaitingForBuilt();
	void TickWaitingAfterRepair();
	void TickWaitingAfterDeath();

	bool StartGameAndGetIsReady() const;
	void CaptureBuilding(ANomadicVehicle& Building, const UStaticMeshComponent& Mesh, const FLinearColor& TeamColor,
	                     const FString& Look) const;
	void CheckBuilt(const ANomadicVehicle& Building, const UStaticMeshComponent& Mesh);
	// Hits from four sides at mid height, each on the mesh's own collision. Returns how many hit the mesh.
	int32 FireShells(ANomadicVehicle& Building, UStaticMeshComponent& Mesh, float DamageShare) const;
	static void DealShellDamage(ANomadicVehicle& Building, float Damage, const FVector& Location, const FVector& Direction);
	static int32 CountHoleMaterials(const UStaticMeshComponent& Mesh);
	static UStaticMeshComponent* FindBuildingMesh(const ANomadicVehicle& Building);
	FString GetCurrentName() const;
	void Check(bool bCondition, const FString& Description, const FString& Details = FString());
	void EnterStage(ENomadicHolesTestStage NewStage);
	float GetNow() const;
	float GetStageElapsed() const;
	void Finish();
};
