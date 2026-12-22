// Copyright (C) Bas Blokzijl - All rights reserved.

#include "HarvesterCargoDumpTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/Game/GameState/CPPGameState.h"
#include "RTS_Survival/Game/GameState/GameResourceManager/GameResourceManager.h"
#include "RTS_Survival/GameUI/Pooled_AnimatedVerticalText/InsufficientResourceText/InsufficientResourceText.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbilityHelpers.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/PlayerError/PlayerError.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/Resources/Resource.h"
#include "RTS_Survival/Resources/Harvester/Harvester.h"
#include "RTS_Survival/Resources/Harvester/HarvesterStatus/HarvesterStatus.h"
#include "RTS_Survival/Resources/ResourceComponent/ResourceComponent.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSCargoDumpTest, Log, All);

namespace HarvesterCargoDumpTestPrivate
{
	int32 ExpectedFieldAmount(const UResourceComponent& Resource, const int32 Multiplier)
	{
		const int32 FullAmount = Resource.GetAmountBeforeFieldBonus() * Multiplier;
		const FString FieldClass = GetNameSafe(Resource.GetOwner() ? Resource.GetOwner()->GetClass() : nullptr);
		// All crystal BPs except the Large and LargeWithGrowth families use the smaller table row.
		if (FieldClass.StartsWith(TEXT("Resource_Radixite_Crystal"))
			&& FieldClass != TEXT("Resource_Radixite_Crystal_Large_C")
			&& not FieldClass.StartsWith(TEXT("Resource_Radixite_Crystal_LargeWithGrowth")))
		{
			return FMath::DivideAndRoundUp(FullAmount * 70, 100);
		}
		return FullAmount;
	}

	const TCHAR* const ValidateSwitch = TEXT("HarvesterCargoDumpValidate");
	// Tried in order; the first that carries both metal and radixite is used.
	const TCHAR* const HarvesterPaths[] = {
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Light/Panzer1/Ger_Harvester_Panzer1.Ger_Harvester_Panzer1_C"),
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/Harvester/Ger_Harvester_PanzerIV.Ger_Harvester_PanzerIV_C")
	};
	constexpr uint8 HumanPlayer = 1;
	constexpr float StartDelaySeconds = 3.f;
	constexpr float HarvesterSetupSeconds = 3.f;
	constexpr float DumpTimeoutSeconds = 10.f;
	// Long enough for the harvester to turn and drive a few metres toward the field.
	constexpr float MoveToFieldSeconds = 8.f;
	constexpr float MinDistanceGainedCm = 150.f;
	constexpr float HarvesterDistanceFromFieldCm = 3000.f;
	constexpr float HarvesterSpawnLiftCm = 150.f;
	constexpr int32 CargoToDump = 300;
	// Far more than any storage: AddResource fills the metal storage to its maximum.
	constexpr int32 FillStorageAmount = 10000000;
	constexpr float MinPackDistanceCm = 400.f;
	constexpr float MaxPackDistanceCm = 1600.f;
	constexpr int32 MissingProbe = 123;
	constexpr int32 RemainingProbe = 500;
	constexpr int32 MaxDrainCalls = 100000;
	// The Pz I harvest montage may only end through the 18 s watchdog headless; two cuts fit easily.
	constexpr float PackHarvestTimeoutSeconds = 120.f;
	constexpr float RadixiteCargoTimeoutSeconds = 60.f;
	const TCHAR* const MetalFieldPath = TEXT("/Game/RTS_Survival/Blueprints/Resources/ChildBps/Metal/OreMountains/"
		"Resource_Metal_Ore_Blutbarren.Resource_Metal_Ore_Blutbarren_C");
	// Docs/Environment/OreMetalResources.md: the Blueprint rolls 1500 - 1725.
	constexpr int32 BlutbarrenMinBlueprintAmount = 1500;
	constexpr int32 BlutbarrenMaxBlueprintAmount = 1725;
	constexpr float MetalFieldDistanceCm = 6000.f;
	constexpr int32 FramesBeforeExit = 3;
	// Every resource Blueprint under these folders gets the field bonus of its type.
	const TCHAR* const FieldClassFolders[] = {
		TEXT("RTS_Survival/Blueprints/Resources/ChildBps/Radixite"),
		TEXT("RTS_Survival/Blueprints/Resources/ChildBps/Metal")
	};
	constexpr float FieldClassRowDistanceCm = 9000.f;
	constexpr float FieldClassSpacingCm = 2500.f;
}

bool UHarvesterCargoDumpTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* OuterWorld = Cast<UWorld>(Outer);
	return IsValid(OuterWorld) && OuterWorld->IsGameWorld()
		&& FParse::Param(FCommandLine::Get(), HarvesterCargoDumpTestPrivate::ValidateSwitch);
}

TStatId UHarvesterCargoDumpTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UHarvesterCargoDumpTestSubsystem, STATGROUP_Tickables);
}

void UHarvesterCargoDumpTestSubsystem::Tick(const float DeltaTime)
{
	if (bM_IsExitPending)
	{
		TickExitPending();
		return;
	}
	const UWorld* World = GetWorld();
	if (M_Phase == EHarvesterCargoDumpTestPhase::Inactive || not IsValid(World) || not World->HasBegunPlay())
	{
		return;
	}
	if (M_PhaseStartSeconds < 0.f)
	{
		M_PhaseStartSeconds = World->GetTimeSeconds();
		UE_LOG(LogRTSCargoDumpTest, Display, TEXT("RTS_CARGO_DUMP_TEST started map=%s"), *World->GetName());
	}
	switch (M_Phase)
	{
	case EHarvesterCargoDumpTestPhase::WaitingForStart:
		TickWaitingForStart();
		return;
	case EHarvesterCargoDumpTestPhase::WaitingForHarvester:
		TickWaitingForHarvester();
		return;
	case EHarvesterCargoDumpTestPhase::WaitingForDump:
		TickWaitingForDump();
		return;
	case EHarvesterCargoDumpTestPhase::WaitingForMoveToNewField:
		TickWaitingForMoveToNewField();
		return;
	case EHarvesterCargoDumpTestPhase::WaitingForPackHarvest:
		TickWaitingForPackHarvest();
		return;
	default:
		return;
	}
}

void UHarvesterCargoDumpTestSubsystem::TickWaitingForStart()
{
	using namespace HarvesterCargoDumpTestPrivate;
	StartGameAndUnpause();
	if (GetPhaseSeconds() < StartDelaySeconds)
	{
		return;
	}
	CheckFieldAmountBonus();
	CheckMissingAmountMessages();

	UResourceComponent* Field = FindRadixiteField();
	Check(IsValid(Field), TEXT("radixite_field_found"));
	if (not IsValid(Field))
	{
		Finish();
		return;
	}
	M_RadixiteField = Field;
	const FVector FieldLocation = Field->GetResourceLocationNotThreadSafe();
	CheckMetalFieldBonus();
	SpawnEveryFieldClass(FieldLocation);
	AActor* HarvesterActor = nullptr;
	for (int32 Attempt = 0; Attempt < 4 && not IsValid(HarvesterActor); ++Attempt)
	{
		const FVector Direction = FVector::ForwardVector.RotateAngleAxis(Attempt * 90.f, FVector::UpVector);
		FVector Ground;
		if (GlobalAbilityHelpers::TryFindGroundLocation(this, FieldLocation + Direction * HarvesterDistanceFromFieldCm,
		                                                Ground))
		{
			HarvesterActor = SpawnHarvester(Ground, FieldLocation);
		}
	}
	M_HarvesterActor = HarvesterActor;
	M_Harvester = IsValid(HarvesterActor) ? HarvesterActor->FindComponentByClass<UHarvester>() : nullptr;
	Check(M_Harvester.IsValid(), TEXT("harvester_spawned"), GetNameSafe(HarvesterActor));
	if (not M_Harvester.IsValid())
	{
		Finish();
		return;
	}
	EnterPhase(EHarvesterCargoDumpTestPhase::WaitingForHarvester);
}

