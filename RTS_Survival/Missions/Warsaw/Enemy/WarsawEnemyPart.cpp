// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WarsawEnemyPart.h"

#include "RTS_Survival/Missions/Warsaw/WarsawEngine.h"

#include "RTS_Survival/Enemy/Skirmish/SkirmishUnitOrders.h"
#include "RTS_Survival/Missions/Warsaw/Data/WarsawData.h"
#include "RTS_Survival/Missions/Warsaw/Director/WarsawDirector.h"
#include "RTS_Survival/Missions/Warsaw/Enemy/WarsawBattery.h"
#include "RTS_Survival/Missions/Warsaw/Enemy/WarsawUnits.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace WarsawEnemyPartPrivate
{
	const FName GatePoint = TEXT("g_gate");
	const FName CourtPoint = TEXT("g_court");
	// Fixed places of the gate garrison once it stands in the courtyard.
	const FName GateInCourtPosts = TEXT("g_gate_court");
	const FName HeadquartersPoint = TEXT("hq");
	// The road of the Praga probe and the late division.
	const FName EastRoad = TEXT("raid_6");
	const FName LateDivisionName = TEXT("late_division");
	constexpr int32 MostSpawnTries = 3;
	// The tactical map takes its last picture of the ground 10 s after the map starts.
	constexpr double MapPictureSeconds = 20.0;
	constexpr double CourtSpreadCm = 1500.0;

	EWarsawPocket GetPocketOf(const EWarsawRaidTarget Target)
	{
		switch (Target)
		{
		case EWarsawRaidTarget::Power: return EWarsawPocket::Power;
		case EWarsawRaidTarget::Brewery: return EWarsawPocket::Brewery;
		case EWarsawRaidTarget::OldTown: return EWarsawPocket::OldTown;
		default: return EWarsawPocket::None;
		}
	}

	EWarsawRaidTarget GetRaidOf(const EWarsawPocket Pocket)
	{
		switch (Pocket)
		{
		case EWarsawPocket::Power: return EWarsawRaidTarget::Power;
		case EWarsawPocket::Brewery: return EWarsawRaidTarget::Brewery;
		default: return EWarsawRaidTarget::OldTown;
		}
	}

	const FWarsawRaidRow* FindRow(const AWarsawDirector& Director, const EWarsawRaidTarget Target)
	{
		return Director.GetRules().GetNumbers().Raids.FindByPredicate(
			[Target](const FWarsawRaidRow& Row) { return Row.Target == Target; });
	}
}

void UWarsawEnemyPart::ApplyCheckpoint(const FWarsawCheckpoint& Checkpoint)
{
	M_DeadPoints.Append(Checkpoint.DeadGarrisons);
}

void UWarsawEnemyPart::Hear(const FWarsawEvent& Event)
{
	// Before the first step the state itself says what must stand on the map.
	if (Event.Type == EWarsawEventType::RaidDeparts)
	{
		constexpr bool bIsThereAlready = false;
		AddRaid(Event.Raid, Event.Number, bIsThereAlready);
		return;
	}
	if (Event.Type == EWarsawEventType::LateDivisionEnters)
	{
		AddLateDivision();
		return;
	}
	if (Event.Type == EWarsawEventType::GateGarrisonToCourt && bM_HasStarted)
	{
		MoveGateGarrisonToCourt();
	}
}

void UWarsawEnemyPart::StepMapPicture()
{
	if (bM_IsMapPictureOver)
	{
		return;
	}
	const UWorld& World = *GetDirector()->GetWorld();
	bM_IsMapPictureOver = World.GetTimeSeconds() >= WarsawEnemyPartPrivate::MapPictureSeconds;
	WarsawUnits::SetInMapPicture(World, bM_IsMapPictureOver);
	if (not bM_IsMapPictureOver)
	{
		WarsawUnits::HideUntilSeen(World);
	}
}

void UWarsawEnemyPart::Step(const float Seconds)
{
	StepMapPicture();
	if (not bM_HasStarted && WarsawUnits::GetIsGroundUnfinished(*this))
	{
		return;
	}
	if (not bM_HasStarted)
	{
		bM_HasStarted = true;
		StartEnemy();
	}
	SpawnSome();
	for (FWarsawGroup& Group : M_Groups)
	{
		WarsawGroups::Step(*GetDirector(), Group, Seconds);
	}
	TellDeaths();
	TellBlocks();
	ForgetGoneGroups();
	M_Battery->Step(*GetDirector());
}

