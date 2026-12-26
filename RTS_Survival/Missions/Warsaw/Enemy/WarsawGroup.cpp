// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WarsawGroup.h"

#include "RTS_Survival/Missions/Warsaw/WarsawEngine.h"

#include "Algo/Transform.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishUnitOrders.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Missions/Warsaw/Data/WarsawData.h"
#include "RTS_Survival/Missions/Warsaw/Director/WarsawDirector.h"
#include "RTS_Survival/Missions/Warsaw/Enemy/WarsawUnits.h"
#include "RTS_Survival/Missions/Warsaw/Parts/WarsawPlayerPart.h"

namespace WarsawGroupPrivate
{
	constexpr double OrderExtent = 3000.0;
	// A unit that stopped by itself this many arrive radii from its post has found the place taken.
	constexpr double StoppedArriveFactor = 2.0;
	// How far the navmesh may be from a fixed post.
	constexpr double PostExtent = 600.0;
	// A unit that cannot reach its post or turn on it stays as it is after this many orders.
	constexpr int32 MostPostTries = 3;
	constexpr double WorthALineCm = 100.0;

	/** @brief A place in the ring round the group's place, moved to free ground. */
	void TakeRingPlace(const AWarsawDirector& Director, const FWarsawGroup& Group, FWarsawFighter& Fighter, const int32 Index,
	                   const double Spread)
	{
		const FVector Offset = WarsawEnemyRules::GetSpread(Index, Group.Fighters.Num(), Spread);
		const FVector Wanted = WarsawUnits::Project(Director, Group.Place + Offset);
		const bool bIsGun = WarsawEnemyRules::GetFit(Fighter.Kind) == EWarsawPostFit::Gun;
		Fighter.Post = bIsGun ? WarsawUnits::FindGunRoom(Director, Wanted) : WarsawUnits::FindRoom(Director, Wanted);
		Fighter.PostYaw.Reset();
		if (FVector::Dist2D(Wanted, Fighter.Post) > WorthALineCm)
		{
			UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW post_moved group=%s unit=%d from=%s to=%s"), *Group.Name.ToString(),
			       Index, *Wanted.ToCompactString(), *Fighter.Post.ToCompactString());
		}
	}

	/** @brief Exactly the place of the table: whoever wrote it looked at the sandbags, the search for free ground does not. */
	void TakePost(const AWarsawDirector& Director, const FWarsawGroup& Group, FWarsawFighter& Fighter, const int32 Index,
	              const FWarsawPost& Post)
	{
		const FVector Ground = Director.GetGround(Post.At);
		Fighter.Post = FVector(Post.At, Ground.Z);
		Fighter.PostYaw = Post.Yaw;
		const double Away = FVector::Dist2D(Ground, Fighter.Post);
		if (Away > WorthALineCm)
		{
			UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW post_off_nav list=%s unit=%d at=%s away_m=%.1f"),
			       *Group.PostList.ToString(), Index, *Fighter.Post.ToCompactString(), Away / 100.0);
		}
	}

	/** @brief Gives every unit that is not dead a fixed post of its kind, or a place in the ring when none is left. */
	void SetPlaces(const AWarsawDirector& Director, FWarsawGroup& Group, const double Spread)
	{
		const FWarsawPosts* const Row = Director.GetForces().Posts.Find(Group.PostList);
		TArray<EWarsawPostFit> Offered;
		if (Row)
		{
			Algo::Transform(Row->Posts, Offered, &FWarsawPost::Fits);
		}
		TArray<EWarsawPostFit> Wanted;
		TArray<int32> Living;
		for (int32 Index = 0; Index < Group.Fighters.Num(); ++Index)
		{
			if (Group.Fighters[Index].Phase != EWarsawFighterPhase::Gone)
			{
				Living.Add(Index);
				Wanted.Add(WarsawEnemyRules::GetFit(Group.Fighters[Index].Kind));
			}
		}
		const TArray<int32> Taken = WarsawEnemyRules::TakePosts(Offered, Wanted);
		for (int32 Entry = 0; Entry < Living.Num(); ++Entry)
		{
			FWarsawFighter& Fighter = Group.Fighters[Living[Entry]];
			if (Taken[Entry] != INDEX_NONE)
			{
				TakePost(Director, Group, Fighter, Living[Entry], Row->Posts[Taken[Entry]]);
				continue;
			}
			TakeRingPlace(Director, Group, Fighter, Living[Entry], Spread);
			UE_CLOG(Row != nullptr, LogWarsaw, Display, TEXT("RTS_WARSAW post_missing list=%s unit=%d fits=%s"),
			        *Group.PostList.ToString(), Living[Entry], *UEnum::GetValueAsString(Wanted[Entry]));
		}
	}

	void NoteOrder(const FWarsawGroup& Group, FWarsawFighter& Fighter, const AActor& Unit, const ESkirmishOrderResult Result)
	{
		if (Result == ESkirmishOrderResult::Issued)
		{
			Fighter.bNeedsOrder = false;
			Fighter.LastRefusal.Reset();
			return;
		}
		if (Fighter.LastRefusal.IsSet() && Fighter.LastRefusal.GetValue() == Result)
		{
			return;
		}
		Fighter.LastRefusal = Result;
		UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW order_refused group=%s unit=%s point=%d reason=%s"),
		       *Group.Name.ToString(), *Unit.GetName(), Fighter.NextPoint, SkirmishUnitOrders::ToString(Result));
	}

	/** @return True when the unit had to leave its dug wall first; the order follows with the next try. */
	bool LeaveWall(AActor& Unit)
	{
		ICommands* const Commands = Cast<ICommands>(&Unit);
		if (not Commands || not WarsawUnits::GetIsDugIn(Unit))
		{
			return false;
		}
		constexpr bool bSetUnitToIdle = true;
		(void)Commands->BreakCover(bSetUnitToIdle);
		return true;
	}

	void OrderToNextPoint(const FWarsawGroup& Group, FWarsawFighter& Fighter, AActor& Unit)
	{
		if (LeaveWall(Unit))
		{
			return;
		}
		const FVector& Point = Fighter.Way[Fighter.NextPoint];
		ESkirmishOrderResult Result = SkirmishUnitOrders::IssueAttackMove(Unit, Point, OrderExtent);
		if (Result == ESkirmishOrderResult::CannotAttack)
		{
			Result = SkirmishUnitOrders::IssueMove(Unit, Point, OrderExtent);
		}
		NoteOrder(Group, Fighter, Unit, Result);
		const bool bIsLastPoint = Fighter.NextPoint == Fighter.Way.Num() - 1;
		if (Result == ESkirmishOrderResult::OffNavmesh && not bIsLastPoint)
		{
			++Fighter.NextPoint;
		}
	}

	bool GetHasArrived(const FWarsawFighter& Fighter, AActor& Unit, const FVector& Place, const FWarsawFighterNumbers& Numbers)
	{
		if (Fighter.NextPoint < Fighter.Way.Num() - 1)
		{
			return false;
		}
		const double Distance = FVector::Dist2D(Place, Fighter.Post);
		return Distance <= Numbers.ArriveRadius
			|| (Distance <= Numbers.ArriveRadius * StoppedArriveFactor && WarsawUnits::GetIsIdle(Unit));
	}

	void SetNextPoint(FWarsawFighter& Fighter, const FVector& Place, const FWarsawFighterNumbers& Numbers)
	{
		while (Fighter.NextPoint < Fighter.Way.Num() - 1
			&& FVector::Dist2D(Place, Fighter.Way[Fighter.NextPoint]) <= Numbers.PathPointRadius)
		{
			++Fighter.NextPoint;
			Fighter.bNeedsOrder = true;
			Fighter.UntilOrder = 0.f;
		}
	}

	void StartHolding(const FWarsawGroup& Group, FWarsawFighter& Fighter, AActor& Unit)
	{
		Fighter.Phase = EWarsawFighterPhase::Holding;
		Fighter.UntilOrder = 0.f;
		const bool bGoesAfterEnemies = Group.Job == EWarsawGroupJob::Island || Group.Job == EWarsawGroupJob::Headquarters;
		WarsawUnits::SetStance(Unit, bGoesAfterEnemies);
	}

	/** @return False when the unit was stuck for good and is gone. */
	bool WatchForStuck(const FWarsawGroup& Group, FWarsawFighter& Fighter, AActor& Unit, const FVector& Place,
	                   const float Seconds, const FWarsawFighterNumbers& Numbers)
	{
		const double Remaining = WarsawEnemyRules::GetRemaining(Place, Fighter.Way, Fighter.NextPoint);
		const EWarsawStuckAction Action = WarsawEnemyRules::WatchProgress(
			Fighter.Progress, Remaining, Seconds, WarsawUnits::GetIsFighting(Unit), Numbers);
		if (Action == EWarsawStuckAction::None)
		{
			return true;
		}
		UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW stuck group=%s unit=%s action=%s left_m=%.0f at=%s"),
		       *Group.Name.ToString(), *Unit.GetName(), Action == EWarsawStuckAction::Remove ? TEXT("removed") : TEXT("ordered"),
		       Remaining / 100.0, *Place.ToCompactString());
		if (Action == EWarsawStuckAction::Remove)
		{
			WarsawUnits::Remove(Unit);
			Fighter.Phase = EWarsawFighterPhase::Gone;
			return false;
		}
		Fighter.bNeedsOrder = true;
		Fighter.UntilOrder = 0.f;
		return true;
	}

	void StepMarch(const FWarsawGroup& Group, FWarsawFighter& Fighter, AActor& Unit, const float Seconds,
	               const FWarsawFighterNumbers& Numbers)
	{
		const FVector Place = SkirmishUnitOrders::GetUnitLocation(Unit);
		SetNextPoint(Fighter, Place, Numbers);
		if (GetHasArrived(Fighter, Unit, Place, Numbers))
		{
			StartHolding(Group, Fighter, Unit);
			return;
		}
		if (not WatchForStuck(Group, Fighter, Unit, Place, Seconds, Numbers))
		{
			return;
		}
		if (Fighter.UntilOrder > 0.f || not(Fighter.bNeedsOrder || WarsawUnits::GetIsIdle(Unit)))
		{
			return;
		}
		Fighter.UntilOrder = Numbers.OrderSeconds;
		OrderToNextPoint(Group, Fighter, Unit);
	}

	FVector GetHeadquarters(const AWarsawDirector& Director, const FVector& Fallback)
	{
		if (const AActor* const Headquarters = Director.GetPlayerPart()->GetHeadquartersActor(); IsValid(Headquarters))
		{
			return Headquarters->GetActorLocation();
		}
		return Fallback;
	}

	/** The headquarters may have moved since the march, so the place is asked for again with every order. */
	void AttackHeadquarters(const AWarsawDirector& Director, const FWarsawGroup& Group, FWarsawFighter& Fighter, AActor& Unit)
	{
		if (not WarsawUnits::GetIsIdle(Unit))
		{
			return;
		}
		const FVector Target = GetHeadquarters(Director, Group.Place);
		NoteOrder(Group, Fighter, Unit, SkirmishUnitOrders::IssueAttackMove(Unit, Target, OrderExtent));
	}

	/** @brief A move that ends with the facing of the post, also when the vehicle arrives in reverse. */
	ESkirmishOrderResult OrderToPost(AActor& Unit, const FVector& Post, const float Yaw)
	{
		ICommands* const Commands = Cast<ICommands>(&Unit);
		FVector Goal;
		if (not Commands || not SkirmishUnitOrders::TryProjectForUnit(Unit, Post, PostExtent, Goal))
		{
			return Commands ? ESkirmishOrderResult::OffNavmesh : ESkirmishOrderResult::NoCommandInterface;
		}
		constexpr bool bSetUnitToIdle = true;
		constexpr bool bForceFacing = true;
		const ECommandQueueError Error = Commands->MoveToLocation(Goal, bSetUnitToIdle, FRotator(0.0, Yaw, 0.0), bForceFacing);
		return Error == ECommandQueueError::NoError ? ESkirmishOrderResult::Issued : ESkirmishOrderResult::CommandRefused;
	}

	/** @return True when an idle unit left its fixed post by more than a few steps and may still try to get back. */
	bool GetIsOffFixedPost(const FWarsawFighter& Fighter, const AActor& Unit, const double Distance,
	                       const FWarsawFighterNumbers& Numbers)
	{
		return Fighter.PostYaw.IsSet() && Distance > Numbers.PostLeash && Fighter.ReturnTries < MostPostTries
			&& not WarsawUnits::GetIsFighting(Unit);
	}

	/** @return True when the unit was sent back to its post. */
	bool ReturnToPost(const FWarsawGroup& Group, FWarsawFighter& Fighter, AActor& Unit, const FWarsawFighterNumbers& Numbers)
	{
		const double Distance = FVector::Dist2D(SkirmishUnitOrders::GetUnitLocation(Unit), Fighter.Post);
		const bool bIsOffPost = Distance > Numbers.GuardLeash || GetIsOffFixedPost(Fighter, Unit, Distance, Numbers);
		if (Distance <= Numbers.ChaseLeash && not(bIsOffPost && WarsawUnits::GetIsIdle(Unit)))
		{
			return false;
		}
		++Fighter.ReturnTries;
		NoteOrder(Group, Fighter, Unit, Fighter.PostYaw.IsSet()
			? OrderToPost(Unit, Fighter.Post, Fighter.PostYaw.GetValue())
			: SkirmishUnitOrders::IssueMove(Unit, Fighter.Post, OrderExtent));
		return true;
	}

	/** @return True when an idle vehicle or gun was told to face the sector of its post again. */
	bool TurnOnPost(FWarsawFighter& Fighter, AActor& Unit, const FWarsawFighterNumbers& Numbers)
	{
		// Soldiers take the facing with the move; their squad itself does not turn.
		const bool bCanTurn = Fighter.PostYaw.IsSet() && WarsawEnemyRules::GetFit(Fighter.Kind) != EWarsawPostFit::Squad;
		ICommands* const Commands = Cast<ICommands>(&Unit);
		if (not bCanTurn || not Commands || Fighter.TurnTries >= MostPostTries || not WarsawUnits::GetIsIdle(Unit)
			|| WarsawUnits::GetIsFighting(Unit))
		{
			return false;
		}
		const double Wanted = Fighter.PostYaw.GetValue();
		if (FMath::Abs(FMath::FindDeltaAngleDegrees(WarsawUnits::GetFacing(Unit), Wanted)) <= Numbers.PostDegrees)
		{
			return false;
		}
		++Fighter.TurnTries;
		constexpr bool bSetUnitToIdle = true;
		return Commands->RotateTowards(FRotator(0.0, Wanted, 0.0), bSetUnitToIdle) == ECommandQueueError::NoError;
	}

	void DigIn(AActor& Unit)
	{
		ICommands* const Commands = Cast<ICommands>(&Unit);
		// Squads and light vehicles without the order just stand there.
		if (not Commands || not Commands->HasAbility(EAbilityID::IdDigIn) || not Commands->GetIsUnitIdle())
		{
			return;
		}
		constexpr bool bSetUnitToIdle = true;
		(void)Commands->DigIn(bSetUnitToIdle);
	}

	void StepHold(const AWarsawDirector& Director, const FWarsawGroup& Group, FWarsawFighter& Fighter, AActor& Unit,
	              const FWarsawFighterNumbers& Numbers)
	{
		if (Fighter.UntilOrder > 0.f || WarsawUnits::GetIsDugIn(Unit))
		{
			return;
		}
		Fighter.UntilOrder = Numbers.OrderSeconds;
		if (Group.Job == EWarsawGroupJob::Headquarters)
		{
			AttackHeadquarters(Director, Group, Fighter, Unit);
			return;
		}
		if (WarsawUnits::GetIsFighting(Unit))
		{
			Fighter.ReturnTries = 0;
			Fighter.TurnTries = 0;
		}
		// A raid on the island hunts freely.
		if (Group.Job == EWarsawGroupJob::Island || ReturnToPost(Group, Fighter, Unit, Numbers)
			|| TurnOnPost(Fighter, Unit, Numbers))
		{
			return;
		}
		if (Group.bIsDiggingIn)
		{
			DigIn(Unit);
		}
	}

	void StepFighter(const AWarsawDirector& Director, const FWarsawGroup& Group, FWarsawFighter& Fighter, const float Seconds)
	{
		if (not Fighter.GetIsOnMap())
		{
			return;
		}
		AActor* const Unit = Fighter.Unit.Get();
		if (not WarsawUnits::GetIsLiving(Unit))
		{
			Fighter.Phase = EWarsawFighterPhase::Gone;
			return;
		}
		if (not WarsawUnits::GetIsReady(*Unit))
		{
			return;
		}
		Fighter.UntilOrder -= Seconds;
		const FWarsawFighterNumbers& Numbers = Director.GetTuning().Fighters;
		if (Fighter.Phase == EWarsawFighterPhase::Marching)
		{
			StepMarch(Group, Fighter, *Unit, Seconds, Numbers);
			return;
		}
		StepHold(Director, Group, Fighter, *Unit, Numbers);
	}
}

