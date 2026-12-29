// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertColumnPart.h"

#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"

#include "RTS_Survival/Enemy/Skirmish/SkirmishUnitOrders.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilitiesManager/GlobalAbilitiesManager.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Missions/Velbert/Data/VelbertData.h"
#include "RTS_Survival/Missions/Velbert/Director/VelbertDirector.h"
#include "RTS_Survival/Missions/Velbert/Enemy/VelbertUnits.h"
#include "RTS_Survival/Missions/Velbert/Parts/VelbertSitesPart.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace VelbertColumnPartPrivate
{
	const FName Road = TEXT("column");
	// The lie it looks at.
	constexpr int32 LookLie = 2;
	constexpr float LookSeconds = 0.5f;
	constexpr double OrderExtent = 3000.0;
	constexpr int32 MostSpawnTries = 3;
	const FName LastGuns = TEXT("guns_3");
	// A shell of an order that has just ended is still in the air so long.
	constexpr float ShellSeconds = 4.f;
}

const TArray<FVector>& UVelbertColumnPart::GetWay(const FVelbertColumnVehicle& Vehicle) const
{
	return Vehicle.Way.bIsLong ? M_Plan.Long : M_Plan.Short;
}

AActor* UVelbertColumnPart::GetLiving(const FVelbertColumnVehicle& Vehicle) const
{
	AActor* const Unit = Vehicle.Unit.Get();
	return Vehicle.Phase == EVelbertColumnPhase::Driving && VelbertUnits::GetIsLiving(Unit) ? Unit : nullptr;
}

void UVelbertColumnPart::Step(const float Seconds)
{
	const FVelbertState& State = GetDirector()->GetState();
	if (State.Stage == EVelbertStageId::GoHome && not State.bIsLieBroken)
	{
		Prepare();
	}
	// Before it enters as well: bombs that were called too early must not count for ever.
	M_MeantLeft = FMath::Max(0.f, M_MeantLeft - Seconds);
	if (not bM_HasEntered && State.Column.bIsOnMap && not State.bIsLieBroken)
	{
		Enter();
	}
	if (not bM_HasEntered)
	{
		return;
	}
	M_SecondsOnMap += Seconds;
	if (State.bIsLieBroken && not bM_IsFleeing)
	{
		StartFleeing();
	}
	M_UntilLook -= Seconds;
	if (M_UntilLook <= 0.f)
	{
		M_UntilLook = VelbertColumnPartPrivate::LookSeconds;
		Look();
	}
	SpawnNext();
	for (int32 Index = 0; Index < M_Vehicles.Num(); ++Index)
	{
		StepVehicle(Index, Seconds);
	}
	M_Hits.Step(*GetWorld(), GetLivingVehicles(), bM_IsHarmless ? FString() : M_MeantBy);
	TellGone();
}

void UVelbertColumnPart::Prepare()
{
	if (bM_IsPrepared)
	{
		return;
	}
	bM_IsPrepared = true;
	const AVelbertDirector& Director = *GetDirector();
	const TArray<FVector> Road = Director.GetGroundPath(VelbertColumnPartPrivate::Road);
	M_Plan = VelbertColumnRules::MakePlan(Road, Director.GetSites()->GetRing(VelbertColumnPartPrivate::LookLie).Middle);
	FVector Guns;
	if (Director.TryGetGround(VelbertColumnPartPrivate::LastGuns, Guns))
	{
		VelbertColumnRules::MoveWaitBack(M_Plan, Guns, Director.GetTuning().World.ColumnWaitFromGunsCm);
	}
	ListenToStrikes();
}

