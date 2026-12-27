// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderValidation.h"

#include "Algo/AnyOf.h"
#include "Algo/Transform.h"
#include "RTS_Survival/GameUI/CameraTour/CameraTourMath.h"
#include "RTS_Survival/WorldBuilder/Coop/WorldBuilderCoopArrival.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderRosters.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderFilmList.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderObjectiveTrigger.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderOwnedObjects.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderUnitLimit.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderIntro.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"
#include "WorldBuilderOwnedObjectCheck.h"
#include "WorldBuilderPathing.h"
#include "WorldBuilderTriggerCheck.h"

#define LOCTEXT_NAMESPACE "WorldBuilderValidation"

namespace WorldBuilderValidationPrivate
{
	constexpr double MinStartDistanceCm = 12000.0;
	constexpr double BaseRadiusCm = 2000.0;
	constexpr float MaxBaseSlope = 12.f;
	constexpr double ResourceRangeCm = WorldBuilderCoopArrival::CrystalRangeCm;
	void AddError(TArray<FWorldBuilderIssue>& Issues, const FText& Text, const TOptional<FVector2D>& Place = {})
	{
		Issues.Add({true, Text, Place});
	}

	void AddCritical(TArray<FWorldBuilderIssue>& Issues, const FText& Text, const TOptional<FVector2D>& Place = {})
	{
		constexpr bool bIsCritical = true;
		Issues.Add({true, Text, Place, bIsCritical});
	}

	void AddAdvice(TArray<FWorldBuilderIssue>& Issues, const FText& Text, const TOptional<FVector2D>& Place = {})
	{
		Issues.Add({false, Text, Place});
	}

	float GetSteepestBaseSlope(const UWorldBuilderTerrain& Terrain, const FVector2D& Center)
	{
		const FVector2D Vertex = Terrain.WorldToVertex(FVector(Center, 0.0));
		const int32 Radius = FMath::CeilToInt32(BaseRadiusCm / Terrain.GetQuadSizeCm());
		float Steepest = 0.f;
		for (int32 Y = -Radius; Y <= Radius; ++Y)
		{
			for (int32 X = -Radius; X <= Radius; ++X)
			{
				Steepest = FMath::Max(Steepest, Terrain.GetData().GetSlopeDegrees(
					FMath::RoundToInt32(Vertex.X) + X, FMath::RoundToInt32(Vertex.Y) + Y, Terrain.GetQuadSizeCm()));
			}
		}
		return Steepest;
	}

	void CheckStarts(const FWorldBuilderDocument& Document, const UWorldBuilderTerrain& Terrain,
	                 TArray<FWorldBuilderIssue>& Issues)
	{
		const TArray<FWorldBuilderStart>& Starts = Document.Header.Starts;
		const int32 MinStarts = Document.Header.GetMinStarts();
		if (Starts.Num() < MinStarts)
		{
			AddCritical(Issues, FText::Format(LOCTEXT("FewStarts", "Place {0} {0}|plural(one=start position,other=start positions)."),
			                               MinStarts));
		}
		const double Limit = Document.Header.GetHalfExtentCm() - WorldBuilderLimits::StartEdgeMarginCm;
		for (int32 Index = 0; Index < Starts.Num(); ++Index)
		{
			const FVector2D& Position = Starts[Index].Position;
			if (Position.GetAbsMax() > Limit)
			{
				AddError(Issues, FText::Format(LOCTEXT("StartEdge", "Start {0} is too close to the edge of the map."),
				                               Index + 1), Position);
			}
			if (GetSteepestBaseSlope(Terrain, Position) > MaxBaseSlope)
			{
				AddError(Issues, FText::Format(LOCTEXT("StartSteep", "The ground at start {0} is too steep for a base."),
				                               Index + 1), Position);
			}
			for (int32 Other = Index + 1; Other < Starts.Num(); ++Other)
			{
				const double DistanceCm = FVector2D::Distance(Position, Starts[Other].Position);
				const bool bIsUsed = Document.GetUsesStart(Other);
				if (DistanceCm < MinStartDistanceCm)
				{
					// Two headquarters cannot stand in each other.
					(bIsUsed && DistanceCm < BaseRadiusCm * 2.0 ? AddCritical : AddError)(Issues, FText::Format(LOCTEXT("StartsClose", "Starts {0} and {1} are too close together."),
					                               Index + 1, Other + 1), Position);
				}
			}
		}
	}

