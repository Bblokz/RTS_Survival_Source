// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#include "SovietNightOpticsTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/PackageName.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "RTS_Survival/Weapons/InfantryWeapon/FieldKit/NightOpticsUnlockSubsystem.h"
#include "RTS_Survival/Weapons/InfantryWeapon/InfantryWeaponMaster.h"
#include "UObject/UnrealType.h"

DEFINE_LOG_CATEGORY_STATIC(LogSovietNightOpticsTest, Log, All);

struct FSovietNightOpticsLoadout
{
	const TCHAR* SquadPath;
	const TCHAR* WeaponClass;
	const TCHAR* DefaultMesh;
};

namespace SovietNightOpticsTest
{
	constexpr uint8 Human = 1;
	constexpr uint8 Builder = 2;
	constexpr uint8 OtherEnemy = 3;
	constexpr double StartDelay = 2.0;
	constexpr double Timeout = 40.0;
	constexpr double MeshLoadDelay = 2.0;
	constexpr double Spacing = 900.0;
	constexpr double Separation = 6000.0;
	constexpr double TraceHeight = 200000.0;
	const FVector2D Anchor(16796.0, -15808.0);
	const FVector2D BuilderOffset(0.0, Separation);
	const FVector2D OtherOffset(Separation, 0.0);
	constexpr FSovietNightOpticsLoadout Fedorov =
	{
		TEXT("Rus/Rus_Squad_Fedrov"), TEXT("Rus_Weapon_Fedrov_C"), TEXT("SM_Rus_InfWeapon_Fedrov_Avotmat")
	};
	constexpr FSovietNightOpticsLoadout Svt =
	{
		TEXT("Rus/Rus_Squad_SVT"), TEXT("Rus_Weapon_SVT_C"), TEXT("SM_Rus_InfWeapon_SVT-40")
	};
	constexpr FSovietNightOpticsLoadout Sniper =
	{
		TEXT("Rus/Rus_Squad_Mosin"), TEXT("Rus_Weapon_MosinSniper_C"), TEXT("SM_InfWeapon_MosinScope")
	};
	constexpr FSovietNightOpticsLoadout Vultures =
	{
		TEXT("Ger/ArmoryUnlocked/Squad_Ger_HazmatVultures"), TEXT("Ger_Weapon_FG42_C"), TEXT("SM_Ger_InfWeapon_FG42")
	};
	constexpr FSovietNightOpticsLoadout Scavengers =
	{
		TEXT("Ger/EliteInfantry/EliteScavengers/Squad_Ger_EliteScavengers"), TEXT("Ger_Weapon_STG44_C"),
		TEXT("SM_Weapon_MP44")
	};
	constexpr const TCHAR* CenterClass = TEXT("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/"
		"RusBuildings/Rus_Building_ResearchCenter.Rus_Building_ResearchCenter_C");
	constexpr const TCHAR* BeamPath = TEXT("/Game/RTS_Survival/Blueprints/Squads/InfantryWeapons/Russian/"
		"NightOptics/MI_SovietNightBeam.MI_SovietNightBeam");

	FVector GroundAt(const UWorld& World, const FVector2D& Offset)
	{
		const FVector Position(Anchor + Offset, 0.0);
		const FVector Vertical(0.0, 0.0, TraceHeight);
		FHitResult Hit;
		const FCollisionObjectQueryParams Objects(ECC_WorldStatic);
		return World.LineTraceSingleByObjectType(Hit, Position + Vertical, Position - Vertical, Objects)
			       ? Hit.Location : Position;
	}

	// No dedicated Mosin sniper squad asset. Replace only this deferred instance's roster before normal loading.
	bool SetSniperRoster(AActor& Squad)
	{
		const FArrayProperty* Roster = FindFProperty<FArrayProperty>(ASquadController::StaticClass(),
		                                                            TEXT("SquadUnitClasses"));
		UClass* Soldier = LoadClass<ASquadUnit>(nullptr, TEXT("/Game/RTS_Survival/Blueprints/Squads/SquadUnits/"
			"Rus/Rus_Inf_MosinSniper.Rus_Inf_MosinSniper_C"));
		if (Roster == nullptr || not CastField<FSoftClassProperty>(Roster->Inner) || not IsValid(Soldier))
		{
			return false;
		}
		auto* Classes = Roster->ContainerPtrToValuePtr<TArray<TSoftClassPtr<ASquadUnit>>>(&Squad);
		constexpr int32 SniperCount = 2;
		Classes->Init(TSoftClassPtr<ASquadUnit>(Soldier), SniperCount);
		return true;
	}