void UHarvesterCargoDumpTestSubsystem::TickWaitingForHarvester()
{
	using namespace HarvesterCargoDumpTestPrivate;
	StartGameAndUnpause();
	if (GetPhaseSeconds() < HarvesterSetupSeconds)
	{
		return;
	}
	CheckEveryFieldClass();
	UHarvester* Harvester = M_Harvester.Get();
	ICommands* Commands = Cast<ICommands>(M_HarvesterActor.Get());
	UPlayerResourceManager* ResourceManager = FRTS_Statics::GetPlayerResourceManager(this);
	if (not IsValid(Harvester) || Commands == nullptr || not M_RadixiteField.IsValid() || not IsValid(ResourceManager))
	{
		Check(false, TEXT("harvester_ready"));
		Finish();
		return;
	}
	// Full metal storage: no drop-off takes the metal cargo, which is the deadlock the dump resolves.
	ResourceManager->AddResource(ERTSResourceType::Resource_Metal, FillStorageAmount);
	Harvester->MapTest_SetCargo(ERTSResourceType::Resource_Metal, CargoToDump);
	M_CargoOnBoard = Harvester->MapTest_GetCargo(ERTSResourceType::Resource_Metal);
	Check(M_CargoOnBoard > 0, TEXT("metal_cargo_on_board"), FString::Printf(TEXT("cargo=%d metal=%d/%d"),
		      M_CargoOnBoard, ResourceManager->GetResourceAmount(ERTSResourceType::Resource_Metal),
		      ResourceManager->GetResourceStorage(ERTSResourceType::Resource_Metal)));
	M_DistanceToFieldAtDump = FVector::Dist2D(M_HarvesterActor->GetActorLocation(),
	                                          M_RadixiteField->GetOwner()->GetActorLocation());
	const ECommandQueueError Error = Commands->HarvestResource(M_RadixiteField->GetOwner(), true);
	Check(Error == ECommandQueueError::NoError, TEXT("radixite_harvest_ordered"),
	      FString::FromInt(static_cast<int32>(Error)));
	EnterPhase(EHarvesterCargoDumpTestPhase::WaitingForDump);
}

void UHarvesterCargoDumpTestSubsystem::TickWaitingForDump()
{
	using namespace HarvesterCargoDumpTestPrivate;
	UHarvester* Harvester = M_Harvester.Get();
	ACPPResourceMaster* Pack = IsValid(Harvester) ? Harvester->MapTest_GetLastCargoPack() : nullptr;
	if (not IsValid(Pack))
	{
		if (GetPhaseSeconds() > DumpTimeoutSeconds)
		{
			Check(false, TEXT("cargo_dumped_in_time"), FString::Printf(TEXT("status=%s cargo=%d"),
				      IsValid(Harvester) ? *GetStringHarvesterAIStatus(Harvester->MapTest_GetHarvestStatus()) : TEXT("-"),
				      IsValid(Harvester) ? Harvester->MapTest_GetCargo(ERTSResourceType::Resource_Metal) : -1));
			Finish();
		}
		return;
	}
	UResourceComponent* PackResource = Pack->GetResourceComponent();
	Check(true, TEXT("cargo_dumped_in_time"), FString::Printf(TEXT("after=%.2fs pack=%s"), GetPhaseSeconds(),
		      *Pack->GetName()));
	Check(IsValid(PackResource) && PackResource->GetResourceType() == ERTSResourceType::Resource_Metal,
	      TEXT("pack_is_metal"));
	Check(IsValid(PackResource) && PackResource->GetTotalAmount() == M_CargoOnBoard, TEXT("pack_holds_exact_cargo"),
	      FString::Printf(TEXT("pack=%d cargo=%d"), IsValid(PackResource) ? PackResource->GetTotalAmount() : -1,
	                      M_CargoOnBoard));
	Check(Harvester->MapTest_GetCargo(ERTSResourceType::Resource_Metal) == 0, TEXT("metal_cargo_emptied"));
	Check(Harvester->GetTargetResourceType() == ERTSResourceType::Resource_Radixite, TEXT("now_targets_radixite"));
	const EHarvesterAIAction Status = Harvester->MapTest_GetHarvestStatus();
	Check(Status == EHarvesterAIAction::MoveToResource || Status == EHarvesterAIAction::PlayHarvestAnimation
	      || Status == EHarvesterAIAction::HarvestResource, TEXT("goes_on_harvesting"),
	      GetStringHarvesterAIStatus(Status));
	const float PackDistance = FVector::Dist2D(Pack->GetActorLocation(), M_HarvesterActor->GetActorLocation());
	Check(PackDistance >= MinPackDistanceCm && PackDistance <= MaxPackDistanceCm, TEXT("pack_beside_harvester"),
	      FString::Printf(TEXT("distance=%.0f pack=%s harvester=%s scale=%.2f"), PackDistance,
	                      *Pack->GetActorLocation().ToString(), *M_HarvesterActor->GetActorLocation().ToString(),
	                      Pack->GetActorScale3D().X));
	// The metal pack is the barrels Blueprint at half its own scale.
	Check(Pack->GetActorScale3D().X < 1.f, TEXT("pack_is_small"),
	      FString::Printf(TEXT("scale=%.2f"), Pack->GetActorScale3D().X));
	FVector PackGround;
	const bool bHasGround = GlobalAbilityHelpers::TryFindGroundLocation(this, Pack->GetActorLocation(), PackGround);
	Check(bHasGround && FMath::Abs(PackGround.Z - Pack->GetActorLocation().Z) < 100.f, TEXT("pack_on_ground"),
	      FString::Printf(TEXT("pack_z=%.0f ground_z=%.0f"), Pack->GetActorLocation().Z, PackGround.Z));
	const ACPPGameState* GameState = GetWorld()->GetGameState<ACPPGameState>();
	const UGameResourceManager* GameResources = IsValid(GameState) ? GameState->GetGameResourceManager() : nullptr;
	Check(IsValid(GameResources) && GameResources->GetCopyOfMapResources().Contains(PackResource),
	      TEXT("pack_registered_as_map_resource"));
	EnterPhase(EHarvesterCargoDumpTestPhase::WaitingForMoveToNewField);
}