	void CheckObjects(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog,
	                  const TFunctionRef<FWorldBuilderFoot(FName)> GetFoot, TArray<FWorldBuilderIssue>& Issues)
	{
		const TArray<FWorldBuilderStart>& Starts = Document.Header.Starts;
		const TBitArray<> Appearing = WorldBuilderOwnedObjects::FindAppearing(Document, Catalog);
		for (int32 Index = 0; Index < Starts.Num(); ++Index)
		{
			bool bHasResource = false;
			bool bIsBlocked = false;
			for (int32 Place = 0; Place < Document.Objects.Num(); ++Place)
			{
				const FWorldBuilderObject& Object = Document.Objects[Place];
				const FWorldBuilderCatalogEntry* const Entry = Catalog.FindEntry(Object.CatalogId);
				if (not Entry || not Appearing[Place])
				{
					continue;
				}
				const double Distance = FVector2D::Distance(Object.Position, Starts[Index].Position);
				const FWorldBuilderFoot Foot = WorldBuilderPathing::GetFootOnMap(Object, GetFoot);
				const double FootDistance = FVector2D::Distance(Foot.Middle, Starts[Index].Position);
				bHasResource |= Entry->Category == EWorldBuilderCategory::Resources && Distance < ResourceRangeCm;
				bIsBlocked |= WorldBuilderPathing::GetBlocksVehicles(*Entry) && FootDistance - Foot.RadiusCm < BaseRadiusCm * 0.5;
			}
			if (bIsBlocked)
			{
				const bool bIsUsed = Document.GetUsesStart(Index);
				(bIsUsed ? AddCritical : AddError)(Issues, FText::Format(LOCTEXT("StartBlocked", "An object stands where the base of start {0} goes."),
				                               Index + 1), Starts[Index].Position);
			}
			if (not bHasResource)
			{
				AddAdvice(Issues, FText::Format(LOCTEXT("StartPoor", "Start {0} has no resources within 120 m."),
				                                Index + 1), Starts[Index].Position);
			}
		}
	}

	int32 GetNearestVertex(const UWorldBuilderTerrain& Terrain, const FVector2D& Position)
	{
		return WorldBuilderPathing::GetNearestVertex(Terrain.GetData(), Terrain.WorldToVertex(FVector(Position, 0.0)));
	}

	/** @return Indices of the starts that a tank cannot reach from start 0. */
	TArray<int32> FindUnreachable(const TArray<FWorldBuilderStart>& Starts, const UWorldBuilderTerrain& Terrain,
	                              const TArray<WorldBuilderPathing::EGround>& Ground)
	{
		TArray<int32> Unreachable;
		TBitArray<> Reached;
		WorldBuilderPathing::Flood(Ground, Terrain.GetData(), Terrain.GetQuadSizeCm(), GetNearestVertex(Terrain, Starts[0].Position),
		                           Reached);
		for (int32 Index = 1; Index < Starts.Num(); ++Index)
		{
			if (not Reached[GetNearestVertex(Terrain, Starts[Index].Position)])
			{
				Unreachable.Add(Index);
			}
		}
		return Unreachable;
	}

	void CheckReach(const FWorldBuilderDocument& Document, const UWorldBuilderTerrain& Terrain,
	                const UWorldBuilderCatalog& Catalog, const TFunctionRef<FWorldBuilderFoot(FName)> GetFoot,
	                TArray<FWorldBuilderIssue>& Issues)
	{
		const TArray<FWorldBuilderStart>& Starts = Document.Header.Starts;
		if (Starts.IsEmpty())
		{
			return;
		}
		TArray<WorldBuilderPathing::EGround> Ground;
		WorldBuilderPathing::BlockSteepGround(Terrain.GetData(), Terrain.GetQuadSizeCm(), Ground);
		const TArray<int32> CutOffByGround = FindUnreachable(Starts, Terrain, Ground);
		for (const int32 Index : CutOffByGround)
		{
			AddError(Issues, FText::Format(LOCTEXT("NoWay", "The slopes leave no way for tanks from start 1 to start {0}."),
			                               Index + 1), Starts[Index].Position);
		}
		const auto WorldToVertex = [&Terrain](const FVector2D& Place) { return Terrain.WorldToVertex(FVector(Place, 0.0)); };
		for (const FWorldBuilderPathingBlock& Block :
			WorldBuilderPathing::FindBlocks(Document, Catalog, GetFoot, WorldToVertex, Terrain.GetQuadSizeCm()))
		{
			WorldBuilderPathing::BlockCircle(Block, Terrain.GetData().GetVertexCount(), Ground);
		}
		for (const int32 Index : FindUnreachable(Starts, Terrain, Ground))
		{
			// Objects are measured generously here, so this stays advice.
			if (not CutOffByGround.Contains(Index))
			{
				AddAdvice(Issues, FText::Format(LOCTEXT("TightWay", "Objects may block the way for tanks from start 1 to start {0}."),
				                                Index + 1), Starts[Index].Position);
			}
		}
	}

