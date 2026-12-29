// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WarsawBattlePlayer.h"

#include "RTS_Survival/Missions/Warsaw/WarsawEngine.h"

#include "GameFramework/Character.h"
#include "NavigationData.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishSiteChecks.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishUnitOrders.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Missions/Warsaw/Director/WarsawDirector.h"
#include "RTS_Survival/Missions/Warsaw/Enemy/WarsawUnits.h"
#include "RTS_Survival/Missions/Warsaw/Parts/WarsawPlayerPart.h"
#include "RTS_Survival/Missions/Warsaw/Parts/WarsawSitesPart.h"
#include "RTS_Survival/Missions/Warsaw/Poles/WarsawPolesPart.h"
#include "RTS_Survival/Missions/Warsaw/Tests/WarsawBattleUnits.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace WarsawBattlePlayerPrivate
{
	constexpr int32 HarvestPlayer = 2;
	constexpr double StepSeconds = 1.5;
	constexpr double TellSeconds = 10.0;
	constexpr double RepeatOrderSeconds = 9.0;
	constexpr double GuardCm = 7000.0;
	// A person starts to shoot at what comes into sight; further away than this the group goes on.
	constexpr double EngageCm = 12000.0;
	constexpr double InfantryEngageCm = 4500.0;
	constexpr double MarchStepCm = 2500.0;
	// Near the goal a smaller step, so that the howitzer sees a gun before the tanks stand in front of it.
	constexpr double NearStepCm = 1200.0;
	constexpr double NearGoalCm = 13000.0;
	constexpr double DropBackCm = 6000.0;
	constexpr double DropBackSeconds = 25.0;
	constexpr double WaitForGroupSeconds = 300.0;
	constexpr float WaitsBelowFrontShare = 0.5f;
	// Guns reach 40 m. Closer than this the tanks are in the fight already.
	constexpr double HowitzerFromCm = 3800.0;
	constexpr double HowitzerSeconds = 40.0;
	// Long enough to drive up to a target; then somebody should have hit it.
	constexpr double GiveUpSeconds = 45.0;
	constexpr double GivenUpSeconds = 60.0;
	// After a target was given up the group only goes on.
	constexpr double OnwardSeconds = 20.0;
	constexpr double WayByLine = 1.5;
	constexpr double WayMoreCm = 1000.0;
	constexpr double WayKnownSeconds = 8.0;
	constexpr int32 SearchesPerStep = 4;
	// Whoever stands this near to the goal belongs to it.
	constexpr double AtGoalCm = 3500.0;
	constexpr double PassesWallCm = 6000.0;
	// Standing vehicles cut a hole into the navigation, so the nearest free ground beside them counts.
	const FVector BesideUnit(1000.0, 1000.0, 500.0);
	constexpr double TogetherCm = 4500.0;
	constexpr double WaitForStragglersSeconds = 20.0;
	constexpr double InfantryBehindCm = 2000.0;
	constexpr double GunsBehindCm = 4500.0;
	constexpr double BesideCm = 700.0;
	constexpr double SameGoalCm = 800.0;
	constexpr double ReachedCm = 1200.0;
	constexpr double ProjectCm = 2000.0;
	constexpr float HurtShare = 0.35f;
	constexpr float ReserveComesAtFrontShare = 0.5f;

	// A vehicle is shot at before a soldier who is this much nearer.
	constexpr double VehicleFirstCm = 2000.0;

	double GetNearestDistance(const TArray<AActor*>& Units, const FVector& Place)
	{
		double Nearest = TNumericLimits<double>::Max();
		for (AActor* const Unit : Units)
		{
			Nearest = FMath::Min(Nearest, FVector::Dist2D(SkirmishUnitOrders::GetUnitLocation(*Unit), Place));
		}
		return Nearest;
	}

	FVector GetNearestPlace(const TArray<AActor*>& Units, const FVector& Place)
	{
		FVector Nearest = Place;
		double Least = TNumericLimits<double>::Max();
		for (AActor* const Unit : Units)
		{
			const FVector Here = SkirmishUnitOrders::GetUnitLocation(*Unit);
			if (FVector::Dist2D(Here, Place) < Least)
			{
				Least = FVector::Dist2D(Here, Place);
				Nearest = Here;
			}
		}
		return Nearest;
	}

	/** @return The length of the whole way for a tank, or a negative number when no way leads there. */
	double GetWayCm(UWorld& World, const FVector& From, const FVector& To)
	{
		const UNavigationSystemV1* const Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
		const ANavigationData* const NavData = SkirmishSiteChecks::FindAttackNavData(World);
		constexpr double NoWay = -1.0;
		FNavLocation Start;
		FNavLocation End;
		if (not IsValid(Navigation) || not IsValid(NavData) || not Navigation->ProjectPointToNavigation(From, Start, BesideUnit, NavData)
			|| not Navigation->ProjectPointToNavigation(To, End, BesideUnit, NavData))
		{
			return NoWay;
		}
		bool bIsPartial = true;
		const TArray<FVector> Points = SkirmishSiteChecks::FindStagedPath(World, NavData, Start.Location, End.Location, bIsPartial);
		if (bIsPartial || Points.IsEmpty())
		{
			return NoWay;
		}
		double Length = 0.0;
		for (int32 Index = 1; Index < Points.Num(); ++Index)
		{
			Length += FVector::Dist2D(Points[Index - 1], Points[Index]);
		}
		return Length;
	}

	bool GetIsGun(const AActor& Unit)
	{
		return Unit.GetName().Contains(TEXT("Wespe")) || Unit.GetName().Contains(TEXT("Hummel"));
	}
}

