// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderOwnedUnits.h"

#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/Buildings/FieldTrench/RTSFieldTrench.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/FieldConstructionAbilityComponent/FieldConstructionActor/FieldConstruction.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Skirmish/SkirmishMatchSubsystem.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadReplacement.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderOwnedObjects.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderAircraft.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderPlacement.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"
#include "TimerManager.h"
#include "WorldBuilderMissionSubsystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogWorldBuilderOwnedUnits, Log, All);

namespace WorldBuilderOwnedUnitsPrivate
{
	constexpr float StartCheckSeconds = 0.5f;
	// A tank takes longer than this alone, so a map full of them comes one by one while the game runs on.
	constexpr double SpawnSecondsPerFrame = 0.008;
	// Units fall this far onto the ground; exactly on it they could start inside a slope.
	constexpr double UnitLiftCm = 50.0;

	/** Builds an expansion the way the enemy AI does, but in no time: attachments, bonuses and trainers come with that. */
	void FinishExpansion(ABuildingExpansion& Expansion, const FTransform& Transform)
	{
		Expansion.StartFieldDefenseConstruction(Transform.GetLocation(), Transform.Rotator());
		if (Expansion.GetBuildingExpansionStatus() != EBuildingExpansionStatus::BXS_BeingBuild)
		{
			RTSFunctionLibrary::ReportError(TEXT("Custom map: cannot finish the building ") + Expansion.GetName());
			return;
		}
		Expansion.FinishFieldDefenseConstruction();
	}

	/** What an actor has to know before it begins play. */
	void Prepare(AActor& Actor, const FTransform& Transform, const FWorldBuilderCatalogEntry& Entry, const bool bIsAirborne)
	{
		ABuildingExpansion* const Expansion = Cast<ABuildingExpansion>(&Actor);
		if (IsValid(Expansion) && not Entry.bSkipsConstruction)
		{
			Expansion->PrepareForStandaloneConstruction();
			return;
		}
		ANomadicVehicle* const Truck = Cast<ANomadicVehicle>(&Actor);
		if (IsValid(Truck) && not WorldBuilderOwnedObjects::GetIsUnit(Entry.Category))
		{
			Truck->StartAsBuildingAt(Transform);
			return;
		}
		if (Entry.GetIsAircraft())
		{
			WorldBuilderAircraft::SetIsAirborne(Actor, bIsAirborne);
		}
	}

	/**
	 * Lays out the places of the soldiers, as for a squad out of a barracks. Vehicles and aircraft do without: they stand
	 * where they were made, like those in the levels of the game, and this would turn them to another side.
	 */
	void ReleaseSquad(ASquadController& Squad)
	{
		constexpr float UnselectableSeconds = 1.f;
		// The squad looks from its place to where it goes, so a step ahead keeps the direction that the author chose.
		constexpr double StepAheadCm = 100.0;
		const FVector Ahead = FRotator(0.0, Squad.GetActorRotation().Yaw, 0.0).Vector() * StepAheadCm;
		Squad.OnRTSUnitSpawned(true, 0.f, FVector::ZeroVector);
		Squad.OnRTSUnitSpawned(false, UnselectableSeconds, Squad.GetActorLocation() + Ahead);
	}
}

bool UWorldBuilderOwnedUnits::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* const World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

void UWorldBuilderOwnedUnits::Init(const TSharedRef<FWorldBuilderDocument>& Document, UWorldBuilderTerrain& Terrain)
{
	if (GetWorld()->GetNetMode() == NM_Client)
	{
		return;
	}
	M_Document = Document;
	M_Terrain = &Terrain;
	bM_HasFinished = false;
}

void UWorldBuilderOwnedUnits::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (not M_Document.IsValid())
	{
		return;
	}
	M_ReplacedHandle = SquadReplacement::OnReplaced().AddUObject(this, &UWorldBuilderOwnedUnits::HandleSquadReplaced);
	constexpr bool bLoops = true;
	InWorld.GetTimerManager().SetTimer(M_StartTimerHandle, this, &UWorldBuilderOwnedUnits::TryStart,
	                                   WorldBuilderOwnedUnitsPrivate::StartCheckSeconds, bLoops);
}

void UWorldBuilderOwnedUnits::Deinitialize()
{
	SquadReplacement::OnReplaced().Remove(M_ReplacedHandle);
	if (M_Classes.IsValid())
	{
		M_Classes->CancelHandle();
	}
	Super::Deinitialize();
}

// ----------------------------------------------------------------------------------------------------------- Start

