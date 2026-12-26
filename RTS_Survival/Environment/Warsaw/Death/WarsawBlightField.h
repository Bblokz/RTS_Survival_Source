// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Environment/Splines/CrushableCropField/CrushableCropFieldActor.h"
#include "RTS_Survival/Missions/Warsaw/State/WarsawStateful.h"
#include "WarsawTrialPlot.h"
#include "WarsawBlightField.generated.h"

class UMaterialInstanceDynamic;

/**
 * @brief Wheat of Harvest's trials: crushable like every crop field, and blacker with each stage of the mission. It is dry
 * and harmless. The material blends between two blights by its own clock, so a change costs nothing on the game thread.
 * A plot has a frayed edge, wheel tracks through it, and stakes with a sign round it.
 */
UCLASS()
class RTS_SURVIVAL_API AWarsawBlightField : public ACrushableCropFieldActor, public IWarsawStateful
{
	GENERATED_BODY()

public:
	virtual void OnConstruction(const FTransform& Transform) override;

	// State is the stage of the mission, 0 to 3.
	virtual void SetWarsawState_Implementation(int32 State, bool bInstant) override;
	virtual int32 GetWarsawState_Implementation() const override { return M_State; }

	bool GetFollowsMission() const { return bFollowsMission; }
	float GetBlight() const { return M_Blight; }
	UWarsawTrialPlot* GetPlot() const { return M_Plot; }

	/** @brief For measuring only: a field of another class with the place and size of this one. This one stays. */
	AWarsawBlightField* SpawnCopyOfClass(UClass* FieldClass) const;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	// Length and width of the field; replaces the outline when both are set. Rows run along the length.
	UPROPERTY(EditAnywhere, Category = "Field")
	FVector2D RectangleCm = FVector2D::ZeroVector;

	// The outline steps back at random by at most this much.
	UPROPERTY(EditAnywhere, Category = "Field", meta = (ClampMin = "0"))
	float EdgeNotchCm = 0.f;

	// Wheel tracks through the plants, and spots where the plants lie flat.
	UPROPERTY(EditAnywhere, Category = "Field", meta = (ClampMin = "0", ClampMax = "6"))
	int32 NumLanes = 0;

	UPROPERTY(EditAnywhere, Category = "Field", meta = (ClampMin = "0", ClampMax = "60"))
	int32 NumFlatSpots = 0;

	// How far inwards from the edge single plants lie trampled.
	UPROPERTY(EditAnywhere, Category = "Field", meta = (ClampMin = "0"))
	float TrampledEdgeCm = 0.f;

	UPROPERTY(EditAnywhere, Category = "Field")
	FWarsawPlotLook PlotLook;

	// Off: a test bed that keeps the blight it starts with.
	UPROPERTY(EditAnywhere, Category = "Blight")
	bool bFollowsMission = true;

	// 0 healthy, 1 black. One entry per stage of the mission; a bed uses the first.
	UPROPERTY(EditAnywhere, Category = "Blight")
	TArray<float> BlightPerState = {0.25f, 0.4f, 0.65f, 1.f};

	UPROPERTY(EditAnywhere, Category = "Blight", meta = (ClampMin = "0.1"))
	float BlendSeconds = 90.f;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> M_Material;

	UPROPERTY(Transient)
	TObjectPtr<UWarsawTrialPlot> M_Plot;

	FTimerHandle M_PlotTimer;
	int32 M_NumStandingBefore = 0;
	int32 M_State = 0;
	float M_Blight = 0.f;

	void SetRectangle() const;
	// Every field has its own, the same one in the editor and in the match.
	int32 GetSeed() const;
	void DressPlot();
	void TramplePlants();
	void TrampleLane(const FRandomStream& Random);
	void TrampleEdge(const FRandomStream& Random);
	void TrampleSpots(const FRandomStream& Random);
	void KeepSoilOffPlants() const;
	void WatchPlot();
	void CreateMaterial();
	float GetBlightOf(int32 State) const;
	void SetBlight(float From, float To, float Start) const;
};
