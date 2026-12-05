// Copyright (C) Bas Blokzijl - All rights reserved.

#include "InfoTakeoverSettings.h"

#include "Engine/DataTable.h"
#include "Engine/Texture2D.h"
#include "W_CameraControlsTakeover.h"
#include "W_CoverTakeover.h"
#include "W_NomadicConversionTakeover.h"
#include "W_BxpPackUpTakeover.h"
#include "W_CapturingTrucksTakeover.h"
#include "W_DocumentTakeover.h"
#include "W_SpacedArmourTakeover.h"
#include "W_VehicleInfoTakeover.h"
#include "W_RattleFeedTakeover.h"
#include "W_WespeBarrageTakeover.h"
#include "W_DigInTakeover.h"
#include "W_DirectionFindingTakeover.h"
#include "W_WallBreachTakeover.h"
#include "W_AdrenalineShotTakeover.h"
#include "W_VulturesAtTakeover.h"
#include "W_RepairTakeover.h"

UInfoTakeoverSettings::UInfoTakeoverSettings()
{
	VehicleTakeoverWidgetClass = TSoftClassPtr<UW_VehicleInfoTakeover>(FSoftObjectPath(TEXT(
		"/Game/RTS_Survival/Blueprints/GameUI/InfoTakeover/WBP_VehicleInfoTakeover.WBP_VehicleInfoTakeover_C")));
	VehicleLibrary = TSoftObjectPtr<UDataTable>(FSoftObjectPath(TEXT(
		"/Game/RTS_Survival/Blueprints/GameUI/InfoTakeover/DT_VehicleInfoTakeovers.DT_VehicleInfoTakeovers")));
	SquadLibrary = TSoftObjectPtr<UDataTable>(FSoftObjectPath(TEXT(
		"/Game/RTS_Survival/Blueprints/GameUI/InfoTakeover/DT_SquadInfoTakeovers.DT_SquadInfoTakeovers")));
	SetupDefaultShellIcons();
	SetupDefaultArchivePictures();
	CameraControlsTakeoverWidgetClass = TSoftClassPtr<UW_CameraControlsTakeover>(FSoftObjectPath(TEXT(
		"/Game/RTS_Survival/Blueprints/GameUI/InfoTakeover/WBP_CameraControlsTakeover.WBP_CameraControlsTakeover_C")));
	CoverTakeoverWidgetClass = TSoftClassPtr<UW_CoverTakeover>(FSoftObjectPath(TEXT(
		"/Game/RTS_Survival/Blueprints/GameUI/InfoTakeover/Cover/WBP_CoverTakeover.WBP_CoverTakeover_C")));
	SpacedArmourTakeoverWidgetClass = TSoftClassPtr<UW_SpacedArmourTakeover>(FSoftObjectPath(TEXT(
		"/Game/RTS_Survival/Blueprints/GameUI/InfoTakeover/SpacedArmour/WBP_SpacedArmourTakeover."
		"WBP_SpacedArmourTakeover_C")));
	NomadicConversionTakeoverWidgetClass = TSoftClassPtr<UW_NomadicConversionTakeover>(FSoftObjectPath(TEXT(
		"/Game/RTS_Survival/Blueprints/GameUI/InfoTakeover/NomadicConversion/WBP_NomadicConversionTakeover."
		"WBP_NomadicConversionTakeover_C")));
	BxpPackUpTakeoverWidgetClass = TSoftClassPtr<UW_BxpPackUpTakeover>(FSoftObjectPath(TEXT(
		"/Game/RTS_Survival/Blueprints/GameUI/InfoTakeover/BxpPackUp/WBP_BxpPackUpTakeover.WBP_BxpPackUpTakeover_C")));
	VulturesAtTakeoverWidgetClass = TSoftClassPtr<UW_VulturesAtTakeover>(FSoftObjectPath(TEXT(
		"/Game/RTS_Survival/Blueprints/GameUI/InfoTakeover/VulturesAt/WBP_VulturesAtTakeover.WBP_VulturesAtTakeover_C")));
	RattleFeedTakeoverWidgetClass = TSoftClassPtr<UW_RattleFeedTakeover>(FSoftObjectPath(TEXT(
		"/Game/RTS_Survival/Blueprints/GameUI/InfoTakeover/RattleFeed/WBP_RattleFeedTakeover.WBP_RattleFeedTakeover_C")));
	WespeBarrageTakeoverWidgetClass = TSoftClassPtr<UW_WespeBarrageTakeover>(FSoftObjectPath(TEXT(
		"/Game/RTS_Survival/Blueprints/GameUI/InfoTakeover/WespeBarrage/WBP_WespeBarrageTakeover.WBP_WespeBarrageTakeover_C")));
	DigInTakeoverWidgetClass = TSoftClassPtr<UW_DigInTakeover>(FSoftObjectPath(TEXT(
		"/Game/RTS_Survival/Blueprints/GameUI/InfoTakeover/DigIn/WBP_DigInTakeover.WBP_DigInTakeover_C")));
	WallBreachTakeoverWidgetClass = TSoftClassPtr<UW_WallBreachTakeover>(FSoftObjectPath(TEXT(
		"/Game/RTS_Survival/Blueprints/GameUI/InfoTakeover/WallBreach/WBP_WallBreachTakeover."
		"WBP_WallBreachTakeover_C")));
	AdrenalineShotTakeoverWidgetClass = TSoftClassPtr<UW_AdrenalineShotTakeover>(FSoftObjectPath(TEXT(
		"/Game/RTS_Survival/Blueprints/GameUI/InfoTakeover/AdrenalineShot/WBP_AdrenalineShotTakeover.WBP_AdrenalineShotTakeover_C")));
	CapturingTrucksTakeoverWidgetClass = TSoftClassPtr<UW_CapturingTrucksTakeover>(FSoftObjectPath(TEXT(
		"/Game/RTS_Survival/Blueprints/GameUI/InfoTakeover/CapturingTrucks/WBP_CapturingTrucksTakeover."
		"WBP_CapturingTrucksTakeover_C")));
	DirectionFindingTakeoverWidgetClass = TSoftClassPtr<UW_DirectionFindingTakeover>(FSoftObjectPath(TEXT(
		"/Game/RTS_Survival/Blueprints/GameUI/InfoTakeover/DirectionFinding/WBP_DirectionFindingTakeover."
		"WBP_DirectionFindingTakeover_C")));
	CapturableBunkersTakeoverWidgetClass = TSoftClassPtr<UW_CapturableBunkersTakeover>(FSoftObjectPath(TEXT(
		"/Game/RTS_Survival/Blueprints/GameUI/InfoTakeover/CapturableBunkers/WBP_CapturableBunkersTakeover."
		"WBP_CapturableBunkersTakeover_C")));
	RepairTakeoverWidgetClass = TSoftClassPtr<UW_RepairTakeover>(FSoftObjectPath(TEXT(
		"/Game/RTS_Survival/Blueprints/GameUI/InfoTakeover/Repair/WBP_RepairTakeover.WBP_RepairTakeover_C")));
	DocumentTakeoverWidgetClass = TSoftClassPtr<UW_DocumentTakeover>(FSoftObjectPath(TEXT(
		"/Game/RTS_Survival/Blueprints/GameUI/InfoTakeover/Document/WBP_DocumentTakeover.WBP_DocumentTakeover_C")));
}

