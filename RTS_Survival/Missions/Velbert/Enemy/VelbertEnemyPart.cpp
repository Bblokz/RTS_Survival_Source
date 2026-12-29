// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertEnemyPart.h"

#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"

#include "RTS_Survival/Enemy/Skirmish/SkirmishUnitOrders.h"
#include "RTS_Survival/Missions/Velbert/Data/VelbertData.h"
#include "RTS_Survival/Missions/Velbert/Director/VelbertDirector.h"
#include "RTS_Survival/Missions/Velbert/Enemy/VelbertUnits.h"
#include "RTS_Survival/Missions/Velbert/Parts/VelbertPlayerPart.h"
#include "RTS_Survival/Missions/Velbert/Parts/VelbertSitesPart.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/Camera/CameraPawn.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace VelbertEnemyPartPrivate
{
	const FName WorkshopPoint = TEXT("workshop");
	const FName HeadquartersPoint = TEXT("hq");
	// The two roads of the division: over the north road and lie 1, and the long one over lie 2 and the high road.
	const FName WorkshopRoad = TEXT("division_1");
	const FName HeadquartersRoad = TEXT("division_2");
	const FName ColumnRoad = TEXT("column");
	constexpr int32 MostSpawnTries = 3;
	// The tactical map takes its last picture of the ground 10 s after the map starts.
	constexpr double MapPictureSeconds = 20.0;
	// Only to guess how far a division has come that a checkpoint finds under way.
	constexpr double MarchCms = 500.0;
	// Nearer to its target no unit appears.
	constexpr double LeastLeftCm = 15000.0;

	/** @return attack_1 to attack_3. */
	FName GetAttackRoad(const int32 Lie)
	{
		return FName(*FString::Printf(TEXT("attack_%d"), Lie + 1));
	}
}

void UVelbertEnemyPart::ApplyCheckpoint(const FVelbertCheckpoint& Checkpoint)
{
	M_DeadPoints.Append(Checkpoint.DeadGarrisons);
}

void UVelbertEnemyPart::Hear(const FVelbertEvent& Event)
{
	switch (Event.Type)
	{
	case EVelbertEventType::AttackDeparts:
		SendAttack(FVelbertState::GetLieOfPlace(Event.Place), Event.Number);
		return;
	case EVelbertEventType::LieFallen:
		MoveOn(FVelbertState::GetLieOfPlace(Event.Place));
		return;
	case EVelbertEventType::WorkshopSafe:
	case EVelbertEventType::Won:
		EndAttacks();
		return;
	case EVelbertEventType::Lost:
		// Who is there may stay; the player watches Shield take the valley.
		bM_AreAttacksOver = true;
		return;
	default:
		return;
	}
}

void UVelbertEnemyPart::StepMapPicture()
{
	if (bM_IsMapPictureOver)
	{
		return;
	}
	const UWorld& World = *GetDirector()->GetWorld();
	bM_IsMapPictureOver = World.GetTimeSeconds() >= VelbertEnemyPartPrivate::MapPictureSeconds;
	VelbertUnits::SetInMapPicture(World, bM_IsMapPictureOver);
	if (not bM_IsMapPictureOver)
	{
		VelbertUnits::HideUntilSeen(World);
	}
}

void UVelbertEnemyPart::Step(const float Seconds)
{
	StepMapPicture();
	if (not bM_HasStarted && VelbertUnits::GetIsGroundUnfinished(*this))
	{
		return;
	}
	if (not bM_HasStarted)
	{
		bM_HasStarted = true;
		StartEnemy();
	}
	StepDivision();
	StepWaitingAttacks(Seconds);
	SpawnSome();
	for (FVelbertGroup& Group : M_Groups)
	{
		VelbertGroups::Step(*GetDirector(), Group, Seconds);
	}
	ForgetGoneGroups();
}

// ----- Start -----

