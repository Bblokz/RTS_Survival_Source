// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RuinFallProbe.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/AudioComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/DirectionalLight.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameStateBase.h"
#include "HAL/IConsoleManager.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Crc.h"
#include "Misc/DefaultValueHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "NavigationOctree.h"
#include "NavigationSystem.h"
#include "RTS_Survival/Environment/DestructableEnvActor/DestructableEnvActor.h"
#include "RTS_Survival/Environment/DestructableEnvActor/RuinSections/RuinFallSubsystem.h"
#include "RTS_Survival/Environment/DestructableEnvActor/RuinSections/RuinLookWarmUp.h"
#include "RTS_Survival/Environment/DestructableEnvActor/RuinSections/RuinSectionComponent.h"
#include "RTS_Survival/Environment/DestructableEnvActor/RuinSections/RuinSectionSet.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallHoleDamageComponent.h"
#include "RTS_Survival/Game/Net/Resume/RTSFacetReadback.h"
#include "RTS_Survival/Game/Net/Resume/RTSResumeSession.h"
#include "RTS_Survival/Game/Net/Start/RTSMatchStart.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "Engine/OverlapResult.h"
#include "ShaderCompiler.h"
#include "UnrealClient.h"

DEFINE_LOG_CATEGORY_STATIC(LogRuinFallProbe, Log, All);

namespace RuinFallProbePrivate
{
	// A 75 mm shell of a Panzer IV before the ruin's own reduction.
	constexpr float TankShell = 221.4f;
	constexpr double WaitSeconds = 25.;
	constexpr double StateSeconds = 10.;
	constexpr double SettleSeconds = 25.;
	constexpr double HostExitSeconds = 25.;
	constexpr double NavSeconds = 6.;
	// Time together before the guest leaves (again), and after its last return.
	constexpr double StaySeconds = 60.;
	constexpr double CompareSeconds = 45.;
	// So many more houses have to be wholly down before it leaves.
	constexpr int32 DownBeforeLeaving = 4;
	// Pictures: frames to load, frames between hits, frames between pictures.
	constexpr int32 ShowLoadFrames = 420;
	constexpr int32 ShowHitFrames = 24;
	constexpr int32 ShowPictureFrames = 2;
	constexpr int32 ShowEndFrames = 210;

	/** @return Pictures a second of game time for a film, 0 for the ordinary pictures: -RTSRuinFallFilm=60 with -fps=60. */
	int32 GetFilmRate()
	{
		int32 Rate = 0;
		FParse::Value(FCommandLine::Get(), TEXT("RTSRuinFallFilm="), Rate);
		return Rate;
	}

	// Of the time the guest stays: the vehicle dies about 10 s before it leaves, the crew while their bodies still lie there.
	constexpr double VehicleDiesBefore = 11.;
	constexpr double CrewDiesBefore = 2.;

	/** The same match without a single shot at a ruin. */
	bool GetHasNoShots()
	{
		return FParse::Param(FCommandLine::Get(), TEXT("RTSRuinFallNoShots"));
	}

	int32 GetWantedLeaves()
	{
		int32 Leaves = 0;
		FParse::Value(FCommandLine::Get(), TEXT("RTSRuinFallLeaves="), Leaves);
		return Leaves;
	}

	/**
	 * @brief The guest leaves then even if too few houses are down, so that a match with little shooting tests its returns too:
	 * -RTSRuinFallLeaveAt=720/1320, by the clock that both sides share.
	 * @param Leave First, second and so on, from 1.
	 */
	bool GetIsLatestTime(const UWorld& World, const int32 Leave)
	{
		FString Text;
		FParse::Value(FCommandLine::Get(), TEXT("RTSRuinFallLeaveAt="), Text);
		TArray<FString> Times;
		Text.ParseIntoArray(Times, TEXT("/"));
		const AGameStateBase* const State = World.GetGameState();
		return State != nullptr && Times.IsValidIndex(Leave - 1) && State->GetServerWorldTimeSeconds() > FCString::Atod(*Times[Leave - 1]);
	}

	FString GetCase()
	{
		FString Case;
		FParse::Value(FCommandLine::Get(), TEXT("RTSRuinFall="), Case);
		return Case;
	}

	// What hangs on a house carries SpotOf_<key> for its SpotHost_<key>; both sides have the same.
	TArray<AActor*> FindSpots(const AActor& House)
	{
		TArray<FName> Wanted;
		for (const FName& Tag : House.Tags)
		{
			FString Text = Tag.ToString();
			if (Text.RemoveFromStart(TEXT("SpotHost_")))
			{
				Wanted.Add(FName(*(TEXT("SpotOf_") + Text)));
			}
		}
		TArray<AActor*> Spots;
		for (TActorIterator<AActor> It(House.GetWorld()); It && not Wanted.IsEmpty(); ++It)
		{
			if (Wanted.ContainsByPredicate([&It](const FName& Tag) { return It->ActorHasTag(Tag); }))
			{
				Spots.Add(*It);
			}
		}
		Spots.Sort([](const AActor& A, const AActor& B) { return A.GetName() < B.GetName(); });
		return Spots;
	}

	bool GetHasWallAt(const UWorld& World, const FVector& Place)
	{
		constexpr float Reach = 100.f;
		TArray<FOverlapResult> Found;
		World.OverlapMultiByObjectType(Found, Place, FQuat::Identity, FCollisionObjectQueryParams(FCollisionObjectQueryParams::AllObjects),
		                                          FCollisionShape::MakeSphere(Reach));
		return Found.ContainsByPredicate([](const FOverlapResult& Result)
		{
			return Cast<ADestructableEnvActor>(Result.GetActor()) != nullptr && Cast<UStaticMeshComponent>(Result.GetComponent()) != nullptr;
		});
	}

	// What has been ended fades and is destroyed a few seconds later. Effects say nothing here: a run without pictures has none.
	// A thing whose wall is gone may still sink away this long; after that it hangs, whatever it was told.
	constexpr double EndingSeconds = 9.;

	FString GetSpotKey(const AActor& Spot)
	{
		for (const FName& Tag : Spot.Tags)
		{
			FString Text = Tag.ToString();
			if (Text.RemoveFromStart(TEXT("SpotOf_")))
			{
				return Text;
			}
		}
		return FString();
	}

	FString GetKind(const AActor& House)
	{
		FString Name = House.GetClass()->GetName();
		Name.RemoveFromStart(TEXT("BP_ParisHaus_"));
		Name.RemoveFromEnd(TEXT("_C"));
		return Name;
	}
}

bool URuinFallProbe::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* const World = Cast<UWorld>(Outer);
	return World != nullptr && World->IsGameWorld() && not RuinFallProbePrivate::GetCase().IsEmpty();
}

TStatId URuinFallProbe::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(URuinFallProbe, STATGROUP_Tickables);
}

void URuinFallProbe::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	const FString Case = RuinFallProbePrivate::GetCase();
	bM_IsGallery = Case == TEXT("Gallery");
	bM_IsCostRun = Case == TEXT("Cost");
	bM_IsShow = Case == TEXT("Show") || bM_IsGallery || bM_IsCostRun;
	if (URuinFallSubsystem* const Falls = InWorld.GetSubsystem<URuinFallSubsystem>())
	{
		Falls->OnSectionLoosened.AddWeakLambda(this, [this](const FRuinSectionEvent& Event) { Watch(TEXT("loosened"), Event); });
		Falls->OnSectionLanded.AddWeakLambda(this, [this](const FRuinSectionEvent& Event) { Watch(TEXT("landed"), Event); });
	}
}