FString FWarsawBattlePlayer::Start(AWarsawDirector& Director, const TArray<FString>& Words)
{
	using namespace WarsawBattlePlayerPrivate;
	*this = FWarsawBattlePlayer();
	FVector Ground;
	for (int32 Index = 1; Index < Words.Num(); ++Index)
	{
		if (FParse::Value(*Words[Index], TEXT("Groups="), M_GroupsToCome))
		{
			continue;
		}
		if (not Director.TryGetGround(FName(*Words[Index]), Ground))
		{
			return TEXT("No such layout point: ") + Words[Index];
		}
		M_Goals.Add(FName(*Words[Index]));
	}
	const UGameUnitManager* const Manager = FRTS_Statics::GetGameUnitManager(&Director);
	const AActor* const Base = Director.GetPlayerPart()->GetHeadquartersActor();
	if (not IsValid(Manager) || not IsValid(Base))
	{
		return TEXT("No army or no headquarters");
	}
	for (AActor* const Unit : SkirmishUnitOrders::GetCombatUnitsOfPlayer(*Manager, UWarsawSitesPart::HumanPlayer))
	{
		if (FVector::Dist2D(SkirmishUnitOrders::GetUnitLocation(*Unit), Base->GetActorLocation()) < GuardCm)
		{
			M_Guard.Add(Unit);
		}
	}
	const TArray<AActor*> Units = FindNewUnits(Director);
	for (AActor* const Unit : Units)
	{
		AddFighter(*Unit, false);
	}
	M_Rally = GetCentre(Units);
	KeepReserve();
	return FString::Printf(TEXT("%d units attack, %d of them wait in reserve, %d groups follow"), M_Fighters.Num(),
	                       M_Fighters.Num() - M_FrontAtStart, M_GroupsToCome);
}

FString FWarsawBattlePlayer::Join(AWarsawDirector& Director)
{
	const TArray<AActor*> Units = FindNewUnits(Director);
	for (AActor* const Unit : Units)
	{
		AddFighter(*Unit, true);
	}
	M_GroupsToCome = FMath::Max(0, M_GroupsToCome - 1);
	return FString::Printf(TEXT("%d units follow"), Units.Num());
}

TArray<AActor*> FWarsawBattlePlayer::FindNewUnits(const AWarsawDirector& Director) const
{
	const UGameUnitManager* const Manager = FRTS_Statics::GetGameUnitManager(&Director);
	TArray<AActor*> Units = IsValid(Manager)
		? SkirmishUnitOrders::GetCombatUnitsOfPlayer(*Manager, UWarsawSitesPart::HumanPlayer) : TArray<AActor*>();
	Units.RemoveAll([this, &Director](AActor* const Unit)
	{
		const bool bIsKnown = M_Fighters.ContainsByPredicate([Unit](const FFighter& Fighter) { return Fighter.Unit == Unit; });
		return bIsKnown || M_Guard.Contains(Unit) || Director.GetPoles()->GetIsPole(Unit);
	});
	return Units;
}

