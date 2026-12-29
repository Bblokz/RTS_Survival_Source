// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PurpleDeathDevourHouses.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "PurpleDeathGrowthSubsystem.h"
#include "RTS_Survival/Environment/DestructableEnvActor/DestructableEnvActor.h"
#include "RTS_Survival/Environment/DestructableEnvActor/RuinSections/RuinFallSubsystem.h"
#include "RTS_Survival/Environment/DestructableEnvActor/RuinSections/RuinSectionComponent.h"
#include "RTS_Survival/Environment/DestructableEnvActor/RuinSections/RuinSectionSet.h"

DEFINE_LOG_CATEGORY_STATIC(LogPurpleDeathHouses, Log, All);

namespace PurpleDeathDevourHouses
{
	constexpr int32 HousesPerTick = 4;
	constexpr int32 MaxHousesEatenAtOnce = 12;
	constexpr float EatStepSeconds = 1.f;
	constexpr float PaintStepSeconds = 0.2f;
	// Just outside the wall, in steps a little finer than two cells.
	constexpr float DoorstepCm = 170.f;
	constexpr float DoorstepApartCm = 300.f;
	// Cover on a bridge above the house or in a shaft below it does not climb it.
	constexpr float TouchHeightCm = 600.f;
	// Shell holes close again: the coat only dries when no cover comes back.
	constexpr float DryAfterSeconds = 4.f;
	// The rubble has to lie still and the way through it has to be known again.
	constexpr float ReopenAfterSeconds = 2.f;
	constexpr float ReopenMarginCm = 250.f;
	constexpr float SamePlaceCm = 50.f;
	constexpr float DirectionSteps = 256.f;
	// For the ears of the player only: roughly one section in this time.
	constexpr float SecondsPerSection = 14.f;

	constexpr int32 HeightSlot = 5;
	constexpr int32 AmountSlot = 6;
	constexpr int32 DrynessSlot = 7;
	constexpr int32 DirectionSlot = 35;
	constexpr float AmountSeconds = 1.f;

	FVector2D GetDirection(const uint8 Direction)
	{
		const float Angle = Direction / DirectionSteps * UE_TWO_PI;
		return FVector2D(FMath::Cos(Angle), FMath::Sin(Angle));
	}

	uint8 ToDirection(const FVector2D& Way)
	{
		const float Turns = FMath::Atan2(Way.Y, Way.X) / UE_TWO_PI;
		return uint8(FMath::RoundToInt(FMath::Frac(Turns + 1.f) * DirectionSteps) & MAX_uint8);
	}

	void LookAtWalls(const URuinSectionComponent* const Sections, FPurpleDeathNearestWall& OutNearest)
	{
		const int32 Count = Sections != nullptr ? Sections->GetModel().Num() : 0;
		for (int32 Section = 0; Section < Count; ++Section)
		{
			const FRuinSectionRow& Row = Sections->GetRow(Section);
			if (not Row.GetIsHeap())
			{
				OutNearest.Look(Sections->GetWorldBounds(Section).GetCenter(), Row.WallArea);
			}
		}
	}

	/** Points along the outline of a box on the ground, all outside it. */
	void AddDoorsteps(const TArray<FVector2D>& Corners, const FVector2D& Middle, TArray<FVector2D>& OutDoorsteps)
	{
		for (int32 Side = 0; Side < Corners.Num(); ++Side)
		{
			const FVector2D& From = Corners[Side];
			const FVector2D& To = Corners[(Side + 1) % Corners.Num()];
			const FVector2D SideMiddle = (From + To) * 0.5;
			const FVector2D Out = (SideMiddle - Middle).GetSafeNormal() * DoorstepCm;
			const int32 Steps = FMath::Max(FMath::CeilToInt(FVector2D::Distance(From, To) / DoorstepApartCm), 1);
			for (int32 Step = 0; Step < Steps; ++Step)
			{
				OutDoorsteps.Add(FMath::Lerp(From, To, (Step + 0.5) / Steps) + Out);
			}
		}
	}

