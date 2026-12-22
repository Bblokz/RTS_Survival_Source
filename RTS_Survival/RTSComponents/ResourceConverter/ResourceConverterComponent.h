// Copyright (C) Bas Blokzijl

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundConcurrency.h"

#include "RTS_Survival/GameUI/Pooled_AnimatedVerticalText/RTSVerticalAnimatedText/RTSVerticalAnimatedText.h"
#include "ResourceConverterComponent.generated.h"

struct FUnitAbilityEntry;
enum class EAbilityID : uint8;
class URTSComponent;
class UPlayerResourceManager;
class UAnimatedTextWidgetPoolManager;
class UAudioComponent;
class ABuildingExpansion;
class UW_HealthBar;

/**
 * @brief Container for vertical text layout/styling to use with the pooled system.
 */
USTRUCT(BlueprintType)
struct FResourceVerticalTextLayout
{
	GENERATED_BODY()

	/** When true the text will auto-wrap at InWrapAt (set by the component). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Animated Text")
	bool bAutoWrap = true;

	/** Width in px when auto-wrap is enabled. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Animated Text")
	float InWrapAt = 320.f;

	/** Text justification for the rich text. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Animated Text")
	TEnumAsByte<ETextJustify::Type> InJustification = ETextJustify::Center;

	/** Animation timings and vertical motion. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Animated Text")
	FRTSVerticalAnimTextSettings InSettings;

	/** Offset added to Owner->GetActorLocation() for the text spawn point. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Animated Text")
	FVector TextOffset = FVector(0.f, 0.f, 120.f);
};

/**
 * @brief Tick settings and deltas for resource conversion.
 */
USTRUCT(BlueprintType)
struct FRTSResourceTickSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Resource Tick")
	bool bStartEnabled = false;
	/** Interval in seconds between conversion ticks. Must be > 0. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Resource Tick")
	float TickRate = 1.0f;

	/**
	 * Resource type → delta per tick (negative = cost; positive = gain).
	 * Only the first 1–2 entries will be used for vertical text display.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Resource Tick")
	TMap<ERTSResourceType, int32> ResourceDeltas;
};

/**
 * @brief Aggregate settings for the converter.
 */
USTRUCT(BlueprintType)
struct FResourceConverterSettings
{
	GENERATED_BODY()

	/** Vertical text layout used when a tick succeeds. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Resource Converter")
	FResourceVerticalTextLayout VerticalText;

	/** Tick rate + resource deltas. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Resource Converter")
	FRTSResourceTickSettings Tick;

	/** Optional: sound played when a tick succeeds. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Resource Converter|Audio")
	TObjectPtr<USoundBase> OnTickSound = nullptr;

	/** Optional attenuation. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Resource Converter|Audio")
	TObjectPtr<USoundAttenuation> OnTickAttenuation = nullptr;

	/** Optional concurrency. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Resource Converter|Audio")
	TObjectPtr<USoundConcurrency> OnTickConcurrency = nullptr;

};


/**
 * @brief State of the conversion progress bar a UResourceConverterComponent drives on its owner's health widget.
 */
USTRUCT()
struct FResourceConverterProgressBarState
{
	GENERATED_BODY()

	// Only runs while conversion runs; refreshes the bar fill from the conversion timer's elapsed time.
	FTimerHandle RefreshTimerHandle;

	// The owner's health widget; resolved lazily as the health component may create it after InitResourceConverter.
	UPROPERTY()
	TWeakObjectPtr<UW_HealthBar> HealthWidget;

	// Whether the bar is currently shown on HealthWidget (avoids re-setting visibility every refresh).
	bool bIsShown = false;