void UVelbertColumnPart::Enter()
{
	Prepare();
	bM_HasEntered = true;
	const AVelbertDirector& Director = *GetDirector();
	const TArray<FVector>& Road = M_Plan.Long;
	M_LookLeft = Director.GetTuning().World.ColumnLookSeconds;
	for (const FEnemyPlacementUnit& Kind : Director.GetForces().Column.Units)
	{
		// Soldiers on foot would hold the whole column up.
		if (Road.Num() < 2 || Kind.Kind != EEnemyPlacementUnitKind::Vehicle || not Kind.GetIsSet())
		{
			UE_LOG(LogVelbert, Warning, TEXT("RTS_VELBERT column: an entry is no vehicle, or the road is missing"));
			continue;
		}
		FVelbertColumnVehicle& Vehicle = M_Vehicles.AddDefaulted_GetRef();
		Vehicle.Kind = Kind;
		Vehicle.Way.bIsLong = M_Vehicles.Num() == 1;
		Vehicle.Way.Next = 1;
	}
	if (M_Vehicles.IsEmpty())
	{
		RTSFunctionLibrary::ReportError(TEXT("Velbert: the column has no vehicles or no road; it counts as gone."));
	}
	UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT column_enters vehicles=%d points=%d look=%d wait=%d rejoin=%d"),
	       M_Vehicles.Num(), Road.Num(), M_Plan.Look, M_Plan.Wait, M_Plan.Rejoin);
}

void UVelbertColumnPart::StartFleeing()
{
	bM_IsFleeing = true;
	M_LookLeft = 0.f;
	constexpr bool bIsHarmless = false;
	SetHarmless(bIsHarmless);
	for (FVelbertColumnVehicle& Vehicle : M_Vehicles)
	{
		if (Vehicle.Phase == EVelbertColumnPhase::Waiting)
		{
			Vehicle.Phase = EVelbertColumnPhase::Gone;
			continue;
		}
		Vehicle.Way = VelbertColumnRules::GetFleeWay(M_Plan, Vehicle.Way);
		Vehicle.Progress = FVelbertProgress();
		Vehicle.bIsStanding = false;
		Vehicle.bNeedsOrder = true;
		Vehicle.UntilOrder = 0.f;
		if (AActor* const Unit = GetLiving(Vehicle))
		{
			constexpr bool bIsPeaceful = false;
			SetPeaceful(*Unit, bIsPeaceful);
		}
	}
	UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT column_flees"));
}

void UVelbertColumnPart::TellGone()
{
	const float Longest = GetDirector()->GetTuning().World.ColumnLongestSeconds;
	const bool bIsTooLong = M_SecondsOnMap >= Longest;
	if (bM_IsGoneTold || (GetIsOnMap() && not bIsTooLong))
	{
		return;
	}
	bM_IsGoneTold = true;
	UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT column_gone seconds=%.0f too_long=%d fleeing=%d"), M_SecondsOnMap,
	       bIsTooLong ? 1 : 0, bM_IsFleeing ? 1 : 0);
	FVelbertRules& Rules = GetDirector()->EditRules();
	Rules.SetColumnSees(false);
	M_SeenPlace.Reset();
	Rules.NoteColumnGone();
}

// ----- Spawning -----

void UVelbertColumnPart::SetPeaceful(AActor& Unit, const bool bIsPeaceful)
{
	VelbertUnits::SetLeftAlone(Unit, bIsPeaceful);
	VelbertUnits::SetWeaponsLocked(Unit, *this, bIsPeaceful);
}

void UVelbertColumnPart::SpawnNext()
{
	const int32 Index = M_Vehicles.IndexOfByPredicate(
		[](const FVelbertColumnVehicle& Vehicle) { return Vehicle.Phase == EVelbertColumnPhase::Waiting; });
	if (Index == INDEX_NONE)
	{
		return;
	}
	const AVelbertDirector& Director = *GetDirector();
	const FVector Start = M_Plan.Short[0];
	const double Gap = Director.GetTuning().World.ColumnGapCm;
	for (const FVelbertColumnVehicle& Other : M_Vehicles)
	{
		const AActor* const Unit = GetLiving(Other);
		const bool bIsInTheWay = Unit && FVector::Dist2D(Unit->GetActorLocation(), Start) < Gap;
		if (bIsInTheWay || Other.Phase == EVelbertColumnPhase::Arriving)
		{
			return;
		}
	}
	FVelbertColumnVehicle& Vehicle = M_Vehicles[Index];
	// First, because a unit whose class is loaded may answer at once.
	Vehicle.Phase = EVelbertColumnPhase::Arriving;
	++Vehicle.SpawnTries;
	const TWeakObjectPtr<UVelbertColumnPart> WeakThis(this);
	VelbertUnits::RequestShield(Director, *this, Vehicle.Kind, VelbertUnits::FindRoomWithWay(Director, Start, M_Plan.Short[1]),
	                            GetYawAt(M_Plan.Short, 1), [WeakThis, Index](AActor* const Unit)
	                            {
		                            if (WeakThis.IsValid())
		                            {
			                            WeakThis->OnVehicleArrived(Index, Unit);
		                            }
	                            });
}

