// Copyright (C) Bas Blokzijl - All rights reserved.

#include "TrenchModificationTypes.h"

namespace TrenchModificationTypesPrivate
{
	// The single MG 42 of the HQ truck: the DShK rig dressed as an MG 42, without a loader.
	const TCHAR* const MG42Turret = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/SKDFZ-7/Turrets/"
		"Ger_BP_EmbTurret_HQ_MG42.Ger_BP_EmbTurret_HQ_MG42_C");
	const TCHAR* const PanzerschreckTurret = TEXT(
		"/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerPits/Turrets/"
		"RTS_BP_EmbTurret_GerPit_Panzerschreck.RTS_BP_EmbTurret_GerPit_Panzerschreck_C");
	// The 8 cm Granatwerfer 34 of the mortar half-track: small enough for the trench floor.
	const TCHAR* const MortarTurret = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_ArmoredCar/Sdkfz251_MortarTW/Turrets/"
		"Ger_EmbTurret_251MortarTW.Ger_EmbTurret_251MortarTW_C");
	const TCHAR* const DShKTurret = TEXT(
		"/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusDShKPit/Turrets/"
		"RTS_BP_EmbTurret_RusDShKPit.RTS_BP_EmbTurret_RusDShKPit_C");

	const TCHAR* const MG42Pillar = TEXT(
		"/Game/RTS_Survival/Blueprints/Environment/Trenches/TrenchPositions/Meshes/"
		"SM_TrenchPosition_GunPost.SM_TrenchPosition_GunPost");
	const TCHAR* const PanzerschreckPillar = TEXT(
		"/Game/RTS_Survival/Blueprints/Environment/Trenches/TrenchPositions/Meshes/"
		"SM_TrenchPosition_Step.SM_TrenchPosition_Step");
	const TCHAR* const MortarPillar = TEXT(
		"/Game/RTS_Survival/Blueprints/Environment/Trenches/TrenchPositions/Meshes/"
		"SM_TrenchPosition_MortarBed.SM_TrenchPosition_MortarBed");
	const TCHAR* const ObservationPillar = TEXT(
		"/Game/RTS_Survival/Blueprints/Environment/Trenches/TrenchPositions/Meshes/"
		"SM_TrenchPosition_ScissorScope.SM_TrenchPosition_ScissorScope");
	const TCHAR* const DShKPillar = TEXT(
		"/Game/RTS_Survival/Blueprints/Environment/Trenches/TrenchPositions/Meshes/"
		"SM_TrenchPosition_GunPost_Sov.SM_TrenchPosition_GunPost_Sov");

	// A machine gunner stands on the duckboard of the gun post's mesh, the gun against his right shoulder. In the
	// gunner's clips the right wrist of a rifleman lies 149 cm above his feet, 19 cm forward and 26 cm right of
	// them: measured by the pose gallery on the German STG and Mauser soldiers and the Soviet armoured Mosin
	// soldier, who are of one build. Each post is as high as brings its gun's grip to his hand, and the barrel
	// clears the bag walls (rim ~128 cm, bags up to ~148 cm above the trench floor). A soldier of a larger model
	// (the scavenger: 158 cm) holds his hands that much above the grip.
	constexpr float DuckboardHeight = 16.0f;
	// The DShK's spade grips lie 110 cm above the rig's origin, 34 cm behind its pivot and 13 cm to each side. The
	// post stays 2 cm under 16 + 149 - 110, so his left hand lies on the receiver and not in it.
	constexpr float DShKHeight = 53.0f;
	constexpr float DShKGunnerDistance = 53.0f;
	constexpr float DShKGunnerSideOffset = 15.0f;
	// The MG 42 of the HQ truck's rig is modelled 1.5 times life size (185 cm long, as long as the DShK the rig was
	// made for). The trench post draws the whole rig at two thirds: a gun of 122 cm, whose butt a soldier seats in
	// his shoulder.
	constexpr float MG42TurretScale = 0.66f;
	// At that size the gun lies 71 cm above the rig's origin, its pistol grip 16 cm and its butt plate 49 cm behind
	// the pivot. The post is as high as brings the grip to the right hand of a rifleman at his sights.
	constexpr float MG42Height = 93.0f;
	// Its gunner stands as a rifleman at his sights: right wrist 31 cm in front of his feet, 24 cm right of them and
	// 141 cm up, his right shoulder over his feet. Here his hand lies on the grip and the butt plate in his shoulder.
	constexpr float MG42GunnerDistance = 52.0f;
	constexpr float MG42GunnerSideOffset = 21.0f;
	// The Panzerschreck's own stand carries the tube at shoulder height; a low step lifts it over the bags. In its
	// pit the gunner stands 30 cm in front of the pivot on the stand's own level, and turns there with the tube: a
	// rifleman on the step holds his hands 11 cm under the tube's line, as the pit's own crew does.
	constexpr float PanzerschreckHeight = 12.0f;
	constexpr float PanzerschreckGunnerDistance = -30.0f;
	// The half-track mortar's mesh hangs ~26 cm above its origin (it stood on the vehicle floor).
	constexpr float MortarHeight = -24.0f;
	// The cover sockets lie 49.5 cm from the centreline, where the post stands: the gunner turns on that circle.
	constexpr float GunnerDistance = 49.5f;
	constexpr float MortarCrewDistance = 62.0f;
	// As far as the barracks' sniper loft sees.
	constexpr float ObservationVisionRadius = 8000.0f;

	// The gunner's clips: a man with the weapon against his right shoulder, his right hand 19 cm in front of his
	// feet, 25 cm right of them and 148 cm up, his left hand further forward. They are copies of the Panzerschreck
	// pit gunner's clips with the root bone back on the origin: a pit clip stands and turns its man in the pit's
	// frame, which sets a squad unit beside his gun and a quarter turn off it. Made by
	// Tools/TrenchModifications/ue_make_trench_operator_clips.py; run it again when a pit clip changes.
	const TCHAR* const GunnerIdle = TEXT(
		"/Game/RTS_Survival/Blueprints/Environment/Trenches/TrenchPositions/Anims/"
		"Anim_TrenchGunner_Idle.Anim_TrenchGunner_Idle");
	const TCHAR* const GunnerFire = TEXT(
		"/Game/RTS_Survival/Blueprints/Environment/Trenches/TrenchPositions/Anims/"
		"Anim_TrenchGunner_Fire.Anim_TrenchGunner_Fire");
	const TCHAR* const GunnerReload = TEXT(
		"/Game/RTS_Survival/Blueprints/Environment/Trenches/TrenchPositions/Anims/"
		"Anim_TrenchGunner_Reload.Anim_TrenchGunner_Reload");
	// The MG 42 gunner's clips: the squad units' own rifleman at his sights, his shot and his reload.
	const TCHAR* const RiflemanAim = TEXT(
		"/Game/RTS_Survival/Blueprints/Squads/SquadUnits/AnimLibrary/StarterAimingAnimations/"
		"Idle_Rifle_Ironsights.Idle_Rifle_Ironsights");
	const TCHAR* const RiflemanFire = TEXT(
		"/Game/RTS_Survival/Blueprints/Squads/SquadUnits/Anims/WeaponMontages/FireRifle/BaseAnim/"
		"Base_Fire_Rifle_Ironsights.Base_Fire_Rifle_Ironsights");
	const TCHAR* const RiflemanReload = TEXT(
		"/Game/RTS_Survival/Blueprints/Squads/SquadUnits/Anims/ReloadAnimations/"
		"Reload_Rifle_Ironsights.Reload_Rifle_Ironsights");
	// Between rounds the mortar man crouches by the tube; the loading clip drops the next round in.
	const TCHAR* const MortarCrewIdle = TEXT(
		"/Game/RTS_Survival/Blueprints/Squads/SquadUnits/Anims/TeamWeaponAnims/Mortar/"
		"AN_Infantry_SpotMortar_Crouched.AN_Infantry_SpotMortar_Crouched");
	const TCHAR* const MortarCrewLoad = TEXT(
		"/Game/RTS_Survival/Blueprints/Squads/SquadUnits/Anims/TeamWeaponAnims/Mortar/"
		"AN_Infantry_LoadMortar.AN_Infantry_LoadMortar");

	TArray<FTrenchModificationDefinition> MakeDefinitions()
	{
		TArray<FTrenchModificationDefinition> Definitions;
		FTrenchModificationDefinition& MG42 = Definitions.AddDefaulted_GetRef();
		MG42.Type = EBuildingExpansionType::BTX_GerTrenchMG42;
		MG42.TurretClassPath = MG42Turret;
		MG42.OperatorIconPath = TEXT("/Game/RTS_Survival/Blueprints/Environment/Trenches/TrenchPositions/UI/T_TrenchOperator_MG42.T_TrenchOperator_MG42");
		MG42.OperatorAnimationPath = RiflemanAim;
		MG42.OperatorFireAnimationPath = RiflemanFire;
		MG42.OperatorReloadAnimationPath = RiflemanReload;
		MG42.PillarMeshPath = MG42Pillar;
		MG42.TurretHeightAboveFloor = MG42Height;
		MG42.TurretScale = MG42TurretScale;
		MG42.OperatorDistance = MG42GunnerDistance;
		MG42.OperatorSideOffset = MG42GunnerSideOffset;
		MG42.OperatorStepHeight = DuckboardHeight;
		MG42.AIWeight = 3;
		MG42.AIBuildingPoints = 1;

		FTrenchModificationDefinition& Panzerschreck = Definitions.AddDefaulted_GetRef();
		Panzerschreck.Type = EBuildingExpansionType::BTX_GerTrenchPanzerschreck;
		Panzerschreck.TurretClassPath = PanzerschreckTurret;
		Panzerschreck.OperatorIconPath = TEXT("/Game/RTS_Survival/Blueprints/Environment/Trenches/TrenchPositions/UI/T_TrenchOperator_Panzerschreck.T_TrenchOperator_Panzerschreck");
		Panzerschreck.OperatorAnimationPath = GunnerIdle;
		Panzerschreck.OperatorFireAnimationPath = GunnerFire;
		Panzerschreck.OperatorReloadAnimationPath = GunnerReload;
		Panzerschreck.PillarMeshPath = PanzerschreckPillar;
		Panzerschreck.TurretHeightAboveFloor = PanzerschreckHeight;
		Panzerschreck.OperatorDistance = PanzerschreckGunnerDistance;
		Panzerschreck.OperatorStepHeight = PanzerschreckHeight;
		Panzerschreck.AIWeight = 1;
		Panzerschreck.AIBuildingPoints = 2;

		FTrenchModificationDefinition& Mortar = Definitions.AddDefaulted_GetRef();
		Mortar.Type = EBuildingExpansionType::BTX_GerTrenchMortar;
		Mortar.TurretClassPath = MortarTurret;
		Mortar.OperatorIconPath = TEXT("/Game/RTS_Survival/Blueprints/Environment/Trenches/TrenchPositions/UI/T_TrenchOperator_Mortar.T_TrenchOperator_Mortar");
		Mortar.OperatorAnimationPath = MortarCrewIdle;
		Mortar.OperatorReloadAnimationPath = MortarCrewLoad;
		Mortar.PillarMeshPath = MortarPillar;
		Mortar.TurretHeightAboveFloor = MortarHeight;
		Mortar.OperatorDistance = MortarCrewDistance;

		FTrenchModificationDefinition& Observation = Definitions.AddDefaulted_GetRef();
		Observation.Type = EBuildingExpansionType::BTX_GerTrenchObservation;
		Observation.OperatorIconPath = TEXT("/Game/RTS_Survival/Blueprints/Environment/Trenches/TrenchPositions/UI/T_TrenchOperator_Observation.T_TrenchOperator_Observation");
		Observation.OperatorAnimationPath = TEXT("/Game/RTS_Survival/Blueprints/Squads/SquadUnits/Anims/TeamWeaponAnims/Howitzer/AN_Infantry_SpotHowitzer_Standing.AN_Infantry_SpotHowitzer_Standing");
		Observation.PillarMeshPath = ObservationPillar;
		Observation.OperatorDistance = GunnerDistance;
		Observation.MannedVisionRadius = ObservationVisionRadius;

		FTrenchModificationDefinition& DShK = Definitions.AddDefaulted_GetRef();
		DShK.Type = EBuildingExpansionType::BTX_RusTrenchDShK;
		DShK.Kit = EFieldTrenchKit::Soviet;
		DShK.TurretClassPath = DShKTurret;
		DShK.OperatorIconPath = TEXT("/Game/RTS_Survival/Blueprints/Environment/Trenches/TrenchPositions/UI/T_TrenchOperator_DShK.T_TrenchOperator_DShK");
		DShK.OperatorAnimationPath = GunnerIdle;
		DShK.OperatorFireAnimationPath = GunnerFire;
		DShK.OperatorReloadAnimationPath = GunnerReload;
		DShK.PillarMeshPath = DShKPillar;
		DShK.TurretHeightAboveFloor = DShKHeight;
		DShK.OperatorDistance = DShKGunnerDistance;
		DShK.OperatorSideOffset = DShKGunnerSideOffset;
		DShK.OperatorStepHeight = DuckboardHeight;
		DShK.AIWeight = 1;
		DShK.AIBuildingPoints = 1;
		return Definitions;
	}

	const TArray<FTrenchModificationDefinition>& GetDefinitions()
	{
		static const TArray<FTrenchModificationDefinition> Definitions = MakeDefinitions();
		return Definitions;
	}
}

