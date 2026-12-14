// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoreMinimal.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/CardSystem/PlayerProfile/PlayerProfileLoader/FRTS_Profile.h"
#include "RTS_Survival/CardSystem/PlayerProfile/SavePlayerProfile/USavePlayerProfile.h"
#include "RTS_Survival/SurvivalMode/Core/SurvivalModeSave.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/DelayedAutoRegister.h"
#include "Modules/ModuleManager.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UObjectIterator.h"
#include "Kismet/GameplayStatics.h"
#include "RTS_Survival/Behaviours/BehaviourComp.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/ArmorCalculation.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/GrenadeComponent/GrenadeAbilityTypes/GrenadeAbilityTypes.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyController.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishEnemyController.h"
#include "RTS_Survival/Game/GameState/CPPGameState.h"
#include "RTS_Survival/UnitData/UnitAbilityEntry.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeapon.h"

IMPLEMENT_MODULE(FDefaultModuleImpl, RTSGCStress)
DEFINE_LOG_CATEGORY_STATIC(LogRTSGCStress, Log, All);

namespace RTSGCStress
{
constexpr int32 DefaultFrameInterval = 10;
constexpr int32 ReportInterval = 20;
int32 FrameInterval = DefaultFrameInterval;
int32 Collections = 0;
int32 Failures = 0;

void Require(const bool bPassed, const FString& Context)
{
	if (bPassed)
	{
		return;
	}
	++Failures;
	UE_LOG(LogRTSGCStress, Error, TEXT("RTS_GC FAIL cycle=%d %s"), Collections, *Context);
}

template<typename TSubtype, typename TLookup>
void TestSubtypes(const EAbilityID Id, TLookup Lookup)
{
	const UEnum* Enum = StaticEnum<TSubtype>();
	const int32 Count = Enum->NumEnums() - (Enum->ContainsExistingMax() ? 1 : 0);
	Require(Count > 0, Enum->GetName());
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const auto Subtype = static_cast<TSubtype>(Enum->GetValueByIndex(Index));
		FUnitAbilityEntry Expected = FAbilityHelpers::CreateAbilityEntryFromId(Id);
		Expected.CustomType = static_cast<int32>(Subtype);
		FUnitAbilityEntry OtherType = Expected;
		OtherType.CustomType = INDEX_NONE;
		FUnitAbilityEntry OtherId = Expected;
		OtherId.AbilityId = EAbilityID::IdMove;
		TArray<FUnitAbilityEntry> Entries = { OtherType, OtherId };
		FUnitAbilityEntry Found;
		const FString Label = Enum->GetName() + TEXT(".") + Enum->GetNameStringByIndex(Index);
		Require(not Lookup(Entries, Subtype, Found), TEXT("false match ") + Label);
		Entries.Add(Expected);
		Require(Lookup(Entries, Subtype, Found) && Found.AbilityId == Id
			&& Found.CustomType == Expected.CustomType, TEXT("missing match ") + Label);
	}
	UE_LOG(LogRTSGCStress, Display, TEXT("RTS_GC subtypes=%s count=%d"), *Enum->GetName(), Count);
}

void TestAbilityLookups()
{
	using namespace FAbilityHelpers;
	TestSubtypes<EBehaviourAbilityType>(EAbilityID::IdApplyBehaviour, GetHasBehaviourAbility);
	TestSubtypes<ETurretSwapAbility>(EAbilityID::IdSwapTurret, GetHasTurretSwapAbility);
	TestSubtypes<EModeAbilityType>(EAbilityID::IdActivateMode, GetHasModeAbility);
	TestSubtypes<EModeAbilityType>(EAbilityID::IdDisableMode, GetHasModeAbility);
	TestSubtypes<EGrenadeAbilityType>(EAbilityID::IdThrowGrenade, [](const auto& Entries, auto Type, auto& Out)
	{
		return GetHasGrenadeAbility(Entries, EAbilityID::IdThrowGrenade, Type, Out);
	});
	TestSubtypes<EAimAbilityType>(EAbilityID::IdAimAbility, [](const auto& Entries, auto Type, auto& Out)
	{
		return GetHasAimAbility(Entries, EAbilityID::IdAimAbility, Type, Out);
	});
	TestSubtypes<EAttachWeaponAbilitySubType>(EAbilityID::IdAttachedWeapon, [](const auto& Entries, auto Type, auto& Out)
	{
		return GetHasAttachedWeaponAbility(Entries, EAbilityID::IdAttachedWeapon, Type, Out);
	});
}