void UWarsawEnemyPart::StartEnemy()
{
	const AWarsawDirector& Director = *GetDirector();
	for (const FWarsawGarrison& Row : Director.GetForces().Garrisons)
	{
		if (not M_DeadPoints.Contains(Row.Point))
		{
			AddGarrison(Row);
		}
	}
	for (const FName Point : {WarsawEnemyPartPrivate::GatePoint, WarsawEnemyPartPrivate::CourtPoint})
	{
		if (M_DeadPoints.Contains(Point) || FindGarrison(Point))
		{
			continue;
		}
		// The way into the Citadel opens with their death, so a missing garrison must not close it for good.
		RTSFunctionLibrary::ReportError(TEXT("Warsaw: no units for garrison ") + Point.ToString() + TEXT("; it counts as dead."));
		TellDeath(Point);
	}
	AddWhatStateKnows();
	M_Battery = NewObject<UWarsawBatteryCrew>(this);
	M_Battery->Begin(Director);
	UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW enemy_start groups=%d units=%d dead_garrisons=%d"),
	       M_Groups.Num(), CountUnits(), M_DeadPoints.Num());
}

void UWarsawEnemyPart::AddGarrison(const FWarsawGarrison& Row)
{
	const AWarsawDirector& Director = *GetDirector();
	const bool bIsInCourt = Row.Point == WarsawEnemyPartPrivate::GatePoint && Director.GetState().bIsGateGarrisonInCourt;
	const FName OwnPlace = Row.StandAt.IsNone() ? Row.Point : Row.StandAt;
	const FName PlaceName = bIsInCourt ? WarsawEnemyPartPrivate::CourtPoint : OwnPlace;
	FVector Place;
	const TArray<FEnemyPlacementUnit> Units = Scale(Row.Units);
	if (Units.IsEmpty() || not Director.TryGetGround(PlaceName, Place))
	{
		return;
	}
	FWarsawGroup& Group = AddGroup(Row.Point, EWarsawGroupJob::Garrison);
	Group.Place = Place;
	const float* const Yaw = Director.GetLayout().Yaws.Find(Row.Point);
	Group.Yaw = Yaw ? *Yaw : 0.f;
	Group.PostList = bIsInCourt ? WarsawEnemyPartPrivate::GateInCourtPosts : Row.Point;
	Group.bIsDiggingIn = Row.bIsDugIn && not bIsInCourt;
	Group.bIsThereAlready = true;
	WarsawGroups::Fill(Director, Group, Units, Row.Radius);
}

void UWarsawEnemyPart::AddWhatStateKnows()
{
	const FWarsawState& State = GetDirector()->GetState();
	for (int32 Index = 0; Index < FWarsawState::PocketCount; ++Index)
	{
		if (not State.Pockets[Index].bIsBlocked)
		{
			continue;
		}
		const EWarsawRaidTarget Target = WarsawEnemyPartPrivate::GetRaidOf(static_cast<EWarsawPocket>(Index));
		const FWarsawRaidRow* const Row = WarsawEnemyPartPrivate::FindRow(*GetDirector(), Target);
		constexpr bool bIsThereAlready = true;
		AddRaid(Target, Row ? Row->Weight : 1, bIsThereAlready);
	}
	if (State.bIsLateDivisionIn)
	{
		AddLateDivision();
	}
}

FWarsawGroup& UWarsawEnemyPart::AddGroup(const FName Name, const EWarsawGroupJob Job)
{
	FWarsawGroup& Group = M_Groups.AddDefaulted_GetRef();
	Group.Id = ++M_LastGroupId;
	Group.Name = Name;
	Group.PostList = Name;
	Group.Job = Job;
	return Group;
}

TArray<FEnemyPlacementUnit> UWarsawEnemyPart::Scale(const TArray<FEnemyPlacementUnit>& Units) const
{
	const AWarsawDirector& Director = *GetDirector();
	return WarsawEnemyRules::ScaleUnits(Units, Director.GetTuning().GetDifficulty(Director.GetDifficulty()).EnemyUnits);
}

FWarsawGroup* UWarsawEnemyPart::FindGarrison(const FName Point)
{
	return M_Groups.FindByPredicate([Point](const FWarsawGroup& Group)
	{
		return Group.Job == EWarsawGroupJob::Garrison && Group.Name == Point;
	});
}