const FTrenchModificationDefinition* TrenchModifications::FindDefinition(const EBuildingExpansionType Type)
{
	for (const FTrenchModificationDefinition& Definition : TrenchModificationTypesPrivate::GetDefinitions())
	{
		if (Definition.Type == Type)
		{
			return &Definition;
		}
	}
	return nullptr;
}

TArray<const FTrenchModificationDefinition*> TrenchModifications::GetAIDefinitionsOfKit(const EFieldTrenchKit Kit)
{
	TArray<const FTrenchModificationDefinition*> KitDefinitions;
	for (const FTrenchModificationDefinition& Definition : TrenchModificationTypesPrivate::GetDefinitions())
	{
		if (Definition.Kit == Kit && Definition.AIWeight > 0)
		{
			KitDefinitions.Add(&Definition);
		}
	}
	return KitDefinitions;
}

const TArray<EBuildingExpansionType>& TrenchModifications::GetPlayerTypes()
{
	static const TArray<EBuildingExpansionType> PlayerTypes = {
		EBuildingExpansionType::BTX_GerTrenchMG42,
		EBuildingExpansionType::BTX_GerTrenchPanzerschreck,
		EBuildingExpansionType::BTX_GerTrenchMortar,
		EBuildingExpansionType::BTX_GerTrenchObservation,
	};
	return PlayerTypes;
}

FText TrenchModifications::GetRefusalText(const ETrenchModificationRefusal Refusal)
{
	switch (Refusal)
	{
	case ETrenchModificationRefusal::None:
		return FText::GetEmpty();
	case ETrenchModificationRefusal::NoTrenchPiece:
		return FText::FromString(TEXT("Place on a trench piece"));
	case ETrenchModificationRefusal::PieceNotBuilt:
		return FText::FromString(TEXT("Trench piece is not dug yet"));
	case ETrenchModificationRefusal::PieceTakesNoPosition:
		return FText::FromString(TEXT("No room on this piece"));
	case ETrenchModificationRefusal::PieceAlreadyHasPosition:
		return FText::FromString(TEXT("Piece already has a position"));
	case ETrenchModificationRefusal::NotOwnTrench:
		return FText::FromString(TEXT("Not your trench"));
	case ETrenchModificationRefusal::TooCloseToPosition:
		return FText::FromString(TEXT("Too close to another position"));
	}
	return FText::GetEmpty();
}