void UHarvesterCargoDumpTestSubsystem::TickWaitingForMoveToNewField()
{
	using namespace HarvesterCargoDumpTestPrivate;
	if (GetPhaseSeconds() < MoveToFieldSeconds)
	{
		return;
	}
	UHarvester* Harvester = M_Harvester.Get();
	if (not IsValid(Harvester) || not M_RadixiteField.IsValid() || not M_HarvesterActor.IsValid())
	{
		Check(false, TEXT("harvester_alive"));
		Finish();
		return;
	}
	const float Distance = FVector::Dist2D(M_HarvesterActor->GetActorLocation(),
	                                       M_RadixiteField->GetOwner()->GetActorLocation());
	const EHarvesterAIAction Status = Harvester->MapTest_GetHarvestStatus();
	if (bM_HasCheckedDrive)
	{
		const bool bHasRadixite = Harvester->MapTest_GetCargo(ERTSResourceType::Resource_Radixite) > 0;
		if (not bHasRadixite && GetPhaseSeconds() < MoveToFieldSeconds + RadixiteCargoTimeoutSeconds)
		{
			return;
		}
		Check(bHasRadixite, TEXT("radixite_cut"), FString::Printf(TEXT("after=%.1fs"), GetPhaseSeconds()));
		OrderHarvesterOntoPack();
		return;
	}
	bM_HasCheckedDrive = true;
	Check(M_DistanceToFieldAtDump - Distance >= MinDistanceGainedCm || Status == EHarvesterAIAction::PlayHarvestAnimation
	      || Status == EHarvesterAIAction::HarvestResource, TEXT("drives_to_new_field"),
	      FString::Printf(TEXT("distance %.0f -> %.0f status=%s"), M_DistanceToFieldAtDump, Distance,
	                      *GetStringHarvesterAIStatus(Status)));
}

void UHarvesterCargoDumpTestSubsystem::OrderHarvesterOntoPack()
{
	using namespace HarvesterCargoDumpTestPrivate;
	UHarvester* Harvester = M_Harvester.Get();
	ACPPResourceMaster* Pack = Harvester->MapTest_GetLastCargoPack();
	ICommands* Commands = Cast<ICommands>(M_HarvesterActor.Get());
	M_MetalPack = IsValid(Pack) ? Pack->GetResourceComponent() : nullptr;
	if (not M_MetalPack.IsValid() || Commands == nullptr)
	{
		Check(false, TEXT("pack_still_there"));
		Finish();
		return;
	}
	// Back onto the pack: it must be mined like any field. Full radixite storage: the radixite on board is dumped too.
	if (UPlayerResourceManager* ResourceManager = FRTS_Statics::GetPlayerResourceManager(this))
	{
		ResourceManager->AddResource(ERTSResourceType::Resource_Radixite, FillStorageAmount);
	}
	M_RadixiteCargoAtPackOrder = Harvester->MapTest_GetCargo(ERTSResourceType::Resource_Radixite);
	const ECommandQueueError Error = Commands->HarvestResource(Pack, true);
	Check(Error == ECommandQueueError::NoError, TEXT("pack_harvest_ordered"),
	      FString::Printf(TEXT("error=%d radixite_on_board=%d"), static_cast<int32>(Error),
	                      M_RadixiteCargoAtPackOrder));
	EnterPhase(EHarvesterCargoDumpTestPhase::WaitingForPackHarvest);
}

