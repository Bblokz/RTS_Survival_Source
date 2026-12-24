// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "Styling/SlateColor.h"
#include "Blueprint/UserWidget.h"
#include "HealthBarSettings/HealthBarVisibilitySettings.h"
#include "Healthbar_TargetTypeIconState/TargetTypeIconState.h"
#include "RTS_Survival/GameUI/Healthbar/HealthBarSettings/HealthBarSettings.h"
#include "RTS_Survival/Units/Squads/SquadControllerHpComp/SquadWeaponIcons/SquadWeaponIconSettings/SquadWeaponIconSettings.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/VehicleModules/VehicleModuleBalance.h"

#include "W_HealthBar.generated.h"

class FRTSMatchSlots;
struct FMatchBarColors;
enum class EWeaponShellType : uint8;
class UProgressBar;
class UTextBlock;
class UImage;
class UHealthComponent;
class UWidgetAnimation;

USTRUCT()
struct FBarState
{
	GENERATED_BODY()
	// between 0 and 1 for progress bar
	// Set to latest value.
	float M_CurrentPercentage = 1;

	// Time when the last damage to the bar occured.
	double M_WorldTimeAtDamageTaken = 0.0f;
};
/**
 * @brief Damage is applied to the healthbar directly with the exception of the Fire Damage;
 * fire damage is applied to the threshold bar which fills when damage builds up; once this bar is full
 * the unit is overheated and takes fire damage.
 */
UCLASS()
class UW_HealthBar : public UUserWidget
{
	GENERATED_BODY()

public:
	// Supposed to be called by owning health component that will propagate health update on upgrades or begin play.
	void OnDamaged(const float NewPercentage);
	// The new percentage to fill the armor_fire_threshold bar.
	void OnFireDamage(const float NewPercentage);
	// On recovery tick of fire threshold; value in threshold bar decreases.
	void OnFireRecovery(const float NewPercentage);
	// To set the amount of slices on the bar.
	void UpdateMaxHealth(const float MaxHealth) const;
	void UpdateMaxFireThreshold (const float MaxFireThreshold) const;

	void UpdateRankIcon(const int32 NewRankLevel,
	                         const EVeterancyIconSet VeterancyIconSet);
	// Null on health bars without a rank icon.
	UImage* GetRankIconImage() const { return M_RankIconImage; }

	// For squad units, gets the icon from settings and loads it in blueprints.
        void UpdateSquadWeaponIcon(const FSquadWeaponIconDisplaySettings& NewWeaponIconSettings);
	
	void SetupUnitName(const FString& UnitName);
	/** @return The health component this bar shows; null before the bar is initialised. */
	UHealthComponent* GetOwningHealthComponent() const { return M_OwningHealthComponent.Get(); }

	void SetSettingsFromHealthComponent(UHealthComponent* OwningHealthComp,
	                                    const FHealthBarCustomization& CustomizationSettings, const
	                                    int8 OwningPlayer);

	// Makes the target type icon invisible if not set.
	void ChangeTargetTypeIcon(const ETargetTypeIcon Icon, const int32 OwningPlayer);

	// ---- Vehicle module icons; operations are entered through the owning health component only ----

	/** @return The reusable icon image of a module type (indexed by EVehicleModuleTypes), or null. */
	UImage* GetCachedModuleIconImage(int32 ModuleTypeIndex) const;

	/** @brief Keeps a detached icon image alive for reuse during this widget's lifetime. */
	void CacheModuleIconImage(int32 ModuleTypeIndex, UImage* ModuleIconImage);

	/** @brief Drops cached icon images on widget replacement or owner EndPlay. */
	void ReleaseModuleIconImages();

	// ---- Resource conversion progress; driven by the owner's UResourceConverterComponent ----

	/** @return Whether this widget blueprint has the optional ConversionProgressBar. */
	bool GetHasConversionProgressBar() const;

	/** @brief Shows or collapses the conversion progress bar; no-op when the widget has none. */
	void SetConversionProgressVisible(const bool bVisible) const;

	/** @brief Fills the conversion progress bar (0..1) towards the next conversion. */
	void SetConversionProgress(const float NewPercentage) const;