	/** Forces beyond the limit of the match would not appear. */
	void CheckUnitLimit(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog, TArray<FWorldBuilderIssue>& Issues)
	{
		const FWorldBuilderMission& Mission = Document.Mission;
		TMap<EWorldBuilderOwner, int32> Counts;
		for (const FWorldBuilderGroup& Group : Mission.Groups)
		{
			const int32 Count = WorldBuilderTriggers::GetStandsAtStart(Mission, Group) ? Group.GetUnitCount() : 0;
			Counts.FindOrAdd(WorldBuilderOwnedObjects::GetOwner(Document, Group)) += Count;
		}
		TMap<EWorldBuilderOwner, int32> LeftOut;
		for (const int32 Index : WorldBuilderOwnedObjects::ListForMatch(Document, Catalog, LeftOut))
		{
			const FWorldBuilderObject& Object = Document.Objects[Index];
			const bool bIsUnit = WorldBuilderOwnedObjects::GetIsUnit(Catalog.FindEntry(Object.CatalogId)->Category);
			Counts.FindOrAdd(WorldBuilderOwnedObjects::GetOwner(Document, Catalog, Object)) += bIsUnit ? 1 : 0;
		}
		const bool bHasTooMany = Algo::AnyOf(Counts, [](const TPair<EWorldBuilderOwner, int32>& Each)
		{
			return Each.Value > WorldBuilderUnitLimit::MaxUnits;
		});
		if (Mission.MatchRules.bHasUnitLimit && bHasTooMany)
		{
			AddError(Issues, FText::Format(LOCTEXT("TooManyUnits", "More than {0} units of one side stand on the map at the start: "
			                               "the others do not appear. Map settings can turn the limit off."),
			                               WorldBuilderUnitLimit::MaxUnits));
		}
	}

	/** What lands from the air patrols its stops; that needs two of them, and squads that jump do not take orders. */
	void CheckPatrolFromAir(const FWorldBuilderGroup& Group, const UWorldBuilderCatalog& Catalog, TArray<FWorldBuilderIssue>& Issues)
	{
		if (Group.Type != EWorldBuilderGroupType::AirDrop || Group.Route.IsEmpty())
		{
			return;
		}
		if (Group.Route.Num() < WorldBuilderMissionLimits::MinPatrolPoints)
		{
			AddError(Issues, LOCTEXT("ShortAirPatrol", "An air drop needs at least two stops to patrol after it has landed."), Group.Position);
		}
		const bool bHasJumpers = Group.bParachute && Group.Units.ContainsByPredicate([&Catalog](const FWorldBuilderUnits& Kind)
		{
			const FWorldBuilderUnitEntry* const Unit = Catalog.FindUnit(Kind.UnitId);
			return Unit && Unit->Unit.Kind == EEnemyPlacementUnitKind::Squad;
		});
		if (bHasJumpers)
		{
			AddAdvice(Issues, LOCTEXT("JumpersStay", "Squads that jump with parachutes do not patrol: let them land with the plane."),
			          Group.Position);
		}
	}

	void CheckGroups(const FWorldBuilderDocument& Document, const UWorldBuilderTerrain& Terrain, const UWorldBuilderCatalog& Catalog,
	                 TArray<FWorldBuilderIssue>& Issues)
	{
		CheckUnitLimit(Document, Catalog, Issues);
		for (const FWorldBuilderGroup& Group : Document.Mission.Groups)
		{
			if (Group.GetUnitCount() == 0)
			{
				AddError(Issues, LOCTEXT("EmptyGroup", "A force has no units."), Group.Position);
			}
			CheckPatrolFromAir(Group, Catalog, Issues);
			if (Group.Type == EWorldBuilderGroupType::Patrol && Group.Route.Num() < WorldBuilderMissionLimits::MinPatrolPoints)
			{
				AddError(Issues, LOCTEXT("ShortPatrol", "A patrol needs at least two stops in its route."), Group.Position);
			}
			const bool bHasGoal = Group.Route.Num() > 0 || Group.bGoToPlayerBase;
			if (Group.Type == EWorldBuilderGroupType::AttackWave && not bHasGoal)
			{
				AddError(Issues, LOCTEXT("NoAttackGoal", "An attack wave has no route and does not go to the player's base."),
				         Group.Position);
			}
			TArray<FVector2D> Places = {Group.Position};
			Algo::Transform(Group.Route, Places, &FWorldBuilderStop::Position);
			for (const FVector2D& Place : Places)
			{
				const FVector2D Vertex = Terrain.WorldToVertex(FVector(Place, 0.0));
				const float Slope = Terrain.GetData().GetSlopeDegrees(FMath::RoundToInt32(Vertex.X), FMath::RoundToInt32(Vertex.Y),
				                                                      Terrain.GetQuadSizeCm());
				if (Slope > WorldBuilderPathing::MaxDriveSlope)
				{
					AddError(Issues, LOCTEXT("SteepGroup", "A force or its route is on a slope that vehicles cannot use."), Place);
				}
			}
		}
	}