bool FWarsawGroup::GetIsComing() const
{
	return Fighters.ContainsByPredicate([](const FWarsawFighter& Fighter) { return Fighter.GetIsComing(); });
}

bool FWarsawGroup::GetIsGone() const
{
	return not Fighters.ContainsByPredicate(
		[](const FWarsawFighter& Fighter) { return Fighter.Phase != EWarsawFighterPhase::Gone; });
}

int32 FWarsawGroup::CountOnMap() const
{
	int32 Count = 0;
	for (const FWarsawFighter& Fighter : Fighters)
	{
		Count += Fighter.GetIsOnMap() ? 1 : 0;
	}
	return Count;
}

bool FWarsawGroup::GetIsAnyoneAtPlace(const double Radius) const
{
	return Fighters.ContainsByPredicate([this, Radius](const FWarsawFighter& Fighter)
	{
		AActor* const Unit = Fighter.Unit.Get();
		return Fighter.GetIsOnMap() && WarsawUnits::GetIsLiving(Unit)
			&& FVector::DistSquared2D(SkirmishUnitOrders::GetUnitLocation(*Unit), Place) <= FMath::Square(Radius);
	});
}

void WarsawGroups::Fill(const AWarsawDirector& Director, FWarsawGroup& Group, const TArray<FEnemyPlacementUnit>& Units,
                        const double Spread)
{
	for (const FEnemyPlacementUnit& Unit : Units)
	{
		Group.Fighters.AddDefaulted_GetRef().Kind = Unit;
	}
	WarsawGroupPrivate::SetPlaces(Director, Group, Spread);
	for (FWarsawFighter& Fighter : Group.Fighters)
	{
		Fighter.Way = Group.Path;
		if (Group.Path.IsEmpty())
		{
			Fighter.Way.Add(Fighter.Post);
			continue;
		}
		Fighter.Way.Last() = Fighter.Post;
	}
}