	bool HasGreenBeam(const AInfantryWeaponMaster& Weapon, const UStaticMesh& Mesh)
	{
		const FName BeamSlot(TEXT("ZeissIRBeam"));
		const int32 Slot = Mesh.GetMaterialIndex(BeamSlot);
		if (Slot == INDEX_NONE)
		{
			return false;
		}
		const TInlineComponentArray<UStaticMeshComponent*> Components(&Weapon);
		for (const UStaticMeshComponent* Component : Components)
		{
			if (not IsValid(Component) || Component->GetStaticMesh() != &Mesh)
			{
				continue;
			}
			const UMaterialInterface* Material = Component->GetMaterial(Slot);
			const UMaterialInstanceDynamic* Dynamic = Cast<UMaterialInstanceDynamic>(Material);
			const UMaterialInterface* Source = IsValid(Dynamic) ? Dynamic->Parent.Get() : Material;
			return IsValid(Source) && Source->GetPathName() == BeamPath;
		}
		return false;
	}

	bool MatchesWeapon(const AInfantryWeaponMaster& Weapon, const FString& ExpectedMesh, const bool bNight)
	{
		const UStaticMesh* Mesh = Weapon.GetWeaponMesh();
		return IsValid(Mesh) && Mesh->GetName() == ExpectedMesh && Weapon.GetHasFieldKitWeaponMesh() == bNight
			&& (not bNight || HasGreenBeam(Weapon, *Mesh));
	}
}

bool USovietNightOpticsTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return IsValid(World) && World->IsGameWorld()
		&& FParse::Param(FCommandLine::Get(), TEXT("SovietNightOpticsValidate"));
}

TStatId USovietNightOpticsTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(USovietNightOpticsTestSubsystem, STATGROUP_Tickables);
}

void USovietNightOpticsTestSubsystem::Check(const bool bSuccess, const FString& Description)
{
	if (bSuccess)
	{
		++M_Passed;
		UE_LOG(LogSovietNightOpticsTest, Display, TEXT("RTS_SOVIET_NIGHT_OPTICS CHECK PASS %s"), *Description);
		return;
	}
	++M_Failed;
	UE_LOG(LogSovietNightOpticsTest, Error, TEXT("RTS_SOVIET_NIGHT_OPTICS CHECK FAIL %s"), *Description);
}

void USovietNightOpticsTestSubsystem::Finish()
{
	M_Phase = ESovietNightOpticsPhase::Finished;
	UE_LOG(LogSovietNightOpticsTest, Display, TEXT("RTS_SOVIET_NIGHT_OPTICS RESULT %s %d/%d"),
	       M_Failed == 0 && M_Passed > 0 ? TEXT("PASS") : TEXT("FAIL"), M_Passed, M_Passed + M_Failed);
	if (APlayerController* Controller = FRTS_Statics::GetRTSController(GetWorld()))
	{
		Controller->ConsoleCommand(TEXT("quit"));
		return;
	}
	FPlatformMisc::RequestExit(false);
}

void USovietNightOpticsTestSubsystem::EnterPhase(const ESovietNightOpticsPhase Phase)
{
	M_Phase = Phase;
	M_ReadySince = 0.0;
	M_PhaseStart = FPlatformTime::Seconds();
}

