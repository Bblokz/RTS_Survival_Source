// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "Components/ActorComponent.h"
#include "CoreMinimal.h"

#include "ShieldRailPathLines.generated.h"

class ULineBatchComponent;
struct FBatchedLine;
struct FShieldRailWay;

namespace ShieldRailPathLines
{
	/**
	 * @brief Adds the dotted line of one car, with arrow heads along it and a larger one where it ends.
	 * @param Route The way it drives.
	 * @param FromDistance Where it is on that way.
	 * @param Color Of the whole line.
	 * @param OutLines Receives the lines; nothing for a car that is about there.
	 */
	void AddPath(const FShieldRailWay& Route, double FromDistance, const FLinearColor& Color,
	             TArray<FBatchedLine>& OutLines);
}

/**
 * @brief Shows the owner of a rail base where its cranes and gun cars are driving, on the track itself. Lives on the base and
 * draws nothing for anybody else.
 */
UCLASS()
class UShieldRailPathLinesComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UShieldRailPathLinesComponent();

	/** @return How many pieces of line are shown now. */
	int32 GetShownLineCount() const;

	virtual void TickComponent(
		float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void EndPlay(EEndPlayReason::Type EndPlayReason) override;

private:
	// Made with the first path; its lines stay until they are flushed.
	UPROPERTY(Transient)
	TObjectPtr<ULineBatchComponent> M_Lines;

	void Show(TArray<FBatchedLine>& Lines);
};