void UHarvesterCargoDumpTestSubsystem::TickWaitingForPackHarvest()
{
	using namespace HarvesterCargoDumpTestPrivate;
	UHarvester* Harvester = M_Harvester.Get();
	UResourceComponent* PackResource = M_MetalPack.Get();
	if (not IsValid(Harvester) || not IsValid(PackResource))
	{
		Check(false, TEXT("pack_harvested"), TEXT("harvester or pack gone"));
		Finish();
		return;
	}
	const int32 MetalOnBoard = Harvester->MapTest_GetCargo(ERTSResourceType::Resource_Metal);
	if (MetalOnBoard <= 0 && GetPhaseSeconds() < PackHarvestTimeoutSeconds)
	{
		return;
	}
	Check(MetalOnBoard > 0, TEXT("pack_harvested"), FString::Printf(TEXT("after=%.1fs metal_on_board=%d status=%s"),
		      GetPhaseSeconds(), MetalOnBoard, *GetStringHarvesterAIStatus(Harvester->MapTest_GetHarvestStatus())));
	Check(MetalOnBoard + PackResource->GetTotalAmount() == M_CargoOnBoard, TEXT("pack_metal_conserved"),
	      FString::Printf(TEXT("on_board=%d left_in_pack=%d dumped=%d"), MetalOnBoard, PackResource->GetTotalAmount(),
	                      M_CargoOnBoard));
	if (M_RadixiteCargoAtPackOrder > 0)
	{
		const ACPPResourceMaster* RadixitePack = Harvester->MapTest_GetLastCargoPack();
		const UResourceComponent* RadixitePackResource = IsValid(RadixitePack)
			                                                 ? RadixitePack->GetResourceComponent()
			                                                 : nullptr;
		const bool bIsRadixitePack = IsValid(RadixitePackResource)
			&& RadixitePackResource->GetResourceType() == ERTSResourceType::Resource_Radixite;
		Check(bIsRadixitePack && RadixitePackResource->GetTotalAmount() == M_RadixiteCargoAtPackOrder,
		      TEXT("radixite_cargo_dumped_as_pack"), FString::Printf(TEXT("pack=%s amount=%d cargo=%d scale=%.2f"),
			      *GetNameSafe(RadixitePack), bIsRadixitePack ? RadixitePackResource->GetTotalAmount() : -1,
			      M_RadixiteCargoAtPackOrder, IsValid(RadixitePack) ? RadixitePack->GetActorScale3D().X : -1.f));
	}
	const int32 LeftInPack = PackResource->GetTotalAmount();
	if (LeftInPack > 0)
	{
		const int32 Drained = DrainPack(*PackResource);
		Check(Drained == LeftInPack, TEXT("pack_drains_to_zero"), FString::Printf(TEXT("drained=%d"), Drained));
	}
	// Harvested out, the pack is a spent field that no harvester search returns again.
	Check(not PackResource->StillContainsResources(), TEXT("pack_spent"),
	      FString::Printf(TEXT("left=%d"), PackResource->GetTotalAmount()));
	Finish();
}

void UHarvesterCargoDumpTestSubsystem::CheckMetalFieldBonus()
{
	using namespace HarvesterCargoDumpTestPrivate;
	UWorld* World = GetWorld();
	UClass* MetalFieldClass = LoadClass<ACPPResourceMaster>(nullptr, MetalFieldPath);
	FVector Ground;
	const FVector Wanted = M_RadixiteField.IsValid()
		                       ? M_RadixiteField->GetResourceLocationNotThreadSafe() + FVector(0.f, MetalFieldDistanceCm, 0.f)
		                       : FVector::ZeroVector;
	if (not IsValid(World) || not IsValid(MetalFieldClass)
		|| not GlobalAbilityHelpers::TryFindGroundLocation(this, Wanted, Ground))
	{
		Check(false, TEXT("metal_field_spawned"));
		return;
	}
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const ACPPResourceMaster* MetalField = World->SpawnActor<ACPPResourceMaster>(
		MetalFieldClass, FTransform(Ground), SpawnParameters);
	const UResourceComponent* MetalResource = IsValid(MetalField) ? MetalField->GetResourceComponent() : nullptr;
	const int32 Amount = IsValid(MetalResource) ? MetalResource->GetTotalAmount() : -1;
	Check(Amount >= BlutbarrenMinBlueprintAmount * ResourceFieldAmount::MetalMultiplier
	      && Amount <= BlutbarrenMaxBlueprintAmount * ResourceFieldAmount::MetalMultiplier,
	      TEXT("metal_field_amount_doubled"), FString::Printf(TEXT("%s amount=%d scale=%.2f"), *GetNameSafe(MetalField),
		      Amount, IsValid(MetalField) ? MetalField->GetActorScale3D().X : -1.f));
}