void UVelbertColumnPart::OnVehicleArrived(const int32 Index, AActor* const Unit)
{
	FVelbertColumnVehicle& Vehicle = M_Vehicles[Index];
	if (Vehicle.Phase != EVelbertColumnPhase::Arriving)
	{
		if (IsValid(Unit))
		{
			VelbertUnits::Remove(*Unit);
		}
		return;
	}
	if (not IsValid(Unit))
	{
		const bool bIsLastTry = Vehicle.SpawnTries >= VelbertColumnPartPrivate::MostSpawnTries;
		Vehicle.Phase = bIsLastTry ? EVelbertColumnPhase::Gone : EVelbertColumnPhase::Waiting;
		UE_CLOG(bIsLastTry, LogVelbert, Warning, TEXT("RTS_VELBERT column vehicle %d could not be made"), Index);
		return;
	}
	Vehicle.Unit = Unit;
	Vehicle.Phase = EVelbertColumnPhase::Driving;
	Vehicle.Health = VelbertUnits::GetHealthShare(*Unit);
	VelbertUnits::TakeForMission(*Unit);
	constexpr bool bGoesAfterEnemies = false;
	VelbertUnits::SetStance(*Unit, bGoesAfterEnemies);
	if (not bM_IsFleeing)
	{
		constexpr bool bIsPeaceful = true;
		SetPeaceful(*Unit, bIsPeaceful);
		if (bM_IsHarmless)
		{
			VelbertUnits::SetHarmless(*Unit, bM_IsHarmless, Vehicle.KeptDamageShare);
		}
	}
}

// ----- Driving -----

bool UVelbertColumnPart::GetIsFirstUp() const
{
	return not M_Vehicles.IsEmpty() && GetLiving(M_Vehicles[0]) && VelbertColumnRules::GetIsUp(M_Plan, M_Vehicles[0].Way);
}

float UVelbertColumnPart::GetYawAt(const TArray<FVector>& Way, const int32 Next) const
{
	const int32 To = FMath::Clamp(Next, 1, Way.Num() - 1);
	return static_cast<float>((Way[To] - Way[To - 1]).GetSafeNormal2D().Rotation().Yaw);
}

void UVelbertColumnPart::StepVehicle(const int32 Index, const float Seconds)
{
	FVelbertColumnVehicle& Vehicle = M_Vehicles[Index];
	if (Vehicle.Phase != EVelbertColumnPhase::Driving)
	{
		return;
	}
	AActor* const Unit = GetLiving(Vehicle);
	if (not Unit)
	{
		Vehicle.Phase = EVelbertColumnPhase::Gone;
		// Between two looks. Only while an act of the player is meant for it was that his work.
		const bool bWasMeant = M_MeantLeft > 0.f;
		UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT column_vehicle_gone index=%d meant=%d by=%s"), Index, bWasMeant ? 1 : 0, *M_MeantBy);
		if (bWasMeant)
		{
			TellAttacked();
		}
		return;
	}
	Vehicle.SecondsOnMap += Seconds;
	Vehicle.UntilOrder -= Seconds;
	if (StepPoints(Vehicle, *Unit, Seconds))
	{
		return;
	}
	if (GetMustStandBehind(Index, Unit->GetActorLocation()))
	{
		Stand(Vehicle, *Unit);
		return;
	}
	if (Vehicle.bIsStanding)
	{
		Vehicle.bIsStanding = false;
		Vehicle.bNeedsOrder = true;
	}
	Drive(Vehicle, *Unit, Seconds);
}

