// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WarsawSightProbe.h"

#include "RTS_Survival/Missions/Warsaw/WarsawEngine.h"

#include "TimerManager.h"
#include "UObject/UObjectIterator.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishUnitOrders.h"
#include "RTS_Survival/FOWSystem/FowComponent/FowComp.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Missions/Warsaw/Director/WarsawDirector.h"
#include "RTS_Survival/Missions/Warsaw/Enemy/WarsawUnits.h"
#include "RTS_Survival/Missions/Warsaw/Parts/WarsawSitesPart.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/CollisionSetup/RTSPlayerCollision.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Weapons/HullWeaponComponent/HullWeaponComponent.h"
#include "RTS_Survival/Weapons/InfantryWeapon/InfantryWeaponMaster.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"

namespace WarsawSightProbePrivate
{
	constexpr int32 HarvestPlayer = 2;
	constexpr int32 Sides = 2;
	constexpr float EverySeconds = 0.1f;
	constexpr double AimEverySeconds = 1.0;

	/** One unit or soldier that takes part in the fog. */
	struct FSeen
	{
		bool bWasInCircle = false;
		bool bWaitsForFog = false;
		double InCircleSince = 0.0;
	};

	/** What the fog did for the units of one side. Shares are the distance to the nearest eye by its radius. */
	struct FSideSight
	{
		int32 Delays = 0;
		double DelaySum = 0.0;
		double LongestDelay = 0.0;
		double FarthestSeen = 0.0;
		double NearestUnseen = TNumericLimits<double>::Max();
		int32 MostHiddenOwn = 0;
	};

	/** One gun and its target, with the seconds it aimed there and the seconds something stood between. */
	struct FAim
	{
		double LastAt = -1.0;
		int32 Times = 0;
		int32 Seconds = 0;
		int32 Blocked = 0;
		double Metres = 0.0;
		FString Behind;
	};

	struct FWatch
	{
		TWeakObjectPtr<AWarsawDirector> Director;
		TMap<TWeakObjectPtr<const UFowComp>, FSeen> Seen;
		FSideSight Sight[Sides];
		TMap<FString, FAim> Aims;
		double EndsAt = 0.0;
		double NextAimAt = 0.0;
		bool bIsFirst = true;
		FTimerHandle Handle;
	};

	bool GetIsPlayers(const UFowComp& Part)
	{
		return Part.GetVisionOwner() == UWarsawSitesPart::HumanPlayer;
	}

	TArray<UFowComp*> GetParts(const UWorld& World)
	{
		TArray<UFowComp*> Parts;
		for (TObjectIterator<UFowComp> It; It; ++It)
		{
			// The fog switches the component on when the unit joins it.
			if (It->GetWorld() == &World && IsValid(It->GetOwner()) && not It->Retired() && It->IsActive())
			{
				Parts.Add(*It);
			}
		}
		return Parts;
	}

	/** @return The smallest distance to an eye of the other side, by the radius of that eye. */
	double GetShare(const UFowComp& Part, const TArray<UFowComp*>& Parts)
	{
		const bool bIsPlayers = GetIsPlayers(Part);
		const FVector Place = Part.GetOwner()->GetActorLocation();
		double Share = TNumericLimits<double>::Max();
		for (const UFowComp* const Eye : Parts)
		{
			if (Eye->GetIsVisionSource() && GetIsPlayers(*Eye) != bIsPlayers)
			{
				Share = FMath::Min(Share, FVector::Dist2D(Place, Eye->GetOwner()->GetActorLocation()) / Eye->GetVisionRadius());
			}
		}
		return Share;
	}