void UHarvesterCargoDumpTestSubsystem::SpawnEveryFieldClass(const FVector& FieldLocation)
{
	using namespace HarvesterCargoDumpTestPrivate;
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	TArray<FString> PackageFiles;
	for (const TCHAR* const Folder : FieldClassFolders)
	{
		TArray<FString> FolderFiles;
		IFileManager::Get().FindFilesRecursive(FolderFiles, *(FPaths::ProjectContentDir() / Folder), TEXT("*.uasset"),
		                                       true, false);
		PackageFiles.Append(FolderFiles);
	}
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	for (const FString& EachFile : PackageFiles)
	{
		FString PackageName;
		if (not FPackageName::TryConvertFilenameToLongPackageName(EachFile, PackageName))
		{
			continue;
		}
		const FString AssetName = FPackageName::GetShortName(PackageName);
		UClass* FieldClass = LoadClass<ACPPResourceMaster>(
			nullptr, *FString::Printf(TEXT("%s.%s_C"), *PackageName, *AssetName), nullptr, LOAD_Quiet | LOAD_NoWarn);
		if (not IsValid(FieldClass) || FieldClass->HasAnyClassFlags(CLASS_Abstract))
		{
			continue;
		}
		const FVector Wanted = FieldLocation + FVector(M_SpawnedFieldClasses.Num() * FieldClassSpacingCm,
		                                               -FieldClassRowDistanceCm, 0.f);
		FVector Ground = Wanted;
		GlobalAbilityHelpers::TryFindGroundLocation(this, Wanted, Ground);
		M_SpawnedFieldClasses.Add(World->SpawnActor<ACPPResourceMaster>(FieldClass, FTransform(Ground),
		                                                                SpawnParameters));
	}
	Check(M_SpawnedFieldClasses.Num() > 0, TEXT("field_classes_spawned"),
	      FString::Printf(TEXT("classes=%d files=%d"), M_SpawnedFieldClasses.Num(), PackageFiles.Num()));
}

void UHarvesterCargoDumpTestSubsystem::CheckEveryFieldClass()
{
	for (const TWeakObjectPtr<ACPPResourceMaster>& EachField : M_SpawnedFieldClasses)
	{
		ACPPResourceMaster* Field = EachField.Get();
		const UResourceComponent* Resource = IsValid(Field) ? Field->GetResourceComponent() : nullptr;
		if (not IsValid(Resource))
		{
			Check(false, TEXT("field_class_amount_multiplied"), GetNameSafe(Field) + TEXT(" no resource component"));
			continue;
		}
		const ERTSResourceType Type = Resource->GetResourceType();
		const int32 Multiplier = Type == ERTSResourceType::Resource_Radixite
			                         ? ResourceFieldAmount::RadixiteMultiplier
			                         : Type == ERTSResourceType::Resource_Metal
			                         ? ResourceFieldAmount::MetalMultiplier
			                         : 1;
		const int32 Amount = Resource->GetTotalAmount();
		// Equal to the amount BeginPlay multiplied: nothing set it again afterwards.
		Check(Amount > 0 && Amount == HarvesterCargoDumpTestPrivate::ExpectedFieldAmount(*Resource, Multiplier)
		      && Amount == Resource->GetOriginalTotalAmount(),
		      TEXT("field_class_amount_multiplied"),
		      FString::Printf(TEXT("%s type=%s amount=%d at_bonus=%d x%d"), *Field->GetClass()->GetName(),
		                      *UEnum::GetValueAsString(Type), Amount, Resource->GetOriginalTotalAmount(), Multiplier));
		Field->Destroy();
	}
	M_SpawnedFieldClasses.Empty();
}

void UHarvesterCargoDumpTestSubsystem::CheckFieldAmountBonus()
{
	const ACPPGameState* GameState = GetWorld()->GetGameState<ACPPGameState>();
	const UGameResourceManager* GameResources = IsValid(GameState) ? GameState->GetGameResourceManager() : nullptr;
	if (not IsValid(GameResources))
	{
		Check(false, TEXT("game_resource_manager"));
		return;
	}
	int32 CheckedFields = 0;
	for (const TWeakObjectPtr<UResourceComponent>& Resource : GameResources->GetCopyOfMapResources())
	{
		if (not Resource.IsValid())
		{
			continue;
		}
		const ERTSResourceType Type = Resource->GetResourceType();
		const int32 Multiplier = Type == ERTSResourceType::Resource_Radixite
			                         ? ResourceFieldAmount::RadixiteMultiplier
			                         : Type == ERTSResourceType::Resource_Metal
			                         ? ResourceFieldAmount::MetalMultiplier
			                         : 0;
		if (Multiplier == 0)
		{
			continue;
		}
		const UResourceComponent* Archetype = Cast<UResourceComponent>(Resource->GetArchetype());
		const int32 ArchetypeAmount = IsValid(Archetype) ? Archetype->GetTotalAmount() : -1;
		++CheckedFields;
		Check(Resource->GetTotalAmount() > 0 && Resource->GetTotalAmount() ==
		      HarvesterCargoDumpTestPrivate::ExpectedFieldAmount(*Resource.Get(), Multiplier),
		      TEXT("field_amount_multiplied"), FString::Printf(TEXT("%s type=%s amount=%d archetype_amount=%d x%d"),
			      *GetNameSafe(Resource->GetOwner()), *Global_GetResourceTypeAsString(Type),
			      Resource->GetTotalAmount(), ArchetypeAmount, Multiplier));
	}
	Check(CheckedFields > 0, TEXT("fields_on_map"), FString::FromInt(CheckedFields));
}

