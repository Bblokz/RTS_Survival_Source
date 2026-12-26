// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WarsawDeathSubsystem.h"

#include "Components/BoxComponent.h"
#include "Components/MeshComponent.h"
#include "Components/SlateWrapperTypes.h"
#include "EngineUtils.h"
#include "GameFramework/DamageType.h"
#include "NavigationSystem.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathGround.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathGrowthSettings.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathGrowthSubsystem.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathOrganism.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathTarget.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathTerrainProbe.h"
#include "RTS_Survival/Navigation/CoverFinder/CoverFinderTypes.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Utils/CollisionSetup/FRTS_CollisionSetup.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "TimerManager.h"
#include "WarsawBlightField.h"
#include "WarsawDeathSite.h"
#include "WarsawGrainBloom.h"
#include "WarsawGrainCargoComponent.h"
#include "WarsawTruckWay.h"

DEFINE_LOG_CATEGORY_STATIC(LogWarsawDeath, Log, All);

namespace WarsawDeath
{
	const TCHAR* const SpillIdPrefix = TEXT("Warsaw_Grain_");
	// A site that should have crept for minutes by now fills its ground at this speed when the mission skips.
	constexpr float CatchUpFrontCmPerSecond = 400.f;
	constexpr float RoadWatchSeconds = 0.5f;
	constexpr float FireRuleSeconds = 0.5f;
	constexpr float HalfTruckCm = 250.f;
	// A kneeling man holds his flame thrower 54 to 65 cm high and stops up to 3.4 m before the target; his lowest flame meets the
	// road 2.7 m ahead of him. So the target stands deeper than the lowest ground at its foot, and has a rim that reaches further.
	// The rim is low: a taller one would catch shells that a wall beside the bloom stops.
	constexpr float TargetDepthCm = 20.f;
	constexpr float SkirtReachCm = 90.f;
	constexpr float SkirtOverStreetCm = 10.f;
	const FName SkirtName(TEXT("WarsawSkirt"));
	// Lower ground than this under the street level is a crater or a cellar.
	constexpr float DeepestSinkCm = 100.f;
	constexpr int32 GroundPoints = 12;
	constexpr int32 MostActorsTried = 32;

#if !UE_BUILD_SHIPPING
	TAutoConsoleVariable<bool> CheckNumbers(TEXT("WAR.Death.CheckNumbers"), true,
	                                        TEXT("0: a bloom may keep the number of an old funnel, to compare. The growth misses its plates."));
#endif

	bool GetChecksNumbers()
	{
#if !UE_BUILD_SHIPPING
		return CheckNumbers.GetValueOnGameThread();
#else
		return true;
#endif
	}
	// Less growth than this left on a dying bloom and trucks drive on.
	constexpr float CleanEnough = 0.02f;

	bool GetDoesWayCross(const TArray<FVector>& Way, const FVector& Centre, const float Radius, const float LookAheadCm)
	{
		float Travelled = 0.f;
		for (int32 Index = 1; Index < Way.Num() && Travelled < LookAheadCm; ++Index)
		{
			const FVector2D Start(Way[Index - 1]);
			const FVector2D Whole = FVector2D(Way[Index]) - Start;
			const float Length = Whole.Size();
			const FVector2D End = Start + Whole.GetSafeNormal() * FMath::Min(Length, LookAheadCm - Travelled);
			const FVector2D Nearest = FMath::ClosestPointOnSegment2D(FVector2D(Centre), Start, End);
			if (FVector2D::Distance(Nearest, FVector2D(Centre)) < Radius)
			{
				return true;
			}
			Travelled += Length;
		}
		return false;
	}

	// The same rule the growth code uses for its own bodies, so the mound and its target stand at one height.
	FVector FindGround(UWorld* World, const FVector& Location)
	{
		FPurpleDeathTerrainProbe Probe;
		Probe.SetWorld(World);
		return FVector(Location.X, Location.Y, Probe.GetStreetLevel(Location));
	}
}

