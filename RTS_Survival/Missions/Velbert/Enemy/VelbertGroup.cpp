// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertGroup.h"

#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"

#include "Algo/Transform.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishUnitOrders.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Missions/Velbert/Data/VelbertData.h"
#include "RTS_Survival/Missions/Velbert/Director/VelbertDirector.h"
#include "RTS_Survival/Missions/Velbert/Enemy/VelbertUnits.h"
#include "RTS_Survival/Missions/Velbert/Parts/VelbertPlayerPart.h"
#include "RTS_Survival/Missions/Velbert/Parts/VelbertSitesPart.h"

namespace VelbertGroupPrivate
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
	void TakeRingPlace(const AVelbertDirector& Director, const FVelbertGroup& Group, FVelbertFighter& Fighter, const int32 Index,
	                   const double Spread)
	{
		const FVector Offset = VelbertEnemyRules::GetSpread(Index, Group.Fighters.Num(), Spread);
		const FVector Wanted = VelbertUnits::Project(Director, Group.Place + Offset);
		const bool bIsGun = VelbertEnemyRules::GetFit(Fighter.Kind) == EVelbertPostFit::Gun;
		Fighter.Post = bIsGun ? VelbertUnits::FindGunRoom(Director, Wanted) : VelbertUnits::FindRoom(Director, Wanted);
		Fighter.PostYaw.Reset();
		if (FVector::Dist2D(Wanted, Fighter.Post) > WorthALineCm)
		{
			UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT post_moved group=%s unit=%d from=%s to=%s"), *Group.Name.ToString(),
			       Index, *Wanted.ToCompactString(), *Fighter.Post.ToCompactString());
		}
	}

	/** @brief Exactly the place of the table: whoever wrote it looked at the sandbags, the search for free ground does not. */
	void TakePost(const AVelbertDirector& Director, const FVelbertGroup& Group, FVelbertFighter& Fighter, const int32 Index,
	              const FVelbertPost& Post)
	{
		const FVector Ground = Director.GetGround(Post.At);
		Fighter.Post = FVector(Post.At, Ground.Z);
		Fighter.PostYaw = Post.Yaw;
		const double Away = FVector::Dist2D(Ground, Fighter.Post);
		if (Away > WorthALineCm)
		{
			UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT post_off_nav list=%s unit=%d at=%s away_m=%.1f"),
			       *Group.PostList.ToString(), Index, *Fighter.Post.ToCompactString(), Away / 100.0);
		}
	}

	/** @brief Gives every unit that is not dead a fixed post of its kind, or a place in the ring when none is left. */
	void SetPlaces(const AVelbertDirector& Director, FVelbertGroup& Group, const double Spread)
	{
		const FVelbertPosts* const Row = Director.GetForces().Posts.Find(Group.PostList);
		TArray<EVelbertPostFit> Offered;
		if (Row)
		{
			Algo::Transform(Row->Posts, Offered, &FVelbertPost::Fits);
		}
		TArray<EVelbertPostFit> Wanted;
		TArray<int32> Living;
		for (int32 Index = 0; Index < Group.Fighters.Num(); ++Index)
		{
			if (Group.Fighters[Index].Phase != EVelbertFighterPhase::Gone)
			{
				Living.Add(Index);
				Wanted.Add(VelbertEnemyRules::GetFit(Group.Fighters[Index].Kind));
			}
		}
		const TArray<int32> Taken = VelbertEnemyRules::TakePosts(Offered, Wanted);
		for (int32 Entry = 0; Entry < Living.Num(); ++Entry)
		{
			FVelbertFighter& Fighter = Group.Fighters[Living[Entry]];
			if (Taken[Entry] != INDEX_NONE)
			{
				TakePost(Director, Group, Fighter, Living[Entry], Row->Posts[Taken[Entry]]);
				continue;
			}
			TakeRingPlace(Director, Group, Fighter, Living[Entry], Spread);
			UE_CLOG(Row != nullptr, LogVelbert, Display, TEXT("RTS_VELBERT post_missing list=%s unit=%d fits=%s"),
			        *Group.PostList.ToString(), Living[Entry], *UEnum::GetValueAsString(Wanted[Entry]));
		}
	}

	void NoteOrder(const FVelbertGroup& Group, FVelbertFighter& Fighter, const AActor& Unit, const ESkirmishOrderResult Result)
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
		UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT order_refused group=%s unit=%s point=%d reason=%s"),
		       *Group.Name.ToString(), *Unit.GetName(), Fighter.NextPoint, SkirmishUnitOrders::ToString(Result));
	}

	/** @return True when the unit had to leave its dug wall first; the order follows with the next try. */
	bool LeaveWall(AActor& Unit)
	{
		ICommands* const Commands = Cast<ICommands>(&Unit);
		if (not Commands || not VelbertUnits::GetIsDugIn(Unit))
		{
			return false;
		}
		constexpr bool bSetUnitToIdle = true;
		(void)Commands->BreakCover(bSetUnitToIdle);
		return true;
	}

	void OrderToNextPoint(const FVelbertGroup& Group, FVelbertFighter& Fighter, AActor& Unit, const FVelbertFighterNumbers& Numbers)
	{
		if (LeaveWall(Unit))
		{
			return;
		}
		const FVector& Point = Fighter.Way[Fighter.NextPoint];
		if (Group.Job == EVelbertGroupJob::Leave)
		{
			bool bUsedRetreat = false;
			NoteOrder(Group, Fighter, Unit, SkirmishUnitOrders::IssueRetreatHome(Unit, Point, OrderExtent, bUsedRetreat));
			return;
		}
		ESkirmishOrderResult Result = SkirmishUnitOrders::IssueAttackMove(Unit, Point, OrderExtent);
		if (Result == ESkirmishOrderResult::CannotAttack)
		{
			Result = SkirmishUnitOrders::IssueMove(Unit, Point, OrderExtent);
		}
		NoteOrder(Group, Fighter, Unit, Result);
		if (Result == ESkirmishOrderResult::Issued)
		{
			VelbertUnits::BringStragglers(Unit, Point, Numbers.StragglerCm);
		}
		const bool bIsLastPoint = Fighter.NextPoint == Fighter.Way.Num() - 1;
		if (Result == ESkirmishOrderResult::OffNavmesh && not bIsLastPoint)
		{
			++Fighter.NextPoint;
		}
	}

	bool GetHasArrived(const FVelbertFighter& Fighter, AActor& Unit, const FVector& Place, const FVelbertFighterNumbers& Numbers)
	{
		if (Fighter.NextPoint < Fighter.Way.Num() - 1)
		{
			return false;
		}
		const double Distance = FVector::Dist2D(Place, Fighter.Post);
		return Distance <= Numbers.ArriveRadius
			|| (Distance <= Numbers.ArriveRadius * StoppedArriveFactor && VelbertUnits::GetIsIdle(Unit));
	}

	void SetNextPoint(FVelbertFighter& Fighter, const FVector& Place, const FVelbertFighterNumbers& Numbers)
	{
		while (Fighter.NextPoint < Fighter.Way.Num() - 1
			&& FVector::Dist2D(Place, Fighter.Way[Fighter.NextPoint]) <= Numbers.PathPointRadius)
		{
			++Fighter.NextPoint;
			Fighter.bNeedsOrder = true;
			Fighter.UntilOrder = 0.f;
		}
	}

	bool GetIsAttacking(const FVelbertGroup& Group)
	{
		return Group.Job == EVelbertGroupJob::Lie || Group.Job == EVelbertGroupJob::Workshop
			|| Group.Job == EVelbertGroupJob::Headquarters;
	}

	void TakeOffMap(FVelbertFighter& Fighter, AActor& Unit)
	{
		VelbertUnits::Remove(Unit);
		Fighter.Phase = EVelbertFighterPhase::Gone;
	}

	void StartHolding(const FVelbertGroup& Group, FVelbertFighter& Fighter, AActor& Unit)
	{
		Fighter.Phase = EVelbertFighterPhase::Holding;
		Fighter.UntilOrder = 0.f;
		VelbertUnits::SetStance(Unit, GetIsAttacking(Group));
	}

	/** @return False when the unit was stuck for good and is gone. */
	bool WatchForStuck(const FVelbertGroup& Group, FVelbertFighter& Fighter, AActor& Unit, const FVector& Place,
	                   const float Seconds, const FVelbertFighterNumbers& Numbers)
	{
		const double Remaining = VelbertEnemyRules::GetRemaining(Place, Fighter.Way, Fighter.NextPoint);
		const EVelbertStuckAction Action = VelbertEnemyRules::WatchProgress(
			Fighter.Progress, Remaining, Seconds, VelbertUnits::GetIsFighting(Unit), Numbers);
		if (Action == EVelbertStuckAction::None)
		{
			return true;
		}
		// Who goes home is not worth a second try.
		const bool bIsGivenUp = Action == EVelbertStuckAction::Remove || Group.Job == EVelbertGroupJob::Leave;
		UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT stuck group=%s unit=%s action=%s left_m=%.0f at=%s"),
		       *Group.Name.ToString(), *Unit.GetName(), bIsGivenUp ? TEXT("removed") : TEXT("ordered"),
		       Remaining / 100.0, *Place.ToCompactString());
		if (bIsGivenUp)
		{
			TakeOffMap(Fighter, Unit);
			return false;
		}
		Fighter.bNeedsOrder = true;
		Fighter.UntilOrder = 0.f;
		return true;
	}

	void StepMarch(const FVelbertGroup& Group, FVelbertFighter& Fighter, AActor& Unit, const float Seconds,
	               const FVelbertFighterNumbers& Numbers)
	{
		const FVector Place = VelbertUnits::GetMarchPlace(Unit);
		SetNextPoint(Fighter, Place, Numbers);
		const bool bHasArrived = GetHasArrived(Fighter, Unit, Place, Numbers);
		if (Group.Job == EVelbertGroupJob::Leave && (bHasArrived || not VelbertUnits::GetIsSeenByPlayer(Unit)))
		{
			TakeOffMap(Fighter, Unit);
			return;
		}
		if (bHasArrived)
		{
			StartHolding(Group, Fighter, Unit);
			return;
		}
		if (not WatchForStuck(Group, Fighter, Unit, Place, Seconds, Numbers))
		{
			return;
		}
		if (Fighter.UntilOrder > 0.f || not(Fighter.bNeedsOrder || VelbertUnits::GetIsIdle(Unit)))
		{
			return;
		}
		Fighter.UntilOrder = Numbers.OrderSeconds;
		OrderToNextPoint(Group, Fighter, Unit, Numbers);
	}

	/** @brief Remembers the actor when it is nearer than the one before. */
	void KeepNearest(AActor* const Candidate, const FVector& From, AActor*& InOutNearest)
	{
		const bool bIsNearer = VelbertUnits::GetIsLiving(Candidate) && (not InOutNearest
			|| FVector::DistSquared2D(Candidate->GetActorLocation(), From) < FVector::DistSquared2D(InOutNearest->GetActorLocation(), From));
		InOutNearest = bIsNearer ? Candidate : InOutNearest;
	}

	AActor* FindDummy(const AVelbertDirector& Director, const int32 Lie, const FVector& From)
	{
		AActor* Nearest = nullptr;
		const FVelbertLieState& State = Director.GetState().Lies[Lie];
		for (int32 Dummy = 0; Dummy < State.Dummies.Num(); ++Dummy)
		{
			if (State.Dummies[Dummy] == EVelbertDummy::Standing)
			{
				KeepNearest(Director.FindTagged(UVelbertSitesPart::MakeDummyTag(Lie, Dummy)), From, Nearest);
			}
		}
		return Nearest;
	}

	AActor* FindMill(const AVelbertDirector& Director, const FVector& From)
	{
		AActor* Nearest = nullptr;
		const TArray<bool>& Lost = Director.GetState().LostMills;
		for (int32 Mill = 0; Mill < Lost.Num(); ++Mill)
		{
			if (not Lost[Mill])
			{
				KeepNearest(Director.FindTagged(UVelbertSitesPart::MakeTag(TEXT("Mill"), Mill + 1)), From, Nearest);
			}
		}
		return Nearest;
	}

	/** @return What an attacker without an enemy in front of it goes for; null when nothing is left. */
	AActor* FindPrey(const AVelbertDirector& Director, const FVelbertGroup& Group, const FVector& From)
	{
		if (Group.Job == EVelbertGroupJob::Lie)
		{
			return FindDummy(Director, Group.Lie, From);
		}
		AActor* const Mill = Group.Job == EVelbertGroupJob::Workshop ? FindMill(Director, From) : nullptr;
		AActor* const Headquarters = Director.GetPlayerPart()->GetHeadquartersActor();
		return Mill ? Mill : Headquarters;
	}

	/** @return True when a unit of the player stands in the ring of the lie. */
	bool FindPlayerInRing(const AVelbertDirector& Director, const int32 Lie, const FVector& From, FVector& OutPlace)
	{
		const FVelbertRingPlace& Ring = Director.GetSites()->GetRing(Lie);
		double Nearest = TNumericLimits<double>::Max();
		for (const FVector& Unit : Director.GetSites()->GetUnitPlaces(UVelbertSitesPart::HumanPlayer))
		{
			const double Distance = FVector::DistSquared2D(Unit, From);
			if (Distance < Nearest && FVector::DistSquared2D(Unit, Ring.Middle) <= FMath::Square(static_cast<double>(Ring.Radius)))
			{
				Nearest = Distance;
				OutPlace = Unit;
			}
		}
		return Nearest < TNumericLimits<double>::Max();
	}

	/**
	 * @brief Gives an attacker that stands idle its next target: units of the player first, then dummies, mills or the
	 * headquarters. The headquarters may have moved, so everything is looked up with every order.
	 * @return False when there is nothing to attack.
	 */
	bool Attack(const AVelbertDirector& Director, const FVelbertGroup& Group, FVelbertFighter& Fighter, AActor& Unit)
	{
		const FVector From = VelbertUnits::GetMarchPlace(Unit);
		FVector Enemy;
		if (Group.Job == EVelbertGroupJob::Lie && FindPlayerInRing(Director, Group.Lie, From, Enemy))
		{
			NoteOrder(Group, Fighter, Unit, SkirmishUnitOrders::IssueAttackMove(Unit, Enemy, OrderExtent));
			return true;
		}
		AActor* const Prey = FindPrey(Director, Group, From);
		if (not VelbertUnits::GetIsLiving(Prey))
		{
			return false;
		}
		VelbertUnits::ShowToShield(*Prey);
		NoteOrder(Group, Fighter, Unit,
		          SkirmishUnitOrders::IssueAttackOnTarget(Unit, Prey, Prey->GetActorLocation(), OrderExtent));
		return true;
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
	bool GetIsOffFixedPost(const FVelbertFighter& Fighter, const AActor& Unit, const double Distance,
	                       const FVelbertFighterNumbers& Numbers)
	{
		return Fighter.PostYaw.IsSet() && Distance > Numbers.PostLeash && Fighter.ReturnTries < MostPostTries
			&& not VelbertUnits::GetIsFighting(Unit);
	}

	/** @return True when the unit was sent back to its post. */
	bool ReturnToPost(const FVelbertGroup& Group, FVelbertFighter& Fighter, AActor& Unit, const FVelbertFighterNumbers& Numbers)
	{
		const double Distance = FVector::Dist2D(VelbertUnits::GetMarchPlace(Unit), Fighter.Post);
		const bool bIsOffPost = Distance > Numbers.GuardLeash || GetIsOffFixedPost(Fighter, Unit, Distance, Numbers);
		if (Distance <= Numbers.ChaseLeash && not(bIsOffPost && VelbertUnits::GetIsIdle(Unit)))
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
	bool TurnOnPost(FVelbertFighter& Fighter, AActor& Unit, const FVelbertFighterNumbers& Numbers)
	{
		// Soldiers take the facing with the move; their squad itself does not turn.
		const bool bCanTurn = Fighter.PostYaw.IsSet() && VelbertEnemyRules::GetFit(Fighter.Kind) != EVelbertPostFit::Squad;
		ICommands* const Commands = Cast<ICommands>(&Unit);
		if (not bCanTurn || not Commands || Fighter.TurnTries >= MostPostTries || not VelbertUnits::GetIsIdle(Unit)
			|| VelbertUnits::GetIsFighting(Unit))
		{
			return false;
		}
		const double Wanted = Fighter.PostYaw.GetValue();
		if (FMath::Abs(FMath::FindDeltaAngleDegrees(VelbertUnits::GetFacing(Unit), Wanted)) <= Numbers.PostDegrees)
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

	void StepAttack(const AVelbertDirector& Director, const FVelbertGroup& Group, FVelbertFighter& Fighter, AActor& Unit)
	{
		const bool bIsFree = VelbertUnits::GetIsIdle(Unit) && not VelbertUnits::GetIsFighting(Unit);
		if (bIsFree && Attack(Director, Group, Fighter, Unit))
		{
			return;
		}
		if (not bIsFree || Group.Job != EVelbertGroupJob::Lie)
		{
			return;
		}
		// It waits inside the ring when nothing is left to shoot: Shield alone there is what convinces it.
		const FVelbertRingPlace& Ring = Director.GetSites()->GetRing(Group.Lie);
		if (FVector::Dist2D(VelbertUnits::GetMarchPlace(Unit), Ring.Middle) > Ring.Radius)
		{
			NoteOrder(Group, Fighter, Unit, SkirmishUnitOrders::IssueAttackMove(Unit, Fighter.Post, OrderExtent));
		}
	}

	void StepHold(const AVelbertDirector& Director, const FVelbertGroup& Group, FVelbertFighter& Fighter, AActor& Unit,
	              const FVelbertFighterNumbers& Numbers)
	{
		if (Fighter.UntilOrder > 0.f || VelbertUnits::GetIsDugIn(Unit))
		{
			return;
		}
		Fighter.UntilOrder = Numbers.OrderSeconds;
		if (GetIsAttacking(Group))
		{
			StepAttack(Director, Group, Fighter, Unit);
			return;
		}
		if (VelbertUnits::GetIsFighting(Unit))
		{
			Fighter.ReturnTries = 0;
			Fighter.TurnTries = 0;
		}
		if (ReturnToPost(Group, Fighter, Unit, Numbers) || TurnOnPost(Fighter, Unit, Numbers))
		{
			return;
		}
		if (Group.bIsDiggingIn)
		{
			DigIn(Unit);
		}
	}

	void StepFighter(const AVelbertDirector& Director, const FVelbertGroup& Group, FVelbertFighter& Fighter, const float Seconds)
	{
		if (not Fighter.GetIsOnMap())
		{
			return;
		}
		AActor* const Unit = Fighter.Unit.Get();
		if (not VelbertUnits::GetIsLiving(Unit))
		{
			Fighter.Phase = EVelbertFighterPhase::Gone;
			return;
		}
		if (not VelbertUnits::GetIsReady(*Unit))
		{
			return;
		}
		Fighter.UntilOrder -= Seconds;
		const FVelbertFighterNumbers& Numbers = Director.GetTuning().Fighters;
		if (Fighter.Phase == EVelbertFighterPhase::Marching)
		{
			StepMarch(Group, Fighter, *Unit, Seconds, Numbers);
			return;
		}
		StepHold(Director, Group, Fighter, *Unit, Numbers);
	}
}

bool FVelbertGroup::GetIsGone() const
{
	return not Fighters.ContainsByPredicate(
		[](const FVelbertFighter& Fighter) { return Fighter.Phase != EVelbertFighterPhase::Gone; });
}

int32 FVelbertGroup::CountOnMap() const
{
	int32 Count = 0;
	for (const FVelbertFighter& Fighter : Fighters)
	{
		Count += Fighter.GetIsOnMap() ? 1 : 0;
	}
	return Count;
}

int32 FVelbertGroup::CountAll() const
{
	int32 Count = 0;
	for (const FVelbertFighter& Fighter : Fighters)
	{
		Count += Fighter.Phase != EVelbertFighterPhase::Gone ? 1 : 0;
	}
	return Count;
}

void VelbertGroups::Fill(const AVelbertDirector& Director, FVelbertGroup& Group, const TArray<FEnemyPlacementUnit>& Units,
                        const double Spread)
{
	for (const FEnemyPlacementUnit& Unit : Units)
	{
		Group.Fighters.AddDefaulted_GetRef().Kind = Unit;
	}
	VelbertGroupPrivate::SetPlaces(Director, Group, Spread);
	for (FVelbertFighter& Fighter : Group.Fighters)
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

void VelbertGroups::March(const AVelbertDirector& Director, FVelbertGroup& Group, const EVelbertGroupJob Job, const FVector& Place,
                          const double Spread)
{
	Group.Job = Job;
	Group.Place = Place;
	VelbertGroupPrivate::SetPlaces(Director, Group, Spread);
	for (FVelbertFighter& Fighter : Group.Fighters)
	{
		Fighter.Way = {Fighter.Post};
		Fighter.NextPoint = 0;
		Fighter.Progress = FVelbertProgress();
		Fighter.bNeedsOrder = true;
		Fighter.UntilOrder = 0.f;
		if (Fighter.GetIsOnMap())
		{
			Fighter.Phase = EVelbertFighterPhase::Marching;
		}
	}
}

FVector VelbertGroups::GetSpawnPlace(const AVelbertDirector& Director, const FVelbertGroup& Group, const int32 Fighter)
{
	if (Group.bIsThereAlready || Group.Path.IsEmpty())
	{
		return Group.Fighters[Fighter].Post;
	}
	const double Spread = Director.GetTuning().Fighters.RaidSpread;
	return VelbertUnits::FindRoomWithWay(
		Director, Group.Path[0] + VelbertEnemyRules::GetSpread(Fighter, Group.Fighters.Num(), Spread), Group.Path[0]);
}

float VelbertGroups::GetSpawnYaw(const FVelbertGroup& Group, const int32 Fighter)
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

void VelbertGroups::Welcome(FVelbertGroup& Group, FVelbertFighter& Fighter, AActor& Unit)
{
	Fighter.Unit = &Unit;
	VelbertUnits::TakeForMission(Unit);
	VelbertUnits::PutOnWalkableGround(Unit);
	if (Group.bIsThereAlready)
	{
		VelbertGroupPrivate::StartHolding(Group, Fighter, Unit);
		return;
	}
	Fighter.Phase = EVelbertFighterPhase::Marching;
}

void VelbertGroups::Step(const AVelbertDirector& Director, FVelbertGroup& Group, const float Seconds)
{
	for (FVelbertFighter& Fighter : Group.Fighters)
	{
		VelbertGroupPrivate::StepFighter(Director, Group, Fighter, Seconds);
	}
}

void VelbertGroups::Remove(FVelbertGroup& Group)
{
	for (FVelbertFighter& Fighter : Group.Fighters)
	{
		if (AActor* const Unit = Fighter.Unit.Get(); VelbertUnits::GetIsLiving(Unit))
		{
			VelbertUnits::Remove(*Unit);
		}
		Fighter.Phase = EVelbertFighterPhase::Gone;
	}
}