void UInfoTakeoverSettings::SetupDefaultShellIcons()
{
	const auto AddShellIcon = [this](const EWeaponShellType ShellType, const TCHAR* TexturePath)
	{
		ShellIcons.Add(ShellType, TSoftObjectPtr<UTexture2D>(FSoftObjectPath(TexturePath)));
	};
	AddShellIcon(EWeaponShellType::Shell_AP,
	             TEXT("/Game/RTS_Survival/Textures/GameUI/WeaponUI/AmmoIcons/T_WPUI_Ammo_AP.T_WPUI_Ammo_AP"));
	AddShellIcon(EWeaponShellType::Shell_APHE,
	             TEXT("/Game/RTS_Survival/Textures/GameUI/WeaponUI/AmmoIcons/T_WPUI_Ammo_APHE.T_WPUI_Ammo_APHE"));
	AddShellIcon(EWeaponShellType::Shell_APHEBC,
	             TEXT("/Game/RTS_Survival/Textures/GameUI/WeaponUI/AmmoIcons/T_WPUI_Ammo_APHEBC.T_WPUI_Ammo_APHEBC"));
	AddShellIcon(EWeaponShellType::Shell_APCR,
	             TEXT("/Game/RTS_Survival/Textures/GameUI/WeaponUI/AmmoIcons/T_WPUI_Ammo_APCR.T_WPUI_Ammo_APCR"));
	AddShellIcon(EWeaponShellType::Shell_HE,
	             TEXT("/Game/RTS_Survival/Textures/GameUI/WeaponUI/AmmoIcons/T_WPUI_Ammo_HE.T_WPUI_Ammo_HE"));
	AddShellIcon(EWeaponShellType::Shell_HEAT,
	             TEXT("/Game/RTS_Survival/Textures/GameUI/WeaponUI/AmmoIcons/T_Ammo_Heat.T_Ammo_Heat"));
	AddShellIcon(EWeaponShellType::Shell_Fire,
	             TEXT("/Game/RTS_Survival/Textures/GameUI/WeaponUI/AmmoIcons/T_Ammo_Fire.T_Ammo_Fire"));
	AddShellIcon(EWeaponShellType::Shell_Radixite,
	             TEXT("/Game/RTS_Survival/Textures/GameUI/WeaponUI/AmmoIcons/T_Ammo_Radixite.T_Ammo_Radixite"));
	AddShellIcon(EWeaponShellType::Shell_Railgun,
	             TEXT("/Game/RTS_Survival/Textures/GameUI/WeaponUI/AmmoIcons/T_Ammo_Railgun.T_Ammo_Railgun"));
}