void FWarsawBattlePlayer::AddFighter(AActor& Unit, const bool bIsComing)
{
	FFighter& Fighter = M_Fighters.AddDefaulted_GetRef();
	Fighter.Unit = &Unit;
	Fighter.Role = Unit.IsA<ASquadController>() ? ERole::Infantry
		: WarsawBattlePlayerPrivate::GetIsGun(Unit) ? ERole::Gun : ERole::Tank;
	Fighter.bIsComing = bIsComing;
}

int32 FWarsawBattlePlayer::CountFront() const
{
	return M_Fighters.FilterByPredicate([](const FFighter& Fighter)
	{
		return not Fighter.bIsReserve && not Fighter.bIsComing;
	}).Num();
}

void FWarsawBattlePlayer::LeadComers()
{
	using namespace WarsawBattlePlayerPrivate;
	const TArray<AActor*> Leaders = GetLeaders();
	const bool bIsAtRally = Leaders.IsEmpty() || M_WaitsForGroupSince >= 0.0;
	const FVector Goal = bIsAtRally ? M_Rally : GetCentre(Leaders);
	for (FFighter& Fighter : M_Fighters)
	{
		if (not Fighter.bIsComing)
		{
			continue;
		}
		if (FVector::Dist2D(SkirmishUnitOrders::GetUnitLocation(*Fighter.Unit), Goal) > TogetherCm)
		{
			OrderMove(Fighter, Goal, not bM_PassesWall);
			continue;
		}
		Fighter.bIsComing = false;
		UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW fight joined %s front=%d"), *Fighter.Unit->GetName(), CountFront());
	}
}

bool FWarsawBattlePlayer::GetIsHoldingOff(const AWarsawDirector& Director)
{
	using namespace WarsawBattlePlayerPrivate;
	const bool bIsAnyComing = M_GroupsToCome > 0
		|| M_Fighters.ContainsByPredicate([](const FFighter& Fighter) { return Fighter.bIsComing; });
	const bool bIsWeak = CountFront() <= M_FrontAtStart * WaitsBelowFrontShare;
	// Whoever is through the gate stays in.
	if (bIsWeak && bIsAnyComing && not Director.GetState().bIsBreached)
	{
		if (M_WaitsForGroupSince < 0.0)
		{
			M_WaitsForGroupSince = M_Now;
			UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW fight waits for the next group, front=%d of %d"), CountFront(), M_FrontAtStart);
		}
		if (M_Now - M_WaitsForGroupSince < WaitForGroupSeconds)
		{
			return true;
		}
	}
	if (M_WaitsForGroupSince >= 0.0)
	{
		M_WaitsForGroupSince = -1.0;
		M_FrontAtStart = CountFront();
		UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW fight goes on, front=%d"), M_FrontAtStart);
	}
	// The vault burns: nobody falls back as a whole any more, only the hurt tanks do.
	return not Director.GetState().bIsBreached && M_Now < M_BackUntil;
}

void FWarsawBattlePlayer::DropBack(const AWarsawDirector& Director, const FVector& Centre)
{
	using namespace WarsawBattlePlayerPrivate;
	constexpr bool bIsFighting = false;
	const bool bIsWaiting = M_WaitsForGroupSince >= 0.0;
	Tell(bIsWaiting ? TEXT("waits") : TEXT("drops_back"), Centre, TEXT("-"));
	if (not bIsWaiting && M_BackPlace.IsZero())
	{
		M_BackPlace = GetStep(Director, Centre, M_Rally, DropBackCm);
	}
	int32 Column = 0;
	for (FFighter& Fighter : M_Fighters)
	{
		if (Fighter.bIsReserve || Fighter.bIsHurt || Fighter.bIsComing)
		{
			continue;
		}
		++Column;
		const double Side = (Column % 2 == 0 ? 1.0 : -1.0) * (Column / 2) * BesideCm;
		OrderMove(Fighter, (bIsWaiting ? M_Rally : M_BackPlace) + FVector(0.0, Side, 0.0), bIsFighting);
	}
}

bool FWarsawBattlePlayer::GetIsForHowitzer(AActor& Target, const double Distance)
{
	using namespace WarsawBattlePlayerPrivate;
	const bool bHasGun = M_Fighters.ContainsByPredicate([](const FFighter& Fighter)
	{
		return Fighter.Role == ERole::Gun && not Fighter.bIsComing && not Fighter.bIsHurt;
	});
	if (not bHasGun || Target.IsA<ACharacter>() || Distance < HowitzerFromCm)
	{
		return false;
	}
	return M_Now - M_Shelled.FindOrAdd(&Target, M_Now) < HowitzerSeconds;
}