	bool bHasReportedMissingBar = false;
};

/**
 * @brief Converts player resources at a fixed interval, optionally showing vertical resource text and playing a sound.
 * The component does not tick; it manages its own timer for conversion.
 * @note InitResourceConverter: call in Blueprint once to configure & start.
 * @note SetResourceConversionEnabled: runtime toggle to pause/resume conversion without destroying state.
 */
UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent), BlueprintType)
class UResourceConverterComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UResourceConverterComponent();


	/**
	 * @brief Initialize the component and start the timer-driven resource conversion.
	 * @param InSettings All converter settings (tick rate, resource map, optional audio, vertical text).
	 */
	UFUNCTION(BlueprintCallable, Category="Resource Converter")
	void InitResourceConverter(const FResourceConverterSettings& InSettings);

	/**
	 * @brief Enable/disable resource conversion without tearing down state/timers permanently.
	 * @param bEnabled true to enable conversion; false to pause conversion.
	 * @note Is idempotent.
	 */
	UFUNCTION(BlueprintCallable, Category="Resource Converter")
	void SetResourceConversionEnabled(const bool bEnabled);

	/** Temporarily pauses conversion without changing whether the player requested conversion to be enabled. */
	void SetResourceConversionTemporarilySuspended(const bool bSuspended);

	/** Reconciles conversion abilities after a building expansion initializes its command card. */
	void OnBuildingExpansionAbilitiesInitialized();

	/** Restores persisted conversion intent after a building expansion is assigned to its owner slot. */
	void OnBuildingExpansionOwnerAssigned();

	/** EResourceConversionAbilityType of this converter; converters of one type share a button on their owner's card. */
	inline int32 GetConversionAbilityCustomType() const { return M_ConversionAbilityCustomType; }

	/** @return Whether the player wants this converter running (it may still wait on construction or packing). */
	inline bool GetIsConversionRequested() const { return bM_ConversionRequested; }

	inline bool GetHasBeenInitialized() const { return bM_HasBeenInitialized; }