void USovietNightOpticsTestSubsystem::Tick(const float DeltaTime)
{
	using namespace SovietNightOpticsTest;
	UWorld* World = GetWorld();
	if (M_Phase == ESovietNightOpticsPhase::Finished || not IsValid(World) || not World->HasBegunPlay())
	{
		return;
	}
	if (M_PhaseStart == 0.0)
	{
		EnterPhase(ESovietNightOpticsPhase::Starting);
	}
	const double Now = FPlatformTime::Seconds();
	if (Now - M_PhaseStart > Timeout)
	{
		Check(false, FString::Printf(TEXT("timeout phase=%d"), static_cast<int32>(M_Phase)));
		Finish();
		return;
	}
	ACPPController* Controller = FRTS_Statics::GetRTSController(World);
	if (not IsValid(Controller))
	{
		return;
	}
	if (Controller->GetIsGameOnPause())
	{
		Controller->PauseGame(ERTSPauseGameOptions::ForceUnpause);
	}
	if (M_Phase == ESovietNightOpticsPhase::Starting)
	{
		if (World->GetTimeSeconds() >= StartDelay)
		{
			SpawnInitialSquads();
		}
		return;
	}
	if (not AreSquadsReady())
	{
		M_ReadySince = 0.0;
		return;
	}
	if (M_ReadySince == 0.0)
	{
		M_ReadySince = Now;
	}
	if (Now - M_ReadySince >= MeshLoadDelay)
	{
		CheckSquads();
	}
}

void USovietNightOpticsTestSubsystem::SpawnInitialSquads()
{
	using namespace SovietNightOpticsTest;
	const FVector2D Along(Spacing, 0.0);
	const FVector2D Across(0.0, Spacing);
	SpawnSquad(TEXT("Fedorov"), Fedorov, Builder, BuilderOffset);
	SpawnSquad(TEXT("SVT"), Svt, Builder, BuilderOffset + Along);
	SpawnSquad(TEXT("MosinSniper"), Sniper, Builder, BuilderOffset - Along);
	SpawnSquad(TEXT("Mission"), Fedorov, OtherEnemy, OtherOffset, true);
	SpawnSquad(TEXT("SameOwnerControl"), Fedorov, OtherEnemy, OtherOffset + Across);
	SpawnSquad(TEXT("HumanControl"), Fedorov, Human, FVector2D::ZeroVector);
	SpawnSquad(TEXT("FG42"), Vultures, Human, -Along);
	SpawnSquad(TEXT("StG44"), Scavengers, Human, -Across);
	EnterPhase(ESovietNightOpticsPhase::BeforeConstruction);
}

void USovietNightOpticsTestSubsystem::SpawnSquad(const FString& Label, const FSovietNightOpticsLoadout& Loadout,
                                                const uint8 Player, const FVector2D& Offset, const bool bMissionTarget)
{
	using namespace SovietNightOpticsTest;
	const FString Package = FString(TEXT("/Game/RTS_Survival/Blueprints/Squads/")) + Loadout.SquadPath;
	const FString ClassPath = Package + TEXT(".") + FPackageName::GetShortName(Package) + TEXT("_C");
	UClass* SquadClass = LoadClass<ASquadController>(nullptr, *ClassPath);
	UWorld* World = GetWorld();
	if (not IsValid(World) || not IsValid(SquadClass))
	{
		Check(false, TEXT("load ") + ClassPath);
		return;
	}
	const bool bSniper = &Loadout == &Sniper;
	bool bRosterReady = not bSniper;
	AActor* Actor = FRTSUnitOwnerSpawning::SpawnUnitForPlayer(*World, SquadClass, FTransform(GroundAt(*World, Offset)),
		Player, ESpawnActorCollisionHandlingMethod::AlwaysSpawn, [bSniper, &bRosterReady](AActor& DeferredSquad)
		{
			if (bSniper)
			{
				bRosterReady = SetSniperRoster(DeferredSquad);
			}
		});
	ASquadController* Squad = Cast<ASquadController>(Actor);
	Check(IsValid(Squad) && bRosterReady, TEXT("spawn ") + Label);
	if (not IsValid(Squad) || not bRosterReady)
	{
		return;
	}
	FSovietNightOpticsTestSquad& Entry = M_Squads.AddDefaulted_GetRef();
	Entry.Squad = Squad;
	Entry.Label = Label;
	Entry.Player = Player;
	Entry.RequiredWeapon = FName(Loadout.WeaponClass);
	Entry.DefaultMesh = Loadout.DefaultMesh;
	Entry.bMissionTarget = bMissionTarget;
}