void URuinFallProbe::Watch(const TCHAR* const What, const FRuinSectionEvent& Event)
{
	M_FallsSeen += FCString::Strcmp(What, TEXT("loosened")) == 0 ? 1 : 0;
	if (Event.bWasLast && FCString::Strcmp(What, TEXT("landed")) == 0)
	{
		FNavCheck Check;
		Check.House = Cast<ADestructableEnvActor>(Event.Ruin.Get());
		Check.Section = Event.Section;
		// The old heap has to sink first.
		constexpr double HeapSeconds = 12.;
		Check.At = M_Seconds + HeapSeconds;
		Check.bWhole = true;
		M_NavChecks.Add(Check);
	}
	const FVector Middle = Event.LiesIn.GetCenter();
	const bool bIsLanded = FCString::Strcmp(What, TEXT("landed")) == 0;
	if (bM_HasUnits && Event.Ruin.Get() == M_UnitHouse.Get() && not bIsLanded && M_UnitSection == INDEX_NONE)
	{
		M_UnitSection = Event.Section;
		M_UnitDirection = Event.FallDirection;
		const double GroundZ = Event.Ruin.IsValid() ? Event.Ruin->GetActorLocation().Z : Event.StoodIn.Min.Z;
		M_UnitPlace = FVector(Event.StoodIn.GetCenter().X, Event.StoodIn.GetCenter().Y, GroundZ + 120.);
	}
	else if (bIsLanded && Event.Ruin.Get() == M_UnitHouse.Get() && Event.Section == M_UnitSection)
	{
		M_UnitSection = INDEX_NONE;
		M_UnitHouse.Reset();
	}
	UE_LOG(LogRuinFallProbe, Display, TEXT("RTS_RUINFALL EVENT %s %s section=%d dir=%.2f,%.2f lies=%s last=%d worn=%d silent=%d"), What,
	       *GetNameSafe(Event.Ruin.Get()), Event.Section, Event.FallDirection.X, Event.FallDirection.Y,
	       bIsLanded ? *FString::Printf(TEXT("%.0f,%.0f,%.0f"), Middle.X, Middle.Y, Middle.Z) : TEXT("-"), Event.bWasLast,
	       Event.bWornDown, Event.bSilentCopy);
}

bool URuinFallProbe::GetIsMatchRunning() const
{
	const FRTSMatchStart* const Match = FRTSMatchStart::Find(GetWorld());
	return Match != nullptr && Match->bReleased;
}

URuinSectionComponent* URuinFallProbe::GetSections(const ADestructableEnvActor& House)
{
	URuinSectionComponent* const Sections = House.FindComponentByClass<URuinSectionComponent>();
	return Sections != nullptr && Sections->GetIsUsable() ? Sections : nullptr;
}

TArray<ADestructableEnvActor*> URuinFallProbe::FindHouses() const
{
	TArray<ADestructableEnvActor*> Houses;
	for (TActorIterator<ADestructableEnvActor> It(GetWorld()); It; ++It)
	{
		if (GetSections(**It) != nullptr)
		{
			Houses.Add(*It);
		}
	}
	Houses.Sort([](const ADestructableEnvActor& A, const ADestructableEnvActor& B) { return A.GetName() < B.GetName(); });
	return Houses;
}

int32 URuinFallProbe::ChooseWall(const URuinSectionComponent& Sections)
{
	int32 Best = INDEX_NONE;
	float BestArea = -1.f;
	for (int32 Section = 0; Section < Sections.GetModel().Num(); ++Section)
	{
		const FRuinSectionRow& Row = Sections.GetRow(Section);
		const float Area = Row.WallArea + (Row.bOnGround ? 1000.f : 0.f);
		if (Sections.GetModel().GetIsWallStanding(Section) && Area > BestArea)
		{
			Best = Section;
			BestArea = Area;
		}
	}
	return Best;
}

bool URuinFallProbe::Hit(ADestructableEnvActor& House, const int32 Section, const float Damage) const
{
	const URuinSectionComponent* const Sections = GetSections(House);
	if (Sections == nullptr || Section == INDEX_NONE)
	{
		return false;
	}
	const FBox Box = Sections->GetWorldBounds(Section);
	const FVector Outward = Sections->GetHouseTransform().TransformVectorNoScale(
		Sections->GetRow(Section).Outward.IsNearlyZero() ? FVector::ForwardVector : Sections->GetRow(Section).Outward);
	FVector Aim = Box.GetCenter() + FVector(0., 0., Box.GetExtent().Z * FMath::FRandRange(-0.1f, 0.4f));
	Aim += FVector::CrossProduct(Outward, FVector::UpVector) * FMath::FRandRange(-90.f, 90.f);
	FHitResult Impact;
	const FVector From = Aim + Outward * 1200.;
	const FVector To = Aim - Outward * 900.;
	TArray<UStaticMeshComponent*> Meshes;
	Sections->GetVisibleMeshes(Meshes);
	bool bHasHit = false;
	for (UStaticMeshComponent* const Mesh : Meshes)
	{
		FHitResult Try;
		const bool bTouches = Mesh->LineTraceComponent(Try, From, To, FCollisionQueryParams(SCENE_QUERY_STAT(RuinFallProbe), false));
		if (bTouches && (not bHasHit || Try.Distance < Impact.Distance))
		{
			Impact = Try;
			bHasHit = true;
		}
	}
	if (not bHasHit)
	{
		Impact.ImpactPoint = Aim;
		Impact.Location = Aim;
	}
	const int32 Before = M_FallsSeen;
	const FPointDamageEvent Event(Damage, Impact, -Outward, nullptr);
	AActor& Target = House;
	Target.TakeDamage(Damage, Event, nullptr, nullptr);
	return M_FallsSeen > Before;
}

// ---------------------------------------------------------------- match

void URuinFallProbe::Plan()
{
	if (RuinFallProbePrivate::GetHasNoShots())
	{
		// The same match and the same records without a single fall of ours.
		constexpr double QuietSeconds = 240.;
		M_End = M_Seconds + QuietSeconds;
		M_UnitsAt = M_End + QuietSeconds;
		return;
	}
	const TArray<ADestructableEnvActor*> Houses = FindHouses();
	TSet<FString> Kinds;
	TArray<ADestructableEnvActor*> Rest;
	double At = M_Seconds;
	for (ADestructableEnvActor* const House : Houses)
	{
		const FString Kind = RuinFallProbePrivate::GetKind(*House);
		if (Kinds.Contains(Kind))
		{
			Rest.Add(House);
			continue;
		}
		Kinds.Add(Kind);
		M_Strikes.Add({House, At += 1.5, 0});
	}
	UE_LOG(LogRuinFallProbe, Display, TEXT("RTS_RUINFALL PLAN houses=%d kinds=%d"), Houses.Num(), Kinds.Num());
	// The second house of every kind: how many shells for the first piece, and for half the front.
	TSet<FString> Halved;
	for (int32 Index = 0; Index < Rest.Num(); ++Index)
	{
		const FString Kind = RuinFallProbePrivate::GetKind(*Rest[Index]);
		if (not Halved.Contains(Kind))
		{
			Halved.Add(Kind);
			// Not all in one frame: every change to sections costs about a millisecond.
			constexpr double GunSpacing = 0.13;
			M_Strikes.Add({Rest[Index], M_Seconds + 5. + GunSpacing * Halved.Num(), 3});
			Rest.RemoveAt(Index--);
		}
	}
	constexpr int32 Volley = 20;
	constexpr double VolleySeconds = 55.;
	At += 10.;
	const auto Take = [&Rest]()
	{
		ADestructableEnvActor* const Next = Rest.IsEmpty() ? nullptr : Rest[(Rest.Num() * 7) / 11];
		Rest.Remove(Next);
		return Next;
	};
	for (int32 Index = 0; Index < Volley; ++Index)
	{
		M_Strikes.Add({Take(), At += VolleySeconds / Volley, 0});
	}
	M_UnitsAt = At += 10.;
	M_UnitHouse = Take();
	At += 12.;
	constexpr int32 WholeHouses = 8;
	for (int32 Index = 0; Index < WholeHouses; ++Index)
	{
		M_Strikes.Add({Take(), At += 4., 1});
		M_Strikes.Add({Take(), At += 4., 2});
	}
	// Every house with something on it: that section goes, and what hung there with it.
	for (ADestructableEnvActor* const House : Houses)
	{
		if (not RuinFallProbePrivate::FindSpots(*House).IsEmpty())
		{
			M_Strikes.Add({House, At += 1., 4});
		}
	}
	M_End = At + 40.;
}