bool UVelbertColumnPart::StepPoints(FVelbertColumnVehicle& Vehicle, AActor& Unit, const float Seconds)
{
	const TArray<FVector>& Way = GetWay(Vehicle);
	const double Reach = GetReach(Vehicle, Unit);
	if (FVector::Dist2D(Unit.GetActorLocation(), Way[Vehicle.Way.Next]) > Reach)
	{
		return false;
	}
	const bool bIsAtLook = Vehicle.Way.bIsLong && Vehicle.Way.Next == M_Plan.Look;
	bM_HasStoodAtLie |= bIsAtLook;
	const bool bIsAtJunction = not Vehicle.Way.bIsLong && Vehicle.Way.Next == M_Plan.Wait;
	if (bIsAtLook && M_LookLeft > 0.f)
	{
		// Its order still ends at the point; standing there is no fault.
		M_LookLeft -= Seconds;
		Vehicle.Progress = FVelbertProgress();
		return true;
	}
	if (bIsAtJunction && not bM_IsFleeing && GetIsFirstUp())
	{
		Vehicle.Progress = FVelbertProgress();
		return true;
	}
	if (GetIsOnLastLeg(Vehicle))
	{
		LeaveMap(Vehicle, Unit);
		return true;
	}
	++Vehicle.Way.Next;
	Vehicle.bNeedsOrder = true;
	Vehicle.UntilOrder = 0.f;
	return false;
}

bool UVelbertColumnPart::GetIsOnLastLeg(const FVelbertColumnVehicle& Vehicle) const
{
	return Vehicle.Way.Next >= GetWay(Vehicle).Num() - 1;
}

double UVelbertColumnPart::GetReach(const FVelbertColumnVehicle& Vehicle, AActor& Unit) const
{
	const FVelbertWorldNumbers& World = GetDirector()->GetTuning().World;
	const bool bMayVanish = GetIsOnLastLeg(Vehicle) && not VelbertUnits::GetIsSeenByPlayer(Unit);
	return bMayVanish ? FMath::Max(World.ColumnTurnCm, World.ColumnGoneCm) : World.ColumnTurnCm;
}

void UVelbertColumnPart::LeaveMap(FVelbertColumnVehicle& Vehicle, AActor& Unit) const
{
	UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT column_left unit=%s at=%s"), *Unit.GetName(), *Unit.GetActorLocation().ToCompactString());
	VelbertUnits::Remove(Unit);
	Vehicle.Phase = EVelbertColumnPhase::Gone;
}

bool UVelbertColumnPart::GetMustStandBehind(const int32 Index, const FVector& Place) const
{
	const bool bIsFirstUp = GetIsFirstUp();
	const double Gap = GetDirector()->GetTuning().World.ColumnGapCm;
	for (int32 Front = Index - 1; Front >= 0; --Front)
	{
		const AActor* const Other = GetLiving(M_Vehicles[Front]);
		if (not Other || (Front == 0 && bIsFirstUp))
		{
			continue;
		}
		return VelbertColumnRules::GetMustStand(M_Vehicles[Index].bIsStanding, FVector::Dist2D(Place, Other->GetActorLocation()), Gap);
	}
	return false;
}

void UVelbertColumnPart::Stand(FVelbertColumnVehicle& Vehicle, AActor& Unit) const
{
	Vehicle.Progress = FVelbertProgress();
	ICommands* const Commands = Cast<ICommands>(&Unit);
	if (Vehicle.bIsStanding || not Commands)
	{
		return;
	}
	Vehicle.bIsStanding = true;
	(void)Commands->StopCommand();
}