	/** The largest mesh of the actor, shown or not: the whole house in one piece. */
	const UStaticMeshComponent* FindHouseMesh(const AActor& Actor)
	{
		const UStaticMeshComponent* Largest = nullptr;
		TInlineComponentArray<UStaticMeshComponent*> Meshes(&Actor);
		for (const UStaticMeshComponent* const Mesh : Meshes)
		{
			const bool bIsLarger = IsValid(Mesh) && IsValid(Mesh->GetStaticMesh()) &&
				(Largest == nullptr || Mesh->Bounds.SphereRadius > Largest->Bounds.SphereRadius);
			Largest = bIsLarger ? Mesh : Largest;
		}
		return Largest;
	}

	const TCHAR* GetSide(const bool bIsHost)
	{
		return bIsHost ? TEXT("host") : TEXT("guest");
	}
}

FPurpleDeathDevourHouses::~FPurpleDeathDevourHouses()
{
	StopListening();
}

void FPurpleDeathDevourHouses::Reset()
{
	StopListening();
	M_Houses.Empty();
	M_Reopenings.Empty();
	M_World.Reset();
	M_NextHouse = 0;
}

// ---- The houses of the map ----

void FPurpleDeathDevourHouses::FindHouses(UPurpleDeathGrowthSubsystem& Growth)
{
	M_Time = Growth.GetGrowthTime();
	UWorld* const World = Growth.GetWorld();
	if (M_World.IsValid() || not IsValid(World))
	{
		return;
	}
	M_World = World;
	Listen(*World);
	for (TActorIterator<ADestructableEnvActor> It(World); It; ++It)
	{
		FHouse House;
		if (URuinFallSubsystem::GetIsSectionRuin(**It) && MakeHouse(**It, House))
		{
			M_Houses.Add(MoveTemp(House));
		}
	}
	UE_LOG(LogPurpleDeathHouses, Log, TEXT("RTS_PD_HOUSE found=%d"), M_Houses.Num());
}

bool FPurpleDeathDevourHouses::MakeHouse(AActor& Actor, FHouse& OutHouse)
{
	using namespace PurpleDeathDevourHouses;
	// Not from URuinFallSubsystem::GetVisibleMeshes: asking for those makes a background house a real one.
	const UStaticMeshComponent* const Mesh = FindHouseMesh(Actor);
	// In the frame of the actor, or a turned house would get a box far wider than it is.
	const FTransform Frame(Actor.GetActorRotation(), Actor.GetActorLocation());
	const FBox Box = Mesh != nullptr
		? Mesh->CalcBounds(Mesh->GetComponentTransform().GetRelativeTransform(Frame)).GetBox() : FBox(ForceInit);
	if (not Box.IsValid)
	{
		return false;
	}
	OutHouse.Actor = &Actor;
	OutHouse.Location = Actor.GetActorLocation();
	OutHouse.Middle = Frame.TransformPosition(Box.GetCenter());
	OutHouse.RadiusCm = Box.GetExtent().Size2D();
	for (const FVector2D Corner : {FVector2D(Box.Min.X, Box.Min.Y), FVector2D(Box.Max.X, Box.Min.Y),
	                               FVector2D(Box.Max.X, Box.Max.Y), FVector2D(Box.Min.X, Box.Max.Y)})
	{
		OutHouse.Corners.Add(FVector2D(Frame.TransformPosition(FVector(Corner, 0.0))));
	}
	AddDoorsteps(OutHouse.Corners, FVector2D(OutHouse.Middle), OutHouse.Doorsteps);
	// Foundations go down below the pavement.
	OutHouse.Climb.FootZ = OutHouse.Location.Z + FMath::Max(Box.Min.Z, 0.0);
	OutHouse.Climb.TopZ = OutHouse.Location.Z + Box.Max.Z;
	return true;
}

