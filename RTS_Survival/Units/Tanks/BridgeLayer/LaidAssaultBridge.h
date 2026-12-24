// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "BridgeLayerTypes.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/FieldConstructionAbilityComponent/FieldConstructionActor/FieldConstruction.h"
#include "LaidAssaultBridge.generated.h"

class ABridgeLayZone;
class ALaidAssaultBridge;
class UBridgeNavLinkComponent;
class URTSVehicleNavFootprintComponent;
enum class ERTSNavAgents : uint8;
struct FNavigationLink;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnAssaultBridgeEvent, ALaidAssaultBridge*, Bridge);

/**
 * @brief A bridge lying over a ditch: units drive and walk over its invisible deck along navmesh links. Laid by a
 * bridge layer, or placed in the map by a mission designer.
 * @note A field construction, so health, owner, clicks and the copy for the second player already work.
 */
UCLASS(Blueprintable)
class ALaidAssaultBridge : public AFieldConstruction
{
	GENERATED_BODY()

public:
	ALaidAssaultBridge(const FObjectInitializer& ObjectInitializer);

	/** @brief Call before FinishSpawning. */
	void InitialiseBridge(const FAssaultBridgeMissionOptions& Options, float HealthLeft);

	/** @brief Lets units cross: solid deck, links, side strips closed for vehicles. Host only. */
	UFUNCTION(BlueprintCallable, Category = "Bridge")
	void OpenForTraffic();

	/** @brief Takes the way over the bridge out of the navmesh and makes crossing vehicles plan again. Host only. */
	UFUNCTION(BlueprintCallable, Category = "Bridge")
	void CloseForTraffic();

	/** @brief The bridge layer takes the bridge back: no death, no wreck. */
	void RemoveForPickUp();

	UFUNCTION(BlueprintPure, Category = "Bridge")
	bool GetHasUnitsOnDeck() const;

	/** @return Whether a laid bridge carries what stands here, so that the ground below does not matter. */
	static bool GetIsOverLaidBridge(const UWorld& World, const FVector& Location);

	bool GetCanBePickedUp();
	const FAssaultBridgeMissionOptions& GetOptions() const { return MissionOptions; }

	UPROPERTY(BlueprintAssignable, Category = "Bridge")
	FOnAssaultBridgeEvent OnBridgeDestroyed;

protected:
	virtual void BeginPlay() override;
	virtual void PostInitializeComponents() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnOwningPlayerChanged(uint8 OldOwningPlayer, uint8 NewOwningPlayer) override;
	virtual void OnUnitDies(const ERTSDeathType DeathType) override;
	virtual float TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator,
	                         AActor* DamageCauser) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Bridge")
	TObjectPtr<UStaticMeshComponent> BridgeMesh;

	// Invisible, convex pieces; what tracks and boots stand on.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Bridge")
	TObjectPtr<UStaticMeshComponent> DeckCollision;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Bridge")
	TObjectPtr<UBridgeNavLinkComponent> NavLinks;

	// Only read for a bridge placed in the map; a laid bridge takes the options of its vehicle.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bridge")
	FAssaultBridgeMissionOptions MissionOptions;

private:
	bool bM_IsOpen = false;
	// Set while the units on the deck die: their explosions must not kill the bridge a second time.
	bool bM_IsCollapsing = false;
	// The vehicle that laid it opens it, once its arm is out of the way.
	bool bM_WasLaidByVehicle = false;

	UPROPERTY()
	TObjectPtr<URTSVehicleNavFootprintComponent> M_SideBlocker;

	UPROPERTY()
	TWeakObjectPtr<ABridgeLayZone> M_Zone;

	bool GetIsValidDeckCollision() const;
	bool GetIsValidNavLinks() const;
	void ApplyDeckCollision() const;
	FBox GetCrossingBounds() const;
	void EnableSideBlocker();
	void NotifyNavigationChanged(bool bIsNowClosed) const;

	bool GetMayAnyVehicleCross() const;
	void AddLinksForAgent(ERTSNavAgents Agent, TConstArrayView<float> LanesY, TArray<FNavigationLink>& OutLinks) const;
	/**
	 * @brief Finds where an agent class can stand in front of one ramp; big vehicles stay further from the ditch.
	 * @param Agent Nav class.
	 * @param Local Start point in bridge space.
	 * @param OutWorld The point on that class's navmesh.
	 * @return False when that class cannot reach this end.
	 */
	bool TryProjectForAgent(ERTSNavAgents Agent, const FVector& Local, FVector& OutWorld) const;

	void CollectActorsOnDeck(TArray<AActor*>& OutActors) const;
	void KillUnitsOnDeck() const;
	static void KillUnit(AActor& Unit);
	static FBox GetDeckBox();
};