void UVelbertEnemyPart::StartEnemy()
{
	for (const FVelbertGarrison& Row : GetDirector()->GetForces().Garrisons)
	{
		if (not M_DeadPoints.Contains(Row.Point))
		{
			AddGarrison(Row);
		}
	}
	UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT enemy_start groups=%d units=%d dead_garrisons=%d"),
	       M_Groups.Num(), CountUnits(), M_DeadPoints.Num());
}

void UVelbertEnemyPart::AddGarrison(const FVelbertGarrison& Row)
{
	const AVelbertDirector& Director = *GetDirector();
	FVector Place;
	const TArray<FEnemyPlacementUnit> Units = Scale(Row.Units);
	if (Units.IsEmpty() || not Director.TryGetGround(Row.StandAt.IsNone() ? Row.Point : Row.StandAt, Place))
	{
		UE_LOG(LogVelbert, Warning, TEXT("RTS_VELBERT garrison %s has no units or no place"), *Row.Point.ToString());
		return;
	}
	FVelbertGroup& Group = AddGroup(Row.Point, EVelbertGroupJob::Garrison);
	Group.Place = Place;
	const float* const Yaw = Director.GetLayout().Yaws.Find(Row.Point);
	Group.Yaw = Yaw ? *Yaw : 0.f;
	Group.bIsDiggingIn = Row.bIsDugIn;
	Group.bIsThereAlready = true;
	Group.bMustCome = true;
	VelbertGroups::Fill(Director, Group, Units, Row.Radius);
}

// ----- Attacks -----

void UVelbertEnemyPart::SendAttack(const int32 Lie, const int32 Number)
{
	if (bM_AreAttacksOver || Lie == INDEX_NONE)
	{
		return;
	}
	constexpr int32 MainAttack = 1;
	if (Number > MainAttack && GetIsMapFull())
	{
		UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT attack lie=%d number=%d stays away, the map is full"), Lie + 1, Number);
		return;
	}
	constexpr bool bMayWait = true;
	if (not TryStartAttack(Lie, Number, bMayWait))
	{
		UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT attack lie=%d number=%d waits, the player's units see both starts"), Lie + 1, Number);
		M_WaitingAttacks.Add({Lie, Number});
	}
}

bool UVelbertEnemyPart::TryStartAttack(const int32 Lie, const int32 Number, const bool bMayWait)
{
	const FName Road = ChooseRoad(VelbertEnemyPartPrivate::GetAttackRoad(Lie), bMayWait);
	if (Road.IsNone())
	{
		return false;
	}
	const AVelbertDirector& Director = *GetDirector();
	const UVelbertForces& Forces = Director.GetForces();
	const FVelbertUnits* const Row = VelbertEnemyRules::FindAttack(Forces.Attacks, Forces.SmallAttacks, Lie, Number);
	const FVector Place = VelbertUnits::Project(*this, Director.GetSites()->GetRing(Lie).Middle);
	constexpr double FromTheStart = 0.0;
	FVelbertGroup* const Group = AddAttackers(Road, EVelbertGroupJob::Lie, Place, Row ? Scale(Row->Units) : TArray<FEnemyPlacementUnit>(),
	                                          FromTheStart);
	if (Group)
	{
		Group->Lie = Lie;
	}
	return true;
}

void UVelbertEnemyPart::StepWaitingAttacks(const float Seconds)
{
	const FVelbertState& State = GetDirector()->GetState();
	const float Longest = GetDirector()->GetTuning().Fighters.HiddenStartWaitSeconds;
	for (int32 Index = M_WaitingAttacks.Num() - 1; Index >= 0; --Index)
	{
		FWaitingAttack& Attack = M_WaitingAttacks[Index];
		Attack.Waited += Seconds;
		// Nobody has seen it yet, so it stays away when its lie is over.
		const bool bIsOver = bM_AreAttacksOver || State.bIsLieBroken || State.Lies[Attack.Lie].bHasFallen;
		if (bIsOver || TryStartAttack(Attack.Lie, Attack.Number, Attack.Waited < Longest))
		{
			M_WaitingAttacks.RemoveAt(Index);
		}
	}
}