bool UWarsawDeathSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* const World = Cast<UWorld>(Outer);
	return World != nullptr && World->IsGameWorld() && Super::ShouldCreateSubsystem(Outer);
}

void UWarsawDeathSubsystem::Deinitialize()
{
	if (UPurpleDeathGrowthSubsystem* const Growth = GetGrowth())
	{
		Growth->OnKilled.Remove(M_KilledHandle);
	}
	M_KilledHandle.Reset();
	if (const UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_RoadWatchTimer);
		World->GetTimerManager().ClearTimer(M_FireRuleTimer);
		for (FWarsawSpill& Spill : M_Spills)
		{
			World->GetTimerManager().ClearTimer(Spill.Timer);
		}
	}
	Super::Deinitialize();
}

void UWarsawDeathSubsystem::RegisterTuning(const UWarsawDeathTuning* Tuning)
{
	if (not IsValid(M_Tuning) && IsValid(Tuning))
	{
		M_Tuning = Tuning;
	}
}

void UWarsawDeathSubsystem::RegisterSite(AWarsawDeathSite* Site)
{
	if (not IsValid(Site))
	{
		return;
	}
	M_Sites.AddUnique(Site);
	if (Site->GetOpensInPhase(M_Phase))
	{
		OpenSite(*Site, Site->GetIsLateIn(M_Phase));
	}
}

void UWarsawDeathSubsystem::RegisterCargo(UWarsawGrainCargoComponent* Cargo)
{
	M_Cargos.RemoveAll([](const TWeakObjectPtr<UWarsawGrainCargoComponent>& Known) { return not Known.IsValid(); });
	if (IsValid(Cargo))
	{
		M_Cargos.AddUnique(Cargo);
	}
}

// ---- Spilled grain ----

bool UWarsawDeathSubsystem::SpillGrain(const FVector& Location, const int32 NumTrucks)
{
	if (not IsValid(GetWorld()) || not GetIsValidTuning() || NumTrucks <= 0)
	{
		return false;
	}
	const FVector Ground = WarsawDeath::FindGround(GetWorld(), Location);
	if (FWarsawSpill* const Living = FindLivingSpill(Ground))
	{
		FeedLivingSpill(*Living, NumTrucks);
		return true;
	}
	FWarsawSpill* const Ripening = FindRipeningSpill(Ground);
	if (Ripening == nullptr)
	{
		return StartSpill(Ground, NumTrucks);
	}
	Ripening->NumTrucks += NumTrucks;
	if (Ripening->Bloom.IsValid())
	{
		Ripening->Bloom->AddGrain(Ground, NumTrucks);
	}
	return true;
}

bool UWarsawDeathSubsystem::StartSpill(const FVector& Ground, const int32 NumTrucks)
{
	const bool bGrows = GetGrainGrowsAt(Ground);
	FWarsawSpill& Spill = AddSpill(Ground);
	Spill.NumTrucks = NumTrucks;
	if (Spill.Bloom.IsValid())
	{
		Spill.Bloom->AddGrain(Ground, NumTrucks);
	}
	if (not bGrows)
	{
		return false;
	}
	Spill.State = EWarsawSpillState::Ripening;
	if (Spill.Bloom.IsValid())
	{
		Spill.Bloom->StartRipening(M_Tuning->WarnSeconds);
	}
	const FTimerDelegate Ripe = FTimerDelegate::CreateUObject(this, &UWarsawDeathSubsystem::OpenSpill, Spill.GrowthId);
	FTimerManager& Timers = GetWorld()->GetTimerManager();
	Timers.SetTimer(Spill.Timer, Ripe, M_Tuning->WarnSeconds, false);
	NoteSameConvoy(Spill);
	if (not Timers.IsTimerActive(M_RoadWatchTimer))
	{
		Timers.SetTimer(M_RoadWatchTimer, this, &UWarsawDeathSubsystem::WatchRoads, WarsawDeath::RoadWatchSeconds, true);
	}
	return true;
}