	/** @return Whether the objective has a target that is there at every difficulty. */
	bool GetHasSureTarget(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog,
	                      const FWorldBuilderObjective& Objective)
	{
		return Objective.Targets.ContainsByPredicate([&](const int32 Key)
		{
			const FWorldBuilderGroup* const Group = Document.Mission.FindGroup(Key);
			const bool bIsSureForce = Group && WorldBuilderTriggers::GetStandsAtStart(Document.Mission, *Group)
				&& Group->GetUnitCount() > 0 && Group->GetComesAt(ERTSGameDifficulty::NewToRTS);
			return (bIsSureForce && Group->GetFitsObjective(Objective.Kind))
				|| WorldBuilderOwnedObjects::GetFitsObjective(Document, Catalog, Key, Objective.Kind);
		});
	}

	FText DescribeMissingTarget(const FWorldBuilderObjective& Objective, const int32 Number)
	{
		if (Objective.Kind == EWorldBuilderObjectiveKind::Protect)
		{
			return FText::Format(LOCTEXT("NothingToProtect", "Objective {0} has nothing to protect: click buildings or units of a "
			                             "player that stand on the map from the start."), Number);
		}
		return Objective.Targets.IsEmpty()
			       ? FText::Format(LOCTEXT("NoTargets", "Objective {0} has nothing to destroy: click its targets on the map."), Number)
			       : FText::Format(LOCTEXT("NoSureTarget", "Objective {0} needs a target that is there at every difficulty."), Number);
	}

	/** The owner of a placed object can change after an objective took it. */
	void CheckTargetOwners(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog,
	                       const FWorldBuilderObjective& Objective, const int32 Number, TArray<FWorldBuilderIssue>& Issues)
	{
		const FWorldBuilderObject* const Wrong = WorldBuilderOwnedObjectCheck::FindWrongTarget(Document, Catalog, Objective);
		if (not Wrong)
		{
			return;
		}
		if (not WorldBuilderOwnedObjects::GetCanBeTarget(Document, Catalog, Wrong->Key))
		{
			// It was replaced by scenery after the objective took it.
			AddError(Issues, FText::Format(LOCTEXT("NamesScenery", "Objective {0} names something that cannot be destroyed or "
			                               "protected: click it to take it out."), Number), Wrong->Position);
			return;
		}
		const FText Format = Objective.Kind == EWorldBuilderObjectiveKind::Protect
			                     ? LOCTEXT("ProtectsEnemy", "Objective {0} protects something of the enemy: give it to a player.")
			                     : LOCTEXT("DestroysOwn", "Objective {0} destroys something of a player: give it to the enemy.");
		AddError(Issues, FText::Format(Format, Number), Wrong->Position);
	}

	void CheckObjective(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog, const int32 Index,
	                    TArray<FWorldBuilderIssue>& Issues)
	{
		const FWorldBuilderObjective& Objective = Document.Mission.Objectives[Index];
		const int32 Number = Index + 1;
		if (Objective.GetNeedsTargets() && not GetHasSureTarget(Document, Catalog, Objective))
		{
			AddError(Issues, DescribeMissingTarget(Objective, Number));
		}
		if (Objective.GetNeedsTargets())
		{
			CheckTargetOwners(Document, Catalog, Objective, Number, Issues);
		}
		if (Objective.GetNeedsRegion() && not Document.Mission.FindRegion(Objective.PointKey))
		{
			AddError(Issues, FText::Format(LOCTEXT("NoRegion", "Objective {0} has no region: place a circle or box with Points "
			                               "and choose it."), Number));
		}
		const bool bIsByTrigger = Objective.Kind == EWorldBuilderObjectiveKind::ByTrigger;
		const FWorldBuilderTrigger* const Decider = WorldBuilderObjectiveTriggers::FindFor(Document.Mission, Index);
		if (bIsByTrigger && (not Decider || not Decider->bIsEnabled))
		{
			AddError(Issues, FText::Format(LOCTEXT("NoTrigger", "Objective {0} has no trigger that decides it."), Number));
		}
		// The trigger check speaks about the title when a trigger sets it.
		if (not bIsByTrigger && Objective.Title.TrimStartAndEnd().IsEmpty())
		{
			AddError(Issues, FText::Format(LOCTEXT("NoTitle", "Objective {0} has no text."), Number));
		}
	}