void TestReinforcementCard()
{
	constexpr int32 SlotLimit = DeveloperSettings::GamePlay::ActionUI::MaxAbilitiesForActionUI;
	constexpr int32 ReinforcementSlot = SlotLimit - 1;
	constexpr int32 MetalCost = 25;
	constexpr int32 Cooldown = 11;
	constexpr int32 Subtype = 2;
	constexpr ERTSResourceType Metal = ERTSResourceType::Resource_Metal;

	TStrongObjectPtr<UCommandData> Card(NewObject<UCommandData>());
	FUnitAbilityEntry Original = FAbilityHelpers::CreateAbilityEntryFromId(EAbilityID::IdAimAbility);
	Original.CustomType = Subtype;
	Original.CooldownRemaining = Cooldown;
	Original.Costs.ResourceCosts.Add(Metal, MetalCost);
	Card->SetAbilities({Original});
	const EAbilityID Hidden[] = {Original.AbilityId};
	FAbilitySuppressionHandle Handle = Card->BeginAbilitySuppression(Card.Get(), Hidden);
	Require(not Card->EnsureAbilitySlot(INDEX_NONE) && not Card->EnsureAbilitySlot(SlotLimit),
		TEXT("invalid command slot accepted"));
	Require(Card->EnsureAbilitySlot(ReinforcementSlot), TEXT("command card expansion"));
	Require(Card->AddAbility(EAbilityID::IdReinforceSquad, ReinforcementSlot), TEXT("reinforcement grant"));
	CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS, true);
	const TArray<FUnitAbilityEntry>& Entries = Card->GetAbilities();
	if (Entries.Num() != SlotLimit)
	{
		Require(false, TEXT("unexpected command card size"));
		return;
	}
	Require(Entries[0].AbilityId == EAbilityID::IdNoAbility, TEXT("premature ability reveal"));
	Card->EndAbilitySuppression(Handle);
	Require(Entries[0].AbilityId == Original.AbilityId && Entries[0].CustomType == Subtype
		&& Entries[0].CooldownRemaining == Cooldown && Entries[0].Costs.ResourceCosts.FindRef(Metal) == MetalCost,
		TEXT("reinforcement erased ability metadata"));
	Require(Entries[ReinforcementSlot].AbilityId == EAbilityID::IdReinforceSquad
		&& Card->RemoveAbility(EAbilityID::IdReinforceSquad)
		&& Entries[ReinforcementSlot].AbilityId == EAbilityID::IdNoAbility, TEXT("reinforcement removal"));
	UE_LOG(LogRTSGCStress, Display, TEXT("RTS_GC reinforcement slots=%d"), SlotLimit);
}

