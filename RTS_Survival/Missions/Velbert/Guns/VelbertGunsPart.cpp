// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertGunsPart.h"

#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"

#include "Algo/Count.h"
#include "RTS_Survival/Missions/Velbert/Data/VelbertData.h"
#include "RTS_Survival/Missions/Velbert/Director/VelbertDirector.h"
#include "RTS_Survival/Missions/Velbert/Enemy/VelbertUnits.h"
#include "RTS_Survival/Missions/Velbert/Guns/VelbertAmmoTrucks.h"
#include "RTS_Survival/Missions/Velbert/Guns/VelbertGunRoads.h"
#include "RTS_Survival/Missions/Velbert/Guns/VelbertGunsRules.h"
#include "RTS_Survival/Missions/Velbert/Guns/VelbertSalvos.h"

namespace VelbertGunsPartPrivate
{

	bool GetIsLivingGun(const FVelbertDriver& Driver)
	{
		return Driver.bIsMain && Driver.GetIsLiving();
	}
}

void UVelbertGunsPart::OnBegin()
{
	M_Salvos = NewObject<UVelbertSalvos>(this);
	M_Salvos->Begin(*GetDirector());
	M_Trucks = NewObject<UVelbertAmmoTrucks>(this);
	M_Trucks->Begin(*GetDirector());
}

void UVelbertGunsPart::Match(const FVelbertState& State, const bool bInstant)
{
	if (bInstant)
	{
		Rebuild(State);
		return;
	}
	if (State.Guns.Place != M_GunPlace)
	{
		SendTo(State.Guns.Place);
	}
}

void UVelbertGunsPart::Hear(const FVelbertEvent& Event)
{
	switch (Event.Type)
	{
	case EVelbertEventType::SalvoFired:
		if (not FindShooters().IsEmpty())
		{
			M_Salvos->Fire(Event.Place, Event.Number);
		}
		return;
	case EVelbertEventType::TruckDeparts:
		M_Trucks->Depart(Event.Number);
		return;
	default:
		return;
	}
}

void UVelbertGunsPart::Step(const float Seconds)
{
	StepSpawns();
	NoticeDeaths();
	StepDrivers(Seconds);
	StepMove(Seconds);
	StepAim();
	M_Salvos->Step(Seconds, FindShooters());
	M_Trucks->Step(Seconds);
}

// ----- Units -----

void UVelbertGunsPart::Rebuild(const FVelbertState& State)
{
	M_Salvos->Clear();
	M_Trucks->Clear();
	for (FVelbertDriver& Driver : M_Drivers)
	{
		VelbertDrivers::Remove(Driver);
	}
	M_Drivers.Reset();
	M_GunPlace = State.Guns.Place;
	bM_LostGun = false;
	if (State.Guns.bIsDestroyed || State.GetIsOver())
	{
		return;
	}
	const UVelbertForces& Forces = GetDirector()->GetForces();
	UE_CLOG(Forces.Howitzers.Units.IsEmpty(), LogVelbert, Warning, TEXT("RTS_VELBERT guns: the forces have no howitzers"));
	constexpr bool bAreGuns = true;
	AddDrivers(Forces.Howitzers, bAreGuns);
	AddDrivers(Forces.HowitzerEscort, not bAreGuns);
	PlaceDrivers(State);
}

void UVelbertGunsPart::AddDrivers(const FVelbertUnits& Units, const bool bAreGuns)
{
	for (const FEnemyPlacementUnit& Kind : Units.Units)
	{
		FVelbertDriver& Driver = M_Drivers.AddDefaulted_GetRef();
		Driver.Kind = Kind;
		Driver.Id = M_NextId++;
		Driver.bIsMain = bAreGuns;
	}
}