FWarsawSpill& UWarsawDeathSubsystem::AddSpill(const FVector& Ground)
{
	FWarsawSpill& Spill = M_Spills.AddDefaulted_GetRef();
	Spill.GrowthId = FName(*(FString(WarsawDeath::SpillIdPrefix) + FString::FromInt(M_Spills.Num())));
	Spill.Location = Ground;
	Spill.Bloom = SpawnBloomActor(Ground, M_Spills.Num());
	return Spill;
}

bool UWarsawDeathSubsystem::GetGrainGrowsAt(const FVector& Location) const
{
	if (not M_Tuning->GetPhase(M_Phase).bGrainGrows || GetIsDeadGround(Location))
	{
		return false;
	}
	int32 NumPending = 0;
	for (const FWarsawSpill& Spill : M_Spills)
	{
		NumPending += Spill.State == EWarsawSpillState::Ripening ? 1 : 0;
	}
	return GetNumLivingBlooms() + NumPending < M_Tuning->MaxLivingBlooms &&
		M_NumOpened + NumPending < M_Tuning->MaxBloomsPerMatch;
}

bool UWarsawDeathSubsystem::GetIsDeadGround(const FVector& Location) const
{
	const auto GetHolds = [&Location](const FWarsawDeadGround& Circle)
	{
		return FVector2D::Distance(Circle.Centre, FVector2D(Location)) < Circle.RadiusCm;
	};
	return M_ExtraDeadGround.ContainsByPredicate(GetHolds) ||
		(IsValid(M_Tuning) && M_Tuning->DeadGround.ContainsByPredicate(GetHolds));
}

FWarsawSpill* UWarsawDeathSubsystem::FindRipeningSpill(const FVector& Location)
{
	return M_Spills.FindByPredicate([this, &Location](const FWarsawSpill& Spill)
	{
		return Spill.State == EWarsawSpillState::Ripening &&
			FVector::Dist2D(Spill.Location, Location) < M_Tuning->MergeRadiusCm;
	});
}

FWarsawSpill* UWarsawDeathSubsystem::FindLivingSpill(const FVector& Location)
{
	return M_Spills.FindByPredicate([&Location](const FWarsawSpill& Spill)
	{
		return Spill.State == EWarsawSpillState::Living && FVector::Dist2D(Spill.Location, Location) < Spill.ReachCm;
	});
}

void UWarsawDeathSubsystem::FeedLivingSpill(FWarsawSpill& Spill, const int32 NumTrucks)
{
	FTimerManager& Timers = GetWorld()->GetTimerManager();
	if (not Spill.bStarves || not Timers.IsTimerActive(Spill.Timer))
	{
		return;
	}
	const float Left = Timers.GetTimerRemaining(Spill.Timer);
	const float MostLeft = M_Tuning->MaxLifeSeconds - (GetWorld()->GetTimeSeconds() - Spill.OpenedAt);
	Spill.NumTrucks += NumTrucks;
	StarveSoon(Spill, FMath::Max(Left, FMath::Min(Left + NumTrucks * M_Tuning->LifePerExtraTruck, MostLeft)));
}

AWarsawGrainBloom* UWarsawDeathSubsystem::SpawnBloomActor(const FVector& Location, const int32 Seed) const
{
	if (not IsValid(M_Tuning->BloomClass))
	{
		return nullptr;
	}
	FActorSpawnParameters Parameters;
	Parameters.ObjectFlags |= RF_Transient;
	Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AWarsawGrainBloom* Bloom = nullptr;
	TArray<AWarsawGrainBloom*> Refused;
	for (int32 Try = 0; Try < WarsawDeath::MostActorsTried; ++Try)
	{
		Bloom = GetWorld()->SpawnActor<AWarsawGrainBloom>(M_Tuning->BloomClass, Location, FRotator::ZeroRotator, Parameters);
		if (not IsValid(Bloom) || not M_NumbersOfFunnels.Contains(Bloom->GetUniqueID()) || not WarsawDeath::GetChecksNumbers())
		{
			break;
		}
		// Its plates would lie there unseen by the growth. It is destroyed after the search, so that its number does not come again.
		Refused.Add(Bloom);
	}
	for (AWarsawGrainBloom* const Actor : Refused)
	{
		UE_LOG(LogWarsawDeath, Display, TEXT("WARSAW DEATH: %s has the number of an old funnel, another actor takes its place"),
		       *Actor->GetName());
		if (Actor != Bloom)
		{
			Actor->Destroy();
		}
	}
	if (IsValid(Bloom))
	{
		Bloom->SetSeed(Seed);
	}
	return Bloom;
}

