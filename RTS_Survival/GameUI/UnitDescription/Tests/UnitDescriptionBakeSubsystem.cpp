// Copyright (C) Bas Blokzijl - All rights reserved.

#include "UnitDescriptionBakeSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#include "Components/SlateWrapperTypes.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/StaticMeshSocket.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/Buildings/FieldTrench/Modifications/RTSTrenchModification.h"
#include "RTS_Survival/Buildings/FieldTrench/Modifications/TrenchModificationTypes.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "RTS_Survival/GameUI/UnitDescription/UnitDescriptionContent.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/Units/Aircraft/AircraftMaster/AAircraftMaster.h"
#include "RTS_Survival/Units/Variants/UnitVariantDataAsset.h"
#include "RTS_Survival/Units/Variants/UnitVariantSettings.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSUnitDescriptionBake, Log, All);

namespace UnitDescriptionBakePrivate
{
	const TCHAR* const FileSwitch = TEXT("UnitDescriptionBake=");
	constexpr uint8 PlayerNumber = 1;
	// The map boots behind the start-game widget and the profile sets the spawner's variants right after.
	constexpr float StartDelaySeconds = 4.f;
	// Squads load their soldiers, soldiers their weapons.
	constexpr float SettleSeconds = 6.f;
	constexpr int32 GroupSize = 12;
	constexpr int32 GroupColumns = 4;
	constexpr float SpacingCm = 2500.f;
	constexpr float SpawnHeightCm = 150.f;
	constexpr int32 MaxSubtype = 255;

	TSharedPtr<FJsonValue> MakeWeaponJson(const FUnitDescriptionWeapon& Weapon)
	{
		const TSharedRef<FJsonObject> Json = MakeShared<FJsonObject>();
		Json->SetStringField(TEXT("weapon"), Weapon.WeaponRow.ToString());
		Json->SetNumberField(TEXT("count"), Weapon.Count);
		Json->SetNumberField(TEXT("damage"), Weapon.Damage);
		Json->SetNumberField(TEXT("armor_pen"), Weapon.ArmorPen);
		Json->SetNumberField(TEXT("rounds_per_minute"), Weapon.RoundsPerMinute);
		Json->SetNumberField(TEXT("table_damage"), Weapon.TableDamage);
		Json->SetNumberField(TEXT("table_armor_pen"), Weapon.TableArmorPen);
		Json->SetNumberField(TEXT("table_rounds_per_minute"), Weapon.TableRoundsPerMinute);
		return MakeShared<FJsonValueObject>(Json);
	}

	TSharedPtr<FJsonValue> MakeStatsJson(const FUnitDescriptionBakeJob& Job, const FUnitDescriptionStats& Stats)
	{
		const TSharedRef<FJsonObject> Json = MakeShared<FJsonObject>();
		Json->SetStringField(TEXT("key"), Job.StatsKey.ToString());
		Json->SetNumberField(TEXT("health"), Stats.Health);
		Json->SetNumberField(TEXT("front_armor_mm"), Stats.FrontArmorMm);
		Json->SetNumberField(TEXT("speed_kmh"), Stats.SpeedKmh);
		TArray<TSharedPtr<FJsonValue>> Weapons;
		for (const FUnitDescriptionWeapon& Weapon : Stats.Weapons)
		{
			Weapons.Add(MakeWeaponJson(Weapon));
		}
		Json->SetArrayField(TEXT("weapons"), Weapons);
		TArray<TSharedPtr<FJsonValue>> Abilities;
		for (const FUnitAbilityEntry& Ability : Stats.Abilities)
		{
			const TSharedRef<FJsonObject> AbilityJson = MakeShared<FJsonObject>();
			AbilityJson->SetStringField(TEXT("id"), StaticEnum<EAbilityID>()->GetNameStringByValue(
				static_cast<int64>(Ability.AbilityId)));
			AbilityJson->SetNumberField(TEXT("type"), Ability.CustomType);
			Abilities.Add(MakeShared<FJsonValueObject>(AbilityJson));
		}
		Json->SetArrayField(TEXT("abilities"), Abilities);
		return MakeShared<FJsonValueObject>(Json);
	}

	AActor* SpawnTrenchPosition(UWorld& World, const EBuildingExpansionType Type, const FTransform& Transform)
	{
		ARTSTrenchModification* const Position = World.SpawnActor<ARTSTrenchModification>(
			ARTSTrenchModification::StaticClass(), Transform);
		if (IsValid(Position))
		{
			Position->InitTrenchModification(Type, PlayerNumber, FTrenchModificationSlot(), false);
		}
		return Position;
	}
}

bool UUnitDescriptionBakeSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
#if RTS_WITH_MAP_TESTS
	const UWorld* const OuterWorld = Cast<UWorld>(Outer);
	FString FilePath;
	return IsValid(OuterWorld) && OuterWorld->IsGameWorld()
		&& FParse::Value(FCommandLine::Get(), UnitDescriptionBakePrivate::FileSwitch, FilePath);
