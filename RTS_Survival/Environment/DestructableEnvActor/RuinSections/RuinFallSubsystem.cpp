// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RuinFallSubsystem.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "ProfilingDebugging/ScopedTimers.h"
#include "RTS_Survival/Environment/DestructableEnvActor/DestructableEnvActor.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "RuinLookWarmUp.h"
#include "RuinSectionComponent.h"
#include "RuinSectionSet.h"
#include "TimerManager.h"

// Which houses have sections, the questions other systems ask, and the clock of every fall.
// What a fall looks, sounds and does is in RuinFallImpact.cpp.

namespace RuinFallConstants
{
	// So many falls keep their own chunks; beyond that a section stays in one piece.
	constexpr int32 MaxBreakingFalls = 14;
	// Work of one frame; the step that passes it is the last one.
	constexpr double FrameSeconds = 0.002;
	constexpr float DeepGroundTrace = 3000.f;
	constexpr float HighGroundTrace = 200.f;
}

void URuinFallSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	const UWorld* const World = GetWorld();
	if (World == nullptr || not World->IsGameWorld())
	{
		return;
	}
	const FString Map = UWorld::RemovePIEPrefix(FPackageName::GetShortName(World->GetOutermost()->GetName()));
	const FSoftObjectPath* const Setting = GetDefault<URuinFallProjectSettings>()->CatalogByMap.Find(FName(*Map));
	FSoftObjectPath Path = Setting != nullptr ? *Setting : FSoftObjectPath();
#if RTS_WITH_MAP_TESTS
	// A rehearsal on any map, before the project setting names it. "none" switches the falls off for a comparison.
	FString Rehearsal;
	if (FParse::Value(FCommandLine::Get(), TEXT("RTSRuinFallCatalog="), Rehearsal))
	{
		Path = Rehearsal == TEXT("none") ? FSoftObjectPath() : FSoftObjectPath(Rehearsal);
	}
#endif
	if (Path.IsNull())
	{
		return;
	}
	M_Catalog = Cast<URuinFallCatalog>(Path.TryLoad());
	if (not IsValid(M_Catalog) || not IsValid(M_Catalog->Settings))
	{
		M_Catalog = nullptr;
		RTSFunctionLibrary::ReportError(TEXT("Ruin falls: no usable catalog at ") + Path.ToString() + TEXT(" for map ") + Map);
	}
}

void URuinFallSubsystem::OnWorldBeginPlay(UWorld& World)
{
	Super::OnWorldBeginPlay(World);
	if (M_Catalog == nullptr || not IsValid(M_Catalog->Settings))
	{
		return;
	}
	// In the next tick: the walls find their meshes at their own begin play.
	World.GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this]
	{
		AActor* const Holder = GetRubbleActor();
		if (IsValid(Holder))
		{
			M_LookWarmUp = NewObject<URuinLookWarmUp>(this);
			M_LookWarmUp->Start(*Holder, *M_Catalog->Settings);
		}
	}));
}

void URuinFallSubsystem::Deinitialize()
{
	if (IsValid(M_LookWarmUp))
	{
		M_LookWarmUp->Stop();
	}
	Super::Deinitialize();
}

int32 URuinFallSubsystem::GetWaitingLooks() const
{
	return IsValid(M_LookWarmUp) ? M_LookWarmUp->GetWaiting() : 0;
}

bool URuinFallSubsystem::GetIsLookReadyOrAsk(const UStaticMeshComponent& Mesh) const
{
	return not IsValid(M_LookWarmUp) || M_LookWarmUp->GetIsReadyOrAsk(FRuinLook::From(Mesh));
}

bool URuinFallSubsystem::GetIsLookReady(const UStaticMeshComponent& Mesh) const
{
	return not IsValid(M_LookWarmUp) || M_LookWarmUp->GetIsReady(FRuinLook::From(Mesh));
}

bool URuinFallSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

ETickableTickType URuinFallSubsystem::GetTickableTickType() const
{
	return IsTemplate() ? ETickableTickType::Never : ETickableTickType::Conditional;
}

bool URuinFallSubsystem::IsTickable() const
{
	return not M_Falls.IsEmpty() || not M_NewFalls.IsEmpty() || not M_WaitingBreaks.IsEmpty();
}

TStatId URuinFallSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(URuinFallSubsystem, STATGROUP_Tickables);
}

// ---------------------------------------------------------------- which houses