// ---- Life of a bloom ----

float UWarsawDeathSubsystem::GetReachOf(const int32 NumTrucks) const
{
	const float Reach = M_Tuning->GetPhase(M_Phase).ReachCm + (NumTrucks - 1) * M_Tuning->ReachPerExtraTruckCm;
	return FMath::Min(Reach, M_Tuning->MaxReachCm);
}

void UWarsawDeathSubsystem::OpenSpill(const FName GrowthId)
{
	FWarsawSpill* const Spill = FindSpill(GrowthId);
	if (Spill == nullptr || Spill->State != EWarsawSpillState::Ripening)
	{
		return;
	}
	const FVector Location = Spill->Location;
	const float Life = FMath::Min(M_Tuning->LifeSeconds + (Spill->NumTrucks - 1) * M_Tuning->LifePerExtraTruck,
	                              M_Tuning->MaxLifeSeconds);
	if (not OpenGrowth(*Spill, GetReachOf(Spill->NumTrucks), M_Tuning->GetPhase(M_Phase).FrontCmPerSecond))
	{
		return;
	}
	StarveSoon(*Spill, Life);
	const bool bIsFirst = M_NumOpened == 0;
	++M_NumOpened;
	UE_LOG(LogWarsawDeath, Display, TEXT("WARSAW DEATH: bloom %d of %d trucks at %s, reach %.0f cm, %.0f s"),
	       M_NumOpened, Spill->NumTrucks, *Location.ToCompactString(), Spill->ReachCm, Life);
	// Last: a listener may spill grain and move the array.
	if (bIsFirst)
	{
		OnFirstBloom.Broadcast(Location);
	}
	OnBloomOpened.Broadcast(Location);
}

void UWarsawDeathSubsystem::StopRipening(FWarsawSpill& Spill)
{
	Spill.State = EWarsawSpillState::Dead;
	if (Spill.Bloom.IsValid())
	{
		Spill.Bloom->StopRipening();
	}
}

bool UWarsawDeathSubsystem::OpenGrowth(FWarsawSpill& Spill, const float ReachCm, const float FrontCmPerSecond)
{
	UPurpleDeathGrowthSubsystem* const Growth = GetGrowth();
	if (not IsValid(Growth))
	{
		return false;
	}
	ListenToGrowth();
	if (Spill.Bloom.IsValid())
	{
		Spill.Bloom->PrepareGround(ReachCm);
	}
	if (not Growth->OpenNest(Spill.GrowthId, Spill.Location, ReachCm, FrontCmPerSecond))
	{
		StopRipening(Spill);
		return false;
	}
	Spill.State = EWarsawSpillState::Living;
	Spill.ReachCm = ReachCm;
	Spill.OpenedAt = GetWorld()->GetTimeSeconds();
	ReplaceNest(Spill);
	if (Spill.Bloom.IsValid())
	{
		Spill.Bloom->Open(ReachCm);
	}
	GetWorld()->GetTimerManager().SetTimer(M_FireRuleTimer, this, &UWarsawDeathSubsystem::UpdateFireRule,
	                                       WarsawDeath::FireRuleSeconds, true);
	UpdateFireRule();
	return true;
}

