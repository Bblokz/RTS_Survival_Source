// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PurpleDeathDevourVehicles.h"

#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Particles/ParticleSystemComponent.h"
#include "PurpleDeathGrowthSubsystem.h"
#include "PurpleDeathMeshes.h"
#include "RTS_Survival/Audio/RTSVoiceLines/RTSVoicelines.h"
#include "RTS_Survival/Player/PlayerAudioController/PlayerAudioController.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventNotes.h"
#include "RTS_Survival/Game/Net/Start/RTSMatchStart.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/RTSComponents/CargoMechanic/Cargo/Cargo.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDUnits.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/TrainUnit/TrainUnit.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeapon.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeaponController.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

DEFINE_LOG_CATEGORY_STATIC(LogPurpleDeathVehicles, Log, All);

namespace PurpleDeathDevourVehicles
{
	// Every player is looked at once in this time.
	constexpr float RoundSeconds = 0.4f;
	constexpr float GunSearchSeconds = 2.f;
	constexpr float NewsApartSeconds = 1.f;
	constexpr float PaintStepSeconds = 0.1f;
	// As for the damage: a bridge above the cover is safe.
	constexpr float TouchHeightCm = 400.f;
	constexpr float DrivingCmPerSecond = 100.f;
	// An order given at the last moment still gets the vehicle out of a shaken-off coat before it is slow again.
	constexpr float NoLongerSlowedBelow = 0.05f;
	constexpr float LineApartSeconds = 20.f;
	constexpr int32 MaxCoats = 20;
	constexpr float FullCoatShare = 0.6f;
	// The top of the turret is under the coat a little before the vehicle is lost.
	constexpr float CoatAtTopShare = 0.92f;
	// It is out of sight before the mound has risen, else both show their barrel.
	constexpr float SunkShare = 0.7f;
	constexpr float DryCoatSeconds = 3.f;
	// A guest whose death row is late keeps the sinking vehicle no longer than this.
	constexpr float ForgetSinkingSeconds = 15.f;
	constexpr float SinkMarginCm = 25.f;

	const FName CoatZName(TEXT("CoatZ"));
	const FName CoatAmountName(TEXT("CoatAmount"));
	const FName DrynessName(TEXT("Dryness"));
	const FName GroundZName(TEXT("GroundZ"));

	const TCHAR* GetSide(const bool bIsHost)
	{
		return bIsHost ? TEXT("host") : TEXT("guest");
	}

	const TCHAR* GetStateName(const EPurpleDeathVehicleState State)
	{
		return State == EPurpleDeathVehicleState::Free ? TEXT("out")
			: State == EPurpleDeathVehicleState::Driving ? TEXT("drives") : TEXT("stands");
	}

	bool GetIsAlive(AActor* const Actor)
	{
		return IsValid(Actor) && Actor->IsUnitAlive();
	}

	float EaseSink(const float Share)
	{
		return FMath::SmoothStep(0.f, 1.f, FMath::Clamp(Share, 0.f, 1.f));
	}

	/** @brief Exhaust, damage smoke and the like end here: nothing frees a vehicle that sinks. Turrets are actors of their own. */
	void StopEffects(const AActor& Vehicle)
	{
		constexpr bool bWithTurrets = true;
		TInlineComponentArray<UFXSystemComponent*> Effects;
		Vehicle.GetComponents(Effects, bWithTurrets);
		for (UFXSystemComponent* const Effect : Effects)
		{
			if (IsValid(Effect))
			{
				Effect->Deactivate();
			}
		}
	}

	// The chassis of a vehicle with live tracks has no wheels or links in its bounds and ends above the ground,
	// but its origin lies at the bottom of the tracks. A gun with a higher origin keeps the bottom of its bounds.
	float GetUndersideZ(const AActor& Vehicle)
	{
		return FMath::Min(Vehicle.GetRootComponent()->Bounds.GetBox().Min.Z, Vehicle.GetActorLocation().Z);
	}
}

// ---- The coat ----

float FPurpleDeathVehicleCoat::GetHeightCm(const EPurpleDeathVehicleSize Size)
{
	constexpr float LightCm = 230.f;
	constexpr float MediumCm = 290.f;
	constexpr float HeavyCm = 330.f;
	return Size == EPurpleDeathVehicleSize::Heavy ? HeavyCm : Size == EPurpleDeathVehicleSize::Medium ? MediumCm : LightCm;
}

float FPurpleDeathVehicleCoat::MeasureHeightCm(const AActor& Vehicle, const EPurpleDeathVehicleSize Size)
{
	constexpr float MostTimesUsual = 1.35f;
	const float Usual = GetHeightCm(Size);
	if (not IsValid(Vehicle.GetRootComponent()))
	{
		return Usual;
	}
	constexpr bool bWithTurrets = true;
	const FBox Box = Vehicle.GetComponentsBoundingBox(false, bWithTurrets);
	const float Height = Box.Max.Z - PurpleDeathDevourVehicles::GetUndersideZ(Vehicle);
	return FMath::Clamp(Height, Usual, MostTimesUsual * Usual);
}