void FWarsawBattlePlayer::Shell(AActor& Target, const FVector& Centre)
{
	using namespace WarsawBattlePlayerPrivate;
	const FVector Behind = (Centre - Target.GetActorLocation()).GetSafeNormal2D() * InfantryBehindCm;
	for (FFighter& Fighter : M_Fighters)
	{
		if (Fighter.bIsReserve || Fighter.bIsHurt || Fighter.bIsComing)
		{
			continue;
		}
		if (Fighter.Role == ERole::Gun)
		{
			OrderAttack(Fighter, Target);
			continue;
		}
		OrderMove(Fighter, Fighter.Role == ERole::Tank ? SkirmishUnitOrders::GetUnitLocation(*Fighter.Unit) : Centre + Behind);
	}
}

void FWarsawBattlePlayer::KeepReserve()
{
	// One tank and one squad stay back, when there are enough of them.
	constexpr int32 LeastOfRole = 4;
	for (const ERole Role : {ERole::Tank, ERole::Infantry})
	{
		const auto GetHasRole = [Role](const FFighter& Fighter) { return Fighter.Role == Role; };
		const int32 Last = M_Fighters.FindLastByPredicate(GetHasRole);
		if (M_Fighters.FilterByPredicate(GetHasRole).Num() >= LeastOfRole)
		{
			M_Fighters[Last].bIsReserve = true;
		}
	}
	M_FrontAtStart = M_Fighters.FilterByPredicate([](const FFighter& Fighter) { return not Fighter.bIsReserve; }).Num();
}

void FWarsawBattlePlayer::Step(AWarsawDirector& Director)
{
	using namespace WarsawBattlePlayerPrivate;
	M_Now = Director.GetWorld()->GetTimeSeconds();
	if (M_Goals.IsEmpty() || M_Now < M_NextStepAt)
	{
		return;
	}
	M_NextStepAt = M_Now + StepSeconds;
	DropDead();
	MayBringReserve(Director);
	SendHurtBack();
	LeadComers();
	const TArray<AActor*> Leaders = GetLeaders();
	if (Leaders.IsEmpty())
	{
		return;
	}
	const FVector Centre = GetCentre(Leaders);
	if (GetIsHoldingOff(Director))
	{
		DropBack(Director, Centre);
		return;
	}
	M_BackPlace = FVector::ZeroVector;
	double Distance = 0.0;
	AActor* const Found = FindTarget(Director, Leaders, Distance);
	bM_PassesWall = bM_PassesWall || M_Now < M_OnwardUntil;
	AActor* const Target = M_Now < M_OnwardUntil ? nullptr : Found;
	if (IsValid(Target) && GetIsForHowitzer(*Target, Distance))
	{
		Tell(TEXT("shells"), Centre, Target->GetName());
		Shell(*Target, Centre);
		return;
	}
	if (IsValid(Target))
	{
		Tell(TEXT("shoots"), Centre, Target->GetName());
		Shoot(*Target, Distance, Centre);
		MayGiveUp(*Target);
		return;
	}
	Advance(Director, Centre);
}

void FWarsawBattlePlayer::DropDead()
{
	M_Fighters.RemoveAll([](const FFighter& Fighter) { return not WarsawUnits::GetIsLiving(Fighter.Unit.Get()); });
}

void FWarsawBattlePlayer::SendHurtBack()
{
	using namespace WarsawBattlePlayerPrivate;
	const bool bHasOthers = M_Fighters.ContainsByPredicate([](const FFighter& Fighter)
	{
		return not Fighter.bIsHurt && not Fighter.bIsReserve && not Fighter.bIsComing && Fighter.Role != ERole::Gun;
	});
	for (FFighter& Fighter : M_Fighters)
	{
		const UHealthComponent* const Health = Fighter.Unit->FindComponentByClass<UHealthComponent>();
		if (Fighter.Role != ERole::Tank || not IsValid(Health))
		{
			continue;
		}
		// With nobody else left the hurt tanks fight on.
		const bool bWasHurt = Fighter.bIsHurt;
		Fighter.bIsHurt = bHasOthers && Health->GetHealthPercentage() < HurtShare;
		if (Fighter.bIsHurt && not bWasHurt)
		{
			(void)SkirmishUnitOrders::IssueMove(*Fighter.Unit, M_Rally, ProjectCm);
			M_BackUntil = Fighter.bHasCalledBack ? M_BackUntil : M_Now + DropBackSeconds;
			Fighter.bHasCalledBack = true;
			UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW fight hurt %s drops back"), *Fighter.Unit->GetName());
		}
	}
}