bool UWorldBuilderOwnedUnits::GetArePlayersKnown() const
{
	if (M_Document->Header.Type == EWorldBuilderMapType::Skirmish)
	{
		const USkirmishMatchSubsystem* const Match = GetWorld()->GetSubsystem<USkirmishMatchSubsystem>();
		return IsValid(Match) && not Match->GetResolvedPlayers().IsEmpty();
	}
	// In co-op the mission starts when both people have arrived.
	const UWorldBuilderMissionSubsystem* const Mission = GetWorld()->GetSubsystem<UWorldBuilderMissionSubsystem>();
	return IsValid(Mission) && Mission->GetIsMissionRunning();
}

void UWorldBuilderOwnedUnits::TryStart()
{
	const bool bCanSpawn = IsValid(FRTS_Statics::GetAsyncSpawner(this)) && IsValid(UWorldBuilderCatalog::Get());
	if (not bCanSpawn || not GetArePlayersKnown())
	{
		return;
	}
	GetWorld()->GetTimerManager().ClearTimer(M_StartTimerHandle);
	ListObjects();
	const UWorldBuilderCatalog& Catalog = *UWorldBuilderCatalog::Get();
	TArray<FSoftObjectPath> Paths;
	for (const FComing& Coming : M_Coming)
	{
		Paths.AddUnique(Catalog.FindEntry(M_Document->Objects[Coming.Object].CatalogId)->ActorClass.ToSoftObjectPath());
	}
	if (Paths.IsEmpty())
	{
		bM_HasFinished = true;
		return;
	}
	M_Classes = UAssetManager::GetStreamableManager().RequestAsyncLoad(
		Paths, FStreamableDelegate::CreateUObject(this, &UWorldBuilderOwnedUnits::HandleClassesLoaded));
	if (not M_Classes.IsValid())
	{
		RTSFunctionLibrary::ReportError(TEXT("Custom map: the placed units could not be loaded."));
		bM_HasFinished = true;
	}
}

void UWorldBuilderOwnedUnits::ListObjects()
{
	const UWorldBuilderCatalog& Catalog = *UWorldBuilderCatalog::Get();
	const USkirmishMatchSubsystem* const Match = GetWorld()->GetSubsystem<USkirmishMatchSubsystem>();
	const TArray<FSkirmishResolvedPlayer> Players = IsValid(Match) ? Match->GetResolvedPlayers()
	                                                               : TArray<FSkirmishResolvedPlayer>();
	TMap<EWorldBuilderOwner, int32> LeftOut;
	const TArray<int32> Objects = WorldBuilderOwnedObjects::ListForMatch(*M_Document, Catalog, LeftOut);
	for (const int32 Index : Objects)
	{
		const EWorldBuilderOwner Owner = WorldBuilderOwnedObjects::GetOwner(*M_Document, Catalog, M_Document->Objects[Index]);
		const int32 Player = WorldBuilderOwnedObjects::GetPlayer(Owner, M_Document->Header.Type, Players);
		if (Player != INDEX_NONE)
		{
			M_Coming.Add({Index, Player});
		}
	}
	for (const TPair<EWorldBuilderOwner, int32>& Each : LeftOut)
	{
		RTSFunctionLibrary::ReportError(FString::Printf(TEXT("Custom map: %d placed units of owner %d are over the limit."),
		                                                Each.Value, static_cast<int32>(Each.Key)));
	}
	UE_LOG(LogWorldBuilderOwnedUnits, Display, TEXT("RTS_CUSTOM_UNITS placed=%d come=%d"), Objects.Num(), M_Coming.Num());
}

// ----------------------------------------------------------------------------------------------------------- Spawn

void UWorldBuilderOwnedUnits::HandleClassesLoaded()
{
	SpawnNext();
}

void UWorldBuilderOwnedUnits::SpawnNext()
{
	const UWorldBuilderCatalog& Catalog = *UWorldBuilderCatalog::Get();
	const double EndSeconds = FPlatformTime::Seconds() + WorldBuilderOwnedUnitsPrivate::SpawnSecondsPerFrame;
	do
	{
		const FComing& Coming = M_Coming[M_NextComing++];
		const FWorldBuilderObject& Object = M_Document->Objects[Coming.Object];
		AActor* const Actor = SpawnObject(Object, *Catalog.FindEntry(Object.CatalogId), Coming.Player);
		if (not IsValid(Actor))
		{
			RTSFunctionLibrary::ReportError(TEXT("Custom map: could not make the placed ") + Object.CatalogId.ToString());
			continue;
		}
		M_Actors.Add(Object.Key, Actor);
		M_Players.Add(Object.Key, Coming.Player);
	}
	while (M_Coming.IsValidIndex(M_NextComing) && FPlatformTime::Seconds() < EndSeconds);
	if (M_Coming.IsValidIndex(M_NextComing))
	{
		GetWorld()->GetTimerManager().SetTimerForNextTick(this, &UWorldBuilderOwnedUnits::SpawnNext);
		return;
	}
	bM_HasFinished = true;
	M_Classes.Reset();
	UE_LOG(LogWorldBuilderOwnedUnits, Display, TEXT("RTS_CUSTOM_UNITS made=%d of %d"), M_Actors.Num(), M_Coming.Num());
}

