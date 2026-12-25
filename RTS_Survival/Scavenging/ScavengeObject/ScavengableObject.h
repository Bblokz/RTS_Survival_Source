#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Environment/DestructableEnvActor/DestructableEnvActor.h"
#include "RTS_Survival/MasterObjects/ActorObjectsMaster.h"
#include "RTS_Survival/RTSComponents/TimeProgressBarWidget.h"
#include "ScavengableObject.generated.h"

enum class ETankSubtype : uint8;
enum class ESquadSubtype : uint8;
enum class ENomadicSubtype : uint8;
struct FWeightedDecalMaterial;
class UGeometryCollection;
class UScavRewardComponent;
class UHarvesterScavengeComponent;
class ACPPController;
class ASquadController;
enum class ERTSResourceType : uint8;

DECLARE_MULTICAST_DELEGATE(FOnScavenged);
DECLARE_MULTICAST_DELEGATE(FOnScavengedOrDestroyed);

USTRUCT()
struct FScavengeRewardSound
{
	GENERATED_BODY()

	UPROPERTY()
	USoundBase* BasicRewardSound = nullptr;
	UPROPERTY()
	USoundAttenuation* Attenuation = nullptr;
	UPROPERTY()
	USoundConcurrency* Concurrency = nullptr;
};

USTRUCT(BlueprintType)
struct FScavengeAmount
{
	GENERATED_BODY()

	// Whether the player always receives the same set amount or if we use the random amount defined by min and max.
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	bool bIsSetAmount = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	int32 SetAmount = 1;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	int32 Min = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	int32 Max = 1;

	// What is the chance of getting this resource. (either as set or as random range amount)
	// in percentage.
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	int32 Chance = 50;
};

/**
 * @brief Placed in the world as a scavenging target and configured through blueprint setup.
 */
UCLASS()
class AScavengeableObject : public ADestructableEnvActor
{
	GENERATED_BODY()

public:
	AScavengeableObject(const FObjectInitializer& ObjectInitializer);

	/** @return Player whose squad last scavenged here; INDEX_NONE before the first one. */
	int32 GetScavengingPlayer() const
	{
		return M_ScavengingPlayer;
	}

	/**
	 * @brief Starts the scavenge timer and progress bar using the squad-specific duration.
	 * @param ScavengingSquadController Squad receiving the reward when scavenging completes.
	 * @param ScavengeDuration Scavenge duration after squad/component speed modifiers.
	 */
	void StartScavengeTimer(TObjectPtr<ASquadController> ScavengingSquadController, float ScavengeDuration);

	/** Pauses the scavenging process */
	void PauseScavenging(const TObjectPtr<ASquadController>& RequestingSquadController);

	/**
	 * @brief Starts the scavenge timer for a harvester (technology Harvester Scavenging); the harvester's reward
	 * multiplier applies and it is told when the timer ends or the object is destroyed.
	 * @param ScavengingHarvester The harvester's scavenge component.
	 * @param ScavengeDuration Scavenge duration after the harvester's speed multiplier.
	 * @return False when the object cannot be scavenged by a harvester now; nothing changed then.
	 */
	bool StartHarvesterScavengeTimer(UHarvesterScavengeComponent* ScavengingHarvester, float ScavengeDuration);

	/** Pauses the harvester's scavenging and makes the object available again; ignored for any other harvester. */
	void PauseHarvesterScavenging(const UHarvesterScavengeComponent* RequestingHarvester);

	/** @return Whether a harvester may scavenge this object now: objects that consume their squad need infantry. */
	bool GetCanHarvesterScavenge() const;

	/**
	 * @return Half the larger horizontal size of the scavenge mesh (the root component's without one), in cm.
	 * Not the actor bounds: helper components make those tens of metres wide (seen on the wreck and crate BPs).
	 */
	float GetScavengeFootprintRadius() const;

	/** @return The time left for scavenging to complete from the timer. */
	float GetScavengeTimeLeft() const;

	/** @return Whether this scavenges object is enabled. */
	bool GetCanScavenge() const;