	void NoteSeen(FWatch& Watch, const UFowComp& Part, const double Share, const double Now)
	{
		const AActor& Owner = *Part.GetOwner();
		const bool bIsPlayers = GetIsPlayers(Part);
		const bool bIsSeen = bIsPlayers ? Owner.Tags.Contains(DeveloperSettings::GamePlay::FoW::TagUnitInEnemyVision) : not Owner.IsHidden();
		FSideSight& Side = Watch.Sight[bIsPlayers ? 0 : 1];
		FSeen& Row = Watch.Seen.FindOrAdd(&Part);
		const bool bIsInCircle = Share < 1.0;
		if (bIsInCircle && not Row.bWasInCircle)
		{
			Row.InCircleSince = Now;
			// Whoever stood in the circle when the watch began has no beginning to measure from.
			Row.bWaitsForFog = not Watch.bIsFirst && not bIsSeen;
		}
		Row.bWasInCircle = bIsInCircle;
		if (bIsSeen && Row.bWaitsForFog)
		{
			const double Delay = Now - Row.InCircleSince;
			++Side.Delays;
			Side.DelaySum += Delay;
			Side.LongestDelay = FMath::Max(Side.LongestDelay, Delay);
		}
		Row.bWaitsForFog = Row.bWaitsForFog && not bIsSeen && bIsInCircle;
		constexpr double FarAway = 10.0;
		if (bIsSeen && Share < FarAway)
		{
			Side.FarthestSeen = FMath::Max(Side.FarthestSeen, Share);
		}
		if (not bIsSeen)
		{
			Side.NearestUnseen = FMath::Min(Side.NearestUnseen, Share);
		}
	}

	void StepSight(FWatch& Watch, const UWorld& World)
	{
		const TArray<UFowComp*> Parts = GetParts(World);
		int32 HiddenOwn = 0;
		for (const UFowComp* const Part : Parts)
		{
			NoteSeen(Watch, *Part, GetShare(*Part, Parts), World.GetTimeSeconds());
			HiddenOwn += GetIsPlayers(*Part) && Part->GetOwner()->IsHidden() ? 1 : 0;
		}
		Watch.Sight[0].MostHiddenOwn = FMath::Max(Watch.Sight[0].MostHiddenOwn, HiddenOwn);
		Watch.bIsFirst = false;
	}