protected:
	// Unreal component entry points
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	// ======= Private state (grouped for readability) =======

	/** Settings provided via InitResourceConverter. */
	UPROPERTY()
	FResourceConverterSettings M_Settings;

	/** Whether conversion is currently allowed to run. */
	UPROPERTY()
	bool bM_Enabled = false;

	/** Player intent is retained while construction or packing temporarily prevents conversion. */
	UPROPERTY()
	bool bM_ConversionRequested = false;

	UPROPERTY()
	bool bM_TemporarilySuspended = false;

	UPROPERTY()
	bool bM_HasBeenInitialized = false;

	UPROPERTY()
	bool bM_IsOwnedByBuildingExpansion = false;

	// CustomType (EResourceConversionAbilityType) put on the conversion card entries; derived from the deltas in
	// InitResourceConverter so the action UI shows what this converter turns into what.
	int32 M_ConversionAbilityCustomType = 0;

	mutable bool bM_HasReportedInvalidAnimatedTextManager = false;

	/** Our conversion timer handle; we do not use actor ticking. */
	FTimerHandle M_TickTimerHandle;

	// Conversion progress bar on the owner's health widget; shown only while conversion runs.
	UPROPERTY()
	FResourceConverterProgressBarState M_ProgressBarState;

	// --- Cached pointers with validity wrappers (rule 0.5) ---

	// Owner’s RTS component (used to read OwningPlayer).
	UPROPERTY()
	TObjectPtr<URTSComponent> M_RTSComponent = nullptr;

	// Player resource manager (owned elsewhere).
	UPROPERTY()
	TWeakObjectPtr<UPlayerResourceManager> M_PlayerResourceManager;

	// Animated text manager (owned elsewhere).
	UPROPERTY()
	TWeakObjectPtr<UAnimatedTextWidgetPoolManager> M_AnimatedTextManager;

	// Optional persistent audio component created on owner when OnTickSound is configured.
	UPROPERTY()
	TObjectPtr<UAudioComponent> M_OnTickAudioComponent = nullptr;

	// Building expansion owner whose construction lifecycle gates conversion and command-card abilities.
	UPROPERTY()
	TWeakObjectPtr<ABuildingExpansion> M_BuildingExpansion;

	// ======= Helpers / flow =======

	/** Start/refresh the timer from current settings; return false if not possible. */
	bool StartResourceTimer();

	/** Clear the running timer. */
	void StopResourceTimer();

	/** Core tick: attempts to apply deltas; plays VFX/SFX on success. */
	void OnResourceTick();
	void PresentSuccessfulTick() const;
	friend struct FConverterTextPlayer;
	bool bM_HasPreparedGuestFeedback = false;

	/** Shows + refreshes the health widget's conversion bar while conversion runs; hides it otherwise. */
	void UpdateConversionProgressBar();
	void StopConversionProgressBar();
	void StopConversionProgressBarRefreshTimer();
	void OnConversionProgressBarRefresh();
	/** @return Whether the health widget was resolved; unset is expected until the health component creates it. */
	bool GetHasProgressBarHealthWidget() const;
	/** @return 0..1 progress of the running conversion timer towards its next tick. */
	float GetConversionProgress() const;
	/** @return The owner's health widget if it exists and has a conversion progress bar, else null. */
	UW_HealthBar* GetProgressBarHealthWidget();

	void ApplyResourceConversionState();
	bool GetCanRunResourceConversion() const;
	void SetupBuildingExpansionOwner();
	void RestoreOrInitializeBuildingExpansionConversionState();
	void HandleBuildingExpansionConstructed();
	void HandleBuildingExpansionPackingUp();
	void HandleBuildingExpansionPackingCancelled();
	void UpdateBuildingExpansionConversionAbility();
	/** Lets the expansion's owner (a deployed nomadic vehicle) mirror this converter's button on its own card. */
	void NotifyBuildingExpansionOwnerConversionChanged() const;
	void RemoveBuildingExpansionConversionAbilities();
	FUnitAbilityEntry MakeConversionAbilityEntry(const EAbilityID ConversionAbility) const;

	/**
	 * @brief Keeps an entry the card already holds but makes sure it carries this converter's subtype
	 * (an entry may have been added before InitResourceConverter derived it).
	 * @param ConversionAbility Enable or Disable Resource Conversion.
	 * @return Whether the building expansion's card holds the ability.
	 */
	bool EnsureBuildingExpansionAbilityHasConversionType(const EAbilityID ConversionAbility) const;

	// ---- Validity helpers with logging (rule 0.5) ----
	bool GetIsValidRTSComponent() const;
	bool GetIsValidPlayerResourceManager() const;
	bool GetIsValidAnimatedTextManager() const;
	bool GetIsValidOnTickAudioComponent() const;
	bool GetIsValidBuildingExpansion() const;

	// ---- Adapter helpers to your PlayerResourceManager API ----
	/**
	 * @brief Return true if the player has at least Required (absolute positive) amount for a given resource.
	 * Assumption: change this body to match your API names.
	 */
	bool HasEnough(const uint8 Player, const ERTSResourceType Res, const int32 RequiredAbs) const;

	/**
	 * @brief Apply a delta for a single resource. Return true if applied.
	 * Assumption: change this body to match your API names.
	 */
	bool ApplyDelta(const uint8 Player, const ERTSResourceType Res, const int32 Delta) const;

	/**
	 * @brief Apply multiple deltas atomically (all-or-nothing). Default: naive two-phase apply.
	 * If your manager exposes an atomic API, replace this.
	 */
	bool TryApplyAllDeltasAtomic(const uint8 Player, const TMap<ERTSResourceType, int32>& Deltas) const;

	// ---- Animated text / audio helpers ----
	void ShowResourceTextAtOwner(const TMap<ERTSResourceType, int32>& AppliedDeltas) const;
	void PlayTickSoundAtOwner() const;
	void Init_SetupOptionalTickAudioComponent();

	// ---- Small utilities ----
	/** Clamp the map to max 2 entries for UI; logs and truncates deterministically. */
	static void ClampMapForDisplay(TMap<ERTSResourceType, int32>& InOutMap);

	bool Init_SetupResourceAndPoolManagers();

	/**
     * @brief Loads and caches the AnimatedTextWidgetPoolManager from the world subsystem.
     * @return true if successfully set the pointer, false otherwise (error already logged).
     */
    bool GetAnimTextMgrFromWorld();
};