	/** @return Whether scavenging or destruction has already made this object unavailable. */
	bool GetIsScavengedOrDestroyed() const;

	FVector GetScavLocationClosestToPosition(const FVector& Position) const;

	inline float GetScavengeTime() const { return ScavengeTime; };

	void SetIsScavengeEnabled(bool bEnabled);

	/**
	 * @brief Additive hook for cargo caches: replaces the rewards with fixed amounts and sets the scavenge time.
	 * @param Rewards Fixed amount per resource; resources with 0 or less are left out.
	 * @param NewScavengeTime Seconds to scavenge; 0 or less keeps the Blueprint's time.
	 */
	void SetFixedScavengeRewards(const TMap<ERTSResourceType, int32>& Rewards, const float NewScavengeTime);

	/** @return The fixed reward of each resource (expected value for random amounts). */
	TMap<ERTSResourceType, float> GetExpectedScavengeRewards() const;

	inline bool GetShowOutline() const { return bShowScavengableObjectOutline; }

	/** Provides scavenge positions for units */
	TArray<FVector> GetScavengePositions(int32 NumUnits);

	// Called when scavenging completes successfully.
	FOnScavenged OnScavenged;

	// Called exactly once when scavenging or destruction first makes this object unavailable.
	FOnScavengedOrDestroyed OnScavengedOrDestroyed;

protected:
	virtual void PostInitializeComponents() override;

	virtual void BeginPlay() override;

	virtual void Destroyed() override;

	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	virtual void BeginDestroy() override;
	// Gives BP the chance to set the scavenger component if needed.
	UFUNCTION(BlueprintImplementableEvent, Category="ScavengeMesh")
	void BP_PostInitSetScavengerComponent();

public:
	// Component tag of a static mesh that is the scavenge mesh even when the Blueprint picked another one
	// (a truck wreck's cargo rack instead of its hull).
	static const FName ScavengeMeshOverrideTag;

protected:

	// Sets the mesh component with the given name as the scavenger mesh component.
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="ScavengeMesh")
	void SetStaticMeshCompOfNameAsScavenegeMesh(const FName MeshCompName);


	/** @note Overwrites the rewards this scav object provides by using the vehicle parts of the destroyed vehicle.
	 * @param TankSubtype The tank subtype to use for the scavenging rewards.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="DestroyedVehicle")
	void SetupAsDestroyedVehicle(const ETankSubtype TankSubtype);

	/** @note Overwrites the rewards this scav object provides by using the cost of a destroyed team weapon.
	 * @param SquadSubtype The team weapon squad subtype to use for scavenging rewards and time.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="DestroyedVehicle")
	void SetupAsDestroyedTeamWeapon(const ESquadSubtype SquadSubtype);

	/** @note Overwrites scavenging rewards based on destroyed nomadic building cost with resource-specific scalers.
	 * @param NomadicSubtype Nomadic subtype used as the base for metal/radixite reward and scavenge time.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="DestroyedVehicle")
	void SetupAsDestroyedNomadic(const ENomadicSubtype NomadicSubtype);

	/** IF this scavenging object needs to set a mesh manually call this in the constructor.
	 * @note in post init components we try to find a component with the correct tag if the mesh comp was
	 * not already set so ensure this is called before that!
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="CONSTRUCTOR")
	void SetScavengeMesh(UStaticMeshComponent* NewMeshComp);

	// Called at bp to setup the widget from the widget component that is used to track the progress
	// of the scavenging
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="ReferenceCasts")
	void InitScavObject(UTimeProgressBarWidget* NewProgressBarWidget);

	// The resources in the scavengable object.
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Scavenge")
	TMap<ERTSResourceType, FScavengeAmount> ScavengeResources;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Scavenge")
	TSoftClassPtr<UScavRewardComponent> RewardComponentWidgetClass;

	// Will be used instead of the scavenging reward sound set in game settings.
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Scavenge")
	USoundBase* RewardSoundOverride;

	// Can be set to false so no resource reward widget will be created.
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Scavenge")
	bool bGivePlayerResourceRewards = true;

	// If true, the scavenging squad is consumed when scavenging completes.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Scavenge")
	bool bConsumeSquadWhenFinished = false;

	// the total time it takes to scavenge the object.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Scavenge")
	float ScavengeTime = 10;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Scavenge")
	FVector DestructionForceOffset = FVector(0, 0, 0);

	// How long the regular visible time is on the reward widget.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RewardWidget")
	float VisibleTimeRewardWidget = 3;

	// How long the fade duraton on the reward widget lasts.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RewardWidget")
	float FadeTimeRewardWidget = 3;
	
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Scavenge")
	bool bShowScavengableObjectOutline = true;

	virtual void OnUnitDies(const ERTSDeathType DeathType) override;

	// Lets subclasses read the finishing squad (its owner) before bConsumeSquadWhenFinished kills its soldiers.
	virtual void OnScavengeCompletedBySquad(ASquadController& ScavengingSquad)
	{
	}

private:
	float M_NetDuration = 0.f;
	bool bM_NetRewardShown = false;
	// Reward notices and their timed OneShot can arrive in either order.
	int32 M_NetExpectedParts = INDEX_NONE;
	int32 M_NetReceivedParts = 0;
	void NetCopy_ShowReward();
	void NetNoteReward(int32 Player) const;
public:
	void NetCopy_Reward(uint8 Part);
	void NetCopy_RewardReady(uint8 Expected);
	virtual void NetCopy_PlayDeath(const FRTSNetDeathLook& Look, float LateSeconds) override;
private:

	friend struct FRTSWorldTimers;

	// Starts with true in c tor. Set to false once one squad unit reaches and ASquadController::StartScavengeObject
	// is called. Is set disabled on MakeScavengingSquadStopScavenging_AndDisableScavObj which happens on complete.
	bool bM_IsScavengeEnabled = true;

	void OnUnitDies_StopScavSquadIfValid();
	void OnUnitDies_StopTimersAndDisableScavObj();
	void BroadcastScavengedOrDestroyedOnce();
	void MakeScavengingSquadStopScavenging_AndDisableScavObj();
	void HandleScavengeCompletionForSquad();
	bool GetIsValidScavengingSquad() const;

	// The socket names of the mesh comp to find the scavenge positions.
	UPROPERTY()
	TArray<FName> M_ScavengeSocketNames;

	void GenerateAdditionalPositions(TArray<FVector>& Positions, int32 NumRequired) const;

	// Scavenging squad controller
	UPROPERTY(Transient)
	TObjectPtr<ASquadController> M_ScavengingSquad = nullptr;

	// The harvester scavenging this object (Harvester Scavenging technology); a squad and a harvester never share it.
	TWeakObjectPtr<UHarvesterScavengeComponent> M_ScavengingHarvester;

	// Owner of the squad or harvester that last started scavenging: the player the reward goes to.
	// INDEX_NONE for a scavenger without an RTS component, which counts as player 1.
	int32 M_ScavengingPlayer = INDEX_NONE;

	// True from StartHarvesterScavengeTimer until the harvester pauses, finishes or loses the object; tells the
	// completion apart from a squad's even when the harvester component is already gone.
	bool bM_IsHarvesterScavenging = false;

	/** @return The squad or harvester that scavenges this now, or null. */
	AActor* FindScavenger() const;
	/** Starts (or resumes) the timer and the progress bar; the scavenger is already stored. */
	void StartScavengeTimerAndProgressBar(const float ScavengeDuration);

	void HandleScavengeCompletionForHarvester();

	/** Tells the harvester the object is gone and frees the object from it. */
	void OnUnitDies_StopScavHarvester();

	// Scavenge timer handle
	FTimerHandle M_ScavengeTimerHandle;

	// Time when the scavenging started
	float M_ScavengeStartTime = 10;

	// Remaining scavenge time
	float M_ScavengeTimeLeft = 0;

	UPROPERTY()
	TObjectPtr<UTimeProgressBarWidget> M_ProgressBarWidget;
	bool EnsureIsValidProgressBarWidget() const;

	bool StartScavTimer_EnsureAliveScavObj(const TObjectPtr<ASquadController>& ScavengingSquad);
	bool EnsureRequestingSquadIsActiveScavenger(const TObjectPtr<ASquadController>& RequestingSquadController) const;

	// Called when scavenging is complete
	void OnScavengingComplete();
	void DisableProgressBarAndTimers();


	// ----------------------------
	// ---------- Reward Widget -----
	// ----------------------------

	// Reward the player with resources.
	void RandomRewardPlayer();
	int32 CalculateMultipliedRoundedScavengeReward(ERTSResourceType ResourceType, int32 BaseReward) const;

	// Asynchronously loads the reward widget class and creates the reward widget component.
	// If the widget is already loaded we create instantly.
	void AsyncLoadAndCreateRewardWidget();

	UPROPERTY()
	TWeakObjectPtr<ACPPController> M_PlayerController;

	bool GetIsValidPlayerController();

	void CreateRewardWidgetComponent();

	// Converts the saved rewards into a single string to display on the reward widget rich text.
	FString GetRewardText();

	void OnRewardWidgetClassLoaded();

	// Saves the text of the rewards as provided by the RandomPlayerReward function.
	UPROPERTY()
	TArray<FString> M_RewardTexts;

	// ----------------------------
	// ---------- END Reward Widget -----
	// ----------------------------

	// Contains the types and amounts of resources the player received through scavenging.
	UPROPERTY()
	TMap<ERTSResourceType, int32> M_PlayerResourceAmountRewards;

	float M_ActiveScavengeRewardMultiplier = 1.f;

	// --------------------------
	// ------ Scavenge Mesh ----
	// --------------------------

	// Reference to the mesh of this object.
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> M_ScavengeMeshComp = nullptr;

	// The mesh the Blueprint picked when ScavengeMeshOverrideTag replaced it (a wreck hull); harvesters keep measuring
	// their reach against it, since the override (a cargo rack) covers only part of the object.
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> M_ScavengeFootprintMeshComp = nullptr;

	/**
     * @brief Find the mesh component marked with FRTSGamePlayTags::ScavengeMeshComponent.
     * Tries Gameplay Tags (IGameplayTagAssetInterface) first, then falls back to ComponentTags (FName).
     * @return UStaticMeshComponent* if found, otherwise nullptr.
     */
	UStaticMeshComponent* FindScavengeMeshComponent() const;

	/** @brief A mesh tagged ScavengeMeshOverrideTag replaces the scavenge mesh the Blueprint set. */
	void PostInit_ApplyScavengeMeshOverride();

	/**
	  * @brief Extract socket names containing "scav" (case-insensitive) from a mesh component.
	  * 
	  * Finds all socket names on the mesh asset that contain the substring "scav"
	  * regardless of casing or position within the name.
	  * 
	  * @param InMeshComponent Mesh component whose sockets to inspect.
	  * @param OutSocketNames Populated with matching socket names.
	  */
	void ExtractScavengeSocketNames(
		const UStaticMeshComponent& InMeshComponent,
		TArray<FName>& OutSocketNames) const;

	const float RewardWidgetHeightOffset = 400.f;

	/**
     * @brief Validates M_MeshComp and logs once if invalid.
     * @param InContext Call-site (for precise diagnostics).
     * @return true if valid; false if null/invalid (and reports).
     */
	bool GetIsValidMeshComp(const FString& InContext) const;
	// --------------------------
	// ----END Scavenge Mesh ----
	// --------------------------
	void BeginPlay_LoadSoundSettings();
	void BeginPlay_RegisterWithMapObjectFilters();
	void PlayRewardSound() const;

	UPROPERTY(Transient)
	FScavengeRewardSound M_ScavRewardSoundSettings;

	bool bM_DestroyedByScavenging = false;

	bool bM_HasBroadcastScavengedOrDestroyed = false;
};