void TestAbilityEntries()
{
	const UEnum* Enum = StaticEnum<EAbilityID>();
	TArray<EAbilityID> Ids;
	const int32 Count = Enum->NumEnums() - (Enum->ContainsExistingMax() ? 1 : 0);
	for (int32 Index = 0; Index < Count; ++Index)
	{
		Ids.Add(static_cast<EAbilityID>(Enum->GetValueByIndex(Index)));
	}

	using namespace FAbilityHelpers;
	const TArray<FUnitAbilityEntry> Entries = ConvertAbilityIdsToEntries(Ids);
	Require(Count > 0 && ExtractAbilityIdsFromEntries(Entries) == Ids, TEXT("ability list round trip"));
	for (const EAbilityID Id : Ids)
	{
		FUnitAbilityEntry Replacement = CreateAbilityEntryFromId(Id);
		constexpr int32 Cooldown = 13;
		Replacement.CooldownRemaining = Cooldown;
		const TArray<FUnitAbilityEntry> Swapped = SwapAtIdForNewEntry(Entries, Id, Replacement);
		const int32 Index = Ids.IndexOfByKey(Id);
		Require(Swapped.IsValidIndex(Index) && Entries.IsValidIndex(Index)
			&& Swapped[Index].CooldownRemaining == Cooldown && Entries[Index].CooldownRemaining == 0
			&& ExtractAbilityIdsFromEntries(Swapped) == Ids, Enum->GetNameStringByValue(static_cast<int64>(Id)));
	}
	Ids.Remove(EAbilityID::IdNoAbility);
	Require(ExtractAbilityIdsFromEntries(Entries, true) == Ids, TEXT("ability placeholder filtering"));
	UE_LOG(LogRTSGCStress, Display, TEXT("RTS_GC abilities=%d"), Count);
}

bool IsSaneWeapon(const FWeaponData* Data)
{
	return Data && FMath::IsFinite(Data->Range) && Data->Range >= 0.f
		&& FMath::IsFinite(Data->BaseDamage) && Data->BaseDamage >= 0.f
		&& FMath::IsFinite(Data->ReloadSpeed) && Data->ReloadSpeed >= 0.f;
}

void TestWeaponInstance(const FWeaponData& Data, const FName Name)
{
	constexpr float Upgrade = 2.f;
	constexpr float UndoUpgrade = 1.f / Upgrade;
	TStrongObjectPtr<UWeaponState> Weapon(NewObject<UWeaponState>());
	*Weapon->GetWeaponDataToUpgrade() = Data;
	Weapon->UpgradeWeaponWithRangeMlt(Upgrade);
	Require(Weapon->GetRange() == Data.Range * Upgrade, TEXT("range upgrade ") + Name.ToString());
	Weapon->UpgradeWeaponWithRangeMlt(UndoUpgrade);
	Require(Weapon->GetRange() == Data.Range, TEXT("range restoration ") + Name.ToString());
}

void TestWeapons(ACPPGameState& State)
{
	constexpr int32 Player = 1;
	constexpr int32 Enemy = 2;
	const UEnum* Enum = StaticEnum<EWeaponName>();
	const int32 Count = Enum->NumEnums() - (Enum->ContainsExistingMax() ? 1 : 0);
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const EWeaponName Id = static_cast<EWeaponName>(Enum->GetValueByIndex(Index));
		const FName Name = Global_GetWeaponNameAsFName(Id);
		Require(not Name.IsNone() && Global_GetWeaponNameFromFName(Name) == Id, TEXT("weapon conversion ") + Name.ToString());
		if (Id == EWeaponName::DEFAULT_WEAPON)
		{
			Require(IsSaneWeapon(State.GetDefaultFallBackWeapon()), TEXT("fallback weapon"));
			continue;
		}
		const FWeaponData* FriendlyData = State.GetWeaponDataOfPlayer(Player, Id);
		const FWeaponData* EnemyData = State.GetWeaponDataOfPlayer(Enemy, Id);
		if (not IsSaneWeapon(FriendlyData) || not IsSaneWeapon(EnemyData) || FriendlyData == EnemyData)
		{
			Require(false, FString::Printf(TEXT("weapon data %s player=%s enemy=%s"),
				*Name.ToString(), FriendlyData ? TEXT("present") : TEXT("missing"),
				EnemyData ? TEXT("present") : TEXT("missing")));
			continue;
		}
		Require(FriendlyData->WeaponName == Id && EnemyData->WeaponName == Id, TEXT("catalogue key ") + Name.ToString());
		TestWeaponInstance(*FriendlyData, Name);
		TestWeaponInstance(*EnemyData, Name);
	}
	Require(Count > 1, TEXT("empty weapon catalogue"));
	UE_LOG(LogRTSGCStress, Display, TEXT("RTS_GC weapons=%d"), Count);
}