URuinSectionComponent* URuinFallSubsystem::AddSectionsTo(ADestructableEnvActor& House)
{
	const UWorld* const World = House.GetWorld();
	const URuinFallSubsystem* const Falls = World != nullptr ? World->GetSubsystem<URuinFallSubsystem>() : nullptr;
	URuinSectionSet* const Set = Falls != nullptr && Falls->M_Catalog != nullptr ? Falls->M_Catalog->FindSet(House) : nullptr;
	if (Set == nullptr)
	{
		return nullptr;
	}
	URuinSectionComponent* const Sections = NewObject<URuinSectionComponent>(&House, TEXT("RuinSections"), RF_Transient);
	Sections->SectionSet = Set;
	Sections->Settings = Falls->M_Catalog->Settings;
	Sections->RegisterComponent();
	return Sections;
}

const URuinSectionSet* URuinFallSubsystem::FindSet(const AActor& Ruin) const
{
	return M_Catalog != nullptr ? M_Catalog->FindSet(Ruin) : nullptr;
}

const URuinSectionComponent* URuinFallSubsystem::FindSections(const AActor& Ruin) const
{
	const URuinSectionComponent* const Sections = M_Catalog != nullptr ? Ruin.FindComponentByClass<URuinSectionComponent>() : nullptr;
	return Sections != nullptr && Sections->GetIsUsable() ? Sections : nullptr;
}

bool URuinFallSubsystem::GetIsSectionRuin(const AActor& Actor)
{
	const UWorld* const World = Actor.GetWorld();
	const URuinFallSubsystem* const Falls = World != nullptr ? World->GetSubsystem<URuinFallSubsystem>() : nullptr;
	return Falls != nullptr && Falls->FindSet(Actor) != nullptr;
}

// ---------------------------------------------------------------- questions of other systems

#if WITH_DEV_AUTOMATION_TESTS
void URuinFallSubsystem::SetCatalogForTest(URuinFallCatalog& Catalog)
{
	M_Catalog = &Catalog;
}
#endif

float URuinFallSubsystem::WearDownRuinNear(AActor& Ruin, const FVector& Point, const float RadiusCm, const float Damage)
{
	URuinSectionComponent* const Sections = const_cast<URuinSectionComponent*>(FindSections(Ruin));
	return Sections != nullptr && Damage > 0.f ? Sections->HostWearDown(Point, RadiusCm, Damage) : 0.f;
}

bool URuinFallSubsystem::GetNextToWearDown(const AActor& Ruin, const FVector& Point, const float RadiusCm, float& OutHealth,
                                           FVector& OutMiddle) const
{
	OutHealth = 0.f;
	OutMiddle = FVector::ZeroVector;
	const URuinSectionComponent* const Sections = FindSections(Ruin);
	return Sections != nullptr && Sections->GetNextToWearDown(Point, RadiusCm, OutHealth, OutMiddle);
}

float URuinFallSubsystem::GetStandingShare(const AActor& Ruin) const
{
	const URuinSectionComponent* const Sections = FindSections(Ruin);
	return Sections != nullptr ? Sections->GetModel().GetStandingShare() : 1.f;
}

float URuinFallSubsystem::GetHealthLeft(const AActor& Ruin) const
{
	const URuinSectionComponent* const Sections = FindSections(Ruin);
	return Sections != nullptr ? Sections->GetModel().GetHealthLeft() : 0.f;
}

float URuinFallSubsystem::GetTotalHealth(const AActor& Ruin) const
{
	const URuinSectionComponent* const Sections = FindSections(Ruin);
	return Sections != nullptr ? Sections->GetModel().GetTotalHealth() : 0.f;
}

int32 URuinFallSubsystem::GetSectionAt(const AActor& Ruin, const FVector& Point) const
{
	// From the data alone: other systems ask before the houses have begun play.
	const URuinSectionSet* const Set = FindSet(Ruin);
	if (Set == nullptr)
	{
		return INDEX_NONE;
	}
	return Set->FindHolder(Ruin.GetActorTransform().InverseTransformPosition(Point), [Set](const int32 Section)
	{
		return not Set->Sections[Section].GetIsHeap();
	});
}

bool URuinFallSubsystem::GetIsSectionStanding(const AActor& Ruin, const int32 Section) const
{
	const URuinSectionComponent* const Sections = FindSections(Ruin);
	return Sections == nullptr || Sections->GetModel().GetIsStanding(Section);
}

void URuinFallSubsystem::GetStandingBoxes(const AActor& Ruin, TArray<FBox>& OutBoxes) const
{
	const URuinSectionComponent* const Sections = FindSections(Ruin);
	const int32 Count = Sections != nullptr ? Sections->GetModel().Num() : 0;
	for (int32 Section = 0; Section < Count; ++Section)
	{
		if (Sections->GetModel().GetIsWallStanding(Section))
		{
			OutBoxes.Add(Sections->GetWorldBounds(Section));
		}
	}
}