void UVelbertGunsPart::PlaceDrivers(const FVelbertState& State)
{
	const AVelbertDirector& Director = *GetDirector();
	const FVelbertGunState& Guns = State.Guns;
	const bool bIsOnRoad = Guns.bIsMoving && Guns.Place > 0;
	const FVelbertUnits& Howitzers = Director.GetForces().Howitzers;
	const TArray<FVelbertGunPost> Posts = VelbertGunRoads::FindPosts(
		Director, Guns.Place, Howitzers.Units.Num(), M_Drivers.Num() - Howitzers.Units.Num());
	const TArray<FVelbertGunPost> OldPosts = bIsOnRoad
		? VelbertGunRoads::FindPosts(Director, Guns.Place - 1, Howitzers.Units.Num(), M_Drivers.Num() - Howitzers.Units.Num())
		: Posts;
	const TArray<FVector> Road = bIsOnRoad ? VelbertGunRoads::FindRoad(Director, Guns.Place - 1, Guns.Place) : TArray<FVector>();
	const float Share = Guns.MovingSeconds / FMath::Max(1.f, Director.GetRules().GetNumbers().Guns.LongestMoveSeconds);
	for (int32 Index = 0; Index < M_Drivers.Num(); ++Index)
	{
		FVelbertDriver& Driver = M_Drivers[Index];
		Driver.Start = OldPosts[Index].Place;
		Driver.StartYaw = OldPosts[Index].Yaw;
		Driver.Post = Posts[Index].Place;
		Driver.PostYaw = Posts[Index].Yaw;
		if (not bIsOnRoad)
		{
			continue;
		}
		Driver.Post = OldPosts[Index].Place;
		SendDriver(Driver, Road, Posts[Index], Index);
		if (Share <= 0.f)
		{
			continue;
		}
		// Its own old post first, so that no two of them appear in one place.
		TArray<FVector> Whole = {Driver.Start};
		Whole.Append(Driver.Way);
		int32 Next = 0;
		Driver.Start = VelbertUnits::Project(Director, VelbertGunsRules::GetPlaceOnWay(Whole, Share, Next)
			+ VelbertGunsRules::GetRowOffset(Index, M_Drivers.Num(), VelbertGunRoads::RoadGapCm, Driver.StartYaw));
		Driver.NextPoint = FMath::Clamp(Next - 1, 0, Driver.Way.Num() - 1);
	}
}

void UVelbertGunsPart::SendTo(const int32 GunPlace)
{
	const AVelbertDirector& Director = *GetDirector();
	const int32 Guns = Director.GetForces().Howitzers.Units.Num();
	const TArray<FVelbertGunPost> Posts = VelbertGunRoads::FindPosts(Director, GunPlace, Guns, FMath::Max(0, M_Drivers.Num() - Guns));
	const TArray<FVector> Road = VelbertGunRoads::FindRoad(Director, M_GunPlace, GunPlace);
	M_GunPlace = GunPlace;
	for (int32 Index = 0; Index < M_Drivers.Num(); ++Index)
	{
		SendDriver(M_Drivers[Index], Road, Posts[Index], Index);
	}
}

void UVelbertGunsPart::SendDriver(FVelbertDriver& Driver, const TArray<FVector>& Road, const FVelbertGunPost& Post, const int32 Index) const
{
	const FVelbertFighterNumbers& Numbers = GetDirector()->GetTuning().Fighters;
	const float Delay = Numbers.ConvoyStartGapSeconds * Index;
	if (Driver.bIsMain)
	{
		VelbertDrivers::SendThroughLanes(Driver, Road, Post.Place, Post.Yaw, Delay, Numbers.LaneCm);
		return;
	}
	VelbertDrivers::SendOn(Driver, Road, Post.Place, Post.Yaw, Delay);
}

void UVelbertGunsPart::StepSpawns()
{
	const AVelbertDirector& Director = *GetDirector();
	if (VelbertUnits::GetIsGroundUnfinished(Director))
	{
		return;
	}
	int32 Requests = Director.GetTuning().Fighters.SpawnsPerStep;
	for (int32 Index = 0; Index < M_Drivers.Num() && Requests > 0; ++Index)
	{
		FVelbertDriver& Driver = M_Drivers[Index];
		if (Driver.Phase != EVelbertDriverPhase::Waiting)
		{
			continue;
		}
		--Requests;
		Driver.Phase = EVelbertDriverPhase::Loading;
		VelbertUnits::RequestShield(Director, *this, Driver.Kind, Driver.Start, static_cast<float>(Driver.StartYaw),
		                            [WeakThis = MakeWeakObjectPtr(this), Id = Driver.Id](AActor* const Unit)
		                            {
			                            if (WeakThis.IsValid())
			                            {
				                            WeakThis->OnUnitArrived(Id, Unit);
			                            }
		                            });
	}
}