	/** A player who starts in the region has reached it before the match begins. */
	void CheckReachedRegions(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog,
	                         TArray<FWorldBuilderIssue>& Issues)
	{
		constexpr EWorldBuilderOwner PlayerOwners[] = {EWorldBuilderOwner::Player1, EWorldBuilderOwner::Player2};
		constexpr EWorldBuilderOwner EnemyOwners[] = {EWorldBuilderOwner::Enemy};
		const TArray<FWorldBuilderStart>& Starts = Document.Header.Starts;
		const int32 Players = Document.Header.Type == EWorldBuilderMapType::Coop ? WorldBuilderCoopArrival::Players : 1;
		for (int32 Index = 0; Index < Document.Mission.Objectives.Num(); ++Index)
		{
			const FWorldBuilderObjective& Objective = Document.Mission.Objectives[Index];
			// One that a trigger starts later does not begin with the match.
			const FWorldBuilderPoint* const Region = WorldBuilderTriggers::GetIsObjectiveHeld(Document.Mission, Index)
				                                         ? nullptr : Document.Mission.FindRegion(Objective.PointKey);
			const bool bHasOwnUnits = Region && WorldBuilderOwnedObjectCheck::GetHasUnitIn(Document, Catalog, *Region, PlayerOwners);
			// The clock stands still while the enemy is there as well.
			if (Objective.Kind == EWorldBuilderObjectiveKind::Hold && bHasOwnUnits
				&& not WorldBuilderOwnedObjectCheck::GetHasUnitIn(Document, Catalog, *Region, EnemyOwners))
			{
				AddAdvice(Issues, FText::Format(LOCTEXT("HeldByForce", "Units of the player stand inside the region of objective {0}, "
				                                "so its time runs from the start."), Index + 1), Region->Position);
			}
			if (not Region || Objective.Kind != EWorldBuilderObjectiveKind::Reach)
			{
				continue;
			}
			if (bHasOwnUnits)
			{
				AddAdvice(Issues, FText::Format(LOCTEXT("ReachedByForce", "Units of the player stand inside the region of objective {0}, "
				                                "so it is done at once."), Index + 1), Region->Position);
			}
			for (int32 Start = 0; Start < FMath::Min(Players, Starts.Num()); ++Start)
			{
				if (Region->GetContains(Starts[Start].Position))
				{
					AddAdvice(Issues, FText::Format(LOCTEXT("ReachedAtStart", "Start {0} is inside the region of objective {1}, so it "
					                                "is done at once."), Start + 1, Index + 1), Region->Position);
				}
			}
		}
	}

	/**
	 * @brief Follows the camera of a match through one shot.
	 * @param Shot Of a tour made for the match.
	 * @param Before What the camera shows when the shot begins; the blend leaves from there.
	 * @param Terrain The ground as shown in the builder.
	 * @return Where the camera is in or right above the ground, if anywhere.
	 */
	TOptional<FVector2D> FindBlockedView(const FMissionCameraTourShot& Shot, const FCameraTourPose& Before, const UWorldBuilderTerrain& Terrain)
	{
		// Many, because a blend can be a small part of a long shot.
		constexpr int32 Steps = 60;
		constexpr double ClearanceCm = 150.0;
		for (int32 Step = 0; Step <= Steps; ++Step)
		{
			const FCameraTourPose Pose = FCameraTourMath::GetShotPose(Shot, Before, Shot.Seconds * Step / Steps, 0.f, 0.f);
			const FVector Eye = WorldBuilderIntro::GetEye(Pose);
			if (Eye.Z < Terrain.GetGroundZ(Eye) + ClearanceCm)
			{
				return FVector2D(Eye);
			}
		}
		return {};
	}

	bool GetIsPlayed(const FWorldBuilderMission& Mission, const int32 Film)
	{
		return Mission.Triggers.ContainsByPredicate([Film](const FWorldBuilderTrigger& Trigger)
		{
			return Trigger.GetHasAction(EWorldBuilderStatementKind::FlyCamera, EWorldBuilderField::Film, Film);
		});
	}