void FWarsawBattlePlayer::MayBringReserve(const AWarsawDirector& Director)
{
	using namespace WarsawBattlePlayerPrivate;
	const int32 Front = CountFront();
	const bool bHasReserve = M_Fighters.ContainsByPredicate([](const FFighter& Fighter) { return Fighter.bIsReserve; });
	const FWarsawState& State = Director.GetState();
	const bool bIsWayOpen = State.bIsGateGarrisonDead || State.bIsBreached;
	if (not bHasReserve || (not bIsWayOpen && Front > M_FrontAtStart * ReserveComesAtFrontShare))
	{
		return;
	}
	for (FFighter& Fighter : M_Fighters)
	{
		Fighter.bIsReserve = false;
	}
	UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW fight reserve comes, front=%d of %d"), Front, M_FrontAtStart);
}

TArray<AActor*> FWarsawBattlePlayer::GetLeaders() const
{
	for (const ERole Role : {ERole::Tank, ERole::Infantry, ERole::Gun})
	{
		TArray<AActor*> Leaders;
		for (const FFighter& Fighter : M_Fighters)
		{
			if (Fighter.Role == Role && not Fighter.bIsReserve && not Fighter.bIsHurt && not Fighter.bIsComing)
			{
				Leaders.Add(Fighter.Unit.Get());
			}
		}
		if (not Leaders.IsEmpty())
		{
			return Leaders;
		}
	}
	return {};
}

FVector FWarsawBattlePlayer::GetCentre(const TArray<AActor*>& Units)
{
	FVector Sum = FVector::ZeroVector;
	for (AActor* const Unit : Units)
	{
		Sum += SkirmishUnitOrders::GetUnitLocation(*Unit);
	}
	return Units.IsEmpty() ? Sum : Sum / Units.Num();
}

AActor* FWarsawBattlePlayer::FindTarget(const AWarsawDirector& Director, const TArray<AActor*>& Leaders, double& OutDistance)
{
	using namespace WarsawBattlePlayerPrivate;
	const UGameUnitManager* const Manager = FRTS_Statics::GetGameUnitManager(&Director);
	bM_PassesWall = false;
	M_SearchesLeft = SearchesPerStep;
	if (not IsValid(Manager))
	{
		return nullptr;
	}
	TArray<FWarsawBody> Enemies = WarsawBattleUnits::GetBodies(*Manager, HarvestPlayer);
	Enemies.RemoveAll([&Leaders](const FWarsawBody& Enemy)
	{
		return Enemy.Body->IsHidden() || GetNearestDistance(Leaders, Enemy.Place) >= EngageCm;
	});
	const auto GetWorth = [&Leaders](const FWarsawBody& Enemy)
	{
		return GetNearestDistance(Leaders, Enemy.Place) - (Enemy.bIsVehicle ? VehicleFirstCm : 0.0);
	};
	Enemies.Sort([&GetWorth](const FWarsawBody& First, const FWarsawBody& Second) { return GetWorth(First) < GetWorth(Second); });
	for (const FWarsawBody& Enemy : Enemies)
	{
		const double Distance = GetNearestDistance(Leaders, Enemy.Place);
		const bool bIsGivenUp = M_GivenUpUntil.FindRef(Enemy.Name) > M_Now;
		if (not bIsGivenUp && GetIsWithinReach(Director, Enemy, GetNearestPlace(Leaders, Enemy.Place)))
		{
			OutDistance = Distance;
			M_TargetName = Enemy.Name;
			return Enemy.Body;
		}
		bM_PassesWall = bM_PassesWall || Distance < PassesWallCm;
	}
	return nullptr;
}

