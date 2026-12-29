// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Missions/Velbert/Guns/VelbertGunsRules.h"
#include "RTS_Survival/Missions/Velbert/Parts/VelbertPart.h"

#include "VelbertSpotterPart.generated.h"

class AVelbertSpotterPlane;

/** @brief The spotter plane in the sky; it follows the flight of the rules and decides nothing. */
UCLASS()
class RTS_SURVIVAL_API UVelbertSpotterPart : public UVelbertPart
{
	GENERATED_BODY()

public:
	UVelbertSpotterPart();

	virtual void Match(const FVelbertState& State, bool bInstant) override;
	virtual void Step(float Seconds) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** @return False while no plane is over the map. */
	bool TryGetPlane(FVector& OutPlace, float& OutYaw) const;
	FString Describe() const;

	/** @brief A film lets the plane fly a line of its own; afterwards it leaves the map by itself. */
	void FlyForFilm(const TArray<FVector2D>& Line, double AlongCm);

protected:
	virtual void OnBegin() override;

private:
	void OnClassLoaded();
	/** @brief Compares the picture with the flight of the rules: begins, corrects or lets the plane leave. */
	void Follow(const FVelbertState& State);
	void BeginLine(int32 Line, double AlongCm);
	void BeginPoints(int32 Line, const TArray<FVector2D>& Points, double AlongCm);
	void Hide();
	/** @return Where the rules have the plane on its line; negative before its first point. */
	double GetRealAlong(const FVelbertState& State) const;
	double GetSpeed() const;
	FVelbertPlanePose GetPose() const;
	FVector GetPlace(const FVelbertPlanePose& Pose) const;

	// Null without a model; the tactical map shows the plane all the same.
	UPROPERTY()
	TObjectPtr<AVelbertSpotterPlane> M_Plane = nullptr;

	// The line it flies, or INDEX_NONE while no plane is in the sky.
	int32 M_Line = INDEX_NONE;
	TArray<FVector2D> M_Points;
	double M_LengthCm = 0.0;
	// Smoothed ground along the line, one per step.
	TArray<double> M_Heights;
	FVelbertPlaneTrack M_Track;
	// The rules are done with this flight; the plane flies out of the map.
	bool bM_IsLeaving = false;
};