FPurpleDeathDevourHouses::FHouse* FPurpleDeathDevourHouses::FindHouseAt(const FVector& Location)
{
	return M_Houses.FindByPredicate([&Location](const FHouse& House)
	{
		return FVector::DistSquared(House.Location, Location) < FMath::Square(PurpleDeathDevourHouses::SamePlaceCm);
	});
}

float PurpleDeathDevour::GetStrainVolume(const float WallSquareMetres)
{
	// The steps of the falls in DA_ParisRuinFall. Each stays below the hit that follows; the largest is as loud as its hit.
	constexpr float MediumWall = 10.f;
	constexpr float LargeWall = 26.f;
	constexpr float SmallVolume = 0.2f;
	constexpr float MediumVolume = 0.4f;
	if (WallSquareMetres >= LargeWall)
	{
		return 1.f;
	}
	return WallSquareMetres >= MediumWall ? MediumVolume : SmallVolume;
}

void FPurpleDeathNearestWall::Look(const FVector& Middle, const float WallSquareMetres)
{
	const double Distance = FVector::DistSquared(Middle, Place);
	if (Distance < NearestSquared)
	{
		NearestSquared = Distance;
		SquareMetres = WallSquareMetres;
	}
}

float FPurpleDeathDevourHouses::FindWallArea(const FVector& Middle) const
{
	using namespace PurpleDeathDevourHouses;
	const URuinFallSubsystem* const Ruins = M_World.IsValid() ? M_World->GetSubsystem<URuinFallSubsystem>() : nullptr;
	FPurpleDeathNearestWall Nearest(Middle);
	if (not IsValid(Ruins))
	{
		return Nearest.SquareMetres;
	}
	for (const FHouse& House : M_Houses)
	{
		const AActor* const Actor = House.Actor.Get();
		const bool bIsNear = IsValid(Actor) && FVector::DistSquared2D(House.Middle, Middle) < FMath::Square(House.RadiusCm);
		const URuinSectionComponent* const Sections = bIsNear ? Ruins->FindSections(*Actor) : nullptr;
		LookAtWalls(Sections, Nearest);
	}
	return Nearest.SquareMetres;
}

bool FPurpleDeathDevourHouses::GetIsGone(const FHouse& House) const
{
	const AActor* const Actor = House.Actor.Get();
	const URuinFallSubsystem* const Ruins = M_World.IsValid() ? M_World->GetSubsystem<URuinFallSubsystem>() : nullptr;
	return not IsValid(Actor) || not IsValid(Ruins) || Ruins->GetStandingShare(*Actor) <= 0.f;
}

void FPurpleDeathDevourHouses::Listen(UWorld& World)
{
	if (URuinFallSubsystem* const Ruins = World.GetSubsystem<URuinFallSubsystem>())
	{
		M_LandedHandle = Ruins->OnSectionLanded.AddRaw(this, &FPurpleDeathDevourHouses::OnSectionLanded);
		M_SplitHandle = Ruins->OnRuinSplit.AddRaw(this, &FPurpleDeathDevourHouses::OnRuinSplit);
	}
}

void FPurpleDeathDevourHouses::StopListening()
{
	URuinFallSubsystem* const Ruins = M_World.IsValid() ? M_World->GetSubsystem<URuinFallSubsystem>() : nullptr;
	if (IsValid(Ruins))
	{
		Ruins->OnSectionLanded.Remove(M_LandedHandle);
		Ruins->OnRuinSplit.Remove(M_SplitHandle);
	}
	M_LandedHandle.Reset();
	M_SplitHandle.Reset();
}