	// ---- Action progress (e.g. a harvester being unloaded); driven by the owner's component ----

	/** @return Whether this widget blueprint has the optional ActionProgressBar. */
	bool GetHasActionProgressBar() const;

	/** @brief Shows or collapses the action progress bar; no-op when the widget has none. */
	void SetActionProgressVisible(const bool bVisible) const;

	/** @brief Fills the action progress bar (0..1). */
	void SetActionProgress(const float NewPercentage) const;

	// ---- Full resource drop-off; driven by the owner's UResourceDropOff ----

	/**
	 * @brief Shows or hides the red "Drop-Off Capacity Full!" line under the bar. The text block is built on first use,
	 * so widget Blueprints need no change and bars of units without a drop-off never get one.
	 */
	void SetDropOffFullTextVisible(const bool bVisible);
	bool GetIsDropOffFullTextVisible() const;

#if RTS_WITH_MAP_TESTS
	/** @brief Compare rendered inputs against the unit rather than a remembered owner.
	 * @param Slots Current viewer and palette.
	 * @param Owner Live unit owner.
	 * @return True when the material, tint, name and target icon agree.
	 */
	bool MatchesBarPresentation(const FRTSMatchSlots& Slots, int32 Owner) const;
#endif

protected:
	/** @brief Keep the seat counter and name readable through captures.
	 * @param NameColor Resolved text foreground.
	 * @param bUseAuthoredLabels Restore the viewer's original rich-text styling.
	 */
	virtual void ApplyMatchLabelColor(const FSlateColor& NameColor, const bool bUseAuthoredLabels);
#if RTS_WITH_MAP_TESTS
	/** @brief Include subclass labels in the material readback check.
	 * @param NameColor Expected foreground.
	 * @param bUseAuthoredLabels Whether the original rich-text run should be active.
	 * @return True when each present label uses its expected style.
	 */
	virtual bool MatchesLabelColor(const FSlateColor& NameColor, const bool bUseAuthoredLabels) const;
#endif
	// Hides the rankicon immediatly if set.
	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void InitRTSHealthBar(
		UWidgetAnimation* DamageAnimation, UMaterialInstanceDynamic* DMIHealthBar,
		UMaterialInstanceDynamic* DMIDamagePoint,
		FDamagePointDynamicMaterialParameter PointDamageParameters,
		FHealthBarDynamicMaterialParameter HealthBarParameters, FHealthBarDMIColorParameter HealthBarColorParameters, UMaterialInstanceDynamic
		* DMIFireThresholdBar, UImage* TargetTypeIconImage, UImage* RankIconImage
	);

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure)
	inline float GetCurrentPercentage() const
	{
		return M_HealthBar_State.M_CurrentPercentage;
	}

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure)
	inline FString GetUnitName() const
	{
		return M_UnitName;
	}

        // If asset is null hide the weapon icon.
        UFUNCTION(BlueprintImplementableEvent, Category="SquadWeapon")
        void BP_UpdateSquadWeaponIcon(const FSquadWeaponIconDisplaySettings& NewWeaponIconSettings);

	UPROPERTY(meta = (BindWidget), BlueprintReadOnly)
	TObjectPtr<UImage> M_HealthBarImage = nullptr;
	
	UPROPERTY(meta = (BindWidget), BlueprintReadOnly)
	TObjectPtr<UImage> M_FireThresholdBarImage = nullptr;

	// Optional: only health bars of resource converters need it; collapsed until conversion runs.
	UPROPERTY(meta = (BindWidgetOptional), BlueprintReadOnly)
	TObjectPtr<UProgressBar> ConversionProgressBar = nullptr;

	// Optional: progress of a timed action the unit cannot leave (harvesters: W_BpHealthBar_Harvester shows the crane
	// unload). Collapsed by default; only the owner's component shows it.
	UPROPERTY(meta = (BindWidgetOptional), BlueprintReadOnly)
	TObjectPtr<UProgressBar> ActionProgressBar = nullptr;

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	TObjectPtr<UTextBlock> M_UnitNameText = nullptr;
	
	virtual void NativeOnInitialized() override;
	UFUNCTION(BlueprintImplementableEvent)
	void BP_UpdateRankIcon(const int32 NewRankLevel, const EVeterancyIconSet VeterancyIconSet);
	

