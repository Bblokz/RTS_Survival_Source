// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "InfoTakeoverTypes.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponShellType/WeaponShellType.h"

#include "InfoTakeoverSettings.generated.h"

class UDataTable;
class UTexture2D;
class UW_CameraControlsTakeover;
class UW_CoverTakeover;
class UW_NomadicConversionTakeover;
class UW_BxpPackUpTakeover;
class UW_SpacedArmourTakeover;
class UW_VulturesAtTakeover;
class UW_RattleFeedTakeover;
class UW_WespeBarrageTakeover;
class UW_DigInTakeover;
class UW_DirectionFindingTakeover;
class UW_CapturableBunkersTakeover;
class UW_RepairTakeover;
class UW_WallBreachTakeover;
class UW_AdrenalineShotTakeover;
class UW_CapturingTrucksTakeover;
class UW_DocumentTakeover;
class UW_VehicleInfoTakeover;

/**
 * @brief Project Settings > Game > Info Takeovers: which widget Blueprint and which prefab library the mission nodes
 * use. Defaults point at GameUI/InfoTakeover, so nothing has to be set for the shipped assets.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Info Takeovers"))
class RTS_SURVIVAL_API UInfoTakeoverSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UInfoTakeoverSettings();

	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	static const UInfoTakeoverSettings* Get() { return GetDefault<UInfoTakeoverSettings>(); }

	// WBP_VehicleInfoTakeover: the Blueprint child that carries the style.
	UPROPERTY(EditAnywhere, Config, Category = "Vehicles")
	TSoftClassPtr<UW_VehicleInfoTakeover> VehicleTakeoverWidgetClass;

	// DT_VehicleInfoTakeovers: one row (FVehicleInfoTakeoverEntry) per prefab, picked by row name in the mission node.
	UPROPERTY(EditAnywhere, Config, Category = "Vehicles",
		meta = (RequiredAssetDataTags = "RowStructure=/Script/RTS_Survival.VehicleInfoTakeoverEntry"))
	TSoftObjectPtr<UDataTable> VehicleLibrary;

	// DT_SquadInfoTakeovers: one row (FSquadInfoTakeoverEntry) per prefab, picked by row name in the mission node. Squads
	// open in the vehicle widget class above, so both share one style.
	UPROPERTY(EditAnywhere, Config, Category = "Squads",
		meta = (RequiredAssetDataTags = "RowStructure=/Script/RTS_Survival.SquadInfoTakeoverEntry"))
	TSoftObjectPtr<UDataTable> SquadLibrary;

	// The loaded shell's icon beside each weapon in the unit intel panel; the same pictures the weapon bar's ammo icon
	// shows (BP_W_WeaponItem). A shell without an entry shows only its calibre.
	UPROPERTY(EditAnywhere, Config, Category = "Vehicles")
	TMap<EWeaponShellType, TSoftObjectPtr<UTexture2D>> ShellIcons;

	// WBP_CameraControlsTakeover: the Blueprint child that carries the style and the animated illustrations.
	UPROPERTY(EditAnywhere, Config, Category = "Tutorials")
	TSoftClassPtr<UW_CameraControlsTakeover> CameraControlsTakeoverWidgetClass;

	// WBP_CoverTakeover: the Blueprint child that carries the style for the cover field manual.
	UPROPERTY(EditAnywhere, Config, Category = "Tutorials")
	TSoftClassPtr<UW_CoverTakeover> CoverTakeoverWidgetClass;

	// WBP_SpacedArmourTakeover: the Blueprint child that carries the style for the spaced armour field manual.
	UPROPERTY(EditAnywhere, Config, Category = "Tutorials")
	TSoftClassPtr<UW_SpacedArmourTakeover> SpacedArmourTakeoverWidgetClass;

	// WBP_NomadicConversionTakeover: the Blueprint child that carries the style for the nomadic conversion field manual.
	UPROPERTY(EditAnywhere, Config, Category = "Tutorials")
	TSoftClassPtr<UW_NomadicConversionTakeover> NomadicConversionTakeoverWidgetClass;

	// WBP_BxpPackUpTakeover: the Blueprint child that carries the style for the building expansion pack-up field manual.
	UPROPERTY(EditAnywhere, Config, Category = "Tutorials")
	TSoftClassPtr<UW_BxpPackUpTakeover> BxpPackUpTakeoverWidgetClass;

	// WBP_VulturesAtTakeover: the Blueprint child that carries the style for the Vultures AT stick grenade field manual.
	UPROPERTY(EditAnywhere, Config, Category = "Tutorials")
	TSoftClassPtr<UW_VulturesAtTakeover> VulturesAtTakeoverWidgetClass;

	// WBP_RattleFeedTakeover: the Blueprint child that carries the style for the Rattle-Feed field manual.
	UPROPERTY(EditAnywhere, Config, Category = "Tutorials")
	TSoftClassPtr<UW_RattleFeedTakeover> RattleFeedTakeoverWidgetClass;

	// WBP_WespeBarrageTakeover: the Blueprint child that carries the style for the Wespe Barrage field manual.
	UPROPERTY(EditAnywhere, Config, Category = "Tutorials")
	TSoftClassPtr<UW_WespeBarrageTakeover> WespeBarrageTakeoverWidgetClass;

	// WBP_DigInTakeover: the Blueprint child that carries the style for the Dig In field manual.
	UPROPERTY(EditAnywhere, Config, Category = "Tutorials")
	TSoftClassPtr<UW_DigInTakeover> DigInTakeoverWidgetClass;

	// WBP_WallBreachTakeover: the Blueprint child that carries the style for the Wall Breach field manual.
	UPROPERTY(EditAnywhere, Config, Category = "Tutorials")
	TSoftClassPtr<UW_WallBreachTakeover> WallBreachTakeoverWidgetClass;

	// WBP_AdrenalineShotTakeover: the Blueprint child that carries the style for the Adrenaline Shot field manual.
	UPROPERTY(EditAnywhere, Config, Category = "Tutorials")
	TSoftClassPtr<UW_AdrenalineShotTakeover> AdrenalineShotTakeoverWidgetClass;

	// WBP_CapturingTrucksTakeover: the Blueprint child that carries the style for the capturing trucks field manual.
	UPROPERTY(EditAnywhere, Config, Category = "Tutorials")
	TSoftClassPtr<UW_CapturingTrucksTakeover> CapturingTrucksTakeoverWidgetClass;

	// WBP_DirectionFindingTakeover: the Blueprint child that carries the style for the Direction Finding field manual.
	UPROPERTY(EditAnywhere, Config, Category = "Tutorials")
	TSoftClassPtr<UW_DirectionFindingTakeover> DirectionFindingTakeoverWidgetClass;

	// WBP_CapturableBunkersTakeover: the Blueprint child that carries the style for the Capturable Bunkers field manual.
	UPROPERTY(EditAnywhere, Config, Category = "Tutorials")
	TSoftClassPtr<UW_CapturableBunkersTakeover> CapturableBunkersTakeoverWidgetClass;

	// WBP_RepairTakeover: the Blueprint child that carries the style for the Repair field manual.
	UPROPERTY(EditAnywhere, Config, Category = "Tutorials")
	TSoftClassPtr<UW_RepairTakeover> RepairTakeoverWidgetClass;

	// WBP_DocumentTakeover: the Blueprint child that carries the style for captured documents (the Ore manifest).
	UPROPERTY(EditAnywhere, Config, Category = "Documents")
	TSoftClassPtr<UW_DocumentTakeover> DocumentTakeoverWidgetClass;

	// The square picture a field manual's archive entry and pop-up show (GameUI/InfoTakeover/ArchiveThumbs, built by
	// Tools/InfoTakeover/ArchiveThumbs). The takeovers' own pictures are 16:9 renders, flipbooks or animated widgets
	// that the archive's square slot cannot show. Unit intel archives its portrait and needs no entry here.
	UPROPERTY(EditAnywhere, Config, Category = "Archive")
	TMap<EInfoTakeoverKind, TSoftObjectPtr<UTexture2D>> ArchivePictures;

	// Shown by any custom archive entry that brings no picture (lore sheets added by missions), so the archive
	// widgets never keep their designer default.
	UPROPERTY(EditAnywhere, Config, Category = "Archive")
	TSoftObjectPtr<UTexture2D> ArchiveFallbackPicture;

	/** @return The archive picture of Kind, loaded; null when the kind has none (unit intel) or it is missing. */
	UTexture2D* LoadArchivePicture(const EInfoTakeoverKind Kind) const;

	/** @return The picture for custom archive entries without one, loaded; null when it is missing. */
	UTexture2D* LoadArchiveFallbackPicture() const;

private:
	void SetupDefaultShellIcons();
	void SetupDefaultArchivePictures();
};