void UVelbertEnemyPart::MoveOn(const int32 Lie)
{
	const AVelbertDirector& Director = *GetDirector();
	const EVelbertPlace Goal = VelbertEnemyRules::GetNextGoal(Director.GetState());
	const int32 NextLie = FVelbertState::GetLieOfPlace(Goal);
	for (FVelbertGroup& Group : M_Groups)
	{
		if (Group.Job != EVelbertGroupJob::Lie || Group.Lie != Lie || NextLie == Lie)
		{
			continue;
		}
		if (NextLie == INDEX_NONE)
		{
			// The column drives home over the same road; when the lie broke, StepDivision takes everybody along.
			SendHome(Group);
			continue;
		}
		Group.Lie = NextLie;
		VelbertGroups::March(Director, Group, EVelbertGroupJob::Lie,
		                     VelbertUnits::Project(*this, Director.GetSites()->GetRing(NextLie).Middle),
		                     Director.GetTuning().Fighters.RaidSpread);
		UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT attack_moves_on from=%d to=%d units=%d"), Lie + 1, NextLie + 1,
		       Group.CountAll());
	}
}

void UVelbertEnemyPart::StepDivision()
{
	const FVelbertState& State = GetDirector()->GetState();
	if (bM_AreAttacksOver || not State.bIsLieBroken || State.Stage != EVelbertStageId::HoldWorkshop)
	{
		return;
	}
	const float HoldSeconds = GetDirector()->GetRules().GetNumbers().Column.HoldSeconds;
	const int32 ReservesDue = VelbertEnemyRules::CountReservesDue(HoldSeconds, State.HoldLeft,
	                                                              GetDirector()->GetForces().DivisionAgainSeconds);
	if (not bM_IsDivisionSent)
	{
		bM_IsDivisionSent = true;
		// What a checkpoint skipped is not sent afterwards.
		M_ReservesSent = ReservesDue;
		SendEverybodyToWorkshop();
		SendDivision(FMath::Max(0.f, HoldSeconds - State.HoldLeft));
		return;
	}
	if (ReservesDue > M_ReservesSent)
	{
		M_ReservesSent = ReservesDue;
		SendReserve();
	}
}

void UVelbertEnemyPart::SendDivision(const float SecondsAgo)
{
	constexpr bool bMustCome = true;
	SendAgainstBase(Scale(GetDirector()->GetForces().Division.Units), bMustCome, SecondsAgo * VelbertEnemyPartPrivate::MarchCms);
}

void UVelbertEnemyPart::SendReserve()
{
	if (GetIsMapFull())
	{
		UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT reserve %d stays away, the map is full"), M_ReservesSent);
		return;
	}
	constexpr bool bMustCome = false;
	constexpr double FromTheStart = 0.0;
	SendAgainstBase(Scale(GetDirector()->GetForces().DivisionReserve.Units), bMustCome, FromTheStart);
}

void UVelbertEnemyPart::SendAgainstBase(const TArray<FEnemyPlacementUnit>& Units, const bool bMustCome, const double DrivenCm)
{
	using namespace VelbertEnemyPartPrivate;
	constexpr int32 Roads = 2;
	FVector Workshop;
	if (GetDirector()->TryGetGround(WorkshopPoint, Workshop))
	{
		constexpr int32 First = 0;
		FVelbertGroup* const Group = AddAttackers(WorkshopRoad, EVelbertGroupJob::Workshop, Workshop,
		                                          VelbertEnemyRules::TakePart(Units, First, Roads), DrivenCm);
		if (Group)
		{
			Group->bMustCome = bMustCome;
		}
	}
	constexpr int32 Second = 1;
	const TArray<FEnemyPlacementUnit> Rest = VelbertEnemyRules::TakePart(Units, Second, Roads);
	if (Rest.IsEmpty())
	{
		return;
	}
	FVelbertGroup* const Group = AddAttackers(HeadquartersRoad, EVelbertGroupJob::Headquarters, GetHeadquartersPlace(), Rest, DrivenCm);
	if (Group)
	{
		Group->bMustCome = bMustCome;
	}
}