void UWarsawDeathSubsystem::DimCover() const
{
	const FName Names[] = {TEXT("GlowStrength"), TEXT("ShadeLift")};
	const float Values[] = {M_Tuning->CoverGlow, M_Tuning->CoverShadeLight};
	for (TActorIterator<APurpleDeathGround> Cover(GetWorld()); Cover; ++Cover)
	{
		Cover->ForEachComponent<UMeshComponent>(false, [&Names, &Values](const UMeshComponent* Mesh)
		{
			UMaterialInstanceDynamic* const Skin = Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(0));
			for (int32 Index = 0; IsValid(Skin) && Index < UE_ARRAY_COUNT(Names); ++Index)
			{
				Skin->SetScalarParameterValue(Names[Index], Values[Index]);
			}
		});
	}
}

void UWarsawDeathSubsystem::UpdateFireRule()
{
	DimCover();
	if (not M_FireRule.Update(*GetWorld(), M_Tuning->QuietRangeCm))
	{
		GetWorld()->GetTimerManager().ClearTimer(M_FireRuleTimer);
	}
}

void UWarsawDeathSubsystem::ReplaceNest(const FWarsawSpill& Spill)
{
	const FPurpleDeathBody* const Body = GetGrowth()->FindBody(Spill.GrowthId);
	if (Body == nullptr)
	{
		return;
	}
	// The funnel of Paris, its light and its nav blocker; the growth code runs on without them.
	if (Body->Organism.IsValid())
	{
		M_NumbersOfFunnels.Add(Body->Organism->GetUniqueID());
		Body->Organism->Destroy();
	}
	if (Body->Target.IsValid())
	{
		Body->Target->SetHealth(UPurpleDeathGrowthSettings::HitsToHealth(M_Tuning->BloomHits), 1.f);
		Body->Target->SetFlameDamageMultiplier(M_Tuning->FlameDamageFactor);
		// Flame soldiers took cover at the very body they burned, and fired past it from there.
		Body->Target->Tags.AddUnique(RTSCoverFinderConstants::NoCoverActorTag);
		SinkTarget(*Body->Target, Spill);
	}
}

void UWarsawDeathSubsystem::SinkTarget(APurpleDeathTarget& Target, const FWarsawSpill& Spill)
{
	using namespace WarsawDeath;
	UBoxComponent* const Box = Cast<UBoxComponent>(Target.GetRootComponent());
	if (not IsValid(Box))
	{
		return;
	}
	const FVector Extent = Box->GetUnscaledBoxExtent();
	FPurpleDeathTerrainProbe Probe;
	Probe.SetWorld(Target.GetWorld());
	if (Spill.Bloom.IsValid())
	{
		Probe.Ignore(*Spill.Bloom);
	}
	const FVector Middle = Target.GetActorLocation();
	const float Street = Middle.Z - Extent.Z;
	float Lowest = Street;
	for (int32 Point = 0; Point < GroundPoints; ++Point)
	{
		const float Angle = UE_TWO_PI * Point / GroundPoints;
		const FVector OnEdge = FVector(Middle.X, Middle.Y, Street) + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.f) * Extent.X;
		const float Ground = Probe.GetGroundAt(OnEdge);
		Lowest = Ground > Street - DeepestSinkCm ? FMath::Min(Lowest, Ground) : Lowest;
	}
	Target.SetActorLocation(FVector(Middle.X, Middle.Y, Lowest - TargetDepthCm + Extent.Z));
	AddSkirt(Target, Lowest - TargetDepthCm, Street + SkirtOverStreetCm);
	UE_LOG(LogWarsawDeath, Display, TEXT("WARSAW DEATH: street level %.0f, lowest ground %.0f, target from %.0f up"), Street, Lowest,
	       Lowest - TargetDepthCm);
}