void UVelbertColumnPart::Drive(FVelbertColumnVehicle& Vehicle, AActor& Unit, const float Seconds)
{
	const UVelbertTuning& Tuning = GetDirector()->GetTuning();
	const TArray<FVector>& Way = GetWay(Vehicle);
	FVelbertFighterNumbers Numbers = Tuning.Fighters;
	Numbers.StuckSeconds = Tuning.World.ColumnStuckSeconds;
	const double Remaining = VelbertEnemyRules::GetRemaining(Unit.GetActorLocation(), Way, Vehicle.Way.Next);
	constexpr bool bIsBusy = false;
	const EVelbertStuckAction Action = VelbertEnemyRules::WatchProgress(Vehicle.Progress, Remaining, Seconds, bIsBusy, Numbers);
	if (Action != EVelbertStuckAction::None)
	{
		UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT column_stuck unit=%s next=%d at=%s"), *Unit.GetName(), Vehicle.Way.Next,
		       *Unit.GetActorLocation().ToCompactString());
		Vehicle.bNeedsOrder = true;
		Vehicle.UntilOrder = 0.f;
	}
	if (Action == EVelbertStuckAction::Remove && GetIsOnLastLeg(Vehicle))
	{
		// New orders did not help, and behind the edge there is no road to put it on.
		LeaveMap(Vehicle, Unit);
		return;
	}
	if (Action == EVelbertStuckAction::Remove)
	{
		HelpStuck(Vehicle, Unit);
	}
	if (Vehicle.UntilOrder > 0.f || not(Vehicle.bNeedsOrder || VelbertUnits::GetIsIdle(Unit)))
	{
		return;
	}
	Vehicle.UntilOrder = Numbers.OrderSeconds;
	// With every order: the vehicle gets its driver, who holds the limit, only some time after it appeared.
	constexpr float AsFastAsItCan = 0.f;
	VelbertUnits::SetTopSpeed(Unit, *this, bM_IsFleeing ? AsFastAsItCan : Tuning.World.ColumnCms);
	const ESkirmishOrderResult Result = SkirmishUnitOrders::IssueMove(Unit, Way[Vehicle.Way.Next],
	                                                                  VelbertColumnPartPrivate::OrderExtent);
	Vehicle.bNeedsOrder = Result != ESkirmishOrderResult::Issued;
	UE_CLOG(Vehicle.bNeedsOrder, LogVelbert, Display, TEXT("RTS_VELBERT column_order_refused unit=%s next=%d reason=%s"),
	        *Unit.GetName(), Vehicle.Way.Next, SkirmishUnitOrders::ToString(Result));
}

void UVelbertColumnPart::HelpStuck(FVelbertColumnVehicle& Vehicle, AActor& Unit)
{
	// The next round of new orders begins, whether it can be lifted now or not.
	Vehicle.Progress = FVelbertProgress();
	const TArray<FVector>& Way = GetWay(Vehicle);
	const FVector& Goal = Way[Vehicle.Way.Next];
	const double Near = GetDirector()->GetTuning().World.ColumnLookCm;
	const auto GetIsNear = [&Goal, Near](const FVector& Place) { return FVector::Dist2D(Place, Goal) <= Near; };
	const bool bIsPlayerThere = GetDirector()->GetSites()->GetUnitPlaces(UVelbertSitesPart::HumanPlayer).ContainsByPredicate(GetIsNear);
	const bool bIsTaken = M_Vehicles.ContainsByPredicate([this, &Unit, &Goal](const FVelbertColumnVehicle& Other)
	{
		const AActor* const Car = GetLiving(Other);
		const double Gap = GetDirector()->GetTuning().World.ColumnGapCm;
		return Car && Car != &Unit && FVector::Dist2D(Car->GetActorLocation(), Goal) < Gap;
	});
	if (bIsPlayerThere || bIsTaken || VelbertUnits::GetIsSeenByPlayer(Unit))
	{
		return;
	}
	VelbertUnits::PlaceVehicle(Unit, Goal, GetYawAt(Way, Vehicle.Way.Next + 1));
	UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT column_lifted unit=%s to=%s"), *Unit.GetName(), *Goal.ToCompactString());
}

// ----- Looking -----

void UVelbertColumnPart::Look()
{
	WatchHealth();
	WatchIntent();
	const bool bCounts = not bM_IsFleeing && not bM_IsGoneTold && not GetDirector()->GetState().GetIsOver();
	const AActor* const Seen = bCounts ? FindSeenUnit() : nullptr;
	NoteSeen(Seen);
	GetDirector()->EditRules().SetColumnSees(Seen != nullptr);
}