void FPurpleDeathVehicleCoat::Choose(AActor& Vehicle)
{
	UMaterialInterface* const Base = FPurpleDeathMeshes::FindMaterial(TEXT("M_PD_VehicleCoat"));
	bM_IsMissing = not IsValid(Base);
	if (bM_IsMissing)
	{
		return;
	}
	UMaterialInstanceDynamic* const Material = UMaterialInstanceDynamic::Create(Base, &Vehicle);
	M_Material = Material;
	M_Waiting.Append(FindMeshes(Vehicle));
}

TArray<UMeshComponent*> FPurpleDeathVehicleCoat::FindMeshes(const AActor& Vehicle)
{
	TArray<UMeshComponent*> Found;
	Vehicle.ForEachComponent<UMeshComponent>(true, [&Found](UMeshComponent* const Mesh)
	{
		// Health bars are meshes too, for the engine.
		const bool bIsHull = IsValid(Mesh) && (Mesh->IsA<UStaticMeshComponent>() || Mesh->IsA<USkeletalMeshComponent>());
		if (bIsHull && Mesh->IsVisible() && not IsValid(Mesh->GetOverlayMaterial()))
		{
			Found.Add(Mesh);
		}
	});
	return Found;
}

void FPurpleDeathVehicleCoat::DressReady(FPurpleDeathCoatWarmup& Warmup)
{
	UMaterialInstanceDynamic* const Material = M_Material.Get();
	for (int32 Index = M_Waiting.Num() - 1; Index >= 0; --Index)
	{
		UMeshComponent* const Mesh = M_Waiting[Index].Get();
		if (IsValid(Mesh) && not Warmup.GetIsReady(*Mesh, *Material))
		{
			continue;
		}
		if (IsValid(Mesh))
		{
			Mesh->SetOverlayMaterial(Material);
			M_Meshes.Add(Mesh);
		}
		M_Waiting.RemoveAtSwap(Index);
	}
}

void FPurpleDeathVehicleCoat::Paint(AActor& Vehicle, const FPurpleDeathVehicleClock& Clock, const float Time,
                                    FPurpleDeathCoatWarmup& Warmup)
{
	using namespace PurpleDeathDevourVehicles;
	if (not FApp::CanEverRender() || bM_IsMissing)
	{
		return;
	}
	if (not M_Material.IsValid())
	{
		Choose(Vehicle);
	}
	if (not M_Material.IsValid())
	{
		return;
	}
	DressReady(Warmup);
	const float Share = Clock.GetShare(Time);
	const float GroundZ = GetUndersideZ(Vehicle);
	const bool bIsFree = Clock.State == EPurpleDeathVehicleState::Free;
	M_Material->SetScalarParameterValue(GroundZName, GroundZ);
	M_HeightCm = M_HeightCm > 0.f ? M_HeightCm : MeasureHeightCm(Vehicle, Clock.Size);
	M_Material->SetScalarParameterValue(CoatZName, GroundZ + FMath::Min(Share / CoatAtTopShare, 1.f) * M_HeightCm);
	M_Material->SetScalarParameterValue(CoatAmountName, FMath::Clamp(Share / FullCoatShare, 0.f, 1.f));
	M_Material->SetScalarParameterValue(DrynessName, bIsFree ? FMath::Clamp((Time - Clock.Since) / DryCoatSeconds, 0.f, 1.f) : 0.f);
}

void FPurpleDeathVehicleCoat::Remove()
{
	for (const TWeakObjectPtr<UMeshComponent>& Mesh : M_Meshes)
	{
		if (Mesh.IsValid())
		{
			Mesh->SetOverlayMaterial(nullptr);
		}
	}
	M_Meshes.Reset();
	M_Waiting.Reset();
	M_Material.Reset();
}

// ---- Who can be taken ----

float FPurpleDeathDevourVehicles::GetShareInCover(const AActor& Unit, const float Time) const
{
	const FVehicle* const Known = M_Vehicles.FindByPredicate([&Unit](const FVehicle& Vehicle) { return Vehicle.Actor.Get() == &Unit; });
	const bool bIsInCover = Known != nullptr && Known->Entry.Clock.State != EPurpleDeathVehicleState::Free;
	return bIsInCover ? Known->Entry.Clock.GetShare(Time) : 0.f;
}

bool FPurpleDeathDevourVehicles::GetIsTaken(const AActor& Actor)
{
	if (const ATankMaster* const Vehicle = Cast<ATankMaster>(&Actor))
	{
		return Vehicle->GetIsSwallowed();
	}
	const ATeamWeapon* const Gun = Cast<ATeamWeapon>(&Actor);
	return Gun != nullptr && Gun->GetIsSwallowed();
}

bool FPurpleDeathDevourVehicles::GetIsDriving(const AActor& Actor)
{
	return Actor.GetVelocity().SizeSquared2D() > FMath::Square(PurpleDeathDevourVehicles::DrivingCmPerSecond);
}