bool URuinFallProbe::StepHalf(FStrike& Strike, ADestructableEnvActor& House) const
{
	const URuinSectionComponent& Sections = *GetSections(House);
	float All = 0.f;
	float Down = 0.f;
	int32 Next = INDEX_NONE;
	int32 Facades = 0;
	for (int32 Section = 0; Section < Sections.GetModel().Num(); ++Section)
	{
		Facades += Sections.GetRow(Section).Kind == ERuinSectionKind::Facade ? 1 : 0;
	}
	for (int32 Section = 0; Section < Sections.GetModel().Num(); ++Section)
	{
		const FRuinSectionRow& Row = Sections.GetRow(Section);
		// A party wall or a shell of walls has no front to speak of: all of it counts.
		if (Row.Kind == ERuinSectionKind::Heap || (Facades > 1 && Row.Kind != ERuinSectionKind::Facade))
		{
			continue;
		}
		All += Row.WallArea;
		if (not Sections.GetModel().GetIsWallStanding(Section))
		{
			Down += Row.WallArea;
		}
		else if (Next == INDEX_NONE || Row.WallArea > Sections.GetRow(Next).WallArea)
		{
			Next = Section;
		}
	}
	if (Down < All / 2.f && Next != INDEX_NONE)
	{
		++Strike.Shells;
		const bool bFell = Hit(House, Next, RuinFallProbePrivate::TankShell);
		Strike.ShellsToFirst = bFell && Strike.ShellsToFirst == 0 ? Strike.Shells : Strike.ShellsToFirst;
		return false;
	}
	UE_LOG(LogRuinFallProbe, Display, TEXT("RTS_RUINFALL HALF %s kind=%s first=%d half=%d down=%.0f of %.0f m2 front=%d"), *House.GetName(),
	       *RuinFallProbePrivate::GetKind(House), Strike.ShellsToFirst, Strike.Shells, Down, All, Facades > 1);
	return true;
}

void URuinFallProbe::StepStrikes()
{
	for (FStrike& Strike : M_Strikes)
	{
		ADestructableEnvActor* const House = Strike.House.Get();
		if (House == nullptr || M_Seconds < Strike.At)
		{
			continue;
		}
		const URuinSectionComponent* const Sections = GetSections(*House);
		const int32 Wall = Sections == nullptr ? INDEX_NONE : (Strike.Way == 4 ? ChooseCarrier(*House) : ChooseWall(*Sections));
		if (Wall == INDEX_NONE)
		{
			UE_LOG(LogRuinFallProbe, Display, TEXT("RTS_RUINFALL GONE %s way=%d alive=%d"), *House->GetName(), Strike.Way, House->IsUnitAlive());
			Strike.House.Reset();
			continue;
		}
		if (Strike.Way == 3)
		{
			constexpr double ReloadSeconds = 4.;
			Strike.At = M_Seconds + ReloadSeconds;
			if (StepHalf(Strike, *House))
			{
				Strike.House.Reset();
			}
			continue;
		}
		if (Strike.Way == 2)
		{
			URuinFallSubsystem* const Falls = GetWorld()->GetSubsystem<URuinFallSubsystem>();
			Falls->WearDownRuinNear(*House, House->GetActorLocation(), 0.f, Falls->GetTotalHealth(*House) / 20.f);
			Strike.At = M_Seconds + 1.;
			continue;
		}
		if (Strike.Way == 1 || Strike.Way == 4)
		{
			Hit(*House, Wall, RuinFallProbePrivate::TankShell);
			Strike.At = M_Seconds + 0.4;
			continue;
		}
		const FRuinSectionRow& Row = Sections->GetRow(Wall);
		FNavCheck Check;
		Check.House = House;
		Check.Section = Wall;
		Check.At = M_Seconds + RuinFallProbePrivate::NavSeconds;
		int32 Hits = 1;
		constexpr int32 MaxHits = 30;
		while (not Hit(*House, Wall, RuinFallProbePrivate::TankShell) && Hits < MaxHits)
		{
			++Hits;
		}
		UE_LOG(LogRuinFallProbe, Display, TEXT("RTS_RUINFALL HITS %s kind=%s section=%d m2=%.0f hits=%d"), *House->GetName(),
		       *RuinFallProbePrivate::GetKind(*House), Wall, Row.WallArea, Hits);
		M_NavChecks.Add(Check);
		Strike.House.Reset();
	}
}

bool URuinFallProbe::FindOpenPlace(const URuinSectionComponent& Sections, FVector& OutPlace)
{
	// Navigation keeps a soldier's radius from every box, and its grid is up to 38 cm wide.
	constexpr double Room = 80.;
	constexpr double Step = 20.;
	TArray<FBox> Closed;
	TArray<FBox> Open;
	for (int32 Section = 0; Section < Sections.GetModel().Num(); ++Section)
	{
		const FRuinSectionRow& Row = Sections.GetRow(Section);
		// The old heap counts as standing until it has sunk with the last wall.
		const bool bStands = Sections.GetModel().GetIsStanding(Section);
		for (int32 Index = 0; Index < Row.NavMin.Num(); ++Index)
		{
			(bStands ? Closed : Open).Add(FBox(Row.NavMin[Index], Row.NavMax[Index]));
		}
	}
	for (const FBox& Box : Open)
	{
		const FVector Size = Box.GetSize();
		const FVector Along = Size.X > Size.Y ? FVector::XAxisVector : FVector::YAxisVector;
		const double Half = FMath::Max(Size.X, Size.Y) / 2.;
		for (double Offset = -Half; Offset <= Half; Offset += Step)
		{
			const FVector Place = Box.GetCenter() + Along * Offset;
			const bool bIsClosed = Closed.ContainsByPredicate([&Place](const FBox& Other)
			{
				return Other.ExpandBy(FVector(Room, Room, 0.)).IsInsideXY(Place);
			});
			if (not bIsClosed)
			{
				OutPlace = Sections.GetHouseTransform().TransformPosition(Place);
				return true;
			}
		}
	}
	return false;
}

FString URuinFallProbe::GetNavBlockers(const FVector& Place) const
{
	UNavigationSystemV1* const Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	FNavigationOctreeFilter Filter;
	Filter.bIncludeAreas = true;
	Filter.bIncludeMetaAreas = true;
	Filter.bIncludeGeometry = true;
	TArray<FNavigationOctreeElement> Elements;
	Navigation->FindElementsInNavOctree(FBox::BuildAABB(Place, FVector(30., 30., 400.)), Filter, Elements);
	FString Text;
	for (const FNavigationOctreeElement& Element : Elements)
	{
		const UObject* const Source = Element.GetSourceElement()->GetWeakUObject().Get();
		const AActor* const Owner = Source != nullptr ? Source->GetTypedOuter<AActor>() : nullptr;
		Text += FString::Printf(TEXT(" %s.%s"), *GetNameSafe(Owner), *GetNameSafe(Source));
	}
	return Text;
}

void URuinFallProbe::StepNavigation()
{
	constexpr int32 MaxTries = 5;
	const UNavigationSystemV1* const Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	for (int32 Index = M_NavChecks.Num() - 1; Index >= 0 && Navigation != nullptr; --Index)
	{
		FNavCheck& Check = M_NavChecks[Index];
		if (M_Seconds < Check.At)
		{
			continue;
		}
		const URuinSectionComponent* const Sections = Check.House.IsValid() ? GetSections(*Check.House) : nullptr;
		const bool bIsDown = Sections == nullptr || not Sections->GetModel().GetIsWallStanding(Check.Section);
		FVector Place = FVector::ZeroVector;
		const bool bCanOpen = Sections != nullptr && FindOpenPlace(*Sections, Place);
		FNavLocation Found;
		// Only the spot itself counts, not the ground beside the wall.
		const bool bFree = bCanOpen && Navigation->ProjectPointToNavigation(Place, Found, FVector(20., 20., 1500.));
		++Check.Tries;
		if (not bFree && bIsDown && bCanOpen && Check.Tries < MaxTries)
		{
			Check.At = M_Seconds + RuinFallProbePrivate::NavSeconds;
			continue;
		}
		UE_LOG(LogRuinFallProbe, Display, TEXT("RTS_RUINFALL NAV %s whole=%d can_open=%d free=%d down=%d tries=%d tiles_waiting=%d place=%.0f,%.0f%s"),
		       *GetNameSafe(Check.House.Get()), Check.bWhole, bCanOpen, bFree, bIsDown, Check.Tries, Navigation->GetNumRemainingBuildTasks(), Place.X, Place.Y,
		       bFree || not bCanOpen ? TEXT("") : *GetNavBlockers(Place));
		M_NavChecks.RemoveAt(Index);
	}
}