void FPurpleDeathDevourHouses::OnSectionLanded(const FRuinSectionEvent& Event)
{
	using namespace PurpleDeathDevourHouses;
	const AActor* const Ruin = Event.Ruin.Get();
	FHouse* const House = M_Houses.FindByPredicate([Ruin](const FHouse& Known)
	{
		return Known.Actor.Get() == Ruin;
	});
	if (House == nullptr || Event.bSilentCopy)
	{
		return;
	}
	House->LastFallTime = M_Time;
	++M_Stats.NumSectionsFallen;
	if (Event.bWasLast && not House->bWasCountedGone)
	{
		// Sections that go down together all come as the last one.
		House->bWasCountedGone = true;
		++M_Stats.NumHousesGone;
	}
	UE_LOG(LogPurpleDeathHouses, Log, TEXT("RTS_PD_HOUSE side=%s time=%.1f section=%d worn=%d last=%d house=%s"),
	       GetSide(bM_IsHost), M_Time, Event.Section, Event.bWornDown ? 1 : 0, Event.bWasLast ? 1 : 0, *GetNameSafe(Ruin));
	if (bM_IsHost)
	{
		const FBox Way = Event.StoodIn + Event.LiesIn;
		M_Reopenings.Add({Way.GetCenter(), float(Way.GetExtent().Size2D()) + ReopenMarginCm, M_Time + ReopenAfterSeconds});
	}
}

void FPurpleDeathDevourHouses::OnRuinSplit(AActor& Ruin)
{
	// The sections took over what was painted; the next step of a climbing coat goes to all of them.
	for (FHouse& House : M_Houses)
	{
		if (House.Actor.Get() == &Ruin)
		{
			House.bIsPainted = false;
		}
	}
}

// ---- Host ----

void FPurpleDeathDevourHouses::TickHost(UPurpleDeathGrowthSubsystem& Growth, FPurpleDeathDevourNews& OutNews)
{
	using namespace PurpleDeathDevourHouses;
	bM_IsHost = true;
	FindHouses(Growth);
	for (int32 Step = 0; Step < FMath::Min(HousesPerTick, M_Houses.Num()); ++Step)
	{
		M_NextHouse = (M_NextHouse + 1) % M_Houses.Num();
		FHouse& House = M_Houses[M_NextHouse];
		if (not GetIsGone(House))
		{
			WatchCover(Growth.GetField(), House, OutNews);
		}
	}
	EatHouses(OutNews);
	SendReopenings(Growth);
}

const FVector2D* FPurpleDeathDevourHouses::FindCoveredDoorstep(const FPurpleDeathField& Field, const FHouse& House,
                                                               const float Time)
{
	return House.Doorsteps.FindByPredicate([&](const FVector2D& Doorstep)
	{
		const int32 Cell = Field.FindCell(Doorstep);
		return Cell != INDEX_NONE && FPurpleDeathField::GetIsCellCovered(Field.GetCell(Cell), Time) &&
			FMath::Abs(Field.GetCell(Cell).Height - House.Climb.FootZ) < PurpleDeathDevourHouses::TouchHeightCm;
	});
}

void FPurpleDeathDevourHouses::WatchCover(const FPurpleDeathField& Field, FHouse& House,
                                          FPurpleDeathDevourNews& OutNews) const
{
	using namespace PurpleDeathDevourHouses;
	const FVector2D* const Doorstep = FindCoveredDoorstep(Field, House, M_Time);
	const bool bIsClimbing = House.Coat.IsSet() && not House.Coat->GetIsStopped();
	if (Doorstep == nullptr)
	{
		House.UncoveredSince = FMath::Min(House.UncoveredSince, M_Time);
		if (bIsClimbing && M_Time - House.UncoveredSince > DryAfterSeconds)
		{
			FPurpleDeathHouseEntry Entry = House.Coat.GetValue();
			Entry.StopTime = M_Time;
			OutNews.Houses.Add(Entry);
		}
		return;
	}
	House.UncoveredSince = PurpleDeath::Never;
	if (bIsClimbing)
	{
		return;
	}
	House.EatFrom = FVector(*Doorstep, House.Climb.FootZ);
	House.FallTime = PurpleDeath::Never;
	FPurpleDeathHouseEntry Entry;
	Entry.Location = House.Location;
	// A dry coat gets wet again and climbs on from where it stopped.
	Entry.Direction = House.Coat.IsSet() ? House.Coat->Direction : ToDirection(FVector2D(House.Middle) - *Doorstep);
	Entry.ClimbTime = M_Time - (House.Coat.IsSet() ? House.Coat->GetClimbedSeconds(M_Time) : 0.f);
	OutNews.Houses.Add(Entry);
}