AActor* UWorldBuilderOwnedUnits::SpawnObject(const FWorldBuilderObject& Object, const FWorldBuilderCatalogEntry& Entry,
                                             const int32 Player) const
{
	using namespace WorldBuilderOwnedUnitsPrivate;
	FTransform Transform = WorldBuilderPlacement::GetObjectTransform(*M_Terrain, Entry, Object);
	if (Entry.TrenchPiece != EFieldTrenchPiece::None)
	{
		return SpawnTrench(Transform, Entry, Player);
	}
	const bool bIsUnit = WorldBuilderOwnedObjects::GetIsUnit(Entry.Category);
	if (bIsUnit && not Entry.GetIsAircraft())
	{
		Transform.AddToTranslation(FVector(0.0, 0.0, UnitLiftCm));
	}
	// Buildings stand where the author put them; units step aside for what is in their way.
	const ESpawnActorCollisionHandlingMethod Handling = bIsUnit
		                                                    ? ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn
		                                                    : ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AActor* const Actor = FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
		*GetWorld(), Entry.ActorClass.Get(), Transform, static_cast<uint8>(Player), Handling,
		[&Transform, &Entry, &Object](AActor& New) { Prepare(New, Transform, Entry, Object.bIsAirborne); });
	if (not IsValid(Actor))
	{
		return nullptr;
	}
	if (ASquadController* const Squad = Cast<ASquadController>(Actor))
	{
		ReleaseSquad(*Squad);
	}
	ABuildingExpansion* const Expansion = Cast<ABuildingExpansion>(Actor);
	if (IsValid(Expansion) && not Entry.bSkipsConstruction)
	{
		FinishExpansion(*Expansion, Transform);
	}
	AFieldConstruction* const Barrier = Cast<AFieldConstruction>(Actor);
	if (IsValid(Barrier) && not IsValid(Barrier->FindComponentByClass<URTSComponent>()))
	{
		Barrier->TakeSideOf(Player);
	}
	return Actor;
}

AActor* UWorldBuilderOwnedUnits::SpawnTrench(const FTransform& Transform, const FWorldBuilderCatalogEntry& Entry,
                                             const int32 Player) const
{
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ARTSFieldTrench* const Trench = GetWorld()->SpawnActor<ARTSFieldTrench>(ARTSFieldTrench::StaticClass(), Transform,
	                                                                        SpawnParameters);
	if (not IsValid(Trench))
	{
		return nullptr;
	}
	constexpr float NoTime = 0.f;
	Trench->SetKit(Entry.TrenchKit);
	Trench->SetDigSecondsPerMetre(NoTime);
	FFieldTrenchPiecePlacement Piece;
	Piece.Piece = Entry.TrenchPiece;
	Piece.Location = Transform.GetLocation();
	Piece.Yaw = static_cast<float>(Transform.Rotator().Yaw);
	Piece.LengthCm = FieldTrenchLayout::GetPieceDefinition(Entry.TrenchPiece).LengthCm;
	Trench->StartConstruction({Piece}, Player, {});
	return Trench;
}

// ------------------------------------------------------------------------------------------------------------ Find

TArray<AActor*> UWorldBuilderOwnedUnits::GetActors(const int32 Key) const
{
	const TWeakObjectPtr<AActor>* const Found = M_Actors.Find(Key);
	return Found && Found->IsValid() ? TArray<AActor*>{Found->Get()} : TArray<AActor*>();
}

int32 UWorldBuilderOwnedUnits::GetPlayerOf(const int32 Key) const
{
	const int32* const Player = M_Players.Find(Key);
	return Player ? *Player : INDEX_NONE;
}

void UWorldBuilderOwnedUnits::HandleSquadReplaced(const ASquadController& OldSquad, ASquadController& NewSquad)
{
	if (OldSquad.GetWorld() != GetWorld())
	{
		return;
	}
	for (TPair<int32, TWeakObjectPtr<AActor>>& Each : M_Actors)
	{
		if (Each.Value.Get() == &OldSquad)
		{
			Each.Value = &NewSquad;
			return;
		}
	}
}