void URuinFallProbe::LogUnits(const TCHAR* const When) const
{
	for (const TWeakObjectPtr<AActor>& Unit : M_Units)
	{
		const UHealthComponent* const Health = Unit.IsValid() ? Unit->FindComponentByClass<UHealthComponent>() : nullptr;
		UE_LOG(LogRuinFallProbe, Display, TEXT("RTS_RUINFALL UNIT %s %s health=%.0f of %.0f"), When, *GetNameSafe(Unit.Get()),
		       IsValid(Health) ? Health->GetCurrentHealth() : 0.f, IsValid(Health) ? Health->GetMaxHealth() : 0.f);
	}
}

void URuinFallProbe::PutUnitsUnder()
{
	ADestructableEnvActor* const House = M_UnitHouse.Get();
	const URuinSectionComponent* const Sections = House != nullptr ? GetSections(*House) : nullptr;
	const int32 Wall = Sections != nullptr ? ChooseWall(*Sections) : INDEX_NONE;
	if (Wall == INDEX_NONE)
	{
		return;
	}
	for (TActorIterator<ASquadUnit> It(GetWorld()); It && M_Units.Num() < 3; ++It)
	{
		M_Units.Add(*It);
	}
	for (TActorIterator<ATankMaster> It(GetWorld()); It && M_Units.Num() < 4; ++It)
	{
		M_Units.Add(*It);
	}
	LogUnits(TEXT("before"));
	constexpr int32 MaxShells = 12;
	int32 Shells = 0;
	// Watch() hears which section falls, and which way.
	while (M_UnitSection == INDEX_NONE && Shells++ < MaxShells)
	{
		(void)Hit(*House, Wall, RuinFallProbePrivate::TankShell);
	}
	HoldUnitsUnder();
}

void URuinFallProbe::HoldUnitsUnder()
{
	if (M_UnitSection == INDEX_NONE)
	{
		return;
	}
	constexpr double FirstAway = 200.;
	constexpr double Spacing = 60.;
	for (int32 Index = 0; Index < M_Units.Num(); ++Index)
	{
		if (AActor* const Unit = M_Units[Index].Get())
		{
			const FVector Place = M_UnitPlace + M_UnitDirection * (FirstAway + Spacing * Index);
			Unit->SetActorLocation(Place, false, nullptr, ETeleportType::TeleportPhysics);
		}
	}
}

int32 URuinFallProbe::ChooseCarrier(const ADestructableEnvActor& House) const
{
	const URuinSectionComponent& Sections = *GetSections(House);
	const URuinFallSubsystem& Falls = *GetWorld()->GetSubsystem<URuinFallSubsystem>();
	for (const AActor* const Spot : RuinFallProbePrivate::FindSpots(House))
	{
		const int32 Section = Falls.GetSectionAt(House, Spot->GetActorLocation());
		if (Section != INDEX_NONE && Sections.GetModel().GetIsWallStanding(Section))
		{
			return Section;
		}
	}
	return INDEX_NONE;
}

int32 URuinFallProbe::CountHanging(int32& OutAll)
{
	// By the walls alone: a thing whose tie to its house is lost or wrong must be found too.
	const bool bIsStart = M_HeldAtStart.IsEmpty();
	int32 Hanging = 0;
	TMap<FName, const AActor*> Seen;
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		const FString Key = RuinFallProbePrivate::GetSpotKey(**It);
		if (Key.IsEmpty())
		{
			continue;
		}
		if (bIsStart)
		{
			if (RuinFallProbePrivate::GetHasWallAt(*GetWorld(), It->GetActorLocation()))
			{
				M_HeldAtStart.Add(It->GetFName(), {It->GetActorLocation(), Key});
			}
			continue;
		}
		if (not It->IsHidden())
		{
			Seen.Add(It->GetFName(), *It);
		}
		// On its way down it is tied to its section.
		if (not M_HeldAtStart.Contains(It->GetFName()) || It->IsHidden() || It->GetAttachParentActor() != nullptr
			|| RuinFallProbePrivate::GetHasWallAt(*GetWorld(), It->GetActorLocation()))
		{
			continue;
		}
		if (M_Seconds - M_LooseSince.FindOrAdd(It->GetFName(), M_Seconds) < RuinFallProbePrivate::EndingSeconds)
		{
			continue;
		}
		++Hanging;
		UE_LOG(LogRuinFallProbe, Display, TEXT("RTS_RUINFALL HANGING %s at=%s"), *It->GetName(), *It->GetActorLocation().ToCompactString());
	}
	OutAll = M_HeldAtStart.Num();
	if (not bIsStart)
	{
		UE_LOG(LogRuinFallProbe, Display, TEXT("RTS_RUINFALL HELD all=%d there=%d lost=%d"), OutAll, Seen.Num(), CountLost(Seen));
	}
	return Hanging;
}

FString URuinFallProbe::GetTie(const FHeld& Held) const
{
	const URuinFallSubsystem& Falls = *GetWorld()->GetSubsystem<URuinFallSubsystem>();
	const FName HostTag(*(TEXT("SpotHost_") + Held.Key));
	for (const ADestructableEnvActor* const House : FindHouses())
	{
		if (House->ActorHasTag(HostTag))
		{
			const int32 Section = Falls.GetSectionAt(*House, Held.Place);
			return FString::Printf(TEXT("house=%s section=%d stands=%d"), *House->GetName(), Section, Falls.GetIsSectionStanding(*House, Section));
		}
	}
	return TEXT("house=none");
}

int32 URuinFallProbe::CountLost(const TMap<FName, const AActor*>& Seen) const
{
	TSet<FString> Burning;
	for (const TPair<FName, const AActor*>& Pair : Seen)
	{
		if (Pair.Value->FindComponentByClass<UAudioComponent>() != nullptr)
		{
			Burning.Add(RuinFallProbePrivate::GetSpotKey(*Pair.Value));
		}
	}
	int32 Lost = 0;
	for (const TPair<FName, FHeld>& Held : M_HeldAtStart)
	{
		if (Seen.Contains(Held.Key) || not RuinFallProbePrivate::GetHasWallAt(*GetWorld(), Held.Value.Place))
		{
			continue;
		}
		++Lost;
		UE_LOG(LogRuinFallProbe, Display, TEXT("RTS_RUINFALL LOST %s key=%s main=%d at=%s %s"), *Held.Key.ToString(), *Held.Value.Key,
		       Burning.Contains(Held.Value.Key), *Held.Value.Place.ToCompactString(), *GetTie(Held.Value));
	}
	return Lost;
}

void URuinFallProbe::WatchSlowFrame(const double Cost)
{
	constexpr double SlowSeconds = 0.003;
	static const TCHAR* const Names[] = {TEXT("split"), TEXT("start"), TEXT("hit"), TEXT("harm"), TEXT("land"), TEXT("cover"), TEXT("end")};
	static_assert(UE_ARRAY_COUNT(Names) == int32(ERuinCost::Num));
	URuinFallSubsystem& Falls = *GetWorld()->GetSubsystem<URuinFallSubsystem>();
	M_PartsBefore.SetNumZeroed(int32(ERuinCost::Num));
	FString Text;
	for (int32 Part = 0; Part < int32(ERuinCost::Num); ++Part)
	{
		const double Now = Falls.GetPartSeconds(ERuinCost(Part));
		Text += FString::Printf(TEXT(" %s=%.2f"), Names[Part], (Now - M_PartsBefore[Part]) * 1000.);
		M_PartsBefore[Part] = Now;
	}
	if (Cost > SlowSeconds)
	{
		UE_LOG(LogRuinFallProbe, Display, TEXT("RTS_RUINFALL SLOW ms=%.2f%s"), Cost * 1000., *Text);
	}
}