bool USovietNightOpticsTestSubsystem::AreSquadsReady() const
{
	for (const FSovietNightOpticsTestSquad& Entry : M_Squads)
	{
		const ASquadController* Squad = Entry.Squad.Get();
		if (not IsValid(Squad) || not Squad->GetIsSquadFullyLoadedAndInitialized())
		{
			return false;
		}
	}
	return true;
}

void USovietNightOpticsTestSubsystem::CheckSquads()
{
	using namespace SovietNightOpticsTest;
	const UNightOpticsUnlockSubsystem* Unlocks = GetWorld()->GetSubsystem<UNightOpticsUnlockSubsystem>();
	const bool bBuiltOnce = M_Phase != ESovietNightOpticsPhase::BeforeConstruction;
	Check(IsValid(Unlocks) && Unlocks->GetIsPlayerUnlocked(Builder) == bBuiltOnce
		&& not Unlocks->GetIsPlayerUnlocked(Human) && not Unlocks->GetIsPlayerUnlocked(OtherEnemy),
		TEXT("owner unlock state"));
	for (const FSovietNightOpticsTestSquad& Entry : M_Squads)
	{
		CheckSquad(Entry);
	}
	switch (M_Phase)
	{
	case ESovietNightOpticsPhase::BeforeConstruction:
		BuildResearchCenter();
		return;
	case ESovietNightOpticsPhase::AfterConstruction:
		DestroyResearchCenter();
		return;
	case ESovietNightOpticsPhase::AfterDestruction:
		EquipMissionSquad();
		return;
	case ESovietNightOpticsPhase::AfterMissionCall:
		Finish();
		return;
	default:
		return;
	}
}

void USovietNightOpticsTestSubsystem::CheckSquad(const FSovietNightOpticsTestSquad& Entry)
{
	using namespace SovietNightOpticsTest;
	ASquadController* Squad = Entry.Squad.Get();
	const URTSComponent* Owner = IsValid(Squad) ? Squad->GetRTSComponent() : nullptr;
	if (not IsValid(Owner) || Owner->GetOwningPlayer() != Entry.Player)
	{
		Check(false, TEXT("owner ") + Entry.Label);
		return;
	}
	const bool bNight = (Entry.Player == Builder && M_Phase != ESovietNightOpticsPhase::BeforeConstruction)
		|| (Entry.bMissionTarget && M_Phase == ESovietNightOpticsPhase::AfterMissionCall);
	const FString Expected = bNight ? Entry.DefaultMesh + TEXT("_Night") : Entry.DefaultMesh;
	const FString Context = FString::Printf(TEXT("phase=%d %s player=%d"), static_cast<int32>(M_Phase),
	                                        *Entry.Label, Entry.Player);
	Check(UNightOpticsUnlockSubsystem::GetIsNightOpticsUnlockedForSquad(Squad) == bNight, Context + TEXT(" squad unlock"));
	const TArray<ASquadUnit*> Soldiers = Squad->GetSquadUnitsChecked();
	int32 Found = 0;
	for (const ASquadUnit* Soldier : Soldiers)
	{
		const AInfantryWeaponMaster* Weapon = IsValid(Soldier) ? Soldier->GetInfantryWeapon() : nullptr;
		if (not IsValid(Weapon) || Soldier->GetOwningPlayer() != Entry.Player)
		{
			Check(false, Context + TEXT(" soldier owner or weapon"));
			continue;
		}
		if (Weapon->GetClass()->GetFName() != Entry.RequiredWeapon)
		{
			Check(not Weapon->GetHasFieldKitWeaponMesh() && Entry.RequiredWeapon == FName(Scavengers.WeaponClass),
			      Context + TEXT(" other weapon ") + Weapon->GetClass()->GetName());
			continue;
		}
		++Found;
		Check(MatchesWeapon(*Weapon, Expected, bNight), Context + TEXT(" expected=") + Expected
		      + TEXT(" actual=") + GetNameSafe(Weapon->GetWeaponMesh()) + (bNight ? TEXT(" + Soviet beam") : TEXT("")));
	}
	Check(Found > 0, Context + TEXT(" carries ") + Entry.RequiredWeapon.ToString());
}