bool FPurpleDeathDevourVehicles::GetIsOrderedOut(const FPurpleDeathField& Field, AActor& Actor, const float Time)
{
	// The crew of a gun takes the orders.
	const ATeamWeapon* const Gun = Cast<ATeamWeapon>(&Actor);
	AActor* const Commanded = Gun != nullptr ? Gun->GetTeamWeaponController() : &Actor;
	ICommands* const Commands = Cast<ICommands>(Commanded);
	const UCommandData* const Queue = Commands != nullptr ? Commands->GetIsValidCommandData() : nullptr;
	const TOptional<FVector> Goal = IsValid(Queue) ? Queue->GetLastMoveGoal() : TOptional<FVector>();
	if (not Goal.IsSet())
	{
		return false;
	}
	const int32 Cell = Field.FindCell(FVector2D(Goal.GetValue()));
	return Cell == INDEX_NONE || not FPurpleDeathField::GetIsCellCovered(Field.GetCell(Cell), Time);
}

TOptional<EPurpleDeathVehicleSize> FPurpleDeathDevourVehicles::GetSize(const AActor& Actor)
{
	// Carried by an aircraft, on a wagon or on a tow bar: the carrier decides.
	if (Actor.GetAttachParentActor() != nullptr || Actor.IsHidden() || GetIsTaken(Actor)
		|| PDUnits::GetIsOfGrowth(&Actor))
	{
		return {};
	}
	if (Actor.IsA<ATeamWeapon>())
	{
		return EPurpleDeathVehicleSize::Light;
	}
	const ATankMaster* const Vehicle = Cast<ATankMaster>(&Actor);
	if (Vehicle == nullptr || Vehicle->IsA<ATrainUnit>())
	{
		return {};
	}
	if (const ANomadicVehicle* const Truck = Cast<ANomadicVehicle>(Vehicle))
	{
		const URTSComponent* const Unit = Truck->GetRTSComponent();
		const ENomadicSubtype Kind = IsValid(Unit) ? Unit->GetSubtypeAsNomadicSubtype() : ENomadicSubtype::Nomadic_None;
		// The headquarters is the match: the cover hurts it, but never takes it.
		const bool bIsHeadquarters = Kind == ENomadicSubtype::Nomadic_GerHq || Kind == ENomadicSubtype::Nomadic_RusHq;
		if (bIsHeadquarters || not Truck->GetIsInTruckMode())
		{
			return {};
		}
	}
	const ERTSNavAgents Agent = Vehicle->GetRTSNavAgentType();
	return Agent == ERTSNavAgents::HeavyTank ? EPurpleDeathVehicleSize::Heavy
		: Agent == ERTSNavAgents::MediumTank ? EPurpleDeathVehicleSize::Medium : EPurpleDeathVehicleSize::Light;
}

// ---- Host ----

void FPurpleDeathDevourVehicles::TickHost(UPurpleDeathGrowthSubsystem& Growth, FPurpleDeathDevourNews& OutNews)
{
	bM_IsHost = true;
	WatchVehicles(Growth);
	CollectNews(Growth, OutNews);
}

bool FPurpleDeathDevourVehicles::PrepareNext(const UWorld& World)
{
	using namespace PurpleDeathDevourVehicles;
	UMaterialInterface* const Coat = FPurpleDeathMeshes::FindMaterial(TEXT("M_PD_VehicleCoat"));
	if (not IsValid(Coat))
	{
		return false;
	}
	if (not bM_HasListed)
	{
		bM_HasListed = true;
		for (TActorIterator<ATankMaster> It(&World); It; ++It)
		{
			if (GetIsAlive(*It) && GetSize(**It).IsSet())
			{
				M_ToPrepare.Append(FPurpleDeathVehicleCoat::FindMeshes(**It));
			}
		}
		for (TActorIterator<ATeamWeapon> It(&World); It; ++It)
		{
			M_ToPrepare.Append(FPurpleDeathVehicleCoat::FindMeshes(**It));
		}
		return not M_ToPrepare.IsEmpty();
	}
	constexpr int32 MeshesPerCall = 4;
	const int32 NumNow = FMath::Min(MeshesPerCall, M_ToPrepare.Num());
	for (int32 Count = 0; Count < NumNow; ++Count)
	{
		const TWeakObjectPtr<UMeshComponent> Next = M_ToPrepare[0];
		M_ToPrepare.RemoveAt(0);
		if (Next.IsValid() && not M_Warmup.GetIsReady(*Next, *Coat))
		{
			M_ToPrepare.Add(Next);
		}
	}
	return not M_ToPrepare.IsEmpty();
}

void FPurpleDeathDevourVehicles::WatchVehicles(UPurpleDeathGrowthSubsystem& Growth)
{
	using namespace PurpleDeathDevourVehicles;
	const float Time = Growth.GetGrowthTime();
	const UGameUnitManager* const Units = FRTS_Statics::GetGameUnitManager(Growth.GetWorld());
	if (Time < M_NextStepTime || not IsValid(Units))
	{
		return;
	}
	M_NextStepTime = Time + RoundSeconds / RTSPlayers::MaxPlayers;
	const int32 Player = M_NextPlayer;
	M_NextPlayer = M_NextPlayer % RTSPlayers::MaxPlayers + 1;
	if (Player == 1)
	{
		WatchGuns(Growth);
	}
	if (not FRTSPlayers::IsPlayerInMask(Player, FRTSPlayers::GetActivePlayersMask()))
	{
		return;
	}
	for (ATankMaster* const Vehicle : Units->GetTanksOfPlayerView(uint8(Player)))
	{
		if (GetIsAlive(Vehicle))
		{
			Watch(Growth, *Vehicle);
		}
	}
}