void URuinFallProbe::LogStates()
{
	int32 Split = 0;
	int32 Dead = 0;
	int32 Fallen = 0;
	uint32 All = 0;
	for (ADestructableEnvActor* const House : FindHouses())
	{
		const URuinSectionComponent& Sections = *GetSections(*House);
		if (not Sections.GetIsSplit())
		{
			continue;
		}
		const TArray<uint8> State = Sections.NetPackState();
		const uint32 Sum = FCrc::MemCrc32(State.GetData(), State.Num());
		All = HashCombineFast(All, Sum);
		++Split;
		Dead += Sections.GetModel().GetHasStandingWall() ? 0 : 1;
		if (not Sections.GetModel().GetHasStandingWall())
		{
			// On a guest who came back these two bytes can only stem from the record.
			TArray<uint8> Death;
			const bool bIsReadable = FRTSFacetReadback::Read(*House, ERTSNetFacet::Dead, Death);
			UE_LOG(LogRuinFallProbe, Display, TEXT("RTS_RUINFALL DOWN %s alive=%d hidden=%d readable=%d death=%s"), *House->GetName(), House->IsUnitAlive(),
			       House->IsHidden(), bIsReadable, *BytesToHex(Death.GetData(), Death.Num()));
		}
		int32 Standing = 0;
		for (int32 Section = 0; Section < Sections.GetModel().Num(); ++Section)
		{
			Standing += Sections.GetModel().GetIsWallStanding(Section) ? 1 : 0;
		}
		Fallen += Sections.GetModel().Num() - Standing;
		UE_LOG(LogRuinFallProbe, Display, TEXT("RTS_RUINFALL STATE %s standing=%d holes=%d sum=%08x bytes=%s"), *House->GetName(), Standing,
		       Sections.GetHoleCount(), Sum, *BytesToHex(State.GetData(), State.Num()));
	}
	const URuinFallSubsystem* const Falls = GetWorld()->GetSubsystem<URuinFallSubsystem>();
	int32 Spots = 0;
	const int32 Hanging = CountHanging(Spots);
	const UNavigationSystemV1* const Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	UE_LOG(LogRuinFallProbe, Display, TEXT("RTS_RUINFALL TOTAL split=%d dead=%d fallen=%d stones=%d moving=%d spots=%d hanging=%d tiles_waiting=%d sum=%08x"), Split,
	       Dead, Fallen, Falls->GetRubbleCount(), Falls->GetActiveFalls(), Spots, Hanging,
	       Navigation != nullptr ? Navigation->GetNumRemainingBuildTasks() : 0, All);
}

void URuinFallProbe::LogCost(const TCHAR* const Phase)
{
	UE_LOG(LogRuinFallProbe, Display, TEXT("RTS_RUINFALL COST %s frames=%d average_ms=%.3f worst_ms=%.3f longest_frame_ms=%.1f"), Phase, M_Frames,
	       M_Frames > 0 ? M_CostSum * 1000. / M_Frames : 0., M_CostWorst * 1000., M_LongestFrame * 1000.);
	M_CostSum = M_CostWorst = M_LongestFrame = 0.;
	M_Frames = 0;
}

bool URuinFallProbe::GetIsWaitingForGuest()
{
	const FRTSMatchStart* const Match = FRTSMatchStart::Find(GetWorld());
	if (RuinFallProbePrivate::GetWantedLeaves() == 0 || Match == nullptr || not Match->Resume.IsValid())
	{
		return false;
	}
	if (Match->Resume->Host.Phase != ERTSReturnPhase::Running)
	{
		M_TogetherSince = -1.;
		return true;
	}
	if (M_TogetherSince < 0.)
	{
		M_TogetherSince = M_Seconds;
		M_DownWhenBack = CountDown();
	}
	return int32(Match->Resume->Host.Generation) <= RuinFallProbePrivate::GetWantedLeaves()
		|| M_Seconds < M_TogetherSince + RuinFallProbePrivate::CompareSeconds;
}

int32 URuinFallProbe::CountDown() const
{
	int32 Down = 0;
	for (const ADestructableEnvActor* const House : FindHouses())
	{
		Down += GetSections(*House)->GetModel().GetHasStandingWall() ? 0 : 1;
	}
	return Down;
}

void URuinFallProbe::LogPresence() const
{
	const FRTSMatchStart* const Match = FRTSMatchStart::Find(GetWorld());
	const AGameStateBase* const State = GetWorld()->GetGameState();
	const int32 Local = FRTSPlayerStates::GetLocalPlayer(GetWorld());
	int32 Own = 0;
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		const URTSComponent* const Unit = It->FindComponentByClass<URTSComponent>();
		Own += IsValid(Unit) && Unit->GetOwningPlayer() == Local && It->IsUnitAlive() ? 1 : 0;
	}
	const bool bHasResume = Match != nullptr && Match->Resume.IsValid();
	// The battle behind the start menu has no link to a host.
	UE_LOG(LogRuinFallProbe, Display, TEXT("RTS_RUINFALL THERE map=%s connected=%d player=%d own_units=%d host_clock=%.1f generation=%d running=%d"),
	       *GetWorld()->GetMapName(), GetWorld()->GetNetMode() == NM_Client, Local, Own, State != nullptr ? State->GetServerWorldTimeSeconds() : 0.,
	       bHasResume ? int32(Match->Resume->Host.Generation) : 0, bHasResume && Match->Resume->Host.Phase == ERTSReturnPhase::Running);
}

void URuinFallProbe::KillVehicleWithCrew() const
{
	IConsoleVariable* const Survivors = IConsoleManager::Get().FindConsoleVariable(TEXT("rts.CrewEscape.ForceSurvivors"));
	const int32 Local = FRTSPlayerStates::GetLocalPlayer(GetWorld());
	ATankMaster* Chosen = nullptr;
	for (TActorIterator<ATankMaster> It(GetWorld()); It; ++It)
	{
		const URTSComponent* const Unit = It->FindComponentByClass<URTSComponent>();
		if (not It->IsUnitAlive() || not IsValid(Unit) || Unit->GetOwningPlayer() != Local || It->GetName().Contains(TEXT("HQ")))
		{
			continue;
		}
		// A harvester, as in the match that failed; any other vehicle when there is none.
		if (Chosen == nullptr || It->GetName().Contains(TEXT("Harvester")))
		{
			Chosen = *It;
		}
	}
	UE_LOG(LogRuinFallProbe, Display, TEXT("RTS_RUINFALL CREW vehicle=%s dies"), *GetNameSafe(Chosen));
	if (Chosen == nullptr || Survivors == nullptr)
	{
		return;
	}
	constexpr int32 TwoGetOut = 2;
	Survivors->Set(TwoGetOut);
	Chosen->TriggerDestroyActor(ERTSDeathType::Kinetic);
}

int32 URuinFallProbe::KillCrews() const
{
	int32 Killed = 0;
	for (TActorIterator<ASquadController> It(GetWorld()); It; ++It)
	{
		if (not It->GetClass()->GetName().Contains(TEXT("TankCrew")))
		{
			continue;
		}
		const TArray<ASquadUnit*> Soldiers = It->GetSquadUnitsChecked();
		for (ASquadUnit* const Soldier : Soldiers)
		{
			if (IsValid(Soldier) && Soldier->IsUnitAlive())
			{
				Soldier->TriggerDestroyActor(ERTSDeathType::Kinetic);
				++Killed;
			}
		}
	}
	return Killed;
}

void URuinFallProbe::StepCrew()
{
	using namespace RuinFallProbePrivate;
	const FRTSMatchStart* const Match = FRTSMatchStart::Find(GetWorld());
	if (not GetHasNoShots() || GetWantedLeaves() < 2 || Match == nullptr || not Match->Resume.IsValid() || M_TogetherSince < 0.
		|| int32(Match->Resume->Host.Generation) != GetWantedLeaves())
	{
		return;
	}
	const double Together = M_Seconds - M_TogetherSince;
	if (M_CrewStep == 0 && Together > StaySeconds - VehicleDiesBefore)
	{
		M_CrewStep = 1;
		KillVehicleWithCrew();
	}
	if (M_CrewStep == 1 && Together > StaySeconds - CrewDiesBefore)
	{
		M_CrewStep = 2;
		UE_LOG(LogRuinFallProbe, Display, TEXT("RTS_RUINFALL CREW soldiers killed=%d"), KillCrews());
	}
}

