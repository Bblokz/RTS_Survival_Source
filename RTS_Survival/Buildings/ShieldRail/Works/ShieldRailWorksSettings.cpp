// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailWorksSettings.h"

#include "Engine/StaticMesh.h"
#include "NiagaraSystem.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"

namespace ShieldRailWorksSettingsPrivate
{
	template <typename AssetType>
	TSoftObjectPtr<AssetType> Get(const FString& Folder, const FString& Name)
	{
		return TSoftObjectPtr<AssetType>(FSoftObjectPath(FString::Printf(
			TEXT("/Game/RTS_Survival/%s/%s.%s"), *Folder, *Name, *Name)));
	}

	TSoftObjectPtr<UNiagaraSystem> GetSmoke(const TCHAR* Name)
	{
		return Get<UNiagaraSystem>(TEXT("Blueprints/Environment/Warsaw/LivingCity/Atmosphere"), Name);
	}

	/** @param Name As in the names of its assets. */
	FShieldRailWorksDesign MakeDesign(const EBuildingExpansionType Building, const FString& Name, const float WorkSeconds)
	{
		const FString Works = TEXT("Blueprints/Buildings/ShieldRail/Works/");
		FShieldRailWorksDesign Design;
		Design.Building = Building;
		Design.WorkSeconds = WorkSeconds;
		Design.Wreck = Get<UStaticMesh>(Works + Name, TEXT("SM_") + Name + TEXT("_Wreck"));
		Design.IdleSound = Get<USoundBase>(Works + TEXT("Sounds"), TEXT("S_") + Name + TEXT("_Idle_Loop"));
		Design.WorkSound = Get<USoundBase>(Works + TEXT("Sounds"), TEXT("S_") + Name + TEXT("_Work_Loop"));
		Design.StartSound = Get<USoundBase>(Works + TEXT("Sounds"), TEXT("S_") + Name + TEXT("_Start"));
		return Design;
	}

	/** Places as in _AssetSource/ShieldRail/Works/build_gun_works.py. */
	FShieldRailWorksDesign MakeGunWorks()
	{
		FShieldRailWorksDesign Design = MakeDesign(EBuildingExpansionType::BTX_RusRailGunWorks, TEXT("GunWorks"), 24.f);
		Design.SoundPlace = FVector(400.0, -200.0, 200.0);
		const TSoftObjectPtr<UNiagaraSystem> Grey = GetSmoke(TEXT("NS_WAR_ATM_Chimney_Grey"));
		const TSoftObjectPtr<UNiagaraSystem> Steam = GetSmoke(TEXT("NS_WAR_ATM_Steam_Thin"));
		Design.Smokes = {
			{FVector(-875.0, 470.0, 1190.0), Steam, 1.f, false},
			{FVector(-875.0, 235.0, 1330.0), Grey, 0.35f, true},
			{FVector(233.0, -510.0, 605.0), Grey, 0.35f, true},
			{FVector(470.0, -400.0, 640.0), Steam, 1.f, true}
		};
		// The billet and the mouth of the furnace.
		Design.Lights = {
			{FVector(540.0, -400.0, 190.0), FLinearColor(1.f, 0.36f, 0.08f), 9000.f, 520.f, 0.45f},
			{FVector(400.0, -510.0, 140.0), FLinearColor(1.f, 0.36f, 0.08f), 7000.f, 420.f, 0.45f}
		};
		return Design;
	}

	/** Places as in _AssetSource/ShieldRail/Works/build_guards_house.py. */
	FShieldRailWorksDesign MakeGuardsHouse()
	{
		FShieldRailWorksDesign Design =
			MakeDesign(EBuildingExpansionType::BTX_RusRailGuardsHouse, TEXT("GuardsHouse"), 12.f);
		Design.SoundPlace = FVector(100.0, 0.0, 300.0);
		Design.Smokes = {{FVector(-450.0, 80.0, 610.0), GetSmoke(TEXT("NS_WAR_ATM_Steam_Thin")), 0.8f, false}};
		// The core of the engine and the two lamps of the gate.
		Design.Lights = {
			{FVector(-62.0, -534.0, 450.0), FLinearColor(1.f, 0.05f, 0.04f), 12000.f, 650.f, 0.3f},
			{FVector(600.0, -186.0, 200.0), FLinearColor(1.f, 0.7f, 0.36f), 3000.f, 380.f, 1.f},
			{FVector(600.0, 186.0, 200.0), FLinearColor(1.f, 0.7f, 0.36f), 3000.f, 380.f, 1.f}
		};
		return Design;
	}