void FPurpleDeathDevourVehicles::WatchGuns(UPurpleDeathGrowthSubsystem& Growth)
{
	using namespace PurpleDeathDevourVehicles;
	const float Time = Growth.GetGrowthTime();
	if (Time >= M_NextGunSearchTime)
	{
		// No list knows the guns without a crew.
		M_NextGunSearchTime = Time + GunSearchSeconds;
		M_Guns.Reset();
		for (TActorIterator<ATeamWeapon> It(Growth.GetWorld()); It; ++It)
		{
			M_Guns.Add(*It);
		}
	}
	for (const TWeakObjectPtr<AActor>& Gun : M_Guns)
	{
		if (GetIsAlive(Gun.Get()))
		{
			Watch(Growth, *Gun);
		}
	}
}

void FPurpleDeathDevourVehicles::Watch(const UPurpleDeathGrowthSubsystem& Growth, AActor& Actor)
{
	using namespace PurpleDeathDevourVehicles;
	const FPurpleDeathField& Field = Growth.GetField();
	const float Time = Growth.GetGrowthTime();
	const FVector Location = Actor.GetActorLocation();
	const int32 Cell = Field.FindCell(FVector2D(Location));
	const bool bTouches = Cell != INDEX_NONE && FPurpleDeathField::GetIsCellCovered(Field.GetCell(Cell), Time) &&
		FMath::Abs(Location.Z - Field.GetCell(Cell).Height) < TouchHeightCm;
	FVehicle* Known = M_Vehicles.FindByPredicate([&Actor](const FVehicle& Vehicle) { return Vehicle.Actor.Get() == &Actor; });
	if (not bTouches && Known == nullptr)
	{
		return;
	}
	const TOptional<EPurpleDeathVehicleSize> Size = GetSize(Actor);
	const bool bIsNew = Known == nullptr;
	if (bIsNew && Size.IsSet())
	{
		Known = &M_Vehicles.AddDefaulted_GetRef();
		Known->Entry.Key = ++M_LastKey;
		Known->Entry.Clock.Size = Size.GetValue();
		Known->Entry.Clock.Since = Time;
		Known->Entry.Clock.Pace = Growth.GetBalance().Swallow.GetPace();
		Known->Actor = &Actor;
	}
	if (Known == nullptr)
	{
		return;
	}
	const bool bIsOnWayOut = Known->WayOut.Look(bTouches && GetIsOrderedOut(Field, Actor, Time), FVector2D(Location), Time);
	const bool bIsDriving = bIsOnWayOut || GetIsDriving(Actor);
	const EPurpleDeathVehicleState State = not bTouches || not Size.IsSet() ? EPurpleDeathVehicleState::Free
		: bIsDriving ? EPurpleDeathVehicleState::Driving : EPurpleDeathVehicleState::Standing;
	if (bIsNew)
	{
		Known->Entry.Clock.SetState(State, Time);
		return;
	}
	if (not Known->Steady.Look(Known->Entry.Clock, State, Time))
	{
		return;
	}
	Known->bHasNews = true;
	UE_LOG(LogPurpleDeathVehicles, Log, TEXT("RTS_PD_VEHICLE side=host time=%.1f state=%s since=%.1f key=%d share=%.2f vehicle=%s way_out=%d"), Time,
	       GetStateName(State), Known->Entry.Clock.Since, Known->Entry.Key, Known->Entry.Clock.GetShare(Time), *Actor.GetName(),
	       bIsOnWayOut ? 1 : 0);
}

void FPurpleDeathDevourVehicles::CollectNews(const UPurpleDeathGrowthSubsystem& Growth, FPurpleDeathDevourNews& OutNews)
{
	using namespace PurpleDeathDevourVehicles;
	const float Time = Growth.GetGrowthTime();
	for (FVehicle& Vehicle : M_Vehicles)
	{
		const FPurpleDeathVehicleClock& Clock = Vehicle.Entry.Clock;
		if (not GetIsAlive(Vehicle.Actor.Get()))
		{
			continue;
		}
		if (Clock.State != EPurpleDeathVehicleState::Free && Clock.GetShare(Time) >= 1.f)
		{
			if (Vehicle.Steady.GetIsWaiting())
			{
				// It may just have got out.
				continue;
			}
			OutNews.Taken.Add(MakeTaken(Vehicle, Growth.GetField(), Time));
			continue;
		}
		if (not Vehicle.bHasNews || Time < Vehicle.NextNewsTime)
		{
			continue;
		}
		Vehicle.bHasNews = false;
		Vehicle.NextNewsTime = Time + NewsApartSeconds;
		Vehicle.Entry.Address = GetAddress(Vehicle.Actor.Get());
		NoteRow(Vehicle, Time);
		OutNews.Vehicles.Add(Vehicle.Entry);
	}
}