bool FWarsawBattlePlayer::GetIsWithinReach(const AWarsawDirector& Director, const FWarsawBody& Enemy, const FVector& From)
{
	using namespace WarsawBattlePlayerPrivate;
	FVector Goal;
	if (Director.TryGetGround(M_Goals[0], Goal) && FVector::Dist2D(Enemy.Place, Goal) < AtGoalCm)
	{
		return true;
	}
	const FWay* const Known = M_Ways.Find(Enemy.Name);
	const bool bIsNew = Known == nullptr;
	const bool bWasShort = Known != nullptr && Known->bIsShort;
	if ((not bIsNew && Known->KnownUntil > M_Now) || M_SearchesLeft <= 0)
	{
		return bWasShort;
	}
	--M_SearchesLeft;
	const double Line = FVector::Dist2D(From, Enemy.Place);
	const double Way = GetWayCm(*Director.GetWorld(), From, Enemy.Place);
	const bool bIsShort = Way >= 0.0 && Way <= Line * WayByLine + WayMoreCm;
	M_Ways.Add(Enemy.Name, {bIsShort, M_Now + WayKnownSeconds});
	if (bIsNew || bIsShort != bWasShort)
	{
		constexpr double CmPerMetre = 100.0;
		UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW fight %s %s line=%.0f way=%.0f at=(%.0f, %.0f)"), bIsShort ? TEXT("may_fight") : TEXT("skips"),
		       *Enemy.Name, Line / CmPerMetre, Way / CmPerMetre, Enemy.Place.X / CmPerMetre, Enemy.Place.Y / CmPerMetre);
	}
	return bIsShort;
}

void FWarsawBattlePlayer::MayGiveUp(AActor& Target)
{
	using namespace WarsawBattlePlayerPrivate;
	const UHealthComponent* const Health = Target.FindComponentByClass<UHealthComponent>();
	const float Now = IsValid(Health) ? Health->GetHealthPercentage() : 0.0f;
	if (M_Target != &Target || Now < M_TargetHealth)
	{
		M_Target = &Target;
		M_TargetHealth = Now;
		M_TargetHurtAt = M_Now;
		return;
	}
	if (M_Now - M_TargetHurtAt < GiveUpSeconds)
	{
		return;
	}
	M_GivenUpUntil.Add(M_TargetName, M_Now + GivenUpSeconds);
	M_OnwardUntil = M_Now + OnwardSeconds;
	M_Target = nullptr;
	UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW fight gives up on %s of %s"), *Target.GetName(), *M_TargetName);
}

void FWarsawBattlePlayer::Shoot(AActor& Target, const double Distance, const FVector& Centre)
{
	using namespace WarsawBattlePlayerPrivate;
	M_WaitsSince = -1.0;
	const FVector Behind = (Centre - Target.GetActorLocation()).GetSafeNormal2D() * InfantryBehindCm;
	const bool bHasTanks = M_Fighters.ContainsByPredicate([](const FFighter& Fighter)
	{
		return Fighter.Role == ERole::Tank && not Fighter.bIsReserve && not Fighter.bIsHurt;
	});
	// Vehicles and guns are for the tanks; the squads only join against soldiers who are near.
	const bool bIsForInfantry = Distance <= InfantryEngageCm && (Target.IsA<ACharacter>() || not bHasTanks);
	for (FFighter& Fighter : M_Fighters)
	{
		if (Fighter.bIsReserve || Fighter.bIsHurt || Fighter.bIsComing)
		{
			continue;
		}
		if (Fighter.Role == ERole::Infantry && not bIsForInfantry)
		{
			OrderMove(Fighter, Centre + Behind);
			continue;
		}
		OrderAttack(Fighter, Target);
	}
}

void FWarsawBattlePlayer::Advance(const AWarsawDirector& Director, const FVector& Centre)
{
	using namespace WarsawBattlePlayerPrivate;
	FVector Goal;
	if (not Director.TryGetGround(M_Goals[0], Goal))
	{
		return;
	}
	if (FVector::Dist2D(Centre, Goal) < ReachedCm && M_Goals.Num() > 1)
	{
		M_Goals.RemoveAt(0);
		return;
	}
	const bool bIsTogether = GetIsTogether(Centre);
	M_WaitsSince = bIsTogether ? -1.0 : M_WaitsSince < 0.0 ? M_Now : M_WaitsSince;
	const bool bGoesOn = bIsTogether || M_Now - M_WaitsSince > WaitForStragglersSeconds;
	const double StepCm = FVector::Dist2D(Centre, Goal) < NearGoalCm ? NearStepCm : MarchStepCm;
	const FVector Next = bGoesOn ? GetStep(Director, Centre, Goal, StepCm) : Centre;
	const FVector Ahead = (Next - Centre).GetSafeNormal2D();
	const FVector Beside(-Ahead.Y, Ahead.X, 0.0);
	Tell(bGoesOn ? TEXT("advances") : TEXT("gathers"), Centre, M_Goals[0].ToString());
	int32 Column = 0;
	for (FFighter& Fighter : M_Fighters)
	{
		if (Fighter.bIsReserve || Fighter.bIsHurt || Fighter.bIsComing)
		{
			continue;
		}
		// 0, 1, -1, 2, -2 ... places beside the way.
		++Column;
		const double Side = (Column % 2 == 0 ? 1.0 : -1.0) * (Column / 2) * BesideCm;
		const double Behind = Fighter.Role == ERole::Tank ? 0.0 : Fighter.Role == ERole::Gun ? GunsBehindCm : InfantryBehindCm;
		OrderMove(Fighter, Next - Ahead * Behind + Beside * Side, not bM_PassesWall);
	}
}