	/** Places as in Saved/ShieldRailKit/dishdrum/places.json, from _AssetSource/ShieldRail/DishDrum/build_dish_drum.py. */
	FShieldRailWorksDesign MakeDishDrum()
	{
		const FString Drum = TEXT("Blueprints/Buildings/ShieldRail/DishDrum");
		const FString Sounds = Drum + TEXT("/Sounds");
		FShieldRailWorksDesign Design;
		Design.Building = EBuildingExpansionType::BTX_RusResearchCenter;
		Design.WorkSeconds = 12.f;
		Design.bWorksForTrain = true;
		Design.Wreck = Get<UStaticMesh>(Drum, TEXT("SM_DishDrum_Wreck"));
		Design.IdleSound = Get<USoundBase>(Sounds, TEXT("S_DishDrum_Idle_Loop"));
		Design.WorkSound = Get<USoundBase>(Sounds, TEXT("S_DishDrum_Work_Loop"));
		Design.StartSound = Get<USoundBase>(Sounds, TEXT("S_DishDrum_Start"));
		Design.SoundPlace = FVector(1000.0, 150.0, 900.0);
		const TSoftObjectPtr<UNiagaraSystem> Steam = GetSmoke(TEXT("NS_WAR_ATM_Steam_Thin"));
		Design.Smokes = {
			{FVector(-252.0, 713.0, 1590.0), Steam, 0.8f, false},
			{FVector(-252.0, -713.0, 1590.0), Steam, 0.8f, false},
			{FVector(862.0, 713.0, 1590.0), GetSmoke(TEXT("NS_WAR_ATM_Chimney_Grey")), 0.35f, true}
		};
		// Three in the tunnel, and the one under the gantry.
		const FLinearColor Warm(1.f, 0.7f, 0.36f);
		Design.Lights = {
			{FVector(-900.0, 0.0, 600.0), Warm, 5000.f, 650.f, 1.f},
			{FVector(305.0, 0.0, 600.0), Warm, 5000.f, 650.f, 1.f},
			{FVector(1350.0, 0.0, 600.0), Warm, 5000.f, 650.f, 1.f},
			{FVector(1710.0, 0.0, 840.0), Warm, 9000.f, 900.f, 0.f}
		};
		return Design;
	}
}

UShieldRailWorksSettings::UShieldRailWorksSettings()
{
	using namespace ShieldRailWorksSettingsPrivate;
	Designs = {MakeGunWorks(), MakeGuardsHouse(), MakeDishDrum()};
	Attenuation = Get<USoundAttenuation>(TEXT("Sounds/Settings/Attachments"), TEXT("Att_Attachments"));
}

const FShieldRailWorksDesign* UShieldRailWorksSettings::FindDesign(const EBuildingExpansionType Building) const
{
	return Designs.FindByPredicate([Building](const FShieldRailWorksDesign& Design)
	{
		return Design.Building == Building;
	});
}

TArray<FSoftObjectPath> UShieldRailWorksSettings::GetAssets() const
{
	TArray<FSoftObjectPath> Assets = {Attenuation.ToSoftObjectPath()};
	for (const FShieldRailWorksDesign& Design : Designs)
	{
		Assets.Append({
			Design.Wreck.ToSoftObjectPath(), Design.IdleSound.ToSoftObjectPath(), Design.WorkSound.ToSoftObjectPath(),
			Design.StartSound.ToSoftObjectPath()
		});
		for (const FShieldRailWorksSmoke& Smoke : Design.Smokes)
		{
			Assets.AddUnique(Smoke.Effect.ToSoftObjectPath());
		}
	}
	return Assets;
}