void URuinFallProbe::StepLeaving()
{
	FRTSMatchStart* const Match = FRTSMatchStart::Find(GetWorld());
	(void)GetIsWaitingForGuest();
	if (bM_HasLeft || Match == nullptr || not Match->Resume.IsValid() || M_TogetherSince < 0.
		|| M_Seconds < M_TogetherSince + RuinFallProbePrivate::StaySeconds
		|| int32(Match->Resume->Host.Generation) > RuinFallProbePrivate::GetWantedLeaves()
		|| (not RuinFallProbePrivate::GetHasNoShots() && CountDown() < M_DownWhenBack + RuinFallProbePrivate::DownBeforeLeaving
			&& not RuinFallProbePrivate::GetIsLatestTime(*GetWorld(), int32(Match->Resume->Host.Generation))))
	{
		return;
	}
	bM_HasLeft = true;
	UE_LOG(LogRuinFallProbe, Display, TEXT("RTS_RUINFALL LEAVES generation=%u down=%d"), Match->Resume->Host.Generation, CountDown());
	Match->Resume->Lost(*Match, Match->Resume->Host.Generation);
}

void URuinFallProbe::StepMatch(const float DeltaTime)
{
	const bool bIsHost = GetWorld()->GetNetMode() != NM_Client;
	const bool bWaitsForGuest = GetIsWaitingForGuest();
	const double Cost = GetWorld()->GetSubsystem<URuinFallSubsystem>()->TakeCostSeconds();
	WatchSlowFrame(Cost);
	M_CostSum += Cost;
	M_CostWorst = FMath::Max(M_CostWorst, Cost);
	M_LongestFrame = FMath::Max(M_LongestFrame, double(DeltaTime));
	++M_Frames;
	if (M_Seconds > M_NextCost)
	{
		M_NextCost = M_Seconds + 20.;
		LogCost(*FString::Printf(TEXT("%s_%.0f"), bIsHost ? TEXT("host") : TEXT("guest"), M_Seconds));
	}
	if (M_Seconds > M_NextState && M_Seconds > RuinFallProbePrivate::WaitSeconds)
	{
		M_NextState = M_Seconds + RuinFallProbePrivate::StateSeconds;
		LogStates();
		LogPresence();
	}
	if (not bIsHost)
	{
		StepLeaving();
		return;
	}
	StepCrew();
	if (M_Seconds < RuinFallProbePrivate::WaitSeconds)
	{
		return;
	}
	if (not bM_IsPlanned)
	{
		bM_IsPlanned = true;
		Plan();
	}
	StepStrikes();
	StepNavigation();
	if (not bM_HasUnits && M_Seconds > M_UnitsAt)
	{
		bM_HasUnits = true;
		PutUnitsUnder();
	}
	HoldUnitsUnder();
	if (bM_HasUnits && not M_Units.IsEmpty() && M_Seconds > M_UnitsAt + 8.)
	{
		LogUnits(TEXT("after"));
		M_Units.Reset();
	}
	if (M_Seconds > M_End + RuinFallProbePrivate::HostExitSeconds && not bWaitsForGuest)
	{
		UE_LOG(LogRuinFallProbe, Display, TEXT("RTS_RUINFALL DONE"));
		FPlatformMisc::RequestExit(false);
		M_End += 1000.;
	}
}

// ---------------------------------------------------------------- pictures

void URuinFallProbe::LogHouses(const bool bHasPlayer) const
{
	TMap<FString, FIntVector> Kinds;
	int32 All = 0;
	for (TActorIterator<ADestructableEnvActor> It(GetWorld()); It; ++It)
	{
		++All;
		if (not It->GetClass()->GetName().StartsWith(TEXT("BP_ParisHaus_")))
		{
			continue;
		}
		FIntVector& Count = Kinds.FindOrAdd(RuinFallProbePrivate::GetKind(**It), FIntVector::ZeroValue);
		++Count.X;
		Count.Y += It->FindComponentByClass<URuinSectionComponent>() != nullptr ? 1 : 0;
		Count.Z += GetSections(**It) != nullptr ? 1 : 0;
	}
	UE_LOG(LogRuinFallProbe, Display, TEXT("RTS_RUINFALL HOUSES frame=%d player=%d destructible=%d usable=%d"), M_ShowFrame, bHasPlayer, All,
	       FindHouses().Num());
	for (const TPair<FString, FIntVector>& Kind : Kinds)
	{
		UE_LOG(LogRuinFallProbe, Display, TEXT("RTS_RUINFALL HOUSES %s all=%d with_sections=%d usable=%d"), *Kind.Key, Kind.Value.X, Kind.Value.Y,
		       Kind.Value.Z);
	}
}

void URuinFallProbe::PlaceCamera(const ADestructableEnvActor& House)
{
	const URuinSectionComponent& Sections = *GetSections(House);
	M_ShowSection = ChooseWall(Sections);
	const FRuinSectionRow& Row = Sections.GetRow(M_ShowSection);
	const FVector Outward = Sections.GetHouseTransform().TransformVectorNoScale(Row.Outward.IsNearlyZero() ? FVector::ForwardVector : Row.Outward);
	const FBox Box = House.GetComponentsBoundingBox();
	const FVector Look(Box.GetCenter().X, Box.GetCenter().Y, FMath::Min(Box.GetCenter().Z, House.GetActorLocation().Z + 500.));
	float Away = 2900.f;
	float Turn = 38.f;
	FParse::Value(FCommandLine::Get(), TEXT("RTSRuinFallAway="), Away);
	FParse::Value(FCommandLine::Get(), TEXT("RTSRuinFallTurn="), Turn);
	const FVector Eye = Look + Outward.RotateAngleAxis(Turn, FVector::UpVector) * Away * 0.75 + FVector(0., 0., Away * 0.66);
	const FRotator Facing = (Look - Eye).Rotation();
	if (not IsValid(M_Camera))
	{
		M_Camera = GetWorld()->SpawnActor<ACameraActor>(Eye, Facing);
		M_Camera->GetCameraComponent()->SetFieldOfView(60.f);
		M_Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
	}
	M_Camera->SetActorLocationAndRotation(Eye, Facing);
	UE_LOG(LogRuinFallProbe, Display, TEXT("RTS_RUINFALL SHOW %s kind=%s section=%d eye=%.0f,%.0f,%.0f facing=%.1f,%.1f,0"), *House.GetName(),
	       *RuinFallProbePrivate::GetKind(House), M_ShowSection, Eye.X, Eye.Y, Eye.Z, Facing.Pitch, Facing.Yaw);
}

void URuinFallProbe::LookThroughCamera(APlayerController& Player) const
{
	Player.SetViewTarget(M_Camera);
	if (Player.GetHUD() != nullptr)
	{
		Player.SetCinematicMode(true, true, true, true, true);
	}
}

void URuinFallProbe::TakePicture(const FString& Name) const
{
	constexpr bool bShowUI = false;
	constexpr bool bAddSuffix = false;
	FString Tag = TEXT("show");
	FParse::Value(FCommandLine::Get(), TEXT("RTSRuinFallTag="), Tag);
	FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Paris/ruins2/fall/show") / Tag / Name + TEXT(".png"), bShowUI, bAddSuffix);
}

// ---------------------------------------------------------------- every kind of house

float URuinFallProbe::GetSunOnFront(const ADestructableEnvActor& House) const
{
	const URuinSectionComponent& Sections = *GetSections(House);
	const FRuinSectionRow& Row = Sections.GetRow(ChooseWall(Sections));
	const FVector Outward = Sections.GetHouseTransform().TransformVectorNoScale(Row.Outward.IsNearlyZero() ? FVector::ForwardVector : Row.Outward);
	const TActorIterator<ADirectionalLight> Sun(GetWorld());
	return Sun ? static_cast<float>(-Sun->GetActorForwardVector() | Outward) : 0.f;
}