void UWarsawEnemyPart::AddRaid(const EWarsawRaidTarget Target, const int32 Weight, const bool bIsThereAlready)
{
	const AWarsawDirector& Director = *GetDirector();
	const UWarsawForces& Forces = Director.GetForces();
	const FWarsawRaidRow* const Row = WarsawEnemyPartPrivate::FindRow(Director, Target);
	if (Target == EWarsawRaidTarget::Praga)
	{
		const bool bHasPath = Row && not Row->Path.IsNone();
		AddHeadquartersAttack(bHasPath ? Row->Path : WarsawEnemyPartPrivate::EastRoad, Scale(Forces.PragaProbe.Units));
		return;
	}
	const TArray<FVector> Path = Row ? Director.GetGroundPath(Row->Path) : TArray<FVector>();
	const int32 Entry = FMath::Min(Weight, Forces.RaidsByWeight.Num()) - 1;
	const TArray<FEnemyPlacementUnit> Units = Forces.RaidsByWeight.IsValidIndex(Entry)
		? Scale(Forces.RaidsByWeight[Entry].Units) : TArray<FEnemyPlacementUnit>();
	if (Path.IsEmpty() || Units.IsEmpty())
	{
		RTSFunctionLibrary::ReportError(TEXT("Warsaw: a raid does not come, its path or units are missing: ")
			+ UEnum::GetValueAsString(Target));
		return;
	}
	const EWarsawPocket Pocket = WarsawEnemyPartPrivate::GetPocketOf(Target);
	const bool bIsIsland = Pocket == EWarsawPocket::None;
	FWarsawGroup& Group = AddGroup(Row->Path, bIsIsland ? EWarsawGroupJob::Island : EWarsawGroupJob::Block);
	Group.Pocket = Pocket;
	Group.Path = Path;
	Group.Place = Path.Last();
	Group.bIsDiggingIn = not bIsIsland;
	Group.bIsThereAlready = bIsThereAlready;
	WarsawGroups::Fill(Director, Group, Units, Director.GetTuning().Fighters.RaidSpread);
	UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW raid target=%s path=%s units=%d already_there=%d"),
	       *UEnum::GetValueAsString(Target), *Group.Name.ToString(), Units.Num(), bIsThereAlready ? 1 : 0);
}

void UWarsawEnemyPart::AddHeadquartersAttack(const FName PathName, const TArray<FEnemyPlacementUnit>& Units)
{
	const AWarsawDirector& Director = *GetDirector();
	TArray<FVector> Path = Director.GetGroundPath(PathName);
	FVector Headquarters;
	if (Units.IsEmpty() || Path.IsEmpty() || not Director.TryGetGround(WarsawEnemyPartPrivate::HeadquartersPoint, Headquarters))
	{
		RTSFunctionLibrary::ReportError(TEXT("Warsaw: an attack on Praga does not come, units or path are missing: ")
			+ PathName.ToString());
		return;
	}
	Path.Add(Headquarters);
	FWarsawGroup& Group = AddGroup(PathName, EWarsawGroupJob::Headquarters);
	Group.Path = Path;
	Group.Place = Headquarters;
	WarsawGroups::Fill(Director, Group, Units, Director.GetTuning().Fighters.RaidSpread);
	UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW raid target=headquarters path=%s units=%d"), *PathName.ToString(), Units.Num());
}

void UWarsawEnemyPart::AddLateDivision()
{
	if (bM_IsLateDivisionSent)
	{
		return;
	}
	bM_IsLateDivisionSent = true;
	const int32 GroupsBefore = M_Groups.Num();
	AddHeadquartersAttack(WarsawEnemyPartPrivate::EastRoad, Scale(GetDirector()->GetForces().LateDivision.Units));
	if (M_Groups.Num() > GroupsBefore)
	{
		M_Groups.Last().Name = WarsawEnemyPartPrivate::LateDivisionName;
	}
}

void UWarsawEnemyPart::MoveGateGarrisonToCourt()
{
	using namespace WarsawEnemyPartPrivate;
	FWarsawGroup* const Gate = FindGarrison(GatePoint);
	FVector Court;
	if (not Gate || Gate->GetIsGone() || not GetDirector()->TryGetGround(CourtPoint, Court))
	{
		return;
	}
	Gate->bIsDiggingIn = false;
	Gate->PostList = GateInCourtPosts;
	WarsawGroups::March(*GetDirector(), *Gate, Court, CourtSpreadCm);
	UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW gate_garrison_to_court units=%d"), Gate->CountOnMap());
}