void UVelbertGunsPart::OnUnitArrived(const int32 Id, AActor* const Unit)
{
	FVelbertDriver* const Driver = M_Drivers.FindByPredicate([Id](const FVelbertDriver& Each) { return Each.Id == Id; });
	VelbertDrivers::TakeArrived(Driver, Unit);
}

void UVelbertGunsPart::NoticeDeaths()
{
	for (int32 Index = 0; Index < M_Drivers.Num(); ++Index)
	{
		if (not VelbertDrivers::NoticeDeath(M_Drivers[Index]) || not M_Drivers[Index].bIsMain)
		{
			continue;
		}
		bM_LostGun = true;
		// The howitzers come first in the list, in the order of their pads.
		GetDirector()->EditRules().NoteGunLost(Index);
	}
	const FVelbertState& State = GetDirector()->GetState();
	const bool bIsKnown = State.Guns.bIsDestroyed || State.GetIsOver();
	if (bM_LostGun && not bIsKnown && CountGuns() == 0 && CountComingGuns() == 0)
	{
		GetDirector()->EditRules().NoteGunsDestroyed();
	}
}

void UVelbertGunsPart::StepDrivers(const float Seconds)
{
	const FVelbertFighterNumbers& Numbers = GetDirector()->GetTuning().Fighters;
	for (FVelbertDriver& Driver : M_Drivers)
	{
		if (not Driver.GetIsLiving())
		{
			continue;
		}
		if (Driver.bIsMain)
		{
			VelbertDrivers::HoldFire(Driver);
		}
		if (Driver.bIsOnRoad)
		{
			VelbertDrivers::StepRoad(Driver, Seconds, Numbers);
			continue;
		}
		VelbertDrivers::StepPost(Driver, Seconds, Numbers);
	}
}

// ----- Moving and aiming -----

void UVelbertGunsPart::StepMove(const float Seconds)
{
	const FVelbertDriver* const Late = M_Drivers.FindByPredicate(
		[](const FVelbertDriver& Driver) { return VelbertGunsPartPrivate::GetIsLivingGun(Driver) && Driver.bIsOnRoad; });
	const FVelbertGunState& Guns = GetDirector()->GetState().Guns;
	if (Guns.bIsMoving)
	{
		M_UntilHelp = 0.f;
		if (not Late && CountGuns() > 0 && CountComingGuns() == 0 && Guns.Place == M_GunPlace)
		{
			GetDirector()->EditRules().NoteGunsReady();
		}
		return;
	}
	M_UntilHelp -= Seconds;
	if (M_UntilHelp > 0.f)
	{
		return;
	}
	M_UntilHelp = GetDirector()->GetTuning().Fighters.OrderSeconds;
	for (FVelbertDriver& Driver : M_Drivers)
	{
		if (Driver.GetIsLiving() && Driver.bIsOnRoad)
		{
			(void)VelbertDrivers::TryPutAtPost(*GetDirector(), Driver);
		}
	}
}

void UVelbertGunsPart::StepAim()
{
	const FVelbertState& State = GetDirector()->GetState();
	const bool bCanShoot = CountGuns() > 0 && not State.GetIsOver();
	const EVelbertPlace Target = bCanShoot ? State.Guns.Target : EVelbertPlace::None;
	M_Salvos->Aim(Target);
	if (Target == EVelbertPlace::None)
	{
		return;
	}
	const TArray<FVector2D>& Places = GetDirector()->GetRules().GetNumbers().Places;
	const int32 Index = static_cast<int32>(Target);
	if (not Places.IsValidIndex(Index))
	{
		return;
	}
	for (FVelbertDriver& Driver : M_Drivers)
	{
		if (Driver.bIsMain && Driver.GetIsLiving() && not Driver.bIsOnRoad)
		{
			// From its post, not from where it stands: turning must not change the wish.
			VelbertDrivers::TurnTo(Driver, VelbertGunsRules::GetYawTo(Driver.Post, FVector(Places[Index], 0.0)));
		}
	}
}