void URuinFallSubsystem::GetVisibleMeshes(const AActor& Ruin, TArray<UStaticMeshComponent*>& OutMeshes) const
{
	if (const URuinSectionComponent* const Sections = FindSections(Ruin))
	{
		// Whoever asks wants to dress it.
		const_cast<URuinFallSubsystem*>(this)->RevealBackWall(Ruin);
		Sections->GetVisibleMeshes(OutMeshes);
	}
}

void URuinFallSubsystem::GetRubbleMeshes(TArray<UStaticMeshComponent*>& OutMeshes) const
{
	for (const auto& Pair : M_Rubble)
	{
		if (IsValid(Pair.Value))
		{
			OutMeshes.Add(Pair.Value);
		}
	}
}

int32 URuinFallSubsystem::GetRubbleCount() const
{
	int32 Count = 0;
	for (const auto& Pair : M_Rubble)
	{
		Count += IsValid(Pair.Value) ? Pair.Value->GetInstanceCount() : 0;
	}
	return Count;
}

// ---------------------------------------------------------------- one fall

float URuinFallSubsystem::FindGround(const URuinSectionComponent& Ruin, const int32 Section) const
{
	const FBox Box = Ruin.GetWorldBounds(Section);
	const float HouseZ = static_cast<float>(Ruin.GetHouseTransform().GetLocation().Z);
	const FVector Middle = Box.GetCenter();
	const FVector From(Middle.X, Middle.Y, HouseZ + RuinFallConstants::HighGroundTrace);
	const FVector To(Middle.X, Middle.Y, HouseZ - RuinFallConstants::DeepGroundTrace);
	FHitResult Hit;
	const FCollisionQueryParams Query(SCENE_QUERY_STAT(RuinFallGround), false, Ruin.GetOwner());
	const bool bHit = GetWorld()->LineTraceSingleByChannel(Hit, From, To, COLLISION_TRACE_LANDSCAPE, Query);
	return bHit ? static_cast<float>(Hit.ImpactPoint.Z) : HouseZ;
}

void URuinFallSubsystem::StartFall(URuinSectionComponent& Ruin, const FRuinFall& Fall, const bool bEffects)
{
	const FScopedDurationTimer Part(M_PartSeconds[int32(ERuinCost::Start)]);
	FRuinActiveFall Active;
	Active.Ruin = &Ruin;
	Active.Fall = Fall;
	const FRuinSectionRow& Row = Ruin.GetRow(Fall.Section);
	Active.Motion.Start(Row.GetBounds(), Ruin.GetHouseTransform(), Fall, FindGround(Ruin, Fall.Section), Row.bOnGround);
	FRuinSectionEvent& Event = Active.Event;
	Event.Ruin = Ruin.GetOwner();
	Event.Section = Fall.Section;
	Event.StoodIn = Ruin.GetWorldBounds(Fall.Section);
	Event.LiesIn = Event.StoodIn;
	Event.FallDirection = Active.Motion.GetDirection();
	Event.bWasLast = not Ruin.GetModel().GetHasStandingWall();
	Event.bWornDown = Fall.bWornDown;
	Event.bSilentCopy = not bEffects;
	Active.bIsCoated = Fall.bWornDown || Ruin.GetHasCoat(Fall.Section);
	OnSectionLoosened.Broadcast(Event);
	if (bEffects)
	{
		StartCrackEffects(Active);
		M_NewFalls.Add(MoveTemp(Active));
		return;
	}
	// An old fall: only its rubble is left. The same path, so it lies where everybody else has it.
	constexpr float OneStep = 0.25f;
	while (not Active.Motion.Advance(OneStep))
	{
	}
	constexpr bool bWithMeshes = false;
	BreakUp(Active, bWithMeshes);
	Land(Active);
}

bool URuinFallSubsystem::GetHasFrameTime()
{
	double Work = 0.;
	for (const ERuinCost Part : {ERuinCost::Split, ERuinCost::Start, ERuinCost::Hit, ERuinCost::Land, ERuinCost::End})
	{
		Work += GetPartSeconds(Part);
	}
	if (M_WorkFrame != GFrameCounter)
	{
		M_WorkFrame = GFrameCounter;
		M_WorkBefore = Work;
	}
	return Work - M_WorkBefore < RuinFallConstants::FrameSeconds;
}