void UVelbertEnemyPart::SendEverybodyToWorkshop()
{
	const AVelbertDirector& Director = *GetDirector();
	FVector Workshop;
	if (not Director.TryGetGround(VelbertEnemyPartPrivate::WorkshopPoint, Workshop))
	{
		return;
	}
	for (FVelbertGroup& Group : M_Groups)
	{
		if (Group.Job != EVelbertGroupJob::Lie && Group.Job != EVelbertGroupJob::Leave)
		{
			continue;
		}
		for (const FVelbertFighter& Fighter : Group.Fighters)
		{
			AActor* const Unit = Fighter.Unit.Get();
			if (Fighter.GetIsOnMap() && VelbertUnits::GetIsLiving(Unit))
			{
				constexpr bool bIsLocked = false;
				VelbertUnits::SetWeaponsLocked(*Unit, *this, bIsLocked);
			}
		}
		VelbertGroups::March(Director, Group, EVelbertGroupJob::Workshop, Workshop, Director.GetTuning().Fighters.RaidSpread);
	}
}

void UVelbertEnemyPart::EndAttacks()
{
	bM_AreAttacksOver = true;
	for (FVelbertGroup& Group : M_Groups)
	{
		if (Group.Job != EVelbertGroupJob::Garrison && Group.Job != EVelbertGroupJob::Leave)
		{
			SendHome(Group);
		}
	}
}

void UVelbertEnemyPart::SendHome(FVelbertGroup& Group)
{
	FVector From = Group.Place;
	for (FVelbertFighter& Fighter : Group.Fighters)
	{
		if (Fighter.GetIsComing())
		{
			// A unit that is still loading is taken away when it appears.
			Fighter.Phase = EVelbertFighterPhase::Gone;
			continue;
		}
		AActor* const Unit = Fighter.Unit.Get();
		if (not Fighter.GetIsOnMap() || not VelbertUnits::GetIsLiving(Unit))
		{
			continue;
		}
		From = SkirmishUnitOrders::GetUnitLocation(*Unit);
		constexpr bool bGoesAfterEnemies = false;
		constexpr bool bIsLocked = true;
		VelbertUnits::SetStance(*Unit, bGoesAfterEnemies);
		VelbertUnits::SetWeaponsLocked(*Unit, *this, bIsLocked);
	}
	const AVelbertDirector& Director = *GetDirector();
	VelbertGroups::March(Director, Group, EVelbertGroupJob::Leave, FindEdge(From), Director.GetTuning().Fighters.RaidSpread);
	UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT goes_home group=%s units=%d"), *Group.Name.ToString(), Group.CountOnMap());
}

// ----- Groups -----

FVelbertGroup& UVelbertEnemyPart::AddGroup(const FName Name, const EVelbertGroupJob Job)
{
	FVelbertGroup& Group = M_Groups.AddDefaulted_GetRef();
	Group.Id = ++M_LastGroupId;
	Group.Name = Name;
	Group.PostList = Name;
	Group.Job = Job;
	return Group;
}

FName UVelbertEnemyPart::ChooseRoad(const FName PathName, const bool bMayWait) const
{
	const AVelbertDirector& Director = *GetDirector();
	const TArray<FName> Names = {PathName, FName(PathName.ToString() + TEXT("_b"))};
	const TArray<FVector> First = Director.GetGroundPath(Names[0]);
	const TArray<FVector> Second = Director.GetGroundPath(Names[1]);
	if (First.IsEmpty() || Second.IsEmpty())
	{
		return PathName;
	}
	const TArray<FVector> Starts = {First[0], Second[0]};
	const TArray<FVector> Units = Director.GetSites()->GetUnitPlaces(UVelbertSitesPart::HumanPlayer);
	TArray<FVector> Cameras;
	const ACPPController* const Controller = FRTS_Statics::GetRTSController(this);
	if (IsValid(Controller) && IsValid(Controller->GetCameraPawn()))
	{
		Cameras.Add(Controller->GetCameraPawn()->GetActorLocation());
	}
	int32 Best = VelbertEnemyRules::FindHiddenStart(Starts, Units, Cameras, Director.GetTuning().Fighters.HiddenStartCm);
	const bool bIsHidden = Best != INDEX_NONE;
	if (not bIsHidden && bMayWait)
	{
		return NAME_None;
	}
	Best = bIsHidden ? Best : VelbertEnemyRules::FindFarthestStart(Starts, Units);
	UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT attack_start %s hidden=%d"), *Names[Best].ToString(), bIsHidden ? 1 : 0);
	return Names[Best];
}