#else
	return false;
#endif
}

TStatId UUnitDescriptionBakeSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UUnitDescriptionBakeSubsystem, STATGROUP_Tickables);
}

void UUnitDescriptionBakeSubsystem::Tick(const float DeltaTime)
{
	Super::Tick(DeltaTime);
	const UWorld* const World = GetWorld();
	if (not IsValid(World) || not World->HasBegunPlay() || not GetIsReadyToMeasure())
	{
		return;
	}
	if (not bM_HasJobs)
	{
		GatherJobs();
		SpawnGroup();
		return;
	}
	if (World->GetTimeSeconds() - M_GroupStartSeconds < UnitDescriptionBakePrivate::SettleSeconds)
	{
		return;
	}
	MeasureGroup();
	if (M_NextJob >= M_Jobs.Num())
	{
		WriteFileAndQuit();
		return;
	}
	SpawnGroup();
}

bool UUnitDescriptionBakeSubsystem::GetIsReadyToMeasure() const
{
	ACPPController* const Controller = Cast<ACPPController>(GetWorld()->GetFirstPlayerController());
	if (not IsValid(Controller))
	{
		return false;
	}
	UPlayerStartGameControl* const StartControl = Controller->FindComponentByClass<UPlayerStartGameControl>();
	if (IsValid(StartControl) && StartControl->GetIsWaitingForPlayerToStart())
	{
		StartControl->PlayerStartedGame();
	}
	if (Controller->GetIsGameOnPause())
	{
		Controller->PauseGame(ERTSPauseGameOptions::ForceUnpause);
	}
	return GetWorld()->GetTimeSeconds() > UnitDescriptionBakePrivate::StartDelaySeconds;
}

void UUnitDescriptionBakeSubsystem::GatherJobs()
{
	bM_HasJobs = true;
	const ARTSAsyncSpawner* const Spawner = FRTS_Statics::GetAsyncSpawner(this);
	if (not IsValid(Spawner))
	{
		UE_LOG(LogRTSUnitDescriptionBake, Error, TEXT("UNITDESC_BAKE FAIL no async spawner"));
		++M_FailedCount;
		return;
	}
	for (const EAllUnitType UnitType : {EAllUnitType::UNType_Tank, EAllUnitType::UNType_Squad,
	                                    EAllUnitType::UNType_Nomadic, EAllUnitType::UNType_Aircraft,
	                                    EAllUnitType::UNType_BuildingExpansion})
	{
		for (int32 Subtype = 1; Subtype <= UnitDescriptionBakePrivate::MaxSubtype; ++Subtype)
		{
			const FTrainingOption Option(UnitType, static_cast<uint8>(Subtype));
			const FSoftObjectPath UnitClass = Spawner->GetBaseTrainingOptionClass(Option).ToSoftObjectPath();
			AddJob(UUnitDescriptionCatalog::GetStatsKey(UnitClass), UnitClass);
		}
	}
	const UUnitVariantDataAsset* const Variants = UUnitVariantSettings::Get()->LoadVariantDataAsset();
	if (IsValid(Variants))
	{
		for (const FTrainingOption& Unit : Variants->GetUnitsWithChoice())
		{
			for (int32 VariantIndex = 1; VariantIndex < Variants->GetImplementedVariantCount(Unit); ++VariantIndex)
			{
				const FSoftObjectPath UnitClass = Variants->FindVariantClass(
					Unit, static_cast<EUnitVariant>(VariantIndex)).ToSoftObjectPath();
				AddJob(UUnitDescriptionCatalog::GetStatsKey(UnitClass), UnitClass);
			}
		}
	}
	for (int32 Subtype = 1; Subtype <= UnitDescriptionBakePrivate::MaxSubtype; ++Subtype)
	{
		const EBuildingExpansionType Type = static_cast<EBuildingExpansionType>(Subtype);
		const FTrenchModificationDefinition* const Position = TrenchModifications::FindDefinition(Type);
		if (Position != nullptr && Position->GetHasGun())
		{
			FUnitDescriptionBakeJob& Job = M_Jobs.AddDefaulted_GetRef();
			Job.StatsKey = UUnitDescriptionCatalog::GetNotesKey(
				FTrainingOption(EAllUnitType::UNType_BuildingExpansion, static_cast<uint8>(Subtype)));
			Job.TrenchPosition = Type;
		}
	}
	UE_LOG(LogRTSUnitDescriptionBake, Display, TEXT("UNITDESC_BAKE classes=%d"), M_Jobs.Num());
}

void UUnitDescriptionBakeSubsystem::AddJob(const FName StatsKey, const FSoftObjectPath& UnitClass)
{
	const bool bIsKnown = M_Jobs.ContainsByPredicate([StatsKey](const FUnitDescriptionBakeJob& Job)
	{
		return Job.StatsKey == StatsKey;
	});
	if (UnitClass.IsNull() || bIsKnown)
	{
		return;
	}
	FUnitDescriptionBakeJob& Job = M_Jobs.AddDefaulted_GetRef();
	Job.StatsKey = StatsKey;
	Job.UnitClass = UnitClass;
}