void UVelbertColumnPart::NoteSeen(const AActor* const Unit)
{
	if (Unit && not M_SeenPlace.IsSet())
	{
		UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT column_sees unit=%s at=%s seconds=%.0f"), *Unit->GetName(),
		       *Unit->GetActorLocation().ToCompactString(), M_SecondsOnMap);
	}
	M_SeenPlace = Unit ? TOptional<FVector2D>(FVector2D(Unit->GetActorLocation())) : TOptional<FVector2D>();
}

void UVelbertColumnPart::WatchHealth()
{
	// In its first moments a vehicle still gets the health of its type.
	constexpr float SettleSeconds = 2.f;
	constexpr float Scratch = 0.002f;
	for (FVelbertColumnVehicle& Vehicle : M_Vehicles)
	{
		AActor* const Unit = GetLiving(Vehicle);
		if (not Unit)
		{
			continue;
		}
		const float Before = Vehicle.Health;
		Vehicle.Health = VelbertUnits::GetHealthShare(*Unit);
		if (Vehicle.SecondsOnMap >= SettleSeconds && Vehicle.Health < Before - Scratch)
		{
			UE_CLOG(not bM_IsFleeing, LogVelbert, Display, TEXT("RTS_VELBERT column_hurt vehicle=%s health=%.3f before=%.3f meant=[%s]"),
			        *Unit->GetName(), Vehicle.Health, Before, *M_MeantBy);
			TellAttacked();
		}
		if (not bM_IsFleeing)
		{
			// A change of owner would put it back into the lists the weapons search.
			constexpr bool bIsLeftAlone = true;
			VelbertUnits::SetLeftAlone(*Unit, bIsLeftAlone);
		}
	}
}

void UVelbertColumnPart::WatchIntent()
{
	if (bM_IsFleeing)
	{
		return;
	}
	if (const AActor* const Who = FindWhoMeansIt())
	{
		OpenWindow(VelbertColumnPartPrivate::ShellSeconds, Who->GetName());
	}
	SetHarmless(M_MeantLeft <= 0.f);
}

void UVelbertColumnPart::OpenWindow(const float Seconds, const FString& Who)
{
	if (Seconds > M_MeantLeft)
	{
		M_MeantLeft = Seconds;
		M_MeantBy = Who;
	}
}

void UVelbertColumnPart::SetHarmless(const bool bIsHarmless)
{
	UE_CLOG(bIsHarmless != bM_IsHarmless, LogVelbert, Display, TEXT("RTS_VELBERT column_harmless=%d by=%s"),
	        bIsHarmless ? 1 : 0, *M_MeantBy);
	bM_IsHarmless = bIsHarmless;
	for (FVelbertColumnVehicle& Vehicle : M_Vehicles)
	{
		if (const AActor* const Unit = GetLiving(Vehicle))
		{
			VelbertUnits::SetHarmless(*Unit, bIsHarmless, Vehicle.KeptDamageShare);
		}
	}
}

TArray<AActor*> UVelbertColumnPart::GetLivingVehicles() const
{
	TArray<AActor*> Vehicles;
	for (const FVelbertColumnVehicle& Vehicle : M_Vehicles)
	{
		if (AActor* const Unit = GetLiving(Vehicle))
		{
			Vehicles.Add(Unit);
		}
	}
	return Vehicles;
}

const AActor* UVelbertColumnPart::FindWhoMeansIt() const
{
	const UGameUnitManager* const Manager = FRTS_Statics::GetGameUnitManager(this);
	const TArray<AActor*> Vehicles = GetLivingVehicles();
	return IsValid(Manager) && not Vehicles.IsEmpty() ? VelbertUnits::FindWhoMeans(*Manager, Vehicles) : nullptr;
}