void FPurpleDeathDevourHouses::EatHouses(FPurpleDeathDevourNews& OutNews)
{
	int32 NumEaten = 0;
	for (FHouse& House : M_Houses)
	{
		const bool bIsWrapped = House.Coat.IsSet() && not House.Coat->GetIsStopped() &&
			House.Coat->GetClimbedSeconds(M_Time) >= House.Climb.GetWrapSeconds();
		if (not bIsWrapped || GetIsGone(House))
		{
			continue;
		}
		if (++NumEaten > PurpleDeathDevourHouses::MaxHousesEatenAtOnce)
		{
			return;
		}
		EatHouse(House, OutNews);
	}
}

void FPurpleDeathDevourHouses::EatHouse(FHouse& House, FPurpleDeathDevourNews& OutNews)
{
	using namespace PurpleDeathDevourHouses;
	URuinFallSubsystem* const Ruins = M_World->GetSubsystem<URuinFallSubsystem>();
	constexpr float WholeHouse = 0.f;
	AActor& Actor = *House.Actor;
	const float HealthPerSecond = Ruins->GetTotalHealth(Actor) / PurpleDeathDevour::EatHouseSeconds;
	if (M_Time < House.NextEatTime || HealthPerSecond <= 0.f)
	{
		return;
	}
	float Health = 0.f;
	FVector Middle = FVector::ZeroVector;
	if (not Ruins->GetNextToWearDown(Actor, House.EatFrom, WholeHouse, Health, Middle))
	{
		return;
	}
	if (House.FallTime < PurpleDeath::Never)
	{
		// The crack is heard already: nothing is taken until it breaks, then all that is left.
		constexpr float Enough = 1.f;
		(void)Ruins->WearDownRuinNear(Actor, House.EatFrom, WholeHouse, Health + Enough);
		House.FallTime = PurpleDeath::Never;
		House.NextEatTime = M_Time + EatStepSeconds;
		return;
	}
	if (Health <= HealthPerSecond * PurpleDeathDevour::StrainSeconds)
	{
		House.FallTime = M_Time + PurpleDeathDevour::StrainSeconds;
		House.NextEatTime = House.FallTime;
		OutNews.Strains.Add({Middle, M_Time});
		return;
	}
	(void)Ruins->WearDownRuinNear(Actor, House.EatFrom, WholeHouse, HealthPerSecond * EatStepSeconds);
	House.NextEatTime = M_Time + EatStepSeconds;
}

void FPurpleDeathDevourHouses::SendReopenings(UPurpleDeathGrowthSubsystem& Growth)
{
	const int32 Due = M_Reopenings.IndexOfByPredicate([this](const FReopening& Reopening)
	{
		return Reopening.Time <= M_Time;
	});
	if (Due == INDEX_NONE)
	{
		return;
	}
	// One each tick: every one restarts a piece of the wave.
	const FReopening Reopening = M_Reopenings[Due];
	M_Reopenings.RemoveAt(Due);
	Growth.ReopenGround(Reopening.Location, Reopening.RadiusCm);
}

// ---- Both sides ----