void UHarvesterCargoDumpTestSubsystem::CheckMissingAmountMessages()
{
	using namespace HarvesterCargoDumpTestPrivate;
	UPlayerResourceManager* ResourceManager = FRTS_Statics::GetPlayerResourceManager(this);
	if (not IsValid(ResourceManager))
	{
		Check(false, TEXT("player_resource_manager"));
		return;
	}
	const int32 Owned = ResourceManager->GetResourceAmount(ERTSResourceType::Resource_Radixite);
	TMap<ERTSResourceType, int32> Cost;
	Cost.Add(ERTSResourceType::Resource_Radixite, Owned + MissingProbe);
	const EPlayerError Error = ResourceManager->GetCanPayForCost(Cost);
	const int32 Missing = ResourceManager->GetMissingAmountOfFailedPayment(ERTSResourceType::Resource_Radixite);
	Check(Error == EPlayerError::Error_NotEnoughRadixite && Missing == MissingProbe, TEXT("missing_amount_recorded"),
	      FString::Printf(TEXT("owned=%d missing=%d"), Owned, Missing));
	const FString Message = FInsufficientResourceText::AppendMissingAmount(TEXT("Not Enough Radixite"), Missing);
	Check(Message == FString::Printf(TEXT("Not Enough Radixite (%d missing)"), MissingProbe), TEXT("message_text"),
	      Message);
	Check(ResourceManager->GetMissingAmountOfFailedPayment(ERTSResourceType::Resource_Metal) == 0,
	      TEXT("other_resource_not_reported"));
	TMap<ERTSResourceType, int32> RemainingCost;
	RemainingCost.Add(ERTSResourceType::Resource_Radixite, Owned + RemainingProbe);
	const int32 MissingToFinish = FInsufficientResourceText::GetMissingAmountToFinish(
		*ResourceManager, EPlayerError::Error_NotEnoughRadixite, RemainingCost);
	Check(MissingToFinish == RemainingProbe, TEXT("site_missing_to_finish"), FString::FromInt(MissingToFinish));
	if (ACPPController* Controller = FRTS_Statics::GetRTSController(GetWorld()))
	{
		// Shows "Not Enough Radixite (123 missing)" on the HUD; logged by the run only as "no crash".
		Controller->DisplayErrorMessage(Error);
	}
}

int32 UHarvesterCargoDumpTestSubsystem::DrainPack(UResourceComponent& PackResource) const
{
	int32 Harvested = 0;
	for (int32 Call = 0; Call < HarvesterCargoDumpTestPrivate::MaxDrainCalls && PackResource.StillContainsResources();
	     ++Call)
	{
		Harvested += PackResource.HarvestResource(MAX_int32, HarvesterYield::HarvestYieldMultiplier);
	}
	return Harvested;
}

UResourceComponent* UHarvesterCargoDumpTestSubsystem::FindRadixiteField() const
{
	const ACPPGameState* GameState = GetWorld()->GetGameState<ACPPGameState>();
	const UGameResourceManager* GameResources = IsValid(GameState) ? GameState->GetGameResourceManager() : nullptr;
	if (not IsValid(GameResources))
	{
		return nullptr;
	}
	UResourceComponent* BestField = nullptr;
	float BestDistanceSquared = TNumericLimits<float>::Max();
	for (const TWeakObjectPtr<UResourceComponent>& Resource : GameResources->GetCopyOfMapResources())
	{
		if (not Resource.IsValid() || Resource->GetResourceType() != ERTSResourceType::Resource_Radixite
			|| not Resource->StillContainsResources())
		{
			continue;
		}
		const float DistanceSquared = FVector2D(Resource->GetResourceLocationNotThreadSafe()).SizeSquared();
		if (DistanceSquared < BestDistanceSquared)
		{
			BestDistanceSquared = DistanceSquared;
			BestField = Resource.Get();
		}
	}
	return BestField;
}