private:
	UPROPERTY()
	UWidgetAnimation* M_DamageAnimation = nullptr;

	
	UPROPERTY()
	FTargetTypeIconState M_TargetTypeIconState;

	UPROPERTY()
	UImage* M_RankIconImage = nullptr;


	FHealthBarCustomization M_CustomizationSettings;
	// Set after adjusting the customization settings depending on the owning player.
	FLinearColor M_CustomHealthBarColor;
	// Preserve the Blueprint's foreground/style reference across hostile ownership.
	TOptional<FSlateColor> M_FriendlyNameColor;
	// Target textures already contain their colours. Retain the authored image tint for either brush.
	TOptional<FLinearColor> M_AuthoredTargetTint;
	friend class FRTSMatchBarHealthChangeTest;
	void ApplyMatchCustomization(int32 Owner);
	void ApplyMatchTint(const FMatchBarColors& Colors);
	void InitializeMatchFraction(const UHealthComponent& Health);
#if RTS_WITH_MAP_TESTS
	/** @brief Catch stale textures even when two seats share a tint.
	 * @param Slots Viewer palette.
	 * @param Owner Unit's current seat.
	 * @return True if the requested icon is displayed correctly or no icon was requested.
	 */
	bool MatchesTargetIcon(const FRTSMatchSlots& Slots, int32 Owner) const;
#endif
	void AdjustCustomizationForPlayer(const int8 OwningPlayer);
	void ApplyCustomization() const;
	const FLinearColor& GetColorGradientForHeath(const float Percentage) const;


	bool GetIsValidDamageAnimation() const;

	void OnDamage_PointDamageAnimation(const float StartHealth, const float TargetHealth);
	void OnDamage_HealthBarAnimation(const float StartHealth, const float TargetHealth) const;
	void OnFireDamage_AnimationIncreaseThresholdBar(const float NewThresholdFill)const;

	void OnHeal_HealthBarAnimation(const float TargetHealth) const;
	void OnHeal_PointDamageAnimation(const float TargetHealth) const;
	void OnFireRecovery_AnimationRecoverThresholdBar(const float CurrentThresholdValue, const float NewThresholdValue) const;

	void UpdateColorForNewPercentage(const float NewPercentage) const;

	// Holds the dynamic material parameters for the point damage animation.
	FDamagePointDynamicMaterialParameter M_PointDamageParameters;

	// Holds the dynamic material parameters for the health bar.
	FHealthBarDynamicMaterialParameter M_HealthBarParameters;

	// Holds the dynamic material parameters for the health bar color.
	FHealthBarDMIColorParameter M_HealthBarColorParameters;

	UPROPERTY()
	UMaterialInstanceDynamic* M_DMI_HealthBar = nullptr;
	FBarState M_HealthBar_State;
	
	UPROPERTY()
	UMaterialInstanceDynamic* M_DMI_FireThresholdBar = nullptr;
	FBarState M_FireThresholdBar_State;

	bool GetIsValidHealthBarDynamicMaterial() const;
	bool GetIsValidFireThresholdBarDynamicMaterial() const;

	UPROPERTY()
	UMaterialInstanceDynamic* M_DMI_DamagePoint = nullptr;

	UPROPERTY()
	TWeakObjectPtr<UHealthComponent> M_OwningHealthComponent = nullptr;

	bool GetIsValidOwningHealthComp() const;
	bool EnsureHealthBarImageIsValid() const;

	// Set by owning health component's reference to the RTS component.
	FString M_UnitName;

	void ReportErrorWithOwner(const FString& Message) const;

	void AddDropOffFullTextIfMissing();

	// Null until the owner's drop-off is full for the first time.
	UPROPERTY()
	TObjectPtr<UTextBlock> M_DropOffFullText = nullptr;

	// One reusable image per module type; GC-visible so detached icons survive until reused or released.
	UPROPERTY()
	TObjectPtr<UImage> M_ModuleIconImages[VehicleModuleBalance::ModuleTypeCount];

};