namespace InfoTakeoverSettingsPrivate
{
	// T_ArchiveThumb_<Kind> lives here; the InfoTakeover folder is always cooked, so the soft references ship.
	const TCHAR* const ArchiveThumbFolder = TEXT("/Game/RTS_Survival/Blueprints/GameUI/InfoTakeover/ArchiveThumbs/");

	TSoftObjectPtr<UTexture2D> MakeArchiveThumb(const TCHAR* KindName)
	{
		const FString AssetName = FString(TEXT("T_ArchiveThumb_")) + KindName;
		return TSoftObjectPtr<UTexture2D>(FSoftObjectPath(ArchiveThumbFolder + AssetName + TEXT(".") + AssetName));
	}
}

void UInfoTakeoverSettings::SetupDefaultArchivePictures()
{
	using namespace InfoTakeoverSettingsPrivate;
	ArchivePictures.Add(EInfoTakeoverKind::CameraControls, MakeArchiveThumb(TEXT("CameraControls")));
	ArchivePictures.Add(EInfoTakeoverKind::Cover, MakeArchiveThumb(TEXT("Cover")));
	ArchivePictures.Add(EInfoTakeoverKind::SpacedArmour, MakeArchiveThumb(TEXT("SpacedArmour")));
	ArchivePictures.Add(EInfoTakeoverKind::NomadicConversion, MakeArchiveThumb(TEXT("NomadicConversion")));
	ArchivePictures.Add(EInfoTakeoverKind::BxpPackUp, MakeArchiveThumb(TEXT("BxpPackUp")));
	ArchivePictures.Add(EInfoTakeoverKind::VulturesAt, MakeArchiveThumb(TEXT("VulturesAt")));
	ArchivePictures.Add(EInfoTakeoverKind::RattleFeed, MakeArchiveThumb(TEXT("RattleFeed")));
	ArchivePictures.Add(EInfoTakeoverKind::AdrenalineShot, MakeArchiveThumb(TEXT("AdrenalineShot")));
	ArchivePictures.Add(EInfoTakeoverKind::WespeBarrage, MakeArchiveThumb(TEXT("WespeBarrage")));
	ArchivePictures.Add(EInfoTakeoverKind::DigIn, MakeArchiveThumb(TEXT("DigIn")));
	ArchivePictures.Add(EInfoTakeoverKind::WallBreach, MakeArchiveThumb(TEXT("WallBreach")));
	ArchivePictures.Add(EInfoTakeoverKind::CapturingTrucks, MakeArchiveThumb(TEXT("CapturingTrucks")));
	ArchivePictures.Add(EInfoTakeoverKind::DirectionFinding, MakeArchiveThumb(TEXT("DirectionFinding")));
	ArchivePictures.Add(EInfoTakeoverKind::CapturableBunkers, MakeArchiveThumb(TEXT("CapturableBunkers")));
	ArchivePictures.Add(EInfoTakeoverKind::Document, MakeArchiveThumb(TEXT("Document")));
	ArchivePictures.Add(EInfoTakeoverKind::Repair, MakeArchiveThumb(TEXT("Repair")));
	// A captured sheet without readable text fits any lore entry.
	ArchiveFallbackPicture = MakeArchiveThumb(TEXT("Document"));
}

UTexture2D* UInfoTakeoverSettings::LoadArchivePicture(const EInfoTakeoverKind Kind) const
{
	const TSoftObjectPtr<UTexture2D>* const Picture = ArchivePictures.Find(Kind);
	if (Picture == nullptr)
	{
		return nullptr;
	}
	return Picture->LoadSynchronous();
}

UTexture2D* UInfoTakeoverSettings::LoadArchiveFallbackPicture() const
{
	return ArchiveFallbackPicture.LoadSynchronous();
}