	void CheckViews(const TArray<FWorldBuilderShot>& Shots, const int32 Film, const UWorldBuilderTerrain& Terrain,
	                TArray<FWorldBuilderIssue>& Issues)
	{
		TArray<FMissionCameraTourShot> Tour = WorldBuilderIntro::MakeTour(WorldBuilderShots::ListFlight(Shots, Film),
		                                                                  [&Terrain](const FVector2D& Place)
		{
			return Terrain.GetGroundZ(FVector(Place, 0.0));
		});
		FCameraTourPose Before;
		for (int32 Index = 0; Index < Tour.Num(); ++Index)
		{
			// The first shot leaves from the view of the player, which is somewhere else each time.
			Tour[Index].BlendInSeconds = Index == 0 ? 0.f : Tour[Index].BlendInSeconds;
			if (const TOptional<FVector2D> Place = FindBlockedView(Tour[Index], Before, Terrain))
			{
				AddAdvice(Issues, FText::Format(LOCTEXT("ShotBlocked", "The camera goes through a hill in shot {0} of the film {1}."), Index + 1,
				                                WorldBuilderFilmList::GetName(Shots, Film)), Place);
			}
			Before = FCameraTourMath::GetShotPose(Tour[Index], Before, Tour[Index].Seconds, 0.f, 0.f);
		}
	}

	void CheckIntro(const FWorldBuilderDocument& Document, const UWorldBuilderTerrain& Terrain, TArray<FWorldBuilderIssue>& Issues)
	{
		const TArray<FWorldBuilderShot>& Shots = Document.Mission.Shots;
		for (int32 Film = WorldBuilderFilmList::Intro; not Shots.IsEmpty() && Film <= WorldBuilderShotLimits::MaxFlight; ++Film)
		{
			CheckViews(Shots, Film, Terrain, Issues);
		}
		for (const FWorldBuilderFilmInfo& Film : WorldBuilderFilmList::List(Shots))
		{
			if (not GetIsPlayed(Document.Mission, Film.Number))
			{
				AddAdvice(Issues, FText::Format(LOCTEXT("FilmUnused", "The film {0} never plays: no trigger flies the camera along it."), Film.Name));
			}
		}
	}

	/** Things of the other army work, but are most often left from before the map got that enemy. */
	void CheckStrangers(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog, TArray<FWorldBuilderIssue>& Issues)
	{
		FVector2D First = FVector2D::ZeroVector;
		const EWorldBuilderEnemyFaction Faction = Document.Mission.EnemyAI.Faction;
		const int32 Count = WorldBuilderRosters::CountStrangers(Document, Catalog, First);
		if (Count > 0)
		{
			AddAdvice(Issues, FText::Format(LOCTEXT("Strangers", "The enemy plays the {0}, but {1} of its buildings and units on the map "
			                                "{1}|plural(one=is,other=are) {2}."), WorldBuilderEnemyFactions::GetName(Faction), Count,
			                                WorldBuilderEnemyFactions::GetIsGerman(Faction) ? LOCTEXT("SovietThings", "Soviet") : LOCTEXT("GermanThings", "German")), First);
		}
	}

	/** A mission needs something that wins it; a co-op match that has nothing else is about the enemy base. */
	void CheckVictory(const FWorldBuilderDocument& Document, TArray<FWorldBuilderIssue>& Issues)
	{
		const FWorldBuilderMission& Mission = Document.Mission;
		if (Document.Header.Type != EWorldBuilderMapType::Mission || Mission.GetCanBeWon() || Mission.GetIsWonByTrigger())
		{
			return;
		}
		if (Document.GetHasEnemyBase())
		{
			AddAdvice(Issues, LOCTEXT("OnlyBase", "No objective wins the mission, so it is won when the enemy base falls. The player sees "
			                          "no text about that."));
			return;
		}
		AddError(Issues, Mission.Objectives.IsEmpty() ? LOCTEXT("NoObjectives", "Add at least one objective.")
			: LOCTEXT("OnlyProtect", "The mission cannot be won: add an objective that is no bonus and can be completed."));
	}

	void CheckExtraStarts(const FWorldBuilderDocument& Document, TArray<FWorldBuilderIssue>& Issues)
	{
		const TArray<FWorldBuilderStart>& Starts = Document.Header.Starts;
		const int32 Needed = Document.GetNeededStarts();
		if (Document.Header.Type != EWorldBuilderMapType::Mission || Starts.Num() <= Needed)
		{
			return;
		}
		AddAdvice(Issues, Document.GetHasEnemyBase()
			                  ? LOCTEXT("ExtraMissionStarts", "A mission uses start 1 for the player and start 2 for the enemy; the others stay empty.")
			                  : LOCTEXT("NoEnemyBase", "Start 2 stays empty: the enemy has no base on this map. \"The enemy builds a base\" changes that."),
		          Starts[Needed].Position);
	}