void UVelbertColumnPart::ListenToStrikes()
{
	const ACPPController* const Controller = FRTS_Statics::GetRTSController(this);
	UGlobalAbilitiesManager* const Abilities = IsValid(Controller) ? Controller->GetGlobalAbilitiesManager() : nullptr;
	if (bM_ListensToStrikes || not IsValid(Abilities))
	{
		return;
	}
	bM_ListensToStrikes = true;
	Abilities->OnPlayerAbilityAimed.AddWeakLambda(this, [this](UGlobalAbility*, const FVector& LineStart, const FVector& LineEnd)
	{
		OnStrikeAimed(LineStart, LineEnd);
	});
}

void UVelbertColumnPart::OnStrikeAimed(const FVector& LineStart, const FVector& LineEnd)
{
	const FVelbertWorldNumbers& World = GetDirector()->GetTuning().World;
	const bool bIsOnRoad = VelbertColumnRules::GetIsStrikeOnRoad(LineStart, LineEnd, M_Plan.Long, World.ColumnStrikeCm);
	UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT strike_aimed on_road=%d from=%s to=%s"), bIsOnRoad ? 1 : 0, *LineStart.ToCompactString(),
	       *LineEnd.ToCompactString());
	if (bIsOnRoad)
	{
		OpenWindow(World.ColumnStrikeSeconds, TEXT("strike"));
	}
}

void UVelbertColumnPart::TellAttacked()
{
	if (bM_IsAttackTold || bM_IsFleeing || bM_IsGoneTold)
	{
		return;
	}
	bM_IsAttackTold = true;
	UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT column_attacked"));
	GetDirector()->EditRules().NoteColumnAttacked();
}

const AActor* UVelbertColumnPart::FindSeenUnit() const
{
	const UGameUnitManager* const Manager = FRTS_Statics::GetGameUnitManager(this);
	if (not IsValid(Manager))
	{
		return nullptr;
	}
	constexpr uint8 Player = static_cast<uint8>(UVelbertSitesPart::HumanPlayer);
	for (const ASquadUnit* const Soldier : Manager->GetSquadUnitsOfPlayerView(Player))
	{
		if (IsValid(Soldier) && GetIsUnitSeen(*Soldier))
		{
			return Soldier;
		}
	}
	for (const ATankMaster* const Tank : Manager->GetTanksOfPlayerView(Player))
	{
		if (IsValid(Tank) && GetIsUnitSeen(*Tank))
		{
			return Tank;
		}
	}
	return nullptr;
}

bool UVelbertColumnPart::GetIsUnitSeen(const AActor& Unit) const
{
	// Inside a building.
	if (Unit.IsHidden())
	{
		return false;
	}
	constexpr double EyeCm = 250.0;
	constexpr double BodyCm = 120.0;
	const FVelbertWorldNumbers& World = GetDirector()->GetTuning().World;
	const FVector Place = Unit.GetActorLocation();
	const FCollisionObjectQueryParams Walls(ECC_WorldStatic);
	for (const FVelbertColumnVehicle& Vehicle : M_Vehicles)
	{
		const AActor* const Eye = GetLiving(Vehicle);
		if (not Eye || not VelbertColumnRules::GetIsInSight(Place, M_Plan.Long, Eye->GetActorLocation(), World.ColumnSightCm,
		                                                    World.ColumnLookCm))
		{
			continue;
		}
		const bool bIsHidden = GetWorld()->LineTraceTestByObjectType(Eye->GetActorLocation() + FVector(0.0, 0.0, EyeCm),
		                                                             Place + FVector(0.0, 0.0, BodyCm), Walls);
		if (not bIsHidden)
		{
			return true;
		}
	}
	return false;
}

// ----- For others and the console -----

bool UVelbertColumnPart::GetIsOnMap() const
{
	return bM_HasEntered && M_Vehicles.ContainsByPredicate(
		[](const FVelbertColumnVehicle& Vehicle) { return Vehicle.Phase != EVelbertColumnPhase::Gone; });
}

bool UVelbertColumnPart::GetIsLooking() const
{
	return bM_HasEntered && M_LookLeft > 0.f && M_LookLeft < GetDirector()->GetTuning().World.ColumnLookSeconds;
}