void UUnitDescriptionBakeSubsystem::SpawnGroup()
{
	using namespace UnitDescriptionBakePrivate;
	UWorld* const World = GetWorld();
	M_Group.Reset();
	M_GroupStartSeconds = World->GetTimeSeconds();
	const FVector Center = World->GetFirstPlayerController()->GetFocalLocation();
	for (int32 GroupIndex = 0; GroupIndex < GroupSize && M_NextJob < M_Jobs.Num(); ++GroupIndex, ++M_NextJob)
	{
		const FUnitDescriptionBakeJob& Job = M_Jobs[M_NextJob];
		const FVector Offset((GroupIndex / GroupColumns) * SpacingCm, (GroupIndex % GroupColumns) * SpacingCm, 0.f);
		FVector Location = Center + Offset;
		Location.Z = SpawnHeightCm;
		FHitResult Ground;
		constexpr float TraceHalfHeightCm = 50000.f;
		if (World->LineTraceSingleByChannel(Ground, Location + FVector(0.f, 0.f, TraceHalfHeightCm),
		                                    Location - FVector(0.f, 0.f, TraceHalfHeightCm), ECC_Visibility))
		{
			Location.Z = Ground.ImpactPoint.Z + SpawnHeightCm;
		}
		const FTransform Transform(Location);
		if (Job.UnitClass.IsNull())
		{
			M_Group.Add(M_NextJob, SpawnTrenchPosition(*World, Job.TrenchPosition, Transform));
			continue;
		}
		UClass* const UnitClass = Cast<UClass>(Job.UnitClass.TryLoad());
		AActor* const Unit = IsValid(UnitClass)
			                     ? FRTSUnitOwnerSpawning::SpawnUnitForPlayer(*World, UnitClass, Transform, PlayerNumber)
			                     : nullptr;
		M_Group.Add(M_NextJob, Unit);
	}
}

void UUnitDescriptionBakeSubsystem::MeasureGroup()
{
	using namespace UnitDescriptionBakePrivate;
	for (const TPair<int32, TWeakObjectPtr<AActor>>& Entry : M_Group)
	{
		const FUnitDescriptionBakeJob& Job = M_Jobs[Entry.Key];
		AActor* const Unit = Entry.Value.Get();
		if (not IsValid(Unit))
		{
			++M_FailedCount;
			UE_LOG(LogRTSUnitDescriptionBake, Warning, TEXT("UNITDESC_BAKE MISSING %s"), *Job.StatsKey.ToString());
			continue;
		}
		FUnitDescriptionStats Stats;
		if (const ARTSTrenchModification* const Position = Cast<ARTSTrenchModification>(Unit))
		{
			ACPPTurretsMaster* const Gun = Position->GetGun();
			Stats.Weapons = IsValid(Gun)
				                ? UnitDescriptionReader::ReadWeapons(this, PlayerNumber, Gun->GetWeapons())
				                : TArray<FUnitDescriptionWeapon>();
		}
		else
		{
			Stats = UnitDescriptionReader::ReadUnit(*Unit, PlayerNumber);
			if (const AAircraftMaster* const Aircraft = Cast<AAircraftMaster>(Unit))
			{
				constexpr float CmsToKmh = 0.036f;
				Stats.SpeedKmh = Aircraft->GetMaxMoveSpeedForTests() * CmsToKmh;
			}
		}
		M_Measured.Add(MakeStatsJson(Job, Stats));
		UE_LOG(LogRTSUnitDescriptionBake, Display, TEXT("UNITDESC_BAKE %s weapons=%d health=%.0f armor=%.0f speed=%.0f"),
		       *Job.StatsKey.ToString(), Stats.Weapons.Num(), Stats.Health, Stats.FrontArmorMm, Stats.SpeedKmh);
		Unit->Destroy();
	}
}

void UUnitDescriptionBakeSubsystem::WriteFileAndQuit() const
{
	const TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetArrayField(TEXT("units"), M_Measured);
	FString Text;
	FJsonSerializer::Serialize(Root, TJsonWriterFactory<>::Create(&Text));
	FString FilePath;
	FParse::Value(FCommandLine::Get(), UnitDescriptionBakePrivate::FileSwitch, FilePath);
	const bool bIsWritten = FFileHelper::SaveStringToFile(Text, *FilePath);
	UE_LOG(LogRTSUnitDescriptionBake, Display, TEXT("UNITDESC_BAKE RESULT %s measured=%d missing=%d file=%s"),
	       bIsWritten && M_FailedCount == 0 ? TEXT("PASS") : TEXT("FAIL"), M_Measured.Num(), M_FailedCount, *FilePath);
	FPlatformMisc::RequestExit(false, TEXT("UnitDescriptionBake"));
}
