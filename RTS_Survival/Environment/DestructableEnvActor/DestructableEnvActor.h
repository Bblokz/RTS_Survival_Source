// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Game/Net/Events/RTSNetDeathLook.h"
#include "Components/SplineComponent.h"
#include "Components/SplineMeshComponent.h"
#include "RTS_Survival/Environment/DestructableEnvActor/CrushDestructionTypes/ECrushDestructionType.h"
#include "RTS_Survival/Environment/DestructableEnvActor/ImpulseOnCrushed/FImpulseOnCrushed.h"
#include "RTS_Survival/Collapse/VerticalCollapse/RTSVerticalCollapseSettings.h"
#include "RTS_Survival/Weapons/AimOffsetProvider/AimOffsetProvider.h"
#include "RTS_Survival/Environment/EnvironmentActor/EnvironmentActor.h"
#include "RTS_Survival/Environment/DestructableEnvActor/VerticalCollapseOnCrushed/FVerticalCollapseOnCrushed.h"
#include "DestructableEnvActor.generated.h"

class URuinSectionComponent;
enum class ECrushDestructionType : uint8;
class IRTSNavAgentInterface;
class ATankMaster;
enum class ERTSNavAgents : uint8;
enum class ERTSDeathType : uint8;
enum class ERTSDamageType : uint8;
enum class ETriggerOverlapLogic : uint8;
struct FDestroySpawnActorsParameters;
struct FSwapToDestroyedMesh;
class UNiagaraSystem;
struct FCollapseFX;
struct FCollapseForce;
struct FCollapseDuration;
class UGeometryCollection;
class UArmorCalculation;
class UBehaviour;
class UWallChunkDamageComponent;
class UWallHoleDamageComponent;
class UWreckHoleDamageComponent;


DECLARE_MULTICAST_DELEGATE(FOnDestructibleCollapse);

// Broadcast exactly once when this actor dies from losing all health or being crushed (i.e. from
// OnUnitDies), NOT on plain actor destruction. Listeners (e.g. ADestructibleSplineActor mutual
// destruction) can react to the health/crush death specifically.
DECLARE_MULTICAST_DELEGATE(FOnDestructableEnvActorDied);


/** @brief A destructable environment actor that can take damage and eventually collapse.
* When damaged and no Health is left calls OnUnitDies.
* @note Has SetupComponentCollisions which only sets collision to weapon traces for static meshes
* @note SEtuPComponentCollisions Disables collision and physics for geometry components.
*/

UCLASS()
class ADestructableEnvActor : public AEnvironmentActor, public IAimOffsetProvider, public IRTSNetDeathLook
{
	GENERATED_BODY()
	friend struct FRTSFacetReadback;
	friend class URuinSectionComponent;

public:
	// Sets default values for this actor's properties
	ADestructableEnvActor(const FObjectInitializer& ObjectInitializer);

	// Destroys the actor with death animation/ other death logic implemented on unit dies.
	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void TriggerDestroyActor(ERTSDeathType DeathType);

	// Called when collapsed; vertically, impulse, geo swap with physics etc.
	FOnDestructibleCollapse OnDestructibleCollapse;

	// Fires once when this actor dies from health loss or a crush (OnUnitDies). Distinct from
	// OnDestructibleCollapse, which also fires for non-lethal collapse presentations.
	FOnDestructableEnvActorDied OnDestructableEnvActorDied;
	FOnDestructableEnvActorDied& GetWallPresentationDelegate();
	/** @brief Play the complete fall even when a snapshot overtook the event.
	 * @param Look Host crush mode, heading, speed and death type.
	 * @param LateSeconds Delivery delay, never used to skip a death.
	 */
	virtual void NetCopy_PlayDeath(const FRTSNetDeathLook& Look, float LateSeconds) override;
	void NetCopy_ApplyDead(TConstArrayView<uint8> State);

	float GetCurrentHealth() const { return Health; }


	/**
	 * @brief Bind this actor's crush-destruction overlap logic to a component's BeginOverlap.
	 * The component should have collision & overlap enabled (we'll ensure overlap is enabled).
	 * @param OverlapComponent Component that will raise overlap events.
	 * @param DestructionType  Which crush rule to apply when overlaps happen.
	 * @param CrushDeathType Use impulse on a geometry component or vertical collapse.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="CrushDestruction")
	void SetupCrushDestructionOverlap(UPrimitiveComponent* OverlapComponent, ECrushDestructionType DestructionType,
	                                  ECrushDeathType CrushDeathType);

	
	/**
	 * @brief Whether a clearing blade should come down for this prop.
	 * @param Vehicle Vehicle with the blade.
	 * @return True for a standing prop the vehicle can crush and that not every vehicle flattens; wire counts too.
	 */
	bool GetIsWorthClearingFor(const AActor& Vehicle);