TArray<FVector> UVelbertColumnPart::GetVehiclePlaces() const
{
	TArray<FVector> Places;
	for (const FVelbertColumnVehicle& Vehicle : M_Vehicles)
	{
		if (const AActor* const Unit = GetLiving(Vehicle))
		{
			Places.Add(Unit->GetActorLocation());
		}
	}
	return Places;
}

void UVelbertColumnPart::AttackNow()
{
	constexpr float ShareOfHealth = 0.1f;
	AActor* const Unit = FindFirstVehicle();
	if (not Unit)
	{
		UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT the column is not on the map"));
		return;
	}
	OpenWindow(VelbertColumnPartPrivate::ShellSeconds, TEXT("console"));
	constexpr bool bIsHarmless = false;
	SetHarmless(bIsHarmless);
	VelbertUnits::Hurt(*Unit, ShareOfHealth);
}

AActor* UVelbertColumnPart::FindFirstVehicle() const
{
	const FVelbertColumnVehicle* const Found = M_Vehicles.FindByPredicate(
		[this](const FVelbertColumnVehicle& Vehicle) { return GetLiving(Vehicle) != nullptr; });
	return Found ? GetLiving(*Found) : nullptr;
}

void UVelbertColumnPart::JumpToExit()
{
	const UVelbertTuning& Tuning = GetDirector()->GetTuning();
	double BeforeEnd = Tuning.World.ColumnGapCm;
	M_LookLeft = 0.f;
	for (FVelbertColumnVehicle& Vehicle : M_Vehicles)
	{
		AActor* const Unit = GetLiving(Vehicle);
		if (not Unit)
		{
			// Who has not come yet stays away.
			Vehicle.Phase = EVelbertColumnPhase::Gone;
			continue;
		}
		Vehicle.Way.bIsLong = false;
		const FVector Place = VelbertColumnRules::GetPlaceBeforeEnd(M_Plan.Short, BeforeEnd, Vehicle.Way.Next);
		VelbertUnits::PlaceVehicle(*Unit, VelbertUnits::Project(*this, Place), GetYawAt(M_Plan.Short, Vehicle.Way.Next));
		Vehicle.Way.Next = FMath::Max(1, Vehicle.Way.Next);
		Vehicle.Progress = FVelbertProgress();
		Vehicle.bIsStanding = false;
		Vehicle.bNeedsOrder = true;
		Vehicle.UntilOrder = 0.f;
		BeforeEnd += Tuning.World.ColumnGapCm;
	}
}

FString UVelbertColumnPart::Describe() const
{
	if (not bM_HasEntered)
	{
		return TEXT("the column has not entered");
	}
	const TCHAR* const PhaseNames[] = {TEXT("waits"), TEXT("loads"), TEXT("drives"), TEXT("gone")};
	constexpr double CmPerMetre = 100.0;
	FString Text = FString::Printf(TEXT("column: %.0f s on the map, look left %.0f s, first up %d, flees %d, attack told %d"),
	                               M_SecondsOnMap, M_LookLeft, GetIsFirstUp() ? 1 : 0, bM_IsFleeing ? 1 : 0, bM_IsAttackTold ? 1 : 0);
	for (const FVelbertColumnVehicle& Vehicle : M_Vehicles)
	{
		const AActor* const Unit = GetLiving(Vehicle);
		const TArray<FVector>& Way = GetWay(Vehicle);
		const double Left = Unit ? VelbertEnemyRules::GetRemaining(Unit->GetActorLocation(), Way, Vehicle.Way.Next) / CmPerMetre : 0.0;
		Text += FString::Printf(TEXT("\n %s %s%s point %d of %d, %.0f m left, health %.0f %%"), *GetNameSafe(Unit),
		                        PhaseNames[static_cast<int32>(Vehicle.Phase)], Vehicle.bIsStanding ? TEXT(" (stands)") : TEXT(""),
		                        Vehicle.Way.Next, Way.Num() - 1, Left, Vehicle.Health * 100.f);
	}
	return Text;
}