FPurpleDeathTakenEntry FPurpleDeathDevourVehicles::MakeTaken(const FVehicle& Vehicle, const FPurpleDeathField& Field,
                                                             const float Time)
{
	const AActor& Actor = *Vehicle.Actor;
	FPurpleDeathTakenEntry Taken;
	Taken.Key = Vehicle.Entry.Key;
	Taken.Address = GetAddress(&Actor);
	Taken.Size = Vehicle.Entry.Clock.Size;
	Taken.Time = Time;
	Taken.Rotation = Actor.GetActorRotation();
	Taken.Location = Actor.GetActorLocation();
	const int32 Cell = Field.FindCell(FVector2D(Taken.Location));
	Taken.Location.Z = Cell != INDEX_NONE ? Field.GetCell(Cell).Height : Taken.Location.Z;
	return Taken;
}

void FPurpleDeathDevourVehicles::SetSlowed(FVehicle& Vehicle, UPurpleDeathGrowthSubsystem& Growth, const float Share)
{
	const FPurpleDeathSwallowNumbers& Numbers = Growth.GetBalance().Swallow;
	ATankMaster* const Tank = Cast<ATankMaster>(Vehicle.Actor.Get());
	const bool bSlow = Share >= Numbers.SlowedShare - (Vehicle.bIsSlowed ? PurpleDeathDevourVehicles::NoLongerSlowedBelow : 0.f);
	const float TurnSpeed = PurpleDeathDevour::GetTurnSpeed(Share, Numbers.SlowedSpeed);
	const bool bIsSame = bSlow == Vehicle.bIsSlowed && (not bSlow || TurnSpeed == Vehicle.TurnSpeed);
	if (not IsValid(Tank) || bIsSame)
	{
		return;
	}
	Vehicle.bIsSlowed = bSlow;
	Vehicle.TurnSpeed = TurnSpeed;
	SetCargoClosed(Vehicle, bSlow);
	if (bSlow)
	{
		Tank->SetMobilityRestriction(&Growth, Numbers.SlowedSpeed, TurnSpeed, Numbers.SlowedSpeed);
		return;
	}
	Tank->ClearMobilityRestriction(&Growth);
}

void FPurpleDeathDevourVehicles::SetCargoClosed(FVehicle& Vehicle, const bool bClosed)
{
	AActor* const Actor = Vehicle.Actor.Get();
	UCargo* const Cargo = IsValid(Actor) ? Actor->FindComponentByClass<UCargo>() : nullptr;
	if (not IsValid(Cargo) || bClosed == Vehicle.bIsCargoClosed)
	{
		return;
	}
	const bool bHadPassengers = not Cargo->GetIsEmpty();
	const bool bWasOpen = bHadPassengers || Cargo->GetIsEnabledAndVacant();
	if (bClosed && not bWasOpen)
	{
		return;
	}
	Vehicle.bIsCargoClosed = bClosed;
	Cargo->SetIsEnabled(not bClosed);
	UE_LOG(LogPurpleDeathVehicles, Log, TEXT("RTS_PD_VEHICLE side=host doors=%s key=%d passengers_got_out=%d vehicle=%s"),
	       bClosed ? TEXT("shut") : TEXT("open"), Vehicle.Entry.Key, bHadPassengers && Cargo->GetIsEmpty() ? 1 : 0, *Actor->GetName());
}

// ---- Both sides ----

uint64 FPurpleDeathDevourVehicles::GetAddress(const AActor* const Actor)
{
	const FRTSNetAddress Address = IsValid(Actor) ? FRTSNetEventNotes::AddressOf(*Actor) : FRTSNetAddress();
	return Address.Id != 0 ? Address.Key() : 0;
}

AActor* FPurpleDeathDevourVehicles::FindActor(const UWorld* const World, const uint64 Address)
{
	const FRTSMatchStart* const Match = Address != 0 ? FRTSMatchStart::Find(World) : nullptr;
	if (Match == nullptr || not Match->Channel.IsValid())
	{
		return nullptr;
	}
	constexpr uint64 KindMask = 3;
	constexpr uint64 KindBits = 2;
	const FRTSNetAddress Key{Address >> KindBits, ERTSNetAddressKind(Address & KindMask)};
	return Key.IsWellFormed() ? Match->Channel->OrderActor(Key) : nullptr;
}

void FPurpleDeathDevourVehicles::Apply(UPurpleDeathGrowthSubsystem& Growth, const FPurpleDeathDevourNews& News)
{
	for (const FPurpleDeathTakenEntry& Entry : News.Taken)
	{
		ApplyTaken(Growth, Entry);
	}
	if (bM_IsHost)
	{
		// Its own clocks are further than the row.
		return;
	}
	for (const FPurpleDeathVehicleEntry& Entry : News.Vehicles)
	{
		ApplyClock(Growth, Entry);
		NoteRow(*M_Vehicles.FindByPredicate([&Entry](const FVehicle& Vehicle) { return Vehicle.Entry.Key == Entry.Key; }),
		        Growth.GetGrowthTime());
	}
}