void FPurpleDeathDevourHouses::Apply(UPurpleDeathGrowthSubsystem& Growth, const FPurpleDeathDevourNews& News)
{
	using namespace PurpleDeathDevourHouses;
	FindHouses(Growth);
	for (const FPurpleDeathHouseEntry& Entry : News.Houses)
	{
		FHouse* const House = FindHouseAt(Entry.Location);
		if (House == nullptr)
		{
			continue;
		}
		// A state that comes again has its times rounded in another way.
		constexpr float SameSeconds = 0.5f;
		const bool bIsKnown = House->Coat.IsSet() && FMath::IsNearlyEqual(House->Coat->ClimbTime, Entry.ClimbTime, SameSeconds) &&
			House->Coat->GetIsStopped() == Entry.GetIsStopped() &&
			(not Entry.GetIsStopped() || FMath::IsNearlyEqual(House->Coat->StopTime, Entry.StopTime, SameSeconds));
		if (bIsKnown)
		{
			continue;
		}
		House->Coat = Entry;
		SetClimb(*House);
		M_Stats.NumClimbed += Entry.GetIsStopped() ? 0 : 1;
		House->bIsPainted = false;
		House->NextPaintTime = 0.f;
		// A guest who joins late finds it wrapped and hears nothing of it.
		constexpr float NewsSeconds = 1.f;
		const bool bIsWrapped = Entry.GetClimbedSeconds(M_Time) > House->Climb.GetWrapSeconds() + NewsSeconds;
		House->bWasHeardWrapped = bIsWrapped;
		UE_LOG(LogPurpleDeathHouses, Log, TEXT("RTS_PD_HOUSE side=%s time=%.1f %s wraps_in=%.0f at=%.0f,%.0f yaw=%.0f house=%s"),
		       GetSide(bM_IsHost), M_Time, Entry.GetIsStopped() ? TEXT("dries") : TEXT("climbs"),
		       House->Climb.GetWrapSeconds() - Entry.GetClimbedSeconds(M_Time), House->Location.X, House->Location.Y,
		       House->Actor.IsValid() ? House->Actor->GetActorRotation().Yaw : 0.f, *GetNameSafe(House->Actor.Get()));
	}
	for (const FPurpleDeathStrainEntry& Strain : News.Strains)
	{
		const float Volume = PurpleDeathDevour::GetStrainVolume(FindWallArea(Strain.Location));
		Growth.NoteCue(EPurpleDeathCue::RuinStrains, Strain.Location, Strain.Time, Volume);
	}
}

void FPurpleDeathDevourHouses::Capture(FPurpleDeathDevourNews& Out) const
{
	for (const FHouse& House : M_Houses)
	{
		if (House.Coat.IsSet() && not GetIsGone(House))
		{
			Out.Houses.Add(House.Coat.GetValue());
		}
	}
}

void FPurpleDeathDevourHouses::SetClimb(FHouse& House)
{
	const FVector2D Way = PurpleDeathDevourHouses::GetDirection(House.Coat->Direction);
	House.Climb.NearCm = 0.f;
	House.Climb.FarCm = 0.f;
	for (const FVector2D& Corner : House.Corners)
	{
		const float Along = FVector2D::DotProduct(Corner - FVector2D(House.Location), Way);
		House.Climb.NearCm = FMath::Min(House.Climb.NearCm, Along);
		House.Climb.FarCm = FMath::Max(House.Climb.FarCm, Along);
	}
}