FVelbertGroup* UVelbertEnemyPart::AddAttackers(const FName PathName, const EVelbertGroupJob Job, const FVector& Place,
                                               const TArray<FEnemyPlacementUnit>& Units, const double DrivenCm)
{
	const TArray<FVector> Way = Units.IsEmpty() ? TArray<FVector>() : MakeWay(PathName, Place);
	if (Way.IsEmpty())
	{
		RTSFunctionLibrary::ReportError(TEXT("Velbert: an attack does not come, its units or its path are missing: ")
			+ PathName.ToString());
		return nullptr;
	}
	const AVelbertDirector& Director = *GetDirector();
	FVelbertGroup& Group = AddGroup(PathName, Job);
	Group.Path = VelbertEnemyRules::CutPath(Way, DrivenCm, VelbertEnemyPartPrivate::LeastLeftCm);
	Group.Place = Place;
	VelbertGroups::Fill(Director, Group, Units, Director.GetTuning().Fighters.RaidSpread);
	UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT attack path=%s units=%d points=%d driven_m=%.0f"), *PathName.ToString(),
	       Units.Num(), Group.Path.Num(), DrivenCm / 100.0);
	return &Group;
}

TArray<FVector> UVelbertEnemyPart::MakeWay(const FName PathName, const FVector& Place) const
{
	const AVelbertDirector& Director = *GetDirector();
	TArray<FVector> Road = Director.GetGroundPath(PathName);
	if (Road.IsEmpty())
	{
		// Without its own road an attack starts where the first one does and finds its way over the navmesh.
		Road = Director.GetGroundPath(VelbertEnemyPartPrivate::GetAttackRoad(0));
		Road.SetNum(FMath::Min(1, Road.Num()));
	}
	if (Road.IsEmpty())
	{
		return Road;
	}
	if (VelbertUnits::GetIsGroundUnfinished(*this))
	{
		// Nothing can be asked yet; a point without a way is skipped later, on the march.
		Road.Add(Place);
		return Road;
	}
	TArray<FVector> Way = {Road[0]};
	for (int32 Index = 1; Index < Road.Num(); ++Index)
	{
		if (VelbertUnits::GetHasWay(*this, Way.Last(), Road[Index]))
		{
			Way.Add(Road[Index]);
			continue;
		}
		UE_LOG(LogVelbert, Warning, TEXT("RTS_VELBERT path %s point %d cannot be reached and is left out: %s"),
		       *PathName.ToString(), Index, *Road[Index].ToCompactString());
	}
	UE_CLOG(not VelbertUnits::GetHasWay(*this, Way.Last(), Place), LogVelbert, Warning,
	        TEXT("RTS_VELBERT path %s has no way to its end %s"), *PathName.ToString(), *Place.ToCompactString());
	Way.Add(Place);
	return Way;
}

