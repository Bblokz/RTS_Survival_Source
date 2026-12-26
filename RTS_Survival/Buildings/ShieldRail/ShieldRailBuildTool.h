// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ShieldRailBase.h"

#include "ShieldRailBuildTool.generated.h"

class ABuildingExpansion;
class FShieldRailBuildInput;
struct FKey;
class STextBlock;
class SWidget;

enum class EShieldRailBuildMode : uint8
{
	PlacingHQ,
	Idle,
	PlacingBuilding,
	DrawingTrack
};

/** @brief A building that the tool is constructing. */
struct FShieldRailToolSite
{
	TWeakObjectPtr<ABuildingExpansion> Building;
	float Progress = 0.f;
};

/**
 * @brief Lets the player build a rail base with the mouse, to try the faction before it has its own menu. Spawned by the
 * console command RTS.ShieldRail.Build. It uses only what the menu will use: AShieldRailBase and its traffic. Costs are shown
 * but not taken. While it lives it takes the few keys it uses before the game sees them.
 */
UCLASS(NotBlueprintable, NotPlaceable)
class AShieldRailBuildTool : public AActor
{
	GENERATED_BODY()

public:
	AShieldRailBuildTool();

	virtual void Tick(float DeltaSeconds) override;

	// ---- From the input; each gives whether the tool uses it.

	bool OnKey(const FKey& Key);
	bool OnClick(const FKey& Button, bool bIsDouble);
	bool OnWheel(float Delta);

	/** Builds a whole base round a place at once, with cars. */
	static void BuildDemo(UWorld& World, const FVector& Location);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(EEndPlayReason::Type EndPlayReason) override;

private:
	UPROPERTY(Transient)
	TObjectPtr<AShieldRailBase> M_Base;

	TSharedPtr<FShieldRailBuildInput> M_Input;
	TSharedPtr<SWidget> M_Overlay;
	TSharedPtr<STextBlock> M_Text;

	EShieldRailBuildMode M_Mode = EShieldRailBuildMode::PlacingHQ;
	int32 M_BuildingIndex = 0;
	double M_YawDegrees = 0.0;
	bool bM_HasMouse = false;
	FVector M_Mouse = FVector::ZeroVector;
	TArray<FVector2D> M_Corners;

	FShieldRailBuildingPlan M_BuildingPlan;
	FShieldRailTrackPlan M_TrackPlan;
	int32 M_PlanRevision = INDEX_NONE;
	bool bM_HasPlan = false;
	bool bM_IsPreviewOld = true;
	FVector M_ShownMouse = FVector::ZeroVector;
	double M_NextPreviewSeconds = 0.0;
	FString M_Message;

	TArray<FShieldRailToolSite> M_Sites;
	// The actor is destroyed in its tick, not while the input is handled.
	bool bM_IsLeaving = false;

	bool GetIsValidBase() const;
	void AddOverlay();
	void RemoveOverlay();
	void UpdateMouse();
	void UpdatePreview();
	void MakePlan();
	void UpdateSites(float DeltaSeconds);
	void UpdateText() const;
	void DrawMarks() const;

	void SetMode(EShieldRailBuildMode Mode);
	void Cancel();
	void Turn(double Degrees);
	void Click(bool bIsDouble);
	void BuyBuilding();
	void BuyTrack();
	void RepairAtMouse();
	void RepairRouteAtMouse();
	void SellPlateAtMouse();
	void CutAtMouse();
	void SendGunToMouse();
	TArray<FVector2D> GetLinePoints() const;
	FString GetHelpText() const;
	FString GetPlanText() const;
};