// Sample the same gameplay properties on both sides of a synchronous collection.
// The closures retain weak references only, so they cannot mask a missing UPROPERTY.
using FChecks = TArray<TFunction<void()>>;

template<typename TActor, typename TRead>
void Capture(UWorld& World, FChecks& Checks, const TCHAR* Category, TRead Read)
{
	int32 Samples = 0;
	for (TActorIterator<TActor> It(&World); It; ++It)
	{
		if (not It->HasActorBegunPlay() || It->IsActorBeingDestroyed())
		{
			continue;
		}
		const TWeakObjectPtr<TActor> WeakActor(*It);
		const auto Before = Read(**It);
		Checks.Emplace([WeakActor, Before, Read, Category]()
		{
			const TActor* Actor = WeakActor.Get();
			if (not Actor || Read(*Actor) != Before)
			{
				Require(false, FString(Category) + TEXT(" changed during GC ") + GetNameSafe(Actor));
			}
		});
		++Samples;
	}
	if (Samples > 0)
	{
		UE_LOG(LogRTSGCStress, Display, TEXT("RTS_GC sample=%s count=%d"), Category, Samples);
	}
}

void CaptureUnits(UWorld& World, FChecks& Checks)
{
	Capture<ATankMaster>(World, Checks, TEXT("vehicle"), [](const ATankMaster& Tank)
	{
		return Tank.GetTankMesh();
	});
	Capture<ASquadUnit>(World, Checks, TEXT("infantry"), [](const ASquadUnit& Soldier)
	{
		return MakeTuple(Soldier.GetInfantryWeapon(), Soldier.GetHasSquadController());
	});
	Capture<ANomadicVehicle>(World, Checks, TEXT("nomadic"), [](const ANomadicVehicle& Truck)
	{
		return MakeTuple(Truck.GetNomadicStatus(), Truck.GetBuildRadiusComp());
	});
	Capture<ATeamWeapon>(World, Checks, TEXT("team"), [](const ATeamWeapon& Team)
	{
		return MakeTuple(Team.GetRequiredOperators(), Team.GetIsAbandoned(), Team.GetDeploymentTime());
	});
	Capture<AEnemyController>(World, Checks, TEXT("enemy"), [](const AEnemyController& AI)
	{
		return MakeTuple(AI.GetControlledPlayer(), AI.GetEnemyFormationController(), AI.GetEnemyStrategicAIComponent());
	});
	Capture<ASkirmishEnemyController>(World, Checks, TEXT("skirmish"), [](const ASkirmishEnemyController& AI)
	{
		return MakeTuple(AI.GetPersonality(), AI.GetBuildFocus(), AI.GetEnemyDirector());
	});
}

void CaptureBehaviours(UWorld& World, FChecks& Checks)
{
	int32 Samples = 0;
	for (TObjectIterator<UBehaviourComp> It; It; ++It)
	{
		if (It->GetWorld() != &World || not It->IsRegistered())
		{
			continue;
		}
		const TWeakObjectPtr<UBehaviourComp> Component(*It);
		const TArray<UBehaviour*> Before = It->GetBehaviours();
		if (Before.IsEmpty())
		{
			continue;
		}
		Samples += Before.Num();
		Checks.Emplace([Component, Before]()
		{
			const UBehaviourComp* Owner = Component.Get();
			Require(Owner && Owner->GetBehaviours() == Before, TEXT("active behaviour list changed during GC"));
		});
	}
	if (Samples > 0)
	{
		UE_LOG(LogRTSGCStress, Display, TEXT("RTS_GC sample=behaviour count=%d"), Samples);
	}
}