int32 UWarsawEnemyPart::CountUnits() const
{
	int32 Count = 0;
	for (const FWarsawGroup& Group : M_Groups)
	{
		for (const FWarsawFighter& Fighter : Group.Fighters)
		{
			Count += Fighter.Phase != EWarsawFighterPhase::Gone ? 1 : 0;
		}
	}
	return Count;
}

void UWarsawEnemyPart::SpawnSome()
{
	const FWarsawFighterNumbers& Numbers = GetDirector()->GetTuning().Fighters;
	int32 OnMap = 0;
	for (const FWarsawGroup& Group : M_Groups)
	{
		OnMap += Group.CountOnMap();
	}
	int32 Left = Numbers.SpawnsPerStep;
	for (FWarsawGroup& Group : M_Groups)
	{
		// A raid can wait for room; garrisons, what a checkpoint puts back and the late division cannot.
		const bool bMustCome = Group.bIsThereAlready || Group.Name == WarsawEnemyPartPrivate::LateDivisionName;
		if (Left <= 0)
		{
			return;
		}
		if (bMustCome || OnMap < Numbers.MostUnits)
		{
			Left -= SpawnOfGroup(Group, Left);
		}
	}
}

int32 UWarsawEnemyPart::SpawnOfGroup(FWarsawGroup& Group, const int32 Most)
{
	int32 Asked = 0;
	for (int32 Index = 0; Index < Group.Fighters.Num() && Asked < Most; ++Index)
	{
		if (Group.Fighters[Index].Phase == EWarsawFighterPhase::Waiting)
		{
			RequestFighter(Group, Index);
			++Asked;
		}
	}
	return Asked;
}

void UWarsawEnemyPart::RequestFighter(FWarsawGroup& Group, const int32 Index)
{
	const AWarsawDirector& Director = *GetDirector();
	FWarsawFighter& Fighter = Group.Fighters[Index];
	// First, because a unit whose class is loaded may answer at once.
	Fighter.Phase = EWarsawFighterPhase::Arriving;
	++Fighter.SpawnTries;
	const TWeakObjectPtr<UWarsawEnemyPart> WeakThis(this);
	WarsawUnits::RequestHarvest(
		Director, *this, Fighter.Kind, WarsawGroups::GetSpawnPlace(Director, Group, Index), WarsawGroups::GetSpawnYaw(Group, Index),
		[WeakThis, GroupId = Group.Id, Index](AActor* const Unit)
		{
			if (WeakThis.IsValid())
			{
				WeakThis->OnFighterArrived(GroupId, Index, Unit);
			}
		});
}

void UWarsawEnemyPart::OnFighterArrived(const int32 GroupId, const int32 Index, AActor* const Unit)
{
	FWarsawGroup* const Group = M_Groups.FindByPredicate([GroupId](const FWarsawGroup& Each) { return Each.Id == GroupId; });
	const bool bIsWanted = Group && Group->Fighters[Index].Phase == EWarsawFighterPhase::Arriving;
	if (not bIsWanted)
	{
		// Its group was removed while it loaded.
		if (IsValid(Unit))
		{
			WarsawUnits::Remove(*Unit);
		}
		return;
	}
	FWarsawFighter& Fighter = Group->Fighters[Index];
	if (IsValid(Unit))
	{
		WarsawGroups::Welcome(*Group, Fighter, *Unit);
		return;
	}
	if (Fighter.SpawnTries < WarsawEnemyPartPrivate::MostSpawnTries)
	{
		Fighter.Phase = EWarsawFighterPhase::Waiting;
		return;
	}
	Fighter.Phase = EWarsawFighterPhase::Gone;
	RTSFunctionLibrary::ReportError(TEXT("Warsaw: a unit of ") + Group->Name.ToString() + TEXT(" could not be made."));
}