void UWarsawDeathSubsystem::AddSkirt(APurpleDeathTarget& Target, const float BottomCm, const float TopCm)
{
	const UBoxComponent* const Box = Cast<UBoxComponent>(Target.GetRootComponent());
	const URTSComponent* const Unit = Target.FindComponentByClass<URTSComponent>();
	if (not IsValid(Box) || not IsValid(Unit))
	{
		return;
	}
	const float HalfHeight = (TopCm - BottomCm) / 2.f;
	const float HalfWidth = Box->GetUnscaledBoxExtent().X + WarsawDeath::SkirtReachCm;
	UBoxComponent* const Skirt = NewObject<UBoxComponent>(&Target, WarsawDeath::SkirtName, RF_Transient);
	Skirt->SetBoxExtent(FVector(HalfWidth, HalfWidth, HalfHeight), false);
	Skirt->SetCanEverAffectNavigation(false);
	FRTS_CollisionSetup::SetupArmorMeshCollision(Skirt, Unit->GetOwningPlayer());
	Skirt->SetGenerateOverlapEvents(false);
	Skirt->SetupAttachment(Target.GetRootComponent());
	Skirt->SetRelativeLocation(FVector(0.f, 0.f, BottomCm + HalfHeight - Target.GetActorLocation().Z));
	Skirt->RegisterComponent();
}

void UWarsawDeathSubsystem::StarveSoon(FWarsawSpill& Spill, const float Seconds)
{
	const FTimerDelegate Hunger = FTimerDelegate::CreateUObject(this, &UWarsawDeathSubsystem::Starve, Spill.GrowthId);
	GetWorld()->GetTimerManager().SetTimer(Spill.Timer, Hunger, FMath::Max(Seconds, KINDA_SMALL_NUMBER), false);
}

void UWarsawDeathSubsystem::Starve(const FName GrowthId)
{
	if (UPurpleDeathGrowthSubsystem* const Growth = GetGrowth())
	{
		// Comes back through OnGrowthKilled.
		Growth->KillGrowth(GrowthId);
	}
}

void UWarsawDeathSubsystem::OnGrowthKilled(const FName GrowthId, int32 /*KillerPlayer*/)
{
	FWarsawSpill* const Spill = FindSpill(GrowthId);
	if (Spill == nullptr || Spill->State != EWarsawSpillState::Living)
	{
		return;
	}
	Spill->State = EWarsawSpillState::Withered;
	GetWorld()->GetTimerManager().ClearTimer(Spill->Timer);
	if (Spill->Bloom.IsValid())
	{
		Spill->Bloom->Wither();
	}
}

void UWarsawDeathSubsystem::EndAllBlooms(const bool bInstant)
{
	for (int32 Index = 0; Index < M_Spills.Num(); ++Index)
	{
		FWarsawSpill& Spill = M_Spills[Index];
		if (not Spill.bStarves)
		{
			continue;
		}
		if (Spill.State == EWarsawSpillState::Ripening)
		{
			GetWorld()->GetTimerManager().ClearTimer(Spill.Timer);
			StopRipening(Spill);
		}
		if (Spill.State == EWarsawSpillState::Living)
		{
			Starve(Spill.GrowthId);
		}
		if (bInstant && Spill.Bloom.IsValid())
		{
			Spill.Bloom->Destroy();
		}
	}
}

int32 UWarsawDeathSubsystem::GetNumLivingBlooms() const
{
	int32 NumLiving = 0;
	for (const FWarsawSpill& Spill : M_Spills)
	{
		NumLiving += Spill.bStarves && Spill.State == EWarsawSpillState::Living ? 1 : 0;
	}
	return NumLiving;
}

FWarsawSpill* UWarsawDeathSubsystem::FindSpill(const FName GrowthId)
{
	return M_Spills.FindByPredicate([GrowthId](const FWarsawSpill& Spill) { return Spill.GrowthId == GrowthId; });
}

// ---- Trucks and the road ----

void UWarsawDeathSubsystem::NoteSameConvoy(FWarsawSpill& Spill) const
{
	for (const TWeakObjectPtr<UWarsawGrainCargoComponent>& Cargo : M_Cargos)
	{
		const bool bIsNear = Cargo.IsValid() && IsValid(Cargo->GetOwner()) &&
			FVector::Dist2D(Cargo->GetOwner()->GetActorLocation(), Spill.Location) < M_Tuning->ConvoyClearDistanceCm;
		if (bIsNear)
		{
			Spill.SameConvoy.Add(Cargo);
		}
	}
}