void StressWorld(UWorld& World)
{
	FChecks Checks;
	CaptureUnits(World, Checks);
	CaptureBehaviours(World, Checks);
	constexpr float Lifetime = 2.f;
	constexpr float Half = Lifetime / 2.f;
	TStrongObjectPtr<UBehaviour> Kept(NewObject<UBehaviour>());
	TWeakObjectPtr<UBehaviour> Released(NewObject<UBehaviour>());
	const FEnumProperty* Mode = FindFProperty<FEnumProperty>(UBehaviour::StaticClass(), TEXT("BehaviourLifeTime"));
	if (Mode)
	{
		*Mode->ContainerPtrToValuePtr<EBehaviourLifeTime>(Kept.Get()) = EBehaviourLifeTime::Timed;
	}
	Kept->SetLifetimeDuration(Lifetime);
	Kept->AdvanceLifetime(Half);
	Require(Kept->IsTimedBehaviour() && not Kept->HasExpired(), TEXT("timed behaviour setup"));

	CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS, true);
	++Collections;
	Require(not Released.IsValid(), TEXT("unreferenced behaviour survived"));
	if (not IsValid(Kept.Get()))
	{
		Require(false, TEXT("retained behaviour lost"));
		return;
	}
	Require(not Kept->HasExpired(), TEXT("premature behaviour expiry"));
	Kept->AdvanceLifetime(Half);
	Require(Kept->HasExpired(), TEXT("behaviour expiry"));
	Kept->RefreshLifetime();
	Require(not Kept->HasExpired(), TEXT("behaviour refresh"));
	for (const auto& Check : Checks)
	{
		Check();
	}
	if (Collections == 1 || Collections % ReportInterval == 0)
	{
		UE_LOG(LogRTSGCStress, Display, TEXT("RTS_GC cycles=%d failures=%d"), Collections, Failures);
	}
}

void StartCrewRepair(ATankMaster& Tank, TArray<TWeakObjectPtr<ATankMaster>>& Started)
{
	if (not Tank.HasActorBegunPlay() || Tank.IsActorBeingDestroyed() || not IsValid(Tank.GetVehicleModuleArmor()))
	{
		return;
	}
	FVehicleModuleSaveData Snapshot = Tank.ExportVehicleModuleSaveData();
	FVehicleModuleSavedInstance* Engine = Snapshot.Modules.FindByPredicate([](const FVehicleModuleSavedInstance& Module)
	{
		return Module.Type == EVehicleModuleTypes::Engine;
	});
	if (not Engine)
	{
		return;
	}
	Engine->HealthFraction = 0.f;
	if (not Tank.ImportVehicleModuleSaveData(Snapshot))
	{
		Require(false, TEXT("module import ") + Tank.GetName());
		return;
	}
	ICommands& Commands = Tank;
	const auto Result = Commands.CrewRepair(ECrewRepairAbilityType::EnableRepair, true);
	Require(Result == ECommandQueueError::NoError, TEXT("start crew repair ") + Tank.GetName());
	if (Result == ECommandQueueError::NoError)
	{
		Started.Add(&Tank);
	}
}

void CheckCrewRepair(const TWeakObjectPtr<ATankMaster> Subject)
{
	ATankMaster* Tank = Subject.Get();
	if (not Tank)
	{
		Require(false, TEXT("crew repair owner lost"));
		return;
	}
	ICommands& Commands = *Tank;
	Require(Tank->GetIsCrewRepairActive() && Tank->GetRemainingCrewRepairSeconds() > 0.f,
		TEXT("crew repair timer ") + Tank->GetName());
	Require(Commands.CrewRepair(ECrewRepairAbilityType::EnableRepair, false) == ECommandQueueError::AbilityNotAllowed,
		TEXT("duplicate crew repair ") + Tank->GetName());
	Require(Commands.CrewRepair(ECrewRepairAbilityType::DisableRepair, false) == ECommandQueueError::NoError
		&& not Tank->GetIsCrewRepairActive(), TEXT("cancel crew repair ") + Tank->GetName());
	UE_LOG(LogRTSGCStress, Display, TEXT("RTS_GC crew subject=%s"), *Tank->GetName());
}