	void CheckMission(const FWorldBuilderDocument& Document, const UWorldBuilderTerrain& Terrain,
	                  const UWorldBuilderCatalog& Catalog, TArray<FWorldBuilderIssue>& Issues)
	{
		CheckGroups(Document, Terrain, Catalog, Issues);
		CheckStrangers(Document, Catalog, Issues);
		constexpr int32 StartsWithEnemyBase = 2;
		if (Document.GetHasEnemyBase() && Document.Header.Starts.Num() < StartsWithEnemyBase)
		{
			AddCritical(Issues, LOCTEXT("NoBaseStart", "The enemy builds a base: place start 2 where it should stand."));
		}
		CheckVictory(Document, Issues);
		CheckExtraStarts(Document, Issues);
		for (int32 Index = 0; Index < Document.Mission.Objectives.Num(); ++Index)
		{
			CheckObjective(Document, Catalog, Index, Issues);
		}
		CheckReachedRegions(Document, Catalog, Issues);
		WorldBuilderTriggerCheck::Check(Document, Catalog, Issues);
		CheckIntro(Document, Terrain, Issues);
	}

	TArray<FVector2D> ListCrystals(const FWorldBuilderDocument& Document)
	{
		const TCHAR* const CrystalIds = TEXT("radixite_crystal");
		TArray<FVector2D> Crystals;
		for (const FWorldBuilderObject& Object : Document.Objects)
		{
			if (Object.CatalogId.ToString().StartsWith(CrystalIds))
			{
				Crystals.Add(Object.Position);
			}
		}
		return Crystals;
	}

	/**
	 * @param Crystals Places of the Radixite crystals.
	 * @param Pair The starts of both human players.
	 * @return Index in the pair of a start whose harvesters have no crystals of their own nearby; INDEX_NONE when all is well.
	 */
	int32 FindStartWithoutCrystals(const TArray<FVector2D>& Crystals, const TArray<FWorldBuilderStart>& Pair, const int32 First = 0)
	{
		const TArray<int32> Shares = WorldBuilderCoopArrival::ShareCrystals(Crystals, Pair);
		for (int32 Player = First; Player < WorldBuilderCoopArrival::Players; ++Player)
		{
			for (int32 Share = 0; Share < WorldBuilderCoopArrival::CrystalsPerPlayer; ++Share)
			{
				const int32 Crystal = Shares[Player * WorldBuilderCoopArrival::CrystalsPerPlayer + Share];
				if (not Crystals.IsValidIndex(Crystal)
					|| FVector2D::Distance(Crystals[Crystal], Pair[Player].Position) >= ResourceRangeCm)
				{
					return Player;
				}
			}
		}
		return INDEX_NONE;
	}

	/** @return How many crystals within reach are closer to this start than to any other. */
	int32 CountOwnCrystals(const TArray<FVector2D>& Crystals, const TArray<FWorldBuilderStart>& Starts, const int32 Start)
	{
		int32 Count = 0;
		for (const FVector2D& Crystal : Crystals)
		{
			const double Distance = FVector2D::Distance(Crystal, Starts[Start].Position);
			const bool bIsCloserToOther = Starts.ContainsByPredicate([&Crystal, Distance](const FWorldBuilderStart& Other)
			{
				return FVector2D::Distance(Crystal, Other.Position) < Distance;
			});
			Count += Distance < ResourceRangeCm && not bIsCloserToOther ? 1 : 0;
		}
		return Count;
	}

	/** @return A start that cannot be used on two PCs, because its harvesters would have to share; INDEX_NONE when all can. */
	int32 FindStartUnfitForLan(const FWorldBuilderDocument& Document)
	{
		constexpr int32 PlayersOfPair = 2;
		const TArray<FVector2D> Crystals = ListCrystals(Document);
		const TArray<FWorldBuilderStart>& Starts = Document.Header.Starts;
		for (int32 First = 0; First < Starts.Num(); ++First)
		{
			// All starts can be in use at once, so with more than two of them the pairs below are not enough.
			if (Starts.Num() > PlayersOfPair && CountOwnCrystals(Crystals, Starts, First) < WorldBuilderCoopArrival::CrystalsPerPlayer)
			{
				return First;
			}
			for (int32 Second = First + 1; Second < Starts.Num(); ++Second)
			{
				const int32 Without = FindStartWithoutCrystals(Crystals, {Starts[First], Starts[Second]});
				if (Without != INDEX_NONE)
				{
					return Without == 0 ? First : Second;
				}
			}
		}
		return INDEX_NONE;
	}