int32 URuinFallProbe::CountGrey(const ADestructableEnvActor& House)
{
	TArray<UStaticMeshComponent*> Meshes;
	House.GetComponents(Meshes);
	const URuinFallSubsystem& Falls = *GetWorld()->GetSubsystem<URuinFallSubsystem>();
	Falls.GetRubbleMeshes(Meshes);
	const URuinSectionComponent& Sections = *GetSections(House);
	const bool bIsStart = not Sections.GetIsSplit() && (Sections.GetHoleComponent() == nullptr || Sections.GetHoleComponent()->GetHoleCount() == 0);
	int32 Grey = 0;
	for (const UStaticMeshComponent* const Mesh : Meshes)
	{
		if (not Mesh->IsRegistered() || not Mesh->IsVisible() || not IsValid(Mesh->GetStaticMesh()))
		{
			continue;
		}
		// The editor program knows no waiting for the driver: there a look counts that has never been drawn. The pictures judge.
		const FString Key = FRuinLook::From(*Mesh).GetKey();
		if (bIsStart)
		{
			M_LooksAtStart.Add(Key);
		}
		Grey += Mesh->IsPSOPrecaching() || not (M_LooksAtStart.Contains(Key) || Falls.GetIsLookReady(*Mesh)) ? 1 : 0;
	}
	return Grey;
}

bool URuinFallProbe::WatchLook(const ADestructableEnvActor& House, const FString& Name)
{
	constexpr int32 LookFrames = 24;
	const URuinSectionComponent& Sections = *GetSections(House);
	const int32 Grey = CountGrey(House);
	M_GreyFrames += Grey > 0 ? 1 : 0;
	M_GreyWorst = FMath::Max(M_GreyWorst, Grey);
	const int32 Holes = Sections.GetHoleComponent() != nullptr ? Sections.GetHoleComponent()->GetHoleCount() : 0;
	const int32 State = Sections.GetIsSplit() ? 2 : (Holes > 0 ? 1 : 0);
	if (State > M_LookState)
	{
		UE_LOG(LogRuinFallProbe, Display, TEXT("RTS_RUINFALL LOOK %s %s grey=%d looks_waiting=%d"), *Name,
		       State == 2 ? TEXT("changes to sections") : TEXT("gets its first hole"), Grey, GetWorld()->GetSubsystem<URuinFallSubsystem>()->GetWaitingLooks());
		M_LookFramesLeft = LookFrames;
	}
	M_LookState = State;
	return M_LookFramesLeft-- > 0;
}

void URuinFallProbe::PlanGallery()
{
	// The house of every kind and pattern whose front has the most sun.
	using FLitHouse = TPair<float, ADestructableEnvActor*>;
	TMap<FString, FLitHouse> Best;
	for (ADestructableEnvActor* const House : FindHouses())
	{
		const float Light = GetSunOnFront(*House);
		const FString Cut = GetNameSafe(GetSections(*House)->SectionSet);
		FLitHouse& Kept = Best.FindOrAdd(Cut, FLitHouse(-2.f, nullptr));
		if (Light > Kept.Key)
		{
			Kept = FLitHouse(Light, House);
		}
	}
	Best.KeySort(TLess<FString>());
	for (const TPair<FString, FLitHouse>& Pair : Best)
	{
		M_Strikes.Add({Pair.Value.Value, 0., 3});
	}
	UE_LOG(LogRuinFallProbe, Display, TEXT("RTS_RUINFALL GALLERY %d cuts"), M_Strikes.Num());
}

void URuinFallProbe::StepGallery(APlayerController& Player)
{
	constexpr int32 LookFrames = 60;
	constexpr int32 SettleFrames = 300;
	constexpr int32 SaveFrames = 4;
	constexpr int32 MostShells = 45;
	if (M_Strikes.IsEmpty())
	{
		UE_LOG(LogRuinFallProbe, Display, TEXT("RTS_RUINFALL DONE"));
		FPlatformMisc::RequestExit(false);
		return;
	}
	FStrike& Strike = M_Strikes[0];
	const int32 Frame = M_GalleryFrame++;
	ADestructableEnvActor* const House = Strike.House.Get();
	const bool bIsOver = M_GalleryEnd > 0 && Frame > M_GalleryEnd + SaveFrames;
	if (bIsOver || House == nullptr || GetSections(*House) == nullptr)
	{
		UE_LOG(LogRuinFallProbe, Display, TEXT("RTS_RUINFALL GREY %s frames=%d worst=%d"), *GetNameSafe(House), M_GreyFrames, M_GreyWorst);
		M_GreyFrames = M_GreyWorst = M_LookState = M_LookFramesLeft = 0;
		M_Strikes.RemoveAt(0);
		M_GalleryFrame = M_GalleryEnd = 0;
		return;
	}
	if (Frame == 0)
	{
		PlaceCamera(*House);
	}
	LookThroughCamera(Player);
	const FString Cut = GetNameSafe(GetSections(*House)->SectionSet).Replace(TEXT("DA_ParisSections_"), TEXT(""));
	if (Frame == LookFrames)
	{
		TakePicture(Cut + TEXT("_0before"));
	}
	if (WatchLook(*House, Cut) && Frame > LookFrames && Frame % RuinFallProbePrivate::ShowPictureFrames == 0)
	{
		TakePicture(FString::Printf(TEXT("%s_look_%04d"), *Cut, Frame));
	}
	if (Frame > 0 && Frame == M_GalleryEnd)
	{
		TakePicture(Cut + TEXT("_1after"));
	}
	const bool bShoots = Frame > LookFrames && M_GalleryEnd == 0 && Frame % RuinFallProbePrivate::ShowHitFrames == 0;
	if (bShoots && (StepHalf(Strike, *House) || Strike.Shells >= MostShells))
	{
		M_GalleryEnd = Frame + SettleFrames;
	}
}

// ---------------------------------------------------------------- frame times

void URuinFallProbe::PlaceFixedCamera()
{
	// The same view for a run without sections, to compare with.
	FString Text;
	FVector Eye;
	FRotator Facing;
	const bool bHasEye = FParse::Value(FCommandLine::Get(), TEXT("RTSRuinFallEye="), Text, false) && FDefaultValueHelper::ParseVector(Text, Eye);
	if (bHasEye && FParse::Value(FCommandLine::Get(), TEXT("RTSRuinFallFacing="), Text, false) && FDefaultValueHelper::ParseRotator(Text, Facing))
	{
		M_Camera = GetWorld()->SpawnActor<ACameraActor>(Eye, Facing);
		M_Camera->GetCameraComponent()->SetFieldOfView(60.f);
		M_Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
	}
}

void URuinFallProbe::LogFrames(const TCHAR* const Phase)
{
	const URuinFallSubsystem* const Falls = GetWorld()->GetSubsystem<URuinFallSubsystem>();
	double Sum = 0.;
	for (const float Time : M_FrameTimes)
	{
		Sum += Time;
	}
	M_FrameTimes.Sort();
	const int32 Count = FMath::Max(1, M_FrameTimes.Num());
	const auto At = [this, Count](const float Share)
	{
		return M_FrameTimes.IsEmpty() ? 0.f : M_FrameTimes[FMath::Min(Count - 1, FMath::FloorToInt32(Count * Share))] * 1000.f;
	};
	UE_LOG(LogRuinFallProbe, Display, TEXT("RTS_RUINFALL FRAMES %s frames=%d average_ms=%.2f middle=%.2f p99=%.2f longest=%.2f falls=%d moving=%d stones=%d"),
	       Phase, M_FrameTimes.Num(), Sum * 1000. / Count, At(0.5f), At(0.99f), At(1.f), M_FallsSeen, Falls->GetActiveFalls(), Falls->GetRubbleCount());
	M_FrameTimes.Reset();
	LogCost(Phase);
}

void URuinFallProbe::PlanCostRun()
{
	// The twenty houses nearest to the one the camera looks at.
	TArray<ADestructableEnvActor*> Near = FindHouses();
	const FVector Middle = M_Camera->GetActorLocation() + M_Camera->GetActorForwardVector() * 3000.;
	Near.Sort([&Middle](const ADestructableEnvActor& A, const ADestructableEnvActor& B)
	{
		return FVector::DistSquared2D(A.GetActorLocation(), Middle) < FVector::DistSquared2D(B.GetActorLocation(), Middle);
	});
	constexpr int32 Houses = 20;
	for (int32 Index = 0; Index < FMath::Min(Houses, Near.Num()); ++Index)
	{
		M_Strikes.Add({Near[Index], 0., 0});
	}
}