// Run in a separate map process so imported module damage never changes the roster or expansion scenarios.
void TickCrewRepairTest(UWorld& World)
{
	if (UGameplayStatics::IsGamePaused(&World))
	{
		ACPPController* Controller = Cast<ACPPController>(World.GetFirstPlayerController());
		if (IsValid(Controller))
		{
			Controller->ShippingTest_ResumeStartGameFlow();
		}
		UGameplayStatics::SetGamePaused(&World, false);
		return;
	}
	constexpr float SetupSeconds = 3.f;
	constexpr float WorkSeconds = 0.5f;
	static TArray<TWeakObjectPtr<ATankMaster>> Started;
	static float StartTime = -1.f;
	if (World.GetTimeSeconds() < SetupSeconds)
	{
		return;
	}
	if (StartTime < 0.f)
	{
		StartTime = World.GetTimeSeconds();
		for (TActorIterator<ATankMaster> It(&World); It; ++It)
		{
			StartCrewRepair(**It, Started);
		}
		return;
	}
	if (World.GetTimeSeconds() - StartTime < WorkSeconds)
	{
		return;
	}
	Require(not Started.IsEmpty(), TEXT("no repair subjects"));
	for (const TWeakObjectPtr<ATankMaster> Subject : Started)
	{
		CheckCrewRepair(Subject);
	}
	StressWorld(World);
	UE_LOG(LogRTSGCStress, Display, TEXT("RTS_GC crew RESULT %s subjects=%d cycles=%d"),
		Failures == 0 ? TEXT("PASS") : TEXT("FAIL"), Started.Num(), Collections);
	FPlatformMisc::RequestExitWithStatus(false, Failures == 0 ? 0 : 1);
}

namespace ProfileTest
{
	constexpr int32 UserIndex = 0;
	const FString Main = TEXT("PlayerProfile");
	const FString Backup = TEXT("PlayerProfile_Backup");

	bool IsIsolated()
	{
		FString UserDir;
		if (not FParse::Value(FCommandLine::Get(), TEXT("UserDir="), UserDir)
			|| not FParse::Param(FCommandLine::Get(), TEXT("NoSteam")))
		{
			return false;
		}
		FString Saved = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir());
		FPaths::NormalizeDirectoryName(Saved);
		FPaths::NormalizeDirectoryName(UserDir);
		return FPaths::IsSamePath(Saved, UserDir / TEXT("Saved"))
			&& Saved.Contains(TEXT("/GCStressRuns/"))
			&& not UGameplayStatics::DoesSaveGameExist(Main, UserIndex)
			&& not UGameplayStatics::DoesSaveGameExist(Backup, UserIndex);
	}

	void Run()
	{
		if (not IsIsolated())
		{
			Require(false, TEXT("profile test requires fresh isolated saves"));
			return;
		}
		constexpr int32 UnitCapacity = 13;
		constexpr int32 TechCapacity = 7;
		Require(not FRTS_Profile::SavePlayerTeamColor(FLinearColor::Blue), TEXT("colour created a profile"));
		Require(FRTS_Profile::SaveUnitVariantSelections({}), TEXT("first variant save"));
		CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS, true);
		const USavePlayerProfile* First = FRTS_Profile::LoadPlayerProfile();
		Require(IsValid(First) && First != FRTS_Profile::GetTestProfile() && not First->M_PLayerAvailableCards.IsEmpty(),
			TEXT("first profile did not preserve the starting deck"));
		Require(FRTS_Profile::SaveNewPlayerProfile({}, {}, UnitCapacity, TechCapacity, {}, {}, {}),
			TEXT("initial profile creation"));
		Require(FRTS_Profile::SavePlayerTeamColor(FLinearColor::Green), TEXT("initial colour save"));
		CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS, true);

		// A valid save of another class exercises recovery without feeding arbitrary bytes to the deserializer.
		TStrongObjectPtr<USurvivalModeSave> WrongType(NewObject<USurvivalModeSave>());
		Require(UGameplayStatics::SaveGameToSlot(WrongType.Get(), Main, UserIndex), TEXT("primary fixture"));
		FLinearColor Recovered;
		Require(FRTS_Profile::LoadSavedPlayerTeamColor(Recovered) && Recovered == FLinearColor::Green,
			TEXT("backup colour recovery"));
		Require(FRTS_Profile::SavePlayerTeamColor(FLinearColor::Red), TEXT("backup colour update"));
		CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS, true);
		const USavePlayerProfile* Profile = FRTS_Profile::LoadPlayerProfile();
		Require(IsValid(Profile) && Profile->M_MaxCardsInUnits == UnitCapacity
			&& Profile->M_MaxCardsInTechResources == TechCapacity && Profile->M_PlayerTeamColor == FLinearColor::Red,
			TEXT("recovered profile data"));

		Require(UGameplayStatics::SaveGameToSlot(WrongType.Get(), Main, UserIndex)
			&& UGameplayStatics::SaveGameToSlot(WrongType.Get(), Backup, UserIndex), TEXT("unreadable fixtures"));
		Require(not FRTS_Profile::SaveUnitVariantSelections({}), TEXT("saved fallback over unreadable profile"));
		Require(not FRTS_Profile::SavePlayerTeamColor(FLinearColor::Blue), TEXT("colour overwrote unreadable profile"));
		Require(Cast<USurvivalModeSave>(UGameplayStatics::LoadGameFromSlot(Main, UserIndex))
			&& Cast<USurvivalModeSave>(UGameplayStatics::LoadGameFromSlot(Backup, UserIndex)),
			TEXT("unreadable slots overwritten"));
	}
}

