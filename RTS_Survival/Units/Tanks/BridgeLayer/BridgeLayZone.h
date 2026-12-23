// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BridgeLayZone.generated.h"

class ALaidAssaultBridge;
class UBoxComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnZoneBridgeChanged, ALaidAssaultBridge*, Bridge);

/**
 * @brief Placed by a mission designer over a ditch: names the crossing, can snap the bridge to the best spot, and
 * tells the mission when a bridge lies there or is gone.
 */
UCLASS(Blueprintable)
class ABridgeLayZone : public AActor
{
	GENERATED_BODY()

public:
	ABridgeLayZone();

	bool GetContains(const FVector& Location) const;
	bool GetSnapsBridge() const { return bSnapBridgeToZone; }
	ALaidAssaultBridge* GetBridge() const { return M_Bridge.Get(); }

	void NoteBridgeLaid(ALaidAssaultBridge* Bridge);
	void NoteBridgeGone(ALaidAssaultBridge* Bridge);

	UPROPERTY(BlueprintAssignable, Category = "Bridge")
	FOnZoneBridgeChanged OnBridgeLaid;

	// Picked up or destroyed.
	UPROPERTY(BlueprintAssignable, Category = "Bridge")
	FOnZoneBridgeChanged OnBridgeGone;

protected:
	// X of the actor is the direction of the bridge; its centre is where a snapped bridge lies.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Bridge")
	TObjectPtr<UBoxComponent> ZoneBox;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bridge")
	bool bSnapBridgeToZone = true;

private:
	UPROPERTY()
	TWeakObjectPtr<ALaidAssaultBridge> M_Bridge;
};