void URuinFallProbe::StepCostRun(const float DeltaTime)
{
	constexpr double WarmUp = 40.;
	constexpr double RestSeconds = 25.;
	constexpr double FallSeconds = 60.;
	constexpr int32 Houses = 20;
	const double Ends[] = {WarmUp + RestSeconds, WarmUp + RestSeconds + FallSeconds, WarmUp + 2. * RestSeconds + FallSeconds};
	const TCHAR* const Names[] = {TEXT("rest"), TEXT("falling"), TEXT("after")};
	const double Cost = GetWorld()->GetSubsystem<URuinFallSubsystem>()->TakeCostSeconds();
	M_Seconds += DeltaTime;
	if (M_Seconds < WarmUp || M_CostPhase >= UE_ARRAY_COUNT(Ends))
	{
		return;
	}
	M_FrameTimes.Add(DeltaTime);
	M_CostSum += Cost;
	M_CostWorst = FMath::Max(M_CostWorst, Cost);
	M_LongestFrame = FMath::Max(M_LongestFrame, double(DeltaTime));
	++M_Frames;
	if (M_CostPhase == 1 && not M_Strikes.IsEmpty() && M_Seconds > Ends[0] + (Houses - M_Strikes.Num()) * FallSeconds / Houses)
	{
		ADestructableEnvActor* const House = M_Strikes[0].House.Get();
		const URuinSectionComponent* const Sections = House != nullptr ? GetSections(*House) : nullptr;
		constexpr int32 MostShells = 12;
		for (int32 Shell = 0; Sections != nullptr && Shell < MostShells; ++Shell)
		{
			Shell += Hit(*House, ChooseWall(*Sections), RuinFallProbePrivate::TankShell) ? MostShells : 0;
		}
		M_Strikes.RemoveAt(0);
	}
	if (M_Seconds <= Ends[M_CostPhase])
	{
		return;
	}
	LogFrames(Names[M_CostPhase]);
	if (M_CostPhase == 0)
	{
		PlanCostRun();
	}
	if (++M_CostPhase == UE_ARRAY_COUNT(Ends))
	{
		UE_LOG(LogRuinFallProbe, Display, TEXT("RTS_RUINFALL DONE"));
		FPlatformMisc::RequestExit(false);
	}
}

void URuinFallProbe::StepShow(const float DeltaTime)
{
	using namespace RuinFallProbePrivate;
	if (UGameplayStatics::IsGamePaused(GetWorld()))
	{
		// A game started without the menu stands still from its first frame.
		(void)UGameplayStatics::SetGamePaused(GetWorld(), false);
	}
	APlayerController* const Player = GetWorld()->GetFirstPlayerController();
	++M_ShowFrame;
	constexpr int32 GiveUpFrames = 300;
	if (bM_IsCostRun && Player != nullptr && not IsValid(M_Camera))
	{
		PlaceFixedCamera();
	}
	const bool bHasView = M_ShowHouse.IsValid() || IsValid(M_Camera);
	if (Player == nullptr || not bHasView)
	{
		if (M_ShowFrame == 1 || M_ShowFrame == GiveUpFrames)
		{
			LogHouses(Player != nullptr);
		}
		if (M_ShowFrame == GiveUpFrames)
		{
			UE_LOG(LogRuinFallProbe, Error, TEXT("RTS_RUINFALL SHOW gives up: no house to show"));
			FPlatformMisc::RequestExit(false);
		}
	}
	if (Player == nullptr)
	{
		return;
	}
	if (not bHasView)
	{
		FString Wanted;
		FParse::Value(FCommandLine::Get(), TEXT("RTSRuinFallHouse="), Wanted);
		int32 Skip = 0;
		FParse::Value(FCommandLine::Get(), TEXT("RTSRuinFallSkip="), Skip);
		for (ADestructableEnvActor* const House : FindHouses())
		{
			if (GetKind(*House).StartsWith(Wanted) && Skip-- == 0)
			{
				M_ShowHouse = House;
				break;
			}
		}
		if (not M_ShowHouse.IsValid())
		{
			return;
		}
		PlaceCamera(*M_ShowHouse);
		// The dark of ground nobody has seen is a picture over everything.
		GEngine->Exec(GetWorld(), TEXT("showflag.PostProcessMaterial 0"));
	}
	LookThroughCamera(*Player);
	if (bM_IsCostRun)
	{
		StepCostRun(DeltaTime);
		return;
	}
	// A film has the same seconds between its hits, more pictures, and rest before and after.
	const int32 Film = GetFilmRate();
	const int32 PictureFrames = Film > 0 ? 1 : ShowPictureFrames;
	const int32 HitFrames = Film > 0 ? Film * ShowHitFrames / 30 : ShowHitFrames;
	const int32 FirstHit = Film > 0 ? Film * 2 : ShowHitFrames;
	const int32 EndFrames = Film > 0 ? Film * 9 : ShowEndFrames;
	const int32 Frame = M_ShowFrame - (Film > 0 ? Film * ShowLoadFrames / 30 : ShowLoadFrames);
	if (Frame < 0)
	{
		return;
	}
	const bool bCompiling = GShaderCompilingManager != nullptr && GShaderCompilingManager->GetNumRemainingJobs() > 0;
	constexpr double MostCompileSeconds = 200.;
	if (Frame == 0 && bCompiling && FPlatformTime::Seconds() - GStartTime < MostCompileSeconds)
	{
		--M_ShowFrame;
		return;
	}
	if (bM_IsGallery)
	{
		if (Frame == 0)
		{
			PlanGallery();
		}
		StepGallery(*Player);
		return;
	}
	// A hole that stays, in the wall next to the one that falls: its rim beside the broken edge.
	if (Frame == 0 && FParse::Param(FCommandLine::Get(), TEXT("RTSRuinFallBeside")))
	{
		const URuinSectionComponent& Sections = *GetSections(*M_ShowHouse);
		for (const int32 Beside : Sections.GetRow(M_ShowSection).Beside)
		{
			if (Sections.GetModel().GetIsWallStanding(Beside))
			{
				Hit(*M_ShowHouse, Beside, TankShell);
				break;
			}
		}
	}
	if (M_FallsSeen == 0 && Frame >= FirstHit && (Frame - FirstHit) % HitFrames == 0)
	{
		Hit(*M_ShowHouse, M_ShowSection, TankShell);
		M_LastFallFrame = Frame;
		UE_LOG(LogRuinFallProbe, Display, TEXT("RTS_RUINFALL SHOW hit %d at picture %d falls=%d"), ++M_ShowHits, Frame / PictureFrames, M_FallsSeen);
	}
	if (M_ShowHouse.IsValid() && GetSections(*M_ShowHouse) != nullptr)
	{
		(void)WatchLook(*M_ShowHouse, TEXT("show"));
	}
	if (Frame % PictureFrames == 0)
	{
		TakePicture(FString::Printf(TEXT("f_%04d"), Frame / PictureFrames));
	}
	if (M_FallsSeen > 0 && Frame > M_LastFallFrame + EndFrames)
	{
		LogStates();
		UE_LOG(LogRuinFallProbe, Display, TEXT("RTS_RUINFALL GREY show frames=%d worst=%d"), M_GreyFrames, M_GreyWorst);
		UE_LOG(LogRuinFallProbe, Display, TEXT("RTS_RUINFALL DONE"));
		FPlatformMisc::RequestExit(false);
		M_LastFallFrame += 100000;
	}
}

void URuinFallProbe::Tick(const float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (bM_IsShow)
	{
		StepShow(DeltaTime);
		return;
	}
	if (not GetIsMatchRunning())
	{
		return;
	}
	M_Seconds += DeltaTime;
	StepMatch(DeltaTime);
}

#else

bool URuinFallProbe::ShouldCreateSubsystem(UObject* Outer) const { return false; }
void URuinFallProbe::OnWorldBeginPlay(UWorld& InWorld) { Super::OnWorldBeginPlay(InWorld); }
void URuinFallProbe::Tick(float DeltaTime) { Super::Tick(DeltaTime); }
TStatId URuinFallProbe::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(URuinFallProbe, STATGROUP_Tickables); }

#endif