void FPurpleDeathDevourVehicles::NoteRow(FVehicle& Vehicle, const float Time)
{
	constexpr float MinuteSeconds = 60.f;
	if (Vehicle.MinuteRows == 0 || Time - Vehicle.MinuteStart > MinuteSeconds)
	{
		Vehicle.MinuteStart = Time;
		Vehicle.MinuteRows = 0;
	}
	++Vehicle.MinuteRows;
	M_Stats.MostRowsPerMinute = FMath::Max(M_Stats.MostRowsPerMinute, Vehicle.MinuteRows);
}

void FPurpleDeathDevourVehicles::ApplyClock(const UPurpleDeathGrowthSubsystem& Growth, const FPurpleDeathVehicleEntry& Entry)
{
	FVehicle* Known = M_Vehicles.FindByPredicate([&Entry](const FVehicle& Vehicle) { return Vehicle.Entry.Key == Entry.Key; });
	if (Known == nullptr)
	{
		Known = &M_Vehicles.AddDefaulted_GetRef();
		// A clock that is further than its first moment was told by a state: its marks are history.
		Known->LastShare = Entry.Clock.ShareThen;
		Known->bWasCaught = Entry.Clock.State != EPurpleDeathVehicleState::Free &&
			Entry.Clock.ShareThen >= PurpleDeathDevour::CaughtShare;
	}
	Known->Entry = Entry;
	Known->Entry.Clock.Pace = Growth.GetBalance().Swallow.GetPace();
}

void FPurpleDeathDevourVehicles::Restore(UPurpleDeathGrowthSubsystem& Growth, const FPurpleDeathDevourNews& News)
{
	for (int32 Index = M_Vehicles.Num() - 1; Index >= 0; --Index)
	{
		const uint16 Key = M_Vehicles[Index].Entry.Key;
		const bool bIsTold = News.Vehicles.ContainsByPredicate([Key](const FPurpleDeathVehicleEntry& Entry) { return Entry.Key == Key; });
		if (not bIsTold)
		{
			M_Vehicles[Index].Coat.Remove();
			M_Vehicles.RemoveAt(Index);
		}
	}
	for (const FPurpleDeathTakenEntry& Entry : News.Taken)
	{
		ApplyTaken(Growth, Entry);
	}
	for (const FPurpleDeathVehicleEntry& Entry : News.Vehicles)
	{
		ApplyClock(Growth, Entry);
	}
}

void FPurpleDeathDevourVehicles::ApplyTaken(UPurpleDeathGrowthSubsystem& Growth, const FPurpleDeathTakenEntry& Entry)
{
	using namespace PurpleDeathDevourVehicles;
	const float Time = Growth.GetGrowthTime();
	const bool bIsKnown = M_Sinking.ContainsByPredicate([&Entry](const FSinking& Sinking) { return Sinking.Entry.Key == Entry.Key; });
	const bool bIsHistory = Time - Entry.Time > PurpleDeathDevour::SinkSeconds;
	if (bIsKnown || bIsHistory)
	{
		return;
	}
	FSinking& Sinking = M_Sinking.AddDefaulted_GetRef();
	Sinking.Entry = Entry;
	const int32 Clock = M_Vehicles.IndexOfByPredicate([&Entry](const FVehicle& Vehicle) { return Vehicle.Entry.Key == Entry.Key; });
	if (Clock != INDEX_NONE)
	{
		Sinking.Actor = M_Vehicles[Clock].Actor;
		Sinking.Coat = MoveTemp(M_Vehicles[Clock].Coat);
		M_Vehicles.RemoveAt(Clock);
	}
	++M_Stats.NumTaken;
	Growth.NoteCue(EPurpleDeathCue::VehicleTaken, Entry.Location, Entry.Time);
	UE_LOG(LogPurpleDeathVehicles, Log, TEXT("RTS_PD_VEHICLE side=%s time=%.1f taken key=%d size=%d vehicle=%s"),
	       GetSide(bM_IsHost), Time, Entry.Key, int32(Entry.Size), *GetNameSafe(Sinking.Actor.Get()));
	if (not bM_IsHost)
	{
		return;
	}
	const FPurpleDeathField& Field = Growth.GetField();
	const int32 Cell = Field.FindCell(FVector2D(Entry.Location));
	const FName Body = Cell != INDEX_NONE ? Growth.FindBodyOfSource(Field.GetCell(Cell).Source) : FName();
	if (not Body.IsNone())
	{
		(void)Growth.HealBody(Body, Growth.GetBalance().Swallow.HealShare);
	}
}