bool URuinFallSubsystem::TakeHeavyStep()
{
	const bool bMayGo = GetHasFrameTime() || bM_HasFreeStep;
	bM_HasFreeStep = false;
	return bMayGo;
}

bool URuinFallSubsystem::PostponeBreak(URuinSectionComponent& Ruin, const TConstArrayView<uint8> Bytes)
{
	const bool bIsBehindOthers = M_WaitingBreaks.ContainsByPredicate([&Ruin](const FWaitingBreak& Break) { return Break.Ruin.Get() == &Ruin; });
	if (not bIsBehindOthers && GetHasFrameTime())
	{
		return false;
	}
	M_WaitingBreaks.Add({&Ruin, TArray<uint8>(Bytes)});
	return true;
}

void URuinFallSubsystem::ApplyWaitingBreaks(const URuinSectionComponent& Ruin)
{
	for (int32 Index = 0; Index < M_WaitingBreaks.Num();)
	{
		if (M_WaitingBreaks[Index].Ruin.Get() != &Ruin)
		{
			++Index;
			continue;
		}
		const FWaitingBreak Break = MoveTemp(M_WaitingBreaks[Index]);
		M_WaitingBreaks.RemoveAt(Index);
		Break.Ruin->NetApplyWaited(Break.Bytes);
	}
}

void URuinFallSubsystem::ApplyNextBreaks()
{
	bool bIsFirst = true;
	while (not M_WaitingBreaks.IsEmpty() && (bIsFirst || GetHasFrameTime()))
	{
		bIsFirst = false;
		const FWaitingBreak Break = MoveTemp(M_WaitingBreaks[0]);
		M_WaitingBreaks.RemoveAt(0);
		if (Break.Ruin.IsValid())
		{
			Break.Ruin->NetApplyWaited(Break.Bytes);
		}
	}
}

void URuinFallSubsystem::Tick(const float DeltaTime)
{
	Super::Tick(DeltaTime);
	const FScopedDurationTimer Cost(M_CostSeconds);
	bM_HasFreeStep = true;
	ApplyNextBreaks();
	M_Falls.Append(MoveTemp(M_NewFalls));
	M_NewFalls.Reset();
	for (int32 Index = 0; Index < M_Falls.Num(); ++Index)
	{
		if (IsValid(M_Falls[Index].Ruin) && IsValid(M_Falls[Index].Ruin->GetOwner()))
		{
			TickFall(M_Falls[Index], DeltaTime);
		}
	}
	for (int32 Index = M_Falls.Num() - 1; Index >= 0; --Index)
	{
		FRuinActiveFall& Active = M_Falls[Index];
		const bool bIsOrphan = not IsValid(Active.Ruin) || not IsValid(Active.Ruin->GetOwner());
		if (not bIsOrphan && not (Active.bHasHit && Active.Break.GetIsDone() && TakeHeavyStep()))
		{
			continue;
		}
		const FScopedDurationTimer Part(M_PartSeconds[int32(ERuinCost::End)]);
		URuinSectionComponent* const Ruin = Active.Ruin;
		EndFall(Active);
		M_Falls.RemoveAt(Index);
		if (not bIsOrphan)
		{
			SinkHeap(*Ruin);
		}
	}
}

void URuinFallSubsystem::TickFall(FRuinActiveFall& Active, const float DeltaTime)
{
	if (not Active.bHasHit)
	{
		const ERuinFallStage Before = Active.Motion.GetStage();
		const bool bHits = Active.Motion.Advance(DeltaTime);
		Active.Ruin->MoveSection(Active.Fall.Section, Active.Motion.GetPieceTransform());
		TickDust(Active, DeltaTime);
		if (Before == ERuinFallStage::Crack && Active.Motion.GetStage() != Before)
		{
			StartMoveEffects(Active);
		}
		Active.bHitWaits |= bHits;
		if (Active.bHitWaits && TakeHeavyStep())
		{
			HitGround(Active);
		}
		return;
	}
	Active.Break.Advance(DeltaTime);
	for (int32 Chunk = 0; Chunk < Active.ChunkMeshes.Num(); ++Chunk)
	{
		if (IsValid(Active.ChunkMeshes[Chunk]))
		{
			Active.ChunkMeshes[Chunk]->SetWorldTransform(Active.Break.GetTransform(Chunk));
		}
	}
	if (Active.Break.GetIsSinking() && not Active.bHasLanded && not Active.bIsHeap && TakeHeavyStep())
	{
		Land(Active);
	}
}