void FPurpleDeathDevourHouses::TickShared(UPurpleDeathGrowthSubsystem& Growth)
{
	FindHouses(Growth);
	for (FHouse& House : M_Houses)
	{
		if (not House.Coat.IsSet() || M_Time < House.NextPaintTime || GetIsGone(House))
		{
			continue;
		}
		House.NextPaintTime = M_Time + PurpleDeathDevourHouses::PaintStepSeconds;
		const bool bIsWrapped = House.Coat->GetClimbedSeconds(M_Time) >= House.Climb.GetWrapSeconds();
		if (bIsWrapped && not House.bWasHeardWrapped)
		{
			House.bWasHeardWrapped = true;
			++M_Stats.NumWrapped;
			House.LastFallTime = M_Time;
			Growth.NoteCue(EPurpleDeathCue::RuinWrapped, FVector(FVector2D(House.Middle), House.Climb.FootZ), M_Time);
			UE_LOG(LogPurpleDeathHouses, Log, TEXT("RTS_PD_HOUSE side=%s time=%.1f wrapped house=%s"),
			       PurpleDeathDevourHouses::GetSide(bM_IsHost), M_Time, *GetNameSafe(House.Actor.Get()));
		}
		if (not House.bIsPainted || GetWeakness(House) != House.PaintedWeakness)
		{
			Paint(House);
			const bool bIsStill = House.Coat->GetIsStopped() ? House.Coat->GetDryness(M_Time) >= 1.f : bIsWrapped;
			House.bIsPainted = bIsStill;
		}
	}
}

float FPurpleDeathDevourHouses::GetWeakness(const FHouse& House) const
{
	const URuinFallSubsystem* const Ruins = M_World->GetSubsystem<URuinFallSubsystem>();
	// The time a coat was dry does not count, on host and guest alike.
	return PurpleDeathDevour::GetWeakness(House.Coat->GetClimbedSeconds(M_Time) - House.Climb.GetWrapSeconds(),
	                                      Ruins->GetStandingShare(*House.Actor));
}

void FPurpleDeathDevourHouses::Paint(FHouse& House) const
{
	using namespace PurpleDeathDevourHouses;
	const URuinFallSubsystem* const Ruins = M_World->GetSubsystem<URuinFallSubsystem>();
	TArray<UStaticMeshComponent*> Meshes;
	Ruins->GetVisibleMeshes(*House.Actor, Meshes);
	const float Climbed = House.Coat->GetClimbedSeconds(M_Time);
	const float Height = House.Climb.GetFrontZ(Climbed) + PurpleDeathDevour::CoatHeightBias;
	const float Direction = House.Coat->Direction / DirectionSteps * UE_TWO_PI;
	const float Dryness = House.Coat->GetDryness(M_Time);
	House.PaintedWeakness = GetWeakness(House);
	// Above 1 the coat shows how much is eaten. That sign of life dies away while it dries.
	const float Amount = FMath::Clamp(Climbed / AmountSeconds, 0.f, 1.f) + House.PaintedWeakness * (1.f - Dryness);
	for (UStaticMeshComponent* const Mesh : Meshes)
	{
		if (not IsValid(Mesh))
		{
			continue;
		}
		Mesh->SetCustomPrimitiveDataFloat(DirectionSlot, Direction);
		Mesh->SetCustomPrimitiveDataFloat(AmountSlot, Amount);
		Mesh->SetCustomPrimitiveDataFloat(DrynessSlot, Dryness);
		Mesh->SetCustomPrimitiveDataFloat(HeightSlot, Height);
	}
}

void FPurpleDeathDevourHouses::AppendGrips(TArray<FPurpleDeathGrip>& Out, const float Time) const
{
	for (int32 Index = 0; Index < M_Houses.Num(); ++Index)
	{
		const FHouse& House = M_Houses[Index];
		if (not House.Coat.IsSet() || House.Coat->GetIsStopped() || GetIsGone(House))
		{
			continue;
		}
		const bool bIsWrapped = House.Coat->GetClimbedSeconds(Time) >= House.Climb.GetWrapSeconds();
		FPurpleDeathGrip& Grip = Out.AddDefaulted_GetRef();
		Grip.Kind = EPurpleDeathGripKind::EatenRuin;
		Grip.Key = Index;
		Grip.Location = FVector(FVector2D(House.Middle), House.Climb.FootZ);
		Grip.Share = bIsWrapped
			? FMath::Clamp((Time - House.LastFallTime) / PurpleDeathDevourHouses::SecondsPerSection, 0.f, 1.f) : 0.f;
	}
}