void FPurpleDeathDevourVehicles::TickShared(UPurpleDeathGrowthSubsystem& Growth)
{
	using namespace PurpleDeathDevourVehicles;
	const float Time = Growth.GetGrowthTime();
	// The clock of a guest can jump back a little.
	const bool bPaint = Time >= M_NextPaintTime || M_NextPaintTime > Time + PaintStepSeconds;
	M_NextPaintTime = bPaint ? Time + PaintStepSeconds : M_NextPaintTime;
	for (int32 Index = M_Vehicles.Num() - 1; Index >= 0; --Index)
	{
		FVehicle& Vehicle = M_Vehicles[Index];
		TickClock(Growth, Vehicle, bPaint && Index < MaxCoats);
		const bool bIsOver = Vehicle.Entry.Clock.State == EPurpleDeathVehicleState::Free && Vehicle.LastShare <= 0.f;
		// A guest may hear of a vehicle before it knows the vehicle.
		const bool bIsDead = (bM_IsHost || not Vehicle.Actor.IsExplicitlyNull()) && not GetIsAlive(Vehicle.Actor.Get());
		if (bIsOver || bIsDead)
		{
			UE_LOG(LogPurpleDeathVehicles, Log, TEXT("RTS_PD_VEHICLE side=%s time=%.1f clock ends key=%d %s"), GetSide(bM_IsHost), Time,
			       Vehicle.Entry.Key, bIsDead ? TEXT("dead") : TEXT("at zero"));
			Vehicle.Coat.Remove();
			M_Vehicles.RemoveAt(Index);
		}
	}
	for (int32 Index = M_Sinking.Num() - 1; Index >= 0; --Index)
	{
		FSinking& Sinking = M_Sinking[Index];
		TickSinking(Growth, Sinking, bPaint);
		const bool bIsDead = Sinking.bHasBegun && not GetIsAlive(Sinking.Actor.Get());
		if (bIsDead || Time - Sinking.Entry.Time > ForgetSinkingSeconds)
		{
			M_Stats.NumGone += bIsDead ? 1 : 0;
			UE_LOG(LogPurpleDeathVehicles, Log, TEXT("RTS_PD_VEHICLE side=%s time=%.1f gone=%d key=%d"), GetSide(bM_IsHost), Time,
			       bIsDead ? 1 : 0, Sinking.Entry.Key);
			M_Sinking.RemoveAt(Index);
		}
	}
}

void FPurpleDeathDevourVehicles::TickClock(UPurpleDeathGrowthSubsystem& Growth, FVehicle& Vehicle, const bool bPaint)
{
	const float Time = Growth.GetGrowthTime();
	const float Share = Vehicle.Entry.Clock.GetShare(Time);
	if (not bM_IsHost && Vehicle.Actor.IsExplicitlyNull())
	{
		Vehicle.Actor = FindActor(Growth.GetWorld(), Vehicle.Entry.Address);
	}
	if (AActor* const Actor = Vehicle.Actor.Get())
	{
		PlayMarks(Growth, Vehicle, Share);
		if (bPaint && Share > 0.f)
		{
			Vehicle.Coat.Paint(*Actor, Vehicle.Entry.Clock, Time, M_Warmup);
		}
	}
	if (bM_IsHost)
	{
		SetSlowed(Vehicle, Growth, Share);
	}
	Vehicle.LastShare = Share;
}

void FPurpleDeathDevourVehicles::PlayMarks(UPurpleDeathGrowthSubsystem& Growth, FVehicle& Vehicle, const float Share)
{
	const float SlowedShare = Growth.GetBalance().Swallow.SlowedShare;
	const float Time = Growth.GetGrowthTime();
	AActor& Actor = *Vehicle.Actor;
	const auto Tell = [&](const EPurpleDeathCue Cue, const TCHAR* const What)
	{
		Growth.NoteCue(Cue, Actor.GetActorLocation(), Time);
		UE_LOG(LogPurpleDeathVehicles, Log, TEXT("RTS_PD_VEHICLE side=%s time=%.1f %s key=%d share=%.2f size=%d vehicle=%s"),
		       PurpleDeathDevourVehicles::GetSide(bM_IsHost), Time, What, Vehicle.Entry.Key, Share,
		       int32(Vehicle.Entry.Clock.Size), *Actor.GetName());
	};
	const bool bWasHeld = Vehicle.bWasCaught;
	Vehicle.bWasCaught = Vehicle.Entry.Clock.GetIsHeld(bWasHeld, Time);
	if (not bWasHeld && Vehicle.bWasCaught)
	{
		++M_Stats.NumCaught;
		Tell(EPurpleDeathCue::VehicleCaught, TEXT("caught"));
		CallForHelp(Actor);
	}
	if (Vehicle.LastShare < SlowedShare && Share >= SlowedShare)
	{
		Tell(EPurpleDeathCue::VehicleGroan, TEXT("slowed"));
	}
	if (bWasHeld && not Vehicle.bWasCaught)
	{
		++M_Stats.NumFreed;
		Tell(EPurpleDeathCue::VehicleFreed, TEXT("freed"));
	}
}