FVector UVelbertEnemyPart::FindEdge(const FVector& From) const
{
	const AVelbertDirector& Director = *GetDirector();
	const TMap<FName, FVelbertPath>& Paths = Director.GetLayout().Paths;
	TArray<FVector2D> Edges;
	for (int32 Lie = 0; Lie < FVelbertState::LieCount; ++Lie)
	{
		const FVelbertPath* const Road = Paths.Find(VelbertEnemyPartPrivate::GetAttackRoad(Lie));
		if (Road && not Road->Points.IsEmpty())
		{
			Edges.Add(Road->Points[0]);
		}
	}
	const FVelbertPath* const Column = Paths.Find(VelbertEnemyPartPrivate::ColumnRoad);
	if (Column && not Column->Points.IsEmpty())
	{
		Edges.Add(Column->Points.Last());
	}
	if (Edges.IsEmpty())
	{
		return From;
	}
	const FVector2D Here(From);
	Edges.Sort([&Here](const FVector2D& First, const FVector2D& Second)
	{
		return FVector2D::DistSquared(First, Here) < FVector2D::DistSquared(Second, Here);
	});
	return Director.GetGround(Edges[0]);
}

FVector UVelbertEnemyPart::GetHeadquartersPlace() const
{
	const AVelbertDirector& Director = *GetDirector();
	if (const AActor* const Headquarters = Director.GetPlayerPart()->GetHeadquartersActor(); IsValid(Headquarters))
	{
		return VelbertUnits::Project(*this, Headquarters->GetActorLocation());
	}
	FVector Place = FVector::ZeroVector;
	(void)Director.TryGetGround(VelbertEnemyPartPrivate::HeadquartersPoint, Place);
	return Place;
}

TArray<FEnemyPlacementUnit> UVelbertEnemyPart::Scale(const TArray<FEnemyPlacementUnit>& Units) const
{
	const AVelbertDirector& Director = *GetDirector();
	return VelbertEnemyRules::ScaleUnits(Units, Director.GetTuning().GetDifficulty(Director.GetDifficulty()).EnemyUnits);
}

bool UVelbertEnemyPart::GetIsMapFull() const
{
	return CountUnits() >= GetDirector()->GetTuning().Fighters.MostUnits;
}

void UVelbertEnemyPart::ForgetGoneGroups()
{
	for (const FVelbertGroup& Group : M_Groups)
	{
		UE_CLOG(Group.GetIsGone(), LogVelbert, Display, TEXT("RTS_VELBERT group_gone name=%s"), *Group.Name.ToString());
	}
	M_Groups.RemoveAll([](const FVelbertGroup& Group) { return Group.GetIsGone(); });
}

// ----- Spawning -----

void UVelbertEnemyPart::SpawnSome()
{
	const FVelbertFighterNumbers& Numbers = GetDirector()->GetTuning().Fighters;
	int32 OnMap = 0;
	for (const FVelbertGroup& Group : M_Groups)
	{
		OnMap += Group.CountOnMap();
	}
	int32 Left = Numbers.SpawnsPerStep;
	for (FVelbertGroup& Group : M_Groups)
	{
		if (Left <= 0)
		{
			return;
		}
		// An attack can wait for room; garrisons and the division cannot.
		if (Group.bMustCome || OnMap < Numbers.MostUnits)
		{
			Left -= SpawnOfGroup(Group, Left);
		}
	}
}

int32 UVelbertEnemyPart::SpawnOfGroup(FVelbertGroup& Group, const int32 Most)
{
	int32 Asked = 0;
	for (int32 Index = 0; Index < Group.Fighters.Num() && Asked < Most; ++Index)
	{
		if (Group.Fighters[Index].Phase == EVelbertFighterPhase::Waiting)
		{
			RequestFighter(Group, Index);
			++Asked;
		}
	}
	return Asked;
}

void UVelbertEnemyPart::RequestFighter(FVelbertGroup& Group, const int32 Index)
{
	const AVelbertDirector& Director = *GetDirector();
	FVelbertFighter& Fighter = Group.Fighters[Index];
	// First, because a unit whose class is loaded may answer at once.
	Fighter.Phase = EVelbertFighterPhase::Arriving;
	++Fighter.SpawnTries;
	const TWeakObjectPtr<UVelbertEnemyPart> WeakThis(this);
	VelbertUnits::RequestShield(
		Director, *this, Fighter.Kind, VelbertGroups::GetSpawnPlace(Director, Group, Index), VelbertGroups::GetSpawnYaw(Group, Index),
		[WeakThis, GroupId = Group.Id, Index](AActor* const Unit)
		{
			if (WeakThis.IsValid())
			{
				WeakThis->OnFighterArrived(GroupId, Index, Unit);
			}
		});
}