// ----- Questions -----

bool UVelbertGunsPart::GetIsSalvoInAir() const
{
	return M_Salvos && M_Salvos->GetIsInAir();
}

FVector UVelbertGunsPart::GetGunsPlace() const
{
	FVector Sum = FVector::ZeroVector;
	int32 Guns = 0;
	for (const FVelbertDriver& Driver : M_Drivers)
	{
		if (VelbertGunsPartPrivate::GetIsLivingGun(Driver))
		{
			Sum += VelbertDrivers::GetPlace(Driver);
			++Guns;
		}
	}
	if (Guns > 0)
	{
		return Sum / Guns;
	}
	return GetDirector() ? VelbertGunRoads::FindPlace(*GetDirector(), M_GunPlace).Place : FVector::ZeroVector;
}

int32 UVelbertGunsPart::CountGuns() const
{
	return static_cast<int32>(Algo::CountIf(M_Drivers, &VelbertGunsPartPrivate::GetIsLivingGun));
}

int32 UVelbertGunsPart::CountComingGuns() const
{
	return static_cast<int32>(Algo::CountIf(M_Drivers, [](const FVelbertDriver& Driver) { return Driver.bIsMain && Driver.GetIsComing(); }));
}

float UVelbertGunsPart::GetSecondsToImpact() const
{
	if (not M_Salvos || not GetDirector())
	{
		return FVelbertState::NotYet;
	}
	const float Landing = M_Salvos->GetSecondsToLanding();
	const FVelbertGunState& Guns = GetDirector()->GetState().Guns;
	if (Landing >= 0.f || Guns.Target == EVelbertPlace::None || CountGuns() == 0)
	{
		return Landing;
	}
	return Guns.AimLeft + GetDirector()->GetTuning().Fighters.ShellFlightSeconds;
}

TArray<FVector> UVelbertGunsPart::GetTruckPlaces() const
{
	return M_Trucks ? M_Trucks->GetPlaces() : TArray<FVector>();
}

TArray<AActor*> UVelbertGunsPart::FindShooters() const
{
	TArray<AActor*> InPlace;
	TArray<AActor*> All;
	for (const FVelbertDriver& Driver : M_Drivers)
	{
		AActor* const Unit = Driver.Unit.Get();
		if (not VelbertGunsPartPrivate::GetIsLivingGun(Driver) || not VelbertUnits::GetIsLiving(Unit))
		{
			continue;
		}
		All.Add(Unit);
		if (not Driver.bIsOnRoad)
		{
			InPlace.Add(Unit);
		}
	}
	return InPlace.IsEmpty() ? All : InPlace;
}

// ----- Console -----

void UVelbertGunsPart::KillGunsNow()
{
	for (const FVelbertDriver& Driver : M_Drivers)
	{
		if (Driver.bIsMain)
		{
			VelbertDrivers::Kill(Driver);
		}
	}
}

bool UVelbertGunsPart::KillTruckNow()
{
	return M_Trucks && M_Trucks->KillOne();
}

FString UVelbertGunsPart::Describe() const
{
	constexpr double CmPerMetre = 100.0;
	const FVector Place = GetGunsPlace() / CmPerMetre;
	const int32 OnRoad = static_cast<int32>(Algo::CountIf(
		M_Drivers, [](const FVelbertDriver& Driver) { return VelbertGunsPartPrivate::GetIsLivingGun(Driver) && Driver.bIsOnRoad; }));
	return FString::Printf(TEXT("guns place=%d living=%d coming=%d driving=%d at=(%.0f, %.0f) salvo=%d impact=%.1f trucks=%d"),
	                       M_GunPlace + 1, CountGuns(), CountComingGuns(), OnRoad, Place.X, Place.Y, GetIsSalvoInAir() ? 1 : 0,
	                       GetSecondsToImpact(), GetTruckPlaces().Num());
}

void UVelbertGunsPart::FireForFilm(const FVector& Centre, const int32 Shells, const float WithinSeconds)
{
	if (M_Salvos)
	{
		M_Salvos->FireForFilm(Centre, Shells, WithinSeconds);
	}
}