void FPurpleDeathDevourVehicles::CallForHelp(AActor& Actor)
{
	const UWorld* const World = Actor.GetWorld();
	const URTSComponent* const Unit = Actor.FindComponentByClass<URTSComponent>();
	ACPPController* const Controller = FRTS_Statics::GetRTSController(&Actor);
	const bool bIsMine = IsValid(Unit) && IsValid(Controller) && Actor.IsA<ATankMaster>() &&
		FRTSPlayerStates::IsLocalPlayer(&Actor, Unit->GetOwningPlayer());
	if (not bIsMine || World->GetTimeSeconds() < M_NextLineSeconds)
	{
		return;
	}
	M_NextLineSeconds = World->GetTimeSeconds() + PurpleDeathDevourVehicles::LineApartSeconds;
	// Not every crew has recorded every line, and asking for a missing one costs an error report of 40 ms.
	const UPlayerAudioController* const Radio = Controller->GetPlayerAudioController();
	for (const ERTSVoiceLine Line : {ERTSVoiceLine::NeedHelp, ERTSVoiceLine::GeneralDamage})
	{
		if (IsValid(Radio) && Radio->GetHasVoiceLine(&Actor, Line))
		{
			UE_LOG(LogPurpleDeathVehicles, Log, TEXT("RTS_PD_VEHICLE radio=%s vehicle=%s"), *UEnum::GetValueAsString(Line), *Actor.GetName());
			Controller->PlayVoiceLine(&Actor, Line);
			return;
		}
	}
	UE_LOG(LogPurpleDeathVehicles, Log, TEXT("RTS_PD_VEHICLE radio=silent vehicle=%s"), *Actor.GetName());
}

void FPurpleDeathDevourVehicles::TickSinking(UPurpleDeathGrowthSubsystem& Growth, FSinking& Sinking, const bool bPaint)
{
	using namespace PurpleDeathDevourVehicles;
	const float Time = Growth.GetGrowthTime();
	if (not bM_IsHost && Sinking.Actor.IsExplicitlyNull())
	{
		Sinking.Actor = FindActor(Growth.GetWorld(), Sinking.Entry.Address);
	}
	AActor* const Actor = Sinking.Actor.Get();
	if (not GetIsAlive(Actor))
	{
		return;
	}
	ATankMaster* const Tank = Cast<ATankMaster>(Actor);
	ATeamWeapon* const Gun = Cast<ATeamWeapon>(Actor);
	if (not Sinking.bHasBegun)
	{
		Sinking.bHasBegun = true;
		Tank != nullptr ? Tank->BeginSwallowed() : Gun != nullptr ? Gun->BeginSwallowed() : void();
		StopEffects(*Actor);
		Sinking.From = Actor->GetActorLocation();
		Sinking.HeightCm = FPurpleDeathVehicleCoat::MeasureHeightCm(*Actor, Sinking.Entry.Size);
	}
	if (bPaint)
	{
		FPurpleDeathVehicleClock Full;
		Full.Size = Sinking.Entry.Size;
		Full.State = EPurpleDeathVehicleState::Standing;
		Full.ShareThen = 1.f;
		Sinking.Coat.Paint(*Actor, Full, Time, M_Warmup);
	}
	if (not bM_IsHost)
	{
		// The host's movement and death arrive by the usual way.
		return;
	}
	const float Share = (Time - Sinking.Entry.Time) / PurpleDeathDevour::SinkSeconds;
	const float Depth = (Sinking.HeightCm + SinkMarginCm) * EaseSink(Share / SunkShare);
	(void)Actor->SetActorLocation(Sinking.From - FVector(0.f, 0.f, Depth), false, nullptr, ETeleportType::TeleportPhysics);
	if (Share < 1.f)
	{
		return;
	}
	Tank != nullptr ? Tank->DieSwallowed() : Gun != nullptr ? Gun->DieSwallowed() : void();
}

void FPurpleDeathDevourVehicles::Capture(FPurpleDeathDevourNews& Out) const
{
	for (const FVehicle& Vehicle : M_Vehicles)
	{
		FPurpleDeathVehicleEntry Entry = Vehicle.Entry;
		Entry.Address = GetAddress(Vehicle.Actor.Get());
		Out.Vehicles.Add(Entry);
	}
}

void FPurpleDeathDevourVehicles::Release()
{
	// Its twins hold materials of vehicles, and with them the world.
	M_Warmup.Reset();
	M_ToPrepare.Reset();
	for (FVehicle& Vehicle : M_Vehicles)
	{
		Vehicle.Coat.Remove();
		ATankMaster* const Tank = Cast<ATankMaster>(Vehicle.Actor.Get());
		if (Vehicle.bIsSlowed && IsValid(Tank))
		{
			Tank->ClearMobilityRestriction(Tank->GetWorld()->GetSubsystem<UPurpleDeathGrowthSubsystem>());
			SetCargoClosed(Vehicle, false);
		}
	}
	M_Vehicles.Empty();
	M_Sinking.Empty();
	M_Guns.Empty();
}

void FPurpleDeathDevourVehicles::AppendGrips(TArray<FPurpleDeathGrip>& Out, const float Time) const
{
	for (const FVehicle& Vehicle : M_Vehicles)
	{
		const AActor* const Actor = Vehicle.Actor.Get();
		const float Share = Vehicle.Entry.Clock.GetShare(Time);
		if (Actor == nullptr || Share < PurpleDeathDevour::CaughtShare || Vehicle.Entry.Clock.State == EPurpleDeathVehicleState::Free)
		{
			continue;
		}
		FPurpleDeathGrip& Grip = Out.AddDefaulted_GetRef();
		Grip.Kind = EPurpleDeathGripKind::CoatedVehicle;
		Grip.Key = Vehicle.Entry.Key;
		Grip.Location = Actor->GetActorLocation();
		Grip.Share = Share;
	}
}