void UVelbertEnemyPart::OnFighterArrived(const int32 GroupId, const int32 Index, AActor* const Unit)
{
	FVelbertGroup* const Group = M_Groups.FindByPredicate([GroupId](const FVelbertGroup& Each) { return Each.Id == GroupId; });
	const bool bIsWanted = Group && Group->Fighters[Index].Phase == EVelbertFighterPhase::Arriving;
	if (not bIsWanted)
	{
		// Its group was removed while it loaded.
		if (IsValid(Unit))
		{
			VelbertUnits::Remove(*Unit);
		}
		return;
	}
	FVelbertFighter& Fighter = Group->Fighters[Index];
	if (IsValid(Unit))
	{
		VelbertGroups::Welcome(*Group, Fighter, *Unit);
		return;
	}
	if (Fighter.SpawnTries < VelbertEnemyPartPrivate::MostSpawnTries)
	{
		Fighter.Phase = EVelbertFighterPhase::Waiting;
		return;
	}
	Fighter.Phase = EVelbertFighterPhase::Gone;
	RTSFunctionLibrary::ReportError(TEXT("Velbert: a unit of ") + Group->Name.ToString() + TEXT(" could not be made."));
}

// ----- Console -----

void UVelbertEnemyPart::KillGarrison(const FName Point)
{
	M_DeadPoints.Add(Point);
	for (FVelbertGroup& Group : M_Groups)
	{
		if (Group.Job == EVelbertGroupJob::Garrison && Group.Name == Point)
		{
			VelbertGroups::Remove(Group);
		}
	}
}

int32 UVelbertEnemyPart::KillAttacks()
{
	int32 Count = 0;
	for (FVelbertGroup& Group : M_Groups)
	{
		if (Group.Job != EVelbertGroupJob::Garrison)
		{
			Count += Group.CountAll();
			VelbertGroups::Remove(Group);
		}
	}
	return Count;
}

int32 UVelbertEnemyPart::CountUnits() const
{
	int32 Count = 0;
	for (const FVelbertGroup& Group : M_Groups)
	{
		Count += Group.CountAll();
	}
	return Count;
}

int32 UVelbertEnemyPart::CountAttackers() const
{
	int32 Count = 0;
	for (const FVelbertGroup& Group : M_Groups)
	{
		Count += Group.Job == EVelbertGroupJob::Lie ? Group.CountAll() : 0;
	}
	return Count;
}

FString UVelbertEnemyPart::Describe() const
{
	const TCHAR* const PhaseNames[] = {TEXT("waits"), TEXT("loads"), TEXT("marches"), TEXT("holds"), TEXT("gone")};
	const TCHAR* const JobNames[] = {TEXT("garrison"), TEXT("lie"), TEXT("workshop"), TEXT("headquarters"), TEXT("goes home")};
	constexpr double CmPerMetre = 100.0;
	FString Text;
	for (const FVelbertGroup& Group : M_Groups)
	{
		Text += FString::Printf(TEXT("\n%s (%s):"), *Group.Name.ToString(), JobNames[static_cast<int32>(Group.Job)]);
		for (const FVelbertFighter& Fighter : Group.Fighters)
		{
			AActor* const Unit = Fighter.Unit.Get();
			const bool bIsThere = Fighter.GetIsOnMap() && VelbertUnits::GetIsLiving(Unit);
			const double Away = bIsThere
				? FVector::Dist2D(VelbertUnits::GetMarchPlace(*Unit), Fighter.Post) / CmPerMetre : -1.0;
			Text += FString::Printf(TEXT(" %s %s %.1f,"), *GetNameSafe(Unit), PhaseNames[static_cast<int32>(Fighter.Phase)], Away);
		}
	}
	return Text;
}