bool UWarsawDeathSubsystem::GetIsNextConvoyNear(const FWarsawSpill& Spill) const
{
	return M_Cargos.ContainsByPredicate([this, &Spill](const TWeakObjectPtr<UWarsawGrainCargoComponent>& Cargo)
	{
		return Cargo.IsValid() && Cargo->GetIsOfConvoy() && not Spill.SameConvoy.Contains(Cargo) &&
			FVector::Dist2D(Cargo->GetOwner()->GetActorLocation(), Spill.Location) < M_Tuning->ConvoyClearDistanceCm;
	});
}

void UWarsawDeathSubsystem::WatchRoads()
{
	bool bIsNeeded = false;
	for (FWarsawSpill& Spill : M_Spills)
	{
		const bool bIsActive = Spill.State == EWarsawSpillState::Ripening || Spill.State == EWarsawSpillState::Living;
		if (not bIsActive || not Spill.bStarves)
		{
			continue;
		}
		if (not GetIsNextConvoyNear(Spill))
		{
			bIsNeeded = true;
			continue;
		}
		GetWorld()->GetTimerManager().ClearTimer(Spill.Timer);
		if (Spill.State == EWarsawSpillState::Ripening)
		{
			Spill.State = EWarsawSpillState::Dead;
			continue;
		}
		Starve(Spill.GrowthId);
	}
	if (not bIsNeeded)
	{
		GetWorld()->GetTimerManager().ClearTimer(M_RoadWatchTimer);
	}
}

bool UWarsawDeathSubsystem::GetIsRoadOvergrown(const FVector& From, const FVector& Goal) const
{
	TArray<FVector> Way;
	for (const FWarsawSpill& Spill : M_Spills)
	{
		const float Radius = GetRadiusInTheWay(Spill);
		const float Distance = FVector::Dist2D(From, Spill.Location);
		// Inside it the only sensible thing is to drive on.
		if (Radius <= 0.f || Distance <= Radius || Distance > Radius + M_Tuning->CapturedTruckGapCm)
		{
			continue;
		}
		if (Way.IsEmpty())
		{
			Way = FindWay(From, Goal);
		}
		if (WarsawDeath::GetDoesWayCross(Way, Spill.Location, Radius, M_Tuning->CapturedTruckGapCm + 2.f * Radius))
		{
			return true;
		}
	}
	return false;
}

float UWarsawDeathSubsystem::GetRadiusInTheWay(const FWarsawSpill& Spill) const
{
	if (not Spill.bStarves || Spill.State == EWarsawSpillState::Dead)
	{
		return 0.f;
	}
	if (Spill.State == EWarsawSpillState::Ripening)
	{
		return GetReachOf(Spill.NumTrucks) + WarsawDeath::HalfTruckCm;
	}
	const UPurpleDeathGrowthSubsystem* const Growth = GetGrowth();
	const bool bIsGone = Spill.State == EWarsawSpillState::Withered &&
		(not IsValid(Growth) || Growth->GetCoveredFraction(Spill.Location, Spill.ReachCm) < WarsawDeath::CleanEnough);
	return bIsGone ? 0.f : Spill.ReachCm + WarsawDeath::HalfTruckCm;
}

TArray<FVector> UWarsawDeathSubsystem::FindWay(const FVector& From, const FVector& Goal) const
{
	TArray<FVector> Way;
	if (WarsawTruckWay::Find(GetWorld(), From, Goal, Way))
	{
		return Way;
	}
	const bool bHasNavigation = IsValid(FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld()));
	if (bHasNavigation && not bM_HasToldNoWay)
	{
		bM_HasToldNoWay = true;
		UE_LOG(LogTemp, Warning, TEXT("RTS_WARSAW no way for a truck from %s to %s; a straight line stands for its road."),
		       *From.ToCompactString(), *Goal.ToCompactString());
	}
	return {From, Goal};
}