	/**
	 * @brief A blade reaches the prop before the hull does: it dies exactly as under the hull.
	 * @param Vehicle Vehicle with the blade.
	 * @return True when it was crushed; never on a co-op guest.
	 */
	bool TryCrushAhead(ATankMaster& Vehicle);

	virtual void GetAimOffsetPoints(TArray<FVector>& OutLocalOffsets) const override;
	/** @return Only for ruins that fall in sections: a weapon turns to the walls that still stand. */
	virtual bool GetDoAimOffsetPointsChange() const override;

	/**
	 * @brief Health lost to a tank driving through (UWallTankBreachComponent). Bypasses TakeDamage so no shell hole is
	 * cut on top of the breach; a wall left without health dies as from a kinetic hit.
	 * @param DamageAmount Health to remove; the damage reduction does not apply (the hull breaks the wall, no shell).
	 */
	void ApplyCrushBreachDamage(float DamageAmount);

protected:
	// Optional persistent rubble at the original transform when a destructive sink finishes.
	UPROPERTY(EditDefaultsOnly, Category = "CrushDestruction")
	TSubclassOf<AActor> VerticalCollapseRemnantClass;

	// Called when the game starts or when spawned
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/**
	 * @brief Configure impulse-on-crush behavior (target primitive, scale, delay).
	 * @param TargetPrimitive Primitive that should receive the impulse (must simulate physics at impulse time).
	 * Usually a geometry collection component {check physics set to simulate}.
	 * 
	 * @param CrushImpulseScale Multiplier for impulse strength.
	 * @param TimeTillImpulse Seconds to wait before applying the impulse.
	 */
	UFUNCTION(BlueprintCallable, Category="CrushDestruction")
	void ConfigureImpulseOnCrushed(UPrimitiveComponent* TargetPrimitive,
	                               float CrushImpulseScale,
	                               float TimeTillImpulse);
	
		UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="AimOffset")
    	TArray<FVector> AimOffsetPoints = {
    		FVector(0, 0, 100), FVector(0, 50, 100),
    		FVector(0,-50,100)
    	};

	/**
	 * @brief Configure vertical collapse-on-crush (target primitive, speed, and audio).
	 * @param TargetPrimitive Primitive that should vertically collapse (must be Movable).
	 * Usually the main static mesh.
	 * @param CollapseSpeedScale Higher => quicker collapse (non-linear ramp).
	 * @param CollapseSound (optional) sound to play once when collapse begins.
	 * @param Attenuation (optional) attenuation asset to apply to CollapseSound.
	 * @param Concurrency (optional) concurrency asset to apply to CollapseSound.
	 */
	UFUNCTION(BlueprintCallable, Category="CrushDestruction")
	void ConfigureVerticalCollapse(UPrimitiveComponent* TargetPrimitive,
	                               float CollapseSpeedScale,
	                               USoundBase* CollapseSound,
	                               USoundAttenuation* Attenuation,
	                               USoundConcurrency* Concurrency);

	/**
	 * @brief Blueprint-friendly wrapper for async AoE damage with falloff.
	 * @param Epicenter Center location for the AoE query.
	 * @param Radius Radius used for the sphere sweep.
	 * @param BaseDamage Damage applied at epicenter before falloff.
	 * @param DamageFalloffExponent Higher values increase damage drop-off.
	 * @param DamageType Damage type used in the generated damage event.
	 * @param OverlapLogic Which object channels should be targeted.
	 * @param ActorsToIgnore Actors excluded from the query and damage.
	 */
	UFUNCTION(BlueprintCallable, Category="AOE")
	void AOE_DealDamageInRadiusAsync(
		const FVector& Epicenter,
		float Radius,
		float BaseDamage,
		float DamageFalloffExponent,
		ERTSDamageType DamageType,
		ETriggerOverlapLogic OverlapLogic,
		const TArray<AActor*>& ActorsToIgnore);

	/**
	 * @brief Blueprint-friendly wrapper for async AoE damage with rear armor handling.
	 * @param Epicenter Center location for the AoE query.
	 * @param Radius Radius used for the sphere sweep.
	 * @param BaseDamage Damage applied at epicenter before falloff.
	 * @param DamageFalloffExponent Higher values increase damage drop-off.
	 * @param FullDmgArmorPen Armor value threshold for full damage.
	 * @param ArmorPenFallOff Controls reduction curve between full and max armor pen.
	 * @param MaxArmorPen Armor value where damage becomes fully negated.
	 * @param DamageType Damage type used in the generated damage event.
	 * @param OverlapLogic Which object channels should be targeted.
	 * @param ActorsToIgnore Actors excluded from the query and damage.
	 */
	UFUNCTION(BlueprintCallable, Category="AOE")
	void AOE_DealDamageVsRearArmorInRadiusAsync(
		const FVector& Epicenter,
		float Radius,
		float BaseDamage,
		float DamageFalloffExponent,
		float FullDmgArmorPen,
		float ArmorPenFallOff,
		float MaxArmorPen,
		ERTSDamageType DamageType,
		ETriggerOverlapLogic OverlapLogic,
		const TArray<AActor*>& ActorsToIgnore);

	/**
	 * @brief Blueprint-friendly wrapper for async AoE damage with custom armor callback.
	 * @param Epicenter Center location for the AoE query.
	 * @param Radius Radius used for the sphere sweep.
	 * @param BaseDamage Damage applied at epicenter before falloff.
	 * @param DamageFalloffExponent Higher values increase damage drop-off.
	 * @param DamageType Damage type used in the generated damage event.
	 * @param OverlapLogic Which object channels should be targeted.
	 * @param ActorsToIgnore Actors excluded from the query and damage.
	 */
	UFUNCTION(BlueprintCallable, Category="AOE")
	void AOE_DealDamageAndCustomArmorHandlingInRadiusAsync(
		const FVector& Epicenter,
		float Radius,
		float BaseDamage,
		float DamageFalloffExponent,
		ERTSDamageType DamageType,
		ETriggerOverlapLogic OverlapLogic,
		const TArray<AActor*>& ActorsToIgnore);

	/**
	 * @brief Blueprint-friendly wrapper for async AoE behaviour application.
	 * @param Epicenter Center location for the AoE query.
	 * @param Radius Radius used for the sphere sweep.
	 * @param BehaviourClass Behaviour to add on matching targets.
	 * @param OverlapLogic Which object channels should be targeted.
	 * @param ActorsToIgnore Actors excluded from the query and behaviour add.
	 */
	UFUNCTION(BlueprintCallable, Category="AOE")
	void AOE_ApplyBehaviourInRadiusAsync(
		const FVector& Epicenter,
		float Radius,
		TSubclassOf<UBehaviour> BehaviourClass,
		ETriggerOverlapLogic OverlapLogic,
		const TArray<AActor*>& ActorsToIgnore);

	UFUNCTION(BlueprintImplementableEvent, Category="AOE")
	void BP_OnAOEArmorComponentHit(UArmorCalculation* ArmorCalculation, AActor* HitActor);


	UFUNCTION(BlueprintCallable)
	void VerticalCollapseInRandomDirection();

	// Use is unit alive check; to prevent multiple death calls.
	// Will have is unit alive set to false when called so any overwritten logic must happen before super call.
	virtual void OnUnitDies(const ERTSDeathType DeathType);
	// Subclasses detach visuals here without running recoveries, occupant deaths or rewards.
	virtual void NetCopy_PrepareDeath();


	virtual void BeginDestroy() override;

	// Takes the damage and if no health is left calls OnUnitDies.
	virtual float TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator,
	                         AActor* DamageCauser) override;

	/**
	 * @brief Shell holes (UWallHoleDamageComponent, UWreckHoleDamageComponent), also for subclasses that keep their
	 * own health, such as ADestructableActorHealth; call after the damage is applied and before the death check.
	 * @param DamageAmount Damage actually applied.
	 * @param DamageEvent The hit; a point event carries the impact.
	 * @param DamageCauser Projectile, bomb or ability actor; may be null.
	 * @param HealthBefore Health before this hit.
	 * @param HealthAfter Health after this hit; zero or less when the hit kills.
	 */
	void ForwardDamageToHoleComponents(float DamageAmount, const FDamageEvent& DamageEvent, const AActor* DamageCauser,
	                                   float HealthBefore, float HealthAfter);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Health")
	float Health = 300.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Health")
	float DamageReduction = 0.f;

	// Called after damage is taken and now health is left or unit dies through manual trigger destroy.
	// At this point  the unit is set to IsAlive=false and will not trigger death anymore.
	UFUNCTION(BlueprintImplementableEvent, Category="Health")
	void BP_OnUnitDies(ERTSDeathType DeathType);


	// Only called if the mesh collapse does not result in destroying the actor.
	UFUNCTION(BlueprintImplementableEvent, Category="Health")
	void BP_OnMeshCollapsed();


	/**
	 * @brief Lets a subclass break MeshToCollapse apart without the geometry collection (chunked resources).
	 * @return True when it handled the collapse; CollapseMesh then skips the geometry collection.
	 */
	virtual bool TryCollapseMeshWithoutGeometry(UMeshComponent* MeshToCollapse, const FCollapseDuration& CollapseDuration,
	                                            const FCollapseFX& CollapseFX) { return false; }

	// Disables the collision on the mesh, calls FRTS_Collapse::CollapseMesh to async load geo collection and
	// collapse it with physics.
	// if set to NOT destroy owning actor after collapse then calls OnMeshCollapsedNoDestroy when done.
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="SceneManipulation")
	void CollapseMesh(
		UGeometryCollectionComponent* GeoCollapseComp,
		TSoftObjectPtr<UGeometryCollection> GeoCollection,
		UMeshComponent* MeshToCollapse,
		FCollapseDuration CollapseDuration,
		FCollapseForce CollapseForce,
		FCollapseFX CollapseFX
	);


	/**
	 * @brief Collapses the mesh by changing the mesh to a destroyed one on the provided component.
	 * Can play VFX/SFX and eventually destroy the component.
	 * @param CollapseParameters To tune the collapse.
	 * @param bNoLongerBlockWeaponsPostCollapse Whether the mesh should no longer block weapon traces / projectiles after collapsing.
	 * @param AttachSystem
	 * @param AttachSound
	 * @param AttachOffset
	 * @param Attenuation
	 * @param SoundConcurrency
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="SceneManipulation")
	void CollapseMeshWithSwapping(
		FSwapToDestroyedMesh CollapseParameters,
		const bool bNoLongerBlockWeaponsPostCollapse = false,
		UNiagaraSystem* AttachSystem = nullptr,
		USoundCue* AttachSound = nullptr,
		const FVector AttachOffset = FVector::ZeroVector);


	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void SetupComponentCollisions(TArray<UMeshComponent*> MeshComponents,
	                              TArray<UGeometryCollectionComponent*> GeometryComponents, bool bOverlapTanks) const;

	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void DestroyAndSpawnActors(
		const FDestroySpawnActorsParameters& SpawnParams,
		FCollapseFX CollapseFX);

	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void VerticalDestruction(
		const FRTSVerticalCollapseSettings& CollapseSettings,
		const FCollapseFX& CollapseFX);

	UFUNCTION(BlueprintImplementableEvent)
	void BP_OnVerticalDestructionComplete();

private:
	FOnDestructableEnvActorDied M_NetWallPresentation;
	FRTSNetDeathLook M_NetDeath;
	void NetNoteDeath(ERTSDeathType DeathType);
	/** @brief Preserve the fall before death callbacks can remove either participant.
	 * @param Other Overlapping vehicle part.
	 * @param bSweep Whether the hit carries a sweep normal.
	 * @param Hit Overlap result.
	 */
	void NetPrepareCrush(UPrimitiveComponent* Other, bool bSweep, const FHitResult& Hit);

	void OnUnitDies_NotifyConnectionComponents() const;

	// Only for ruins on maps where they fall in sections; null for everything else.
	UPROPERTY()
	TObjectPtr<URuinSectionComponent> M_RuinSections;

	void AttemptAttachSpawnSystem(const FSwapToDestroyedMesh& CollapseParameters, UNiagaraSystem* AttachSystem);

	FTimerHandle M_PostCollapseTimerHandle;
	FTimerDelegate M_PostCollapseTimerDelegate;

	// Optional: walls cut into chunks get their hits forwarded so shells knock chunks out (null on other actors).
	UPROPERTY()
	TObjectPtr<UWallChunkDamageComponent> M_WallChunkDamage;

	// Optional: walls with procedural holes (no chunk mesh) get their hits forwarded the same way. Usually one; actors
	// with several meshes (wall gates: frame + leaf) carry one per mesh and each hit goes to the mesh it struck.
	UPROPERTY()
	TArray<TObjectPtr<UWallHoleDamageComponent>> M_WallHoleDamageComponents;

	/**
	 * @brief With several hole components a hit must only hole the mesh it struck, not every mesh of the actor.
	 * @param DamageAmount Damage actually applied.
	 * @param DamageEvent The hit; a point event carries the impact.
	 * @param DamageCauser Projectile, bomb or ability actor; may be null.
	 * @param HealthBefore Health before this hit.
	 * @param HealthAfter Health after this hit.
	 */
	void ForwardDamageToWallHoleComponents(float DamageAmount, const FDamageEvent& DamageEvent, const AActor* DamageCauser,
	                                       float HealthBefore, float HealthAfter) const;

	/**
	 * @brief Projectiles only fill HitInfo.Location, so the struck mesh is the one whose collision lies nearest.
	 * @param DamageEvent The hit.
	 * @return The hole component of the struck mesh; null for splash or when no mesh has query collision.
	 */
	UWallHoleDamageComponent* FindWallHoleComponentForPointHit(const FDamageEvent& DamageEvent) const;

	// Optional: vehicle wrecks and scavengeable vehicle parts get shell holes on any of their meshes.
	UPROPERTY()
	TObjectPtr<UWreckHoleDamageComponent> M_WreckHoleDamage;

	// Called when collapsed but actor not destroyed (as specified by the collapse settings).
	UFUNCTION()
	void OnMeshCollapsedNoDestroy(UGeometryCollectionComponent* GeoComponent, const bool bKeepGeometryVisible);

	// ------------------------- CRUSH DESTRUCTION ----------------------------------

	// Keeps track of the impulse timer, impulse target primitive and force settings.
	UPROPERTY(Transient)
	FImpulseOnCrushed M_ImpulseOnCrushed;

	// Keeps track of the type of crush destruction to apply on (the correct killing type of) overlap.
	ECrushDeathType M_CrushDeathType = ECrushDeathType::Impulse;

	// Both set by SetupCrushDestructionOverlap; no component on props that no vehicle crushes, which is no error.
	UPROPERTY()
	TWeakObjectPtr<UPrimitiveComponent> M_CrushComponent;
	ECrushDestructionType M_CrushDestructionType = ECrushDestructionType::AnyTank;

	UFUNCTION()
	void HandleBeginOverlap_HeavyTank(UPrimitiveComponent* OverlappedComponent,
	                                  AActor* OtherActor,
	                                  UPrimitiveComponent* OtherComp,
	                                  int32 OtherBodyIndex,
	                                  bool bFromSweep,
	                                  const FHitResult& SweepResult);

	UFUNCTION()
	void HandleBeginOverlap_MediumOrHeavy(UPrimitiveComponent* OverlappedComponent,
	                                      AActor* OtherActor,
	                                      UPrimitiveComponent* OtherComp,
	                                      int32 OtherBodyIndex,
	                                      bool bFromSweep,
	                                      const FHitResult& SweepResult);

	UFUNCTION()
	void HandleBeginOverlap_AnyTank(UPrimitiveComponent* OverlappedComponent,
	                                AActor* OtherActor,
	                                UPrimitiveComponent* OtherComp,
	                                int32 OtherBodyIndex,
	                                bool bFromSweep,
	                                const FHitResult& SweepResult);

	// Will trigger destroy on the actor when overlapping with a Heavy Tank nav agent.
	bool GetIsOverLapDestroyByHeavyTank(AActor* OtherActor);

	// Will trigger destroy on the actor when overlapping with a Heavy Tank Medium tank nav agent.
	bool GetIsOverLapDestroyByMediumOrHeavyTank(AActor* OtherActor);

	// Will trigger destroy on the actor when overlapping with a Heavy Tank Medium tank nav agent.
	bool GetIsOverlapByAnyTank(AActor* OtherActor);

	IRTSNavAgentInterface* GetNavAgentInterfaceFromOverlapActor(AActor* OverlappingActor) const;

	// ------------------------- END CRUSH DESTRUCTION ----------------------------------V

	UFUNCTION()
	void OnVerticalDestructionComplete();

	// Keeps track of the vertical collapse timing/target and ramp.
	UPROPERTY(Transient)
	FVerticalCollapseOnCrushed M_VerticalCollapseOnCrushed;
};