AActor* UHarvesterCargoDumpTestSubsystem::SpawnHarvester(const FVector& Location, const FVector& FacingTarget) const
{
	using namespace HarvesterCargoDumpTestPrivate;
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return nullptr;
	}
	const FTransform SpawnTransform(FRotator(0.f, (FacingTarget - Location).Rotation().Yaw, 0.f),
	                                Location + FVector(0.f, 0.f, HarvesterSpawnLiftCm));
	for (const TCHAR* const Path : HarvesterPaths)
	{
		UClass* HarvesterClass = LoadClass<AActor>(nullptr, Path);
		AActor* Spawned = IsValid(HarvesterClass)
			                  ? FRTSUnitOwnerSpawning::SpawnUnitForPlayer(*World, HarvesterClass, SpawnTransform,
			                                                              HumanPlayer)
			                  : nullptr;
		const UHarvester* Harvester = IsValid(Spawned) ? Spawned->FindComponentByClass<UHarvester>() : nullptr;
		if (IsValid(Harvester) && Harvester->GetCanHarvestResource(ERTSResourceType::Resource_Metal)
			&& Harvester->GetCanHarvestResource(ERTSResourceType::Resource_Radixite))
		{
			UE_LOG(LogRTSCargoDumpTest, Display, TEXT("RTS_CARGO_DUMP_TEST harvester=%s"), *Spawned->GetName());
			return Spawned;
		}
		if (IsValid(Spawned))
		{
			Spawned->Destroy();
		}
	}
	return nullptr;
}

void UHarvesterCargoDumpTestSubsystem::StartGameAndUnpause() const
{
	ACPPController* Controller = FRTS_Statics::GetRTSController(GetWorld());
	UPlayerStartGameControl* StartGameControl = IsValid(Controller)
		                                            ? Controller->FindComponentByClass<UPlayerStartGameControl>()
		                                            : nullptr;
	if (IsValid(StartGameControl) && StartGameControl->GetIsWaitingForPlayerToStart())
	{
		StartGameControl->PlayerStartedGame();
	}
	if (IsValid(Controller) && Controller->GetIsGameOnPause())
	{
		Controller->PauseGame(ERTSPauseGameOptions::ForceUnpause);
	}
}

float UHarvesterCargoDumpTestSubsystem::GetPhaseSeconds() const
{
	const UWorld* World = GetWorld();
	return IsValid(World) && M_PhaseStartSeconds >= 0.f ? World->GetTimeSeconds() - M_PhaseStartSeconds : 0.f;
}

void UHarvesterCargoDumpTestSubsystem::EnterPhase(const EHarvesterCargoDumpTestPhase NewPhase)
{
	M_Phase = NewPhase;
	const UWorld* World = GetWorld();
	M_PhaseStartSeconds = IsValid(World) ? World->GetTimeSeconds() : 0.f;
}

void UHarvesterCargoDumpTestSubsystem::Check(const bool bCondition, const FString& Description, const FString& Details)
{
	M_FailedCheckCount += bCondition ? 0 : 1;
	UE_LOG(LogRTSCargoDumpTest, Display, TEXT("RTS_CARGO_DUMP_TEST check=%s %s %s"),
	       bCondition ? TEXT("PASS") : TEXT("FAIL"), *Description, *Details);
}

void UHarvesterCargoDumpTestSubsystem::Finish()
{
	M_Phase = EHarvesterCargoDumpTestPhase::Inactive;
	UE_LOG(LogRTSCargoDumpTest, Display, TEXT("RTS_CARGO_DUMP_TEST RESULT %s failed_checks=%d"),
	       M_FailedCheckCount == 0 ? TEXT("PASS") : TEXT("FAIL"), M_FailedCheckCount);
	bM_IsExitPending = true;
	M_ExitFramesLeft = HarvesterCargoDumpTestPrivate::FramesBeforeExit;
}

void UHarvesterCargoDumpTestSubsystem::TickExitPending()
{
	if (--M_ExitFramesLeft > 0)
	{
		return;
	}
	bM_IsExitPending = false;
	FPlatformMisc::RequestExit(false, TEXT("HarvesterCargoDumpValidate"));
}

#else

bool UHarvesterCargoDumpTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return false;
}

void UHarvesterCargoDumpTestSubsystem::Tick(float DeltaTime)
{
}

TStatId UHarvesterCargoDumpTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UHarvesterCargoDumpTestSubsystem, STATGROUP_Tickables);
}

#endif