// ---- Mission clock ----

void UWarsawDeathSubsystem::SetDeathPhase(const EWarsawDeathPhase Phase, const bool bInstant)
{
	if (Phase >= EWarsawDeathPhase::Count)
	{
		return;
	}
	M_Phase = Phase;
	UpdateFields(bInstant);
	if (not GetIsValidTuning())
	{
		return;
	}
	OpenDueSites(bInstant);
	if (M_Tuning->GetPhase(Phase).bGrainGrows)
	{
		return;
	}
	for (FWarsawSpill& Spill : M_Spills)
	{
		if (Spill.State == EWarsawSpillState::Ripening)
		{
			// The heap stays as it is: dark, and dead.
			GetWorld()->GetTimerManager().ClearTimer(Spill.Timer);
			StopRipening(Spill);
		}
		if (Spill.State == EWarsawSpillState::Living && Spill.bStarves)
		{
			const float Left = GetWorld()->GetTimerManager().GetTimerRemaining(Spill.Timer);
			StarveSoon(Spill, FMath::Min(Left, bInstant ? 0.f : M_Tuning->LastSecondsAfterStop));
		}
	}
}

void UWarsawDeathSubsystem::AddDeadGround(const FVector& Centre, const float RadiusCm)
{
	FWarsawDeadGround& Circle = M_ExtraDeadGround.AddDefaulted_GetRef();
	Circle.Centre = FVector2D(Centre);
	Circle.RadiusCm = RadiusCm;
}

void UWarsawDeathSubsystem::UpdateFields(const bool bInstant) const
{
	// A handful of actors, a few times per match.
	for (TActorIterator<AWarsawBlightField> Field(GetWorld()); Field; ++Field)
	{
		if (Field->GetFollowsMission())
		{
			IWarsawStateful::Execute_SetWarsawState(*Field, static_cast<int32>(M_Phase), bInstant);
		}
	}
}

void UWarsawDeathSubsystem::OpenDueSites(const bool bInstant)
{
	for (const TWeakObjectPtr<AWarsawDeathSite>& Site : M_Sites)
	{
		if (Site.IsValid() && Site->GetOpensInPhase(M_Phase))
		{
			OpenSite(*Site, bInstant || Site->GetIsLateIn(M_Phase));
		}
	}
}

void UWarsawDeathSubsystem::OpenSite(AWarsawDeathSite& Site, const bool bCatchUp)
{
	if (not GetIsValidTuning())
	{
		return;
	}
	Site.MarkOpened();
	FWarsawSpill& Spill = AddSpill(WarsawDeath::FindGround(GetWorld(), Site.GetGrowthLocation()));
	Spill.bStarves = false;
	const float Front = bCatchUp ? WarsawDeath::CatchUpFrontCmPerSecond : Site.GetFrontCmPerSecond();
	if (not OpenGrowth(Spill, Site.GetReachCm(), Front))
	{
		RTSFunctionLibrary::ReportError(TEXT("The Purple Death of a Warsaw site did not open: ") + Site.GetName());
	}
}

// ---- Helpers ----

bool UWarsawDeathSubsystem::GetIsValidTuning() const
{
	if (IsValid(M_Tuning))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, TEXT("M_Tuning"), TEXT("GetIsValidTuning"), this);
	return false;
}

UPurpleDeathGrowthSubsystem* UWarsawDeathSubsystem::GetGrowth() const
{
	const UWorld* const World = GetWorld();
	return IsValid(World) ? World->GetSubsystem<UPurpleDeathGrowthSubsystem>() : nullptr;
}

void UWarsawDeathSubsystem::ListenToGrowth()
{
	if (not M_KilledHandle.IsValid())
	{
		M_KilledHandle = GetGrowth()->OnKilled.AddUObject(this, &UWarsawDeathSubsystem::OnGrowthKilled);
	}
}