void WarsawGroups::March(const AWarsawDirector& Director, FWarsawGroup& Group, const FVector& Place, const double Spread)
{
	Group.Place = Place;
	WarsawGroupPrivate::SetPlaces(Director, Group, Spread);
	for (FWarsawFighter& Fighter : Group.Fighters)
	{
		Fighter.Way = {Fighter.Post};
		Fighter.NextPoint = 0;
		Fighter.Progress = FWarsawProgress();
		Fighter.bNeedsOrder = true;
		Fighter.UntilOrder = 0.f;
		if (Fighter.GetIsOnMap())
		{
			Fighter.Phase = EWarsawFighterPhase::Marching;
		}
	}
}

FVector WarsawGroups::GetSpawnPlace(const AWarsawDirector& Director, const FWarsawGroup& Group, const int32 Fighter)
{
	if (Group.bIsThereAlready || Group.Path.IsEmpty())
	{
		return Group.Fighters[Fighter].Post;
	}
	const double Spread = Director.GetTuning().Fighters.RaidSpread;
	return WarsawUnits::FindRoomWithWay(
		Director, Group.Path[0] + WarsawEnemyRules::GetSpread(Fighter, Group.Fighters.Num(), Spread), Group.Path[0]);
}

float WarsawGroups::GetSpawnYaw(const FWarsawGroup& Group, const int32 Fighter)
{
	const TOptional<float>& PostYaw = Group.Fighters[Fighter].PostYaw;
	if (PostYaw.IsSet() && (Group.bIsThereAlready || Group.Path.IsEmpty()))
	{
		return PostYaw.GetValue();
	}
	if (Group.Path.Num() < 2)
	{
		return Group.Yaw;
	}
	const int32 From = Group.bIsThereAlready ? Group.Path.Num() - 2 : 0;
	return static_cast<float>((Group.Path[From + 1] - Group.Path[From]).GetSafeNormal2D().Rotation().Yaw);
}

void WarsawGroups::Welcome(FWarsawGroup& Group, FWarsawFighter& Fighter, AActor& Unit)
{
	Fighter.Unit = &Unit;
	WarsawUnits::TakeForMission(Unit);
	WarsawUnits::PutOnWalkableGround(Unit);
	if (Group.bIsThereAlready)
	{
		WarsawGroupPrivate::StartHolding(Group, Fighter, Unit);
		return;
	}
	Fighter.Phase = EWarsawFighterPhase::Marching;
}

void WarsawGroups::Step(const AWarsawDirector& Director, FWarsawGroup& Group, const float Seconds)
{
	for (FWarsawFighter& Fighter : Group.Fighters)
	{
		WarsawGroupPrivate::StepFighter(Director, Group, Fighter, Seconds);
	}
}

void WarsawGroups::Remove(FWarsawGroup& Group)
{
	for (FWarsawFighter& Fighter : Group.Fighters)
	{
		if (AActor* const Unit = Fighter.Unit.Get(); WarsawUnits::GetIsLiving(Unit))
		{
			WarsawUnits::Remove(*Unit);
		}
		Fighter.Phase = EWarsawFighterPhase::Gone;
	}
}