	void NoteAim(FWatch& Watch, const UWorld& World, const AActor& Unit, const AActor& Gun, const FVector& Muzzle, AActor* const Target,
	             const int32 Player)
	{
		if (not IsValid(Target))
		{
			return;
		}
		constexpr double BodyHeightCm = 80.0;
		constexpr double CmPerMetre = 100.0;
		const FVector Goal = Target->GetActorLocation() + FVector(0.0, 0.0, BodyHeightCm);
		FCollisionQueryParams Query;
		Query.AddIgnoredActor(&Unit);
		Query.AddIgnoredActor(&Gun);
		FHitResult Hit;
		const bool bIsHit = World.LineTraceSingleByChannel(Hit, Muzzle, Goal, FRTSPlayerCollision::GetWeaponTraceChannel(Player), Query);
		const AActor* const Between = bIsHit ? Hit.GetActor() : nullptr;
		const bool bIsBlocked = bIsHit && Between != Target && not (IsValid(Between) && Between->IsAttachedTo(Target));
		FAim& Aim = Watch.Aims.FindOrAdd(FString::Printf(TEXT("player=%d %s to %s"), Player, *Unit.GetName(), *Target->GetName()));
		const double Now = World.GetTimeSeconds();
		// One look may be missed; a longer pause is a new fight.
		constexpr double PauseSeconds = 2.5;
		if (Aim.LastAt < 0.0 || Now - Aim.LastAt > PauseSeconds)
		{
			++Aim.Times;
			UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW aim_begins player=%d %s to %s time=%d blocked=%d"), Player, *Unit.GetName(),
			       *Target->GetName(), Aim.Times, bIsBlocked ? 1 : 0);
		}
		Aim.LastAt = Now;
		++Aim.Seconds;
		Aim.Blocked += bIsBlocked ? 1 : 0;
		Aim.Metres = FVector::Dist2D(Muzzle, Goal) / CmPerMetre;
		Aim.Behind = bIsBlocked ? GetNameSafe(Between) : Aim.Behind;
	}

	void NoteAimsOf(FWatch& Watch, const UWorld& World, AActor& Unit, const int32 Player)
	{
		for (ACPPTurretsMaster* const Turret : WarsawUnits::GetTurrets(Unit))
		{
			if (IsValid(Turret))
			{
				NoteAim(Watch, World, Unit, *Turret, Turret->GetActorLocation(), Turret->GetCurrentTargetActor(), Player);
			}
		}
		constexpr double HullGunHeightCm = 130.0;
		TInlineComponentArray<UHullWeaponComponent*> HullGuns(&Unit);
		for (const UHullWeaponComponent* const Gun : HullGuns)
		{
			NoteAim(Watch, World, Unit, Unit, Unit.GetActorLocation() + FVector(0.0, 0.0, HullGunHeightCm), Gun->GetCurrentTargetActor(), Player);
		}
		const ASquadController* const Squad = Cast<ASquadController>(&Unit);
		if (not Squad)
		{
			return;
		}
		for (const ASquadUnit* const Soldier : Squad->GetSquadUnitsForNetRoster())
		{
			const AInfantryWeaponMaster* const Rifle = IsValid(Soldier) ? Soldier->GetInfantryWeapon() : nullptr;
			if (IsValid(Rifle))
			{
				NoteAim(Watch, World, *Soldier, *Rifle, Rifle->GetActorLocation(), Rifle->GetCurrentTargetActor(), Player);
			}
		}
	}

	void StepAims(FWatch& Watch, const UWorld& World)
	{
		const UGameUnitManager* const Manager = FRTS_Statics::GetGameUnitManager(&World);
		if (World.GetTimeSeconds() < Watch.NextAimAt || not IsValid(Manager))
		{
			return;
		}
		Watch.NextAimAt = World.GetTimeSeconds() + AimEverySeconds;
		for (const int32 Player : {UWarsawSitesPart::HumanPlayer, HarvestPlayer})
		{
			for (AActor* const Unit : SkirmishUnitOrders::GetCombatUnitsOfPlayer(*Manager, Player))
			{
				NoteAimsOf(Watch, World, *Unit, Player);
			}
		}
	}

	void Tell(const FWatch& Watch)
	{
		const TCHAR* const Names[Sides] = {TEXT("player"), TEXT("harvest")};
		for (int32 Index = 0; Index < Sides; ++Index)
		{
			const FSideSight& Side = Watch.Sight[Index];
			UE_LOG(LogWarsaw, Display,
			       TEXT("RTS_WARSAW sight units_of=%s delays=%d average=%.2f longest=%.2f farthest_seen=%.3f nearest_unseen=%.3f hidden_own=%d"),
			       Names[Index], Side.Delays, Side.Delays > 0 ? Side.DelaySum / Side.Delays : 0.0, Side.LongestDelay, Side.FarthestSeen,
			       Side.NearestUnseen, Side.MostHiddenOwn);
		}
		for (const TPair<FString, FAim>& Row : Watch.Aims)
		{
			UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW aim %s seconds=%d blocked=%d metres=%.0f behind=%s"), *Row.Key,
			       Row.Value.Seconds, Row.Value.Blocked, Row.Value.Metres, *Row.Value.Behind);
		}
		UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW sight watch over"));
	}
}

FString WarsawSightProbe::Watch(AWarsawDirector& Director, const double Seconds)
{
	using namespace WarsawSightProbePrivate;
	UWorld* const World = Director.GetWorld();
	const TSharedRef<FWatch> Row = MakeShared<FWatch>();
	Row->Director = &Director;
	Row->EndsAt = World->GetTimeSeconds() + Seconds;
	constexpr bool bIsRepeated = true;
	World->GetTimerManager().SetTimer(Row->Handle, FTimerDelegate::CreateWeakLambda(&Director, [Row, World]()
	{
		// The timer owns this function, so the row must outlive the moment that ends the timer.
		const TSharedRef<FWatch> Kept = Row;
		StepSight(*Kept, *World);
		StepAims(*Kept, *World);
		if (World->GetTimeSeconds() < Kept->EndsAt)
		{
			return;
		}
		Tell(*Kept);
		World->GetTimerManager().ClearTimer(Kept->Handle);
	}), EverySeconds, bIsRepeated);
	return FString::Printf(TEXT("Watching sight and aims for %.0f seconds"), Seconds);
}