	/** A map that became a skirmish map keeps its enemy forces, but they do not appear in a match. */
	void CheckSkirmish(const FWorldBuilderDocument& Document, TArray<FWorldBuilderIssue>& Issues)
	{
		if (Document.Mission.Groups.Num() > 0)
		{
			AddAdvice(Issues, LOCTEXT("SkirmishForces", "Forces do not appear on a skirmish map."),
			          Document.Mission.Groups[0].Position);
		}
		const int32 Unfit = FindStartUnfitForLan(Document);
		if (Unfit != INDEX_NONE)
		{
			AddAdvice(Issues, FText::Format(
				          LOCTEXT("LanCrystals", "Start {0} has fewer than two Radixite crystals of its own within 120 m: on two "
				                  "PCs a harvester waits there."), Unfit + 1),
			          Document.Header.Starts[Unfit].Position);
		}
	}

	/** Both players of a co-op map arrive with two harvesters, and each of those is sent to a crystal of its own. */
	void CheckCoop(const FWorldBuilderDocument& Document, TArray<FWorldBuilderIssue>& Issues)
	{
		const TArray<FWorldBuilderStart>& Starts = Document.Header.Starts;
		if (Starts.Num() > WorldBuilderLimits::MinCoopStarts)
		{
			AddAdvice(Issues, LOCTEXT("ExtraCoopStarts",
			                          "A co-op map uses starts 1 and 2 for the players and start 3 for the enemy; the others stay empty."));
		}
		if (Starts.Num() < WorldBuilderCoopArrival::Players)
		{
			return;
		}
		const TArray<FVector2D> Crystals = ListCrystals(Document);
		int32 Player = FindStartWithoutCrystals(Crystals, Starts);
		while (Player != INDEX_NONE)
		{
			AddError(Issues, FText::Format(
				         LOCTEXT("CoopCrystals", "Start {0} needs two Radixite crystals of its own within 120 m."), Player + 1),
			         Starts[Player].Position);
			Player = FindStartWithoutCrystals(Crystals, Starts, Player + 1);
		}
	}
}

TArray<FWorldBuilderIssue> WorldBuilderValidation::Check(const FWorldBuilderDocument& Document,
                                                         const UWorldBuilderTerrain& Terrain,
                                                         const UWorldBuilderCatalog& Catalog,
                                                         const TFunctionRef<FWorldBuilderFoot(FName)> GetFoot)
{
	using namespace WorldBuilderValidationPrivate;
	TArray<FWorldBuilderIssue> Issues;
	CheckStarts(Document, Terrain, Issues);
	CheckObjects(Document, Catalog, GetFoot, Issues);
	CheckReach(Document, Terrain, Catalog, GetFoot, Issues);
	WorldBuilderOwnedObjectCheck::Check(Document, Terrain, Catalog, Issues);
	if (Document.Header.Type == EWorldBuilderMapType::Skirmish)
	{
		CheckSkirmish(Document, Issues);
	}
	else
	{
		CheckMission(Document, Terrain, Catalog, Issues);
	}
	if (Document.Header.Type == EWorldBuilderMapType::Coop)
	{
		CheckCoop(Document, Issues);
	}
	const auto GetWeight = [](const FWorldBuilderIssue& Issue) { return (Issue.bIsCritical ? 2 : 0) + (Issue.bIsError ? 1 : 0); };
	Issues.StableSort([&GetWeight](const FWorldBuilderIssue& A, const FWorldBuilderIssue& B) { return GetWeight(A) > GetWeight(B); });
	return Issues;
}

bool WorldBuilderValidation::GetIsFitForLan(const FWorldBuilderDocument& Document)
{
	return Document.Header.Type == EWorldBuilderMapType::Skirmish
		&& WorldBuilderValidationPrivate::FindStartUnfitForLan(Document) == INDEX_NONE;
}

bool WorldBuilderValidation::GetCanPlay(const TArray<FWorldBuilderIssue>& Issues)
{
	return not Issues.ContainsByPredicate([](const FWorldBuilderIssue& Issue) { return Issue.bIsCritical; });
}

EWorldBuilderCheckResult WorldBuilderValidation::GetResult(const TArray<FWorldBuilderIssue>& Issues)
{
	if (Issues.IsEmpty())
	{
		return EWorldBuilderCheckResult::Fine;
	}
	return GetCanPlay(Issues) ? EWorldBuilderCheckResult::Problems : EWorldBuilderCheckResult::Critical;
}

#undef LOCTEXT_NAMESPACE
