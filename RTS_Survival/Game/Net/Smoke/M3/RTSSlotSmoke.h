#pragma once

#include "CoreMinimal.h"
#include "UObject/StrongObjectPtr.h"

#include "RTS_Survival/SupplyPoints/SupplyPoint.h"
#include "RTSSlotSmoke.generated.h"

/** @brief Both fixture providers create this same persistent-level key before the first transfer. */
UCLASS(NotBlueprintable, NotPlaceable, Transient)
class ARTSSlotCapture : public ASupplyPoint
{
	GENERATED_BODY()

public:
	ARTSSlotCapture();
};

/** @brief Register from the existing frozen inventory pass. Sample independent state after release. */
struct FRTSSlotSmoke
{
	using FRow = TFunctionRef<void(const FString&, const FString&, const FString&)>;
	void Observe(AActor& Actor);
	static bool IsGeneratedCapture(const AActor& Actor);
	void Step(UWorld& World, FRow Row);

private:
	TWeakObjectPtr<ASupplyPoint> M_Point;
	int32 M_Points = 0;
	int32 M_Transfer = 0;
	double M_NextCapture = 0;
	bool bM_Sampled = false;
	bool bM_LiveSampled = false;
	struct FPaintProbe
	{
		TStrongObjectPtr<AActor> Actor;
		TWeakObjectPtr<class UMeshComponent> Mesh;
		FString Label;
		uint8 Owner = 0;
	};
	TArray<FPaintProbe> M_Probes;
	void Sample(UWorld& World, FRow Row);
	void Family(UWorld& World, UClass* FamilyClass, const FString& Name, uint8 Owner);
	bool bM_Capturing = false;
	void SupplyFixture(UWorld& World);
};