void USovietNightOpticsTestSubsystem::BuildResearchCenter()
{
	using namespace SovietNightOpticsTest;
	UWorld* World = GetWorld();
	UClass* BuildingClass = LoadClass<ABuildingExpansion>(nullptr, CenterClass);
	if (not IsValid(World) || not IsValid(BuildingClass))
	{
		Check(false, TEXT("load Research Center"));
		Finish();
		return;
	}
	const FVector Location = GroundAt(*World, BuilderOffset + FVector2D(0.0, -Spacing));
	ABuildingExpansion* Center = Cast<ABuildingExpansion>(FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
		*World, BuildingClass, FTransform(Location), Builder));
	const URTSComponent* Owner = IsValid(Center) ? Center->GetRTSComponent() : nullptr;
	if (not IsValid(Owner) || Owner->GetOwningPlayer() != Builder
		|| Center->GetBuildingExpansionType() != EBuildingExpansionType::BTX_RusResearchCenter)
	{
		Check(false, TEXT("spawn BTX_RusResearchCenter for player 2"));
		Finish();
		return;
	}
	M_ResearchCenter = Center;
	// As in the Zeiss test, drive the ownerless expansion lifecycle through the real completion handler.
	Center->StartFieldDefenseConstruction(Location, FRotator::ZeroRotator);
	const UNightOpticsUnlockSubsystem* Unlocks = World->GetSubsystem<UNightOpticsUnlockSubsystem>();
	Check(IsValid(Center) && Center->GetBuildingExpansionStatus() == EBuildingExpansionStatus::BXS_BeingBuild
	      && IsValid(Unlocks) && not Unlocks->GetIsPlayerUnlocked(Builder), TEXT("locked during construction"));
	if (not GetIsValidResearchCenter())
	{
		Check(false, TEXT("lost center during construction"));
		Finish();
		return;
	}
	Center->FinishFieldDefenseConstruction();
	Check(IsValid(Center) && Center->GetBuildingExpansionStatus() == EBuildingExpansionStatus::BXS_Built
	      && IsValid(Unlocks) && Unlocks->GetIsPlayerUnlocked(Builder), TEXT("completed Research Center unlocks owner"));
	SpawnSquad(TEXT("AfterBuild"), Svt, Builder, BuilderOffset + FVector2D(0.0, Spacing));
	EnterPhase(ESovietNightOpticsPhase::AfterConstruction);
}

bool USovietNightOpticsTestSubsystem::GetIsValidResearchCenter() const
{
	if (M_ResearchCenter.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, "M_ResearchCenter",
	                                                           "GetIsValidResearchCenter", this);
	return false;
}

void USovietNightOpticsTestSubsystem::DestroyResearchCenter()
{
	using namespace SovietNightOpticsTest;
	if (not GetIsValidResearchCenter())
	{
		Check(false, TEXT("Research Center missing before destruction"));
		Finish();
		return;
	}
	ABuildingExpansion* Center = M_ResearchCenter.Get();
	Check(Center->Destroy() && not IsValid(Center), TEXT("Research Center destroyed"));
	SpawnSquad(TEXT("AfterLoss"), Fedorov, Builder, BuilderOffset + FVector2D(Spacing, Spacing));
	EnterPhase(ESovietNightOpticsPhase::AfterDestruction);
}

void USovietNightOpticsTestSubsystem::EquipMissionSquad()
{
	const FSovietNightOpticsTestSquad* Target = M_Squads.FindByPredicate([](const FSovietNightOpticsTestSquad& Entry)
	{
		return Entry.bMissionTarget;
	});
	ASquadController* Squad = Target ? Target->Squad.Get() : nullptr;
	Check(IsValid(Squad), TEXT("mission target available"));
	UNightOpticsUnlockSubsystem::UnlockNightOpticsForSquad(Squad);
	EnterPhase(ESovietNightOpticsPhase::AfterMissionCall);
}

#else

bool USovietNightOpticsTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return false;
}

void USovietNightOpticsTestSubsystem::Tick(float DeltaTime)
{
}

TStatId USovietNightOpticsTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(USovietNightOpticsTestSubsystem, STATGROUP_Tickables);
}

#endif