FString UWarsawEnemyPart::Describe() const
{
	const TCHAR* const PhaseNames[] = {TEXT("waits"), TEXT("loads"), TEXT("marches"), TEXT("holds"), TEXT("gone")};
	constexpr double CmPerMetre = 100.0;
	FString Text;
	for (const FWarsawGroup& Group : M_Groups)
	{
		Text += FString::Printf(TEXT("\n%s:"), *Group.Name.ToString());
		for (const FWarsawFighter& Fighter : Group.Fighters)
		{
			AActor* const Unit = Fighter.Unit.Get();
			const bool bIsThere = Fighter.GetIsOnMap() && WarsawUnits::GetIsLiving(Unit);
			const double Away = bIsThere
				? FVector::Dist2D(SkirmishUnitOrders::GetUnitLocation(*Unit), Fighter.Post) / CmPerMetre : -1.0;
			Text += FString::Printf(TEXT(" %s %s %.1f"), *GetNameSafe(Unit), PhaseNames[static_cast<int32>(Fighter.Phase)], Away);
			if (bIsThere && Fighter.PostYaw.IsSet())
			{
				Text += FString::Printf(TEXT(" turned %.0f"),
				                        FMath::FindDeltaAngleDegrees<double>(WarsawUnits::GetFacing(*Unit), Fighter.PostYaw.GetValue()));
			}
			Text += TEXT(",");
		}
	}
	return Text;
}

int32 UWarsawEnemyPart::KillRaids(const EWarsawPocket Pocket)
{
	int32 Count = 0;
	for (FWarsawGroup& Group : M_Groups)
	{
		if (Group.Job == EWarsawGroupJob::Block && Group.Pocket == Pocket)
		{
			WarsawGroups::Remove(Group);
			++Count;
		}
	}
	return Count;
}

void UWarsawEnemyPart::BlockNow(const EWarsawPocket Pocket)
{
	constexpr int32 LightRaid = 1;
	constexpr bool bIsThereAlready = true;
	AddRaid(WarsawEnemyPartPrivate::GetRaidOf(Pocket), LightRaid, bIsThereAlready);
}

void UWarsawEnemyPart::KillGarrison(const FName Point)
{
	M_DeadPoints.Add(Point);
	if (FWarsawGroup* const Group = FindGarrison(Point))
	{
		WarsawGroups::Remove(*Group);
		Group->bIsDeathTold = true;
	}
	TellDeath(Point);
}

void UWarsawEnemyPart::TellDeath(const FName Point) const
{
	UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW garrison_dead point=%s"), *Point.ToString());
	if (Point == WarsawEnemyPartPrivate::GatePoint)
	{
		GetDirector()->EditRules().NoteGateGarrisonDead();
	}
	if (Point == WarsawEnemyPartPrivate::CourtPoint)
	{
		GetDirector()->EditRules().NoteCourtGarrisonDead();
	}
}

void UWarsawEnemyPart::TellDeaths()
{
	for (FWarsawGroup& Group : M_Groups)
	{
		const bool bIsNews = Group.Job == EWarsawGroupJob::Garrison && not Group.bIsDeathTold && Group.GetIsGone();
		if (bIsNews)
		{
			Group.bIsDeathTold = true;
			TellDeath(Group.Name);
		}
	}
}

bool UWarsawEnemyPart::GetIsBlocked(const EWarsawPocket Pocket) const
{
	const double Radius = GetDirector()->GetTuning().World.BlockRadius;
	return M_Groups.ContainsByPredicate([Pocket, Radius](const FWarsawGroup& Group)
	{
		if (Group.Job != EWarsawGroupJob::Block || Group.Pocket != Pocket)
		{
			return false;
		}
		// The raid of a checkpoint blocks the road while its units still load.
		return (Group.bIsThereAlready && Group.GetIsComing()) || Group.GetIsAnyoneAtPlace(Radius);
	});
}

void UWarsawEnemyPart::TellBlocks()
{
	for (int32 Index = 0; Index < FWarsawState::PocketCount; ++Index)
	{
		const EWarsawPocket Pocket = static_cast<EWarsawPocket>(Index);
		const FWarsawPocketState& State = GetDirector()->GetState().Pockets[Index];
		const bool bIsBlocked = GetIsBlocked(Pocket);
		if (not State.GetIsAlive() || State.bIsBlocked == bIsBlocked)
		{
			continue;
		}
		GetDirector()->EditRules().SetPocketBlocked(Pocket, bIsBlocked);
		UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW pocket_blocked pocket=%s blocked=%d"),
		       *UEnum::GetValueAsString(Pocket), bIsBlocked ? 1 : 0);
	}
}

void UWarsawEnemyPart::ForgetGoneGroups()
{
	M_Groups.RemoveAll([](const FWarsawGroup& Group)
	{
		return Group.GetIsGone() && (Group.Job != EWarsawGroupJob::Garrison || Group.bIsDeathTold);
	});
}