void URuinFallSubsystem::HitGround(FRuinActiveFall& Active)
{
	const FScopedDurationTimer Part(M_PartSeconds[int32(ERuinCost::Hit)]);
	constexpr bool bWithMeshes = true;
	BreakUp(Active, bWithMeshes);
	StartImpactEffects(Active);
	HarmUnder(Active);
}

void URuinFallSubsystem::BreakUp(FRuinActiveFall& Active, const bool bWithMeshes)
{
	const FRuinSectionRow& Row = Active.Ruin->GetRow(Active.Fall.Section);
	int32 Breaking = 0;
	for (const FRuinActiveFall& Other : M_Falls)
	{
		Breaking += Other.ChunkMeshes.Num() > 1 ? 1 : 0;
	}
	// Rubble must not depend on how much falls at once: the motion always has all chunks, only the meshes may be one.
	const bool bInChunks = Row.Chunks.Num() > 1 && Breaking < RuinFallConstants::MaxBreakingFalls;
	TArray<FBox> Bounds;
	TArray<UStaticMesh*> Meshes;
	if (Row.Chunks.Num() > 1 && (bInChunks || not bWithMeshes))
	{
		for (const FRuinChunkRow& Chunk : Row.Chunks)
		{
			Bounds.Emplace(Chunk.BoundsMin, Chunk.BoundsMax);
			Meshes.Add(Chunk.Mesh);
		}
	}
	else
	{
		Bounds.Add(Row.GetBounds());
		Meshes.Add(Row.Mesh);
	}
	const int32 Seed = Active.Fall.Section * 256 + Active.Fall.Yaw;
	Active.Break.Start(Bounds, Active.Motion, Seed);
	Active.Event.LiesIn = Active.Motion.GetWorldBox();
	Active.bHasHit = true;
	if (bWithMeshes)
	{
		TArray<FTransform> Places;
		for (int32 Chunk = 0; Chunk < Meshes.Num(); ++Chunk)
		{
			Places.Add(Active.Break.GetTransform(Chunk));
		}
		Active.Ruin->MakeChunkMeshes(Active.Fall.Section, Meshes, Places, Active.ChunkMeshes);
	}
	Active.Ruin->FinishSection(Active.Fall.Section, Active.Event.bSilentCopy);
}

void URuinFallSubsystem::Land(FRuinActiveFall& Active)
{
	const FScopedDurationTimer Part(M_PartSeconds[int32(ERuinCost::Land)]);
	Active.bHasLanded = true;
	LeaveRubble(Active);
	RescanCover(Active);
	// Two walls that break at the same moment both leave nothing standing; only the one that lands last says so.
	const auto IsOtherOfRuin = [&Active](const FRuinActiveFall& Other)
	{
		return &Other != &Active && Other.Ruin == Active.Ruin && not Other.bHasLanded;
	};
	Active.Event.bWasLast = Active.Event.bWasLast && not M_Falls.ContainsByPredicate(IsOtherOfRuin)
		&& not M_NewFalls.ContainsByPredicate(IsOtherOfRuin);
	OnSectionLanded.Broadcast(Active.Event);
}

void URuinFallSubsystem::EndFall(FRuinActiveFall& Active)
{
	for (UStaticMeshComponent* const Mesh : Active.ChunkMeshes)
	{
		if (IsValid(Mesh))
		{
			Mesh->DestroyComponent();
		}
	}
	Active.ChunkMeshes.Reset();
}

void URuinFallSubsystem::SinkHeap(URuinSectionComponent& Ruin)
{
	const auto IsOfRuin = [&Ruin](const FRuinActiveFall& Other) { return Other.Ruin == &Ruin; };
	const bool bStillFalling = M_Falls.ContainsByPredicate(IsOfRuin) || M_NewFalls.ContainsByPredicate(IsOfRuin);
	int32 Heap = INDEX_NONE;
	if (bStillFalling || not Ruin.TryTakeHeap(Heap))
	{
		return;
	}
	FRuinActiveFall Active;
	Active.Ruin = &Ruin;
	Active.Fall.Section = Heap;
	Active.bIsHeap = true;
	Active.bHasHit = true;
	Active.bHasLanded = true;
	Active.Break.StartSinking(Ruin.GetRow(Heap).GetBounds(), Ruin.GetHouseTransform());
	Ruin.MakeChunkMeshes(Heap, {Ruin.GetRow(Heap).Mesh}, {Active.Break.GetTransform(0)}, Active.ChunkMeshes);
	constexpr bool bSilent = false;
	Ruin.FinishSection(Heap, bSilent);
	M_NewFalls.Add(MoveTemp(Active));
}