void EndFrame()
{
	static int32 Frames = 0;
	if (IsEngineExitRequested() || not GEngine || ++Frames < FrameInterval)
	{
		return;
	}
	Frames = 0;
	UWorld* World = GEngine->GetCurrentPlayWorld();
	if (not IsValid(World) || not World->HasBegunPlay() || World->bIsTearingDown)
	{
		return;
	}
	static const bool bUnitOnly = FParse::Param(FCommandLine::Get(), TEXT("RTSGCUnitOnly"));
	if (Collections == 0)
	{
		float Speed = 1.f;
		if (FParse::Value(FCommandLine::Get(), TEXT("RTSGCSpeed="), Speed) && Speed > 0.f)
		{
			UGameplayStatics::SetGlobalTimeDilation(World, Speed);
		}
		if (bUnitOnly)
		{
			TestAbilityEntries();
			TestAbilityLookups();
			TestReinforcementCard();
			TestWeapons(*GetMutableDefault<ACPPGameState>());
		}
	}
	StressWorld(*World);
	if (FParse::Param(FCommandLine::Get(), TEXT("RTSGCProfile")))
	{
		ProfileTest::Run();
		UE_LOG(LogRTSGCStress, Display, TEXT("RTS_GC profile RESULT %s failures=%d"),
			Failures == 0 ? TEXT("PASS") : TEXT("FAIL"), Failures);
		FPlatformMisc::RequestExitWithStatus(false, Failures == 0 ? 0 : 1);
		return;
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("RTSGCCrew")))
	{
		TickCrewRepairTest(*World);
	}
	if (bUnitOnly && Collections == 1)
	{
		TestWeapons(*GetMutableDefault<ACPPGameState>());
	}
	if (bUnitOnly && Collections >= ReportInterval)
	{
		FPlatformMisc::RequestExitWithStatus(false, Failures == 0 ? 0 : 1);
	}
}

static FDelayedAutoRegisterHelper Register(EDelayedRegisterRunPhase::EndOfEngineInit, []()
{
	FParse::Value(FCommandLine::Get(), TEXT("RTSGCFrames="), FrameInterval);
	FrameInterval = FMath::Max(1, FrameInterval);
	FCoreDelegates::OnEndFrame.AddStatic(&EndFrame);
});
}