bool FWarsawBattlePlayer::GetIsTogether(const FVector& Centre) const
{
	using namespace WarsawBattlePlayerPrivate;
	return not M_Fighters.ContainsByPredicate([&Centre](const FFighter& Fighter)
	{
		const bool bCounts = not Fighter.bIsReserve && not Fighter.bIsHurt && not Fighter.bIsComing && Fighter.Role != ERole::Gun;
		return bCounts && FVector::Dist2D(SkirmishUnitOrders::GetUnitLocation(*Fighter.Unit), Centre) > TogetherCm;
	});
}

FVector FWarsawBattlePlayer::GetStep(const AWarsawDirector& Director, const FVector& Centre, const FVector& Goal, const double StepCm)
{
	const UNavigationPath* const Way = UNavigationSystemV1::FindPathToLocationSynchronously(Director.GetWorld(), Centre, Goal);
	if (not IsValid(Way) || Way->PathPoints.Num() < 2)
	{
		return Centre + (Goal - Centre).GetClampedToMaxSize2D(StepCm);
	}
	double Left = StepCm;
	for (int32 Index = 1; Index < Way->PathPoints.Num(); ++Index)
	{
		const FVector Leg = Way->PathPoints[Index] - Way->PathPoints[Index - 1];
		if (Leg.Size2D() >= Left)
		{
			return Way->PathPoints[Index - 1] + Leg.GetSafeNormal2D() * Left;
		}
		Left -= Leg.Size2D();
	}
	return Way->PathPoints.Last();
}

void FWarsawBattlePlayer::OrderAttack(FFighter& Fighter, AActor& Target)
{
	using namespace WarsawBattlePlayerPrivate;
	if (Fighter.Target == &Target && M_Now - Fighter.OrderedAt < RepeatOrderSeconds)
	{
		return;
	}
	Fighter.Target = &Target;
	Fighter.Goal = FVector::ZeroVector;
	Fighter.OrderedAt = M_Now;
	(void)SkirmishUnitOrders::IssueAttackOnTarget(*Fighter.Unit, &Target, Target.GetActorLocation(), ProjectCm);
}

void FWarsawBattlePlayer::OrderMove(FFighter& Fighter, const FVector& Goal, const bool bIsFighting)
{
	using namespace WarsawBattlePlayerPrivate;
	const bool bIsSame = not Fighter.Target.IsValid() && Fighter.bStopsToShoot == bIsFighting
		&& FVector::Dist2D(Fighter.Goal, Goal) < SameGoalCm;
	if (bIsSame && M_Now - Fighter.OrderedAt < RepeatOrderSeconds)
	{
		return;
	}
	Fighter.Target = nullptr;
	Fighter.Goal = Goal;
	Fighter.OrderedAt = M_Now;
	Fighter.bStopsToShoot = bIsFighting;
	if (not bIsFighting)
	{
		(void)SkirmishUnitOrders::IssueMove(*Fighter.Unit, Goal, ProjectCm);
		return;
	}
	(void)SkirmishUnitOrders::IssueAttackMove(*Fighter.Unit, Goal, ProjectCm);
}

void FWarsawBattlePlayer::Tell(const TCHAR* const Deed, const FVector& Centre, const FString& What)
{
	using namespace WarsawBattlePlayerPrivate;
	if (M_Now < M_NextTellAt)
	{
		return;
	}
	M_NextTellAt = M_Now + TellSeconds;
	constexpr double CmPerMetre = 100.0;
	UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW fight %s at=(%.0f, %.0f) what=%s left=%d"), Deed, Centre.X / CmPerMetre,
	       Centre.Y / CmPerMetre, *What, M_Fighters.Num());
}
