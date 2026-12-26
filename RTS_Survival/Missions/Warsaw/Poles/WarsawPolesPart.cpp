// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WarsawPolesPart.h"

#include "RTS_Survival/Missions/Warsaw/WarsawEngine.h"

#include "RTS_Survival/Enemy/Skirmish/SkirmishUnitOrders.h"
#include "RTS_Survival/Environment/WarsawPockets/WarsawPocketYard.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Missions/Warsaw/Data/WarsawData.h"
#include "RTS_Survival/Missions/Warsaw/Director/WarsawDirector.h"
#include "RTS_Survival/Missions/Warsaw/Enemy/WarsawUnits.h"
#include "RTS_Survival/Missions/Warsaw/Parts/WarsawSitesPart.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Weapons/InfantryWeapon/InfantryWeaponMaster.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"

namespace WarsawPolesPrivate
{
	const FName DefenderTag = TEXT("Defender");
	const FName GunTag = TEXT("GunMount");
	constexpr double OrderExtent = 1000.0;
	// A smaller difference of reach is not worth an upgrade.
	constexpr float LeastReachChangeCm = 100.f;
	constexpr float WakeCheckSeconds = 1.f;

	TArray<ASquadUnit*> GetMen(const FWarsawPolePost& Post)
	{
		ASquadController* const Squad = Cast<ASquadController>(Post.Unit.Get());
		if (not IsValid(Squad) || not Squad->GetIsSquadFullyLoadedAndInitialized())
		{
			return {};
		}
		TArray<ASquadUnit*> Men = Squad->GetSquadUnitsChecked();
		Men.RemoveAll([](ASquadUnit* const Man) { return not RTSFunctionLibrary::RTSIsValid(Man); });
		return Men;
	}
}

bool UWarsawPolesPart::GetIsPostWanted(const FWarsawPocketState& Pocket, const bool bIsGun)
{
	return bIsGun ? Pocket.GetHasJoined() : Pocket.GetIsAlive();
}

bool UWarsawPolesPart::GetMayReplace(const FWarsawPocketState& Pocket, const float SecondsToWait)
{
	return SecondsToWait <= 0.f && Pocket.Food > 0.f;
}

void UWarsawPolesPart::OnBegin()
{
	const UWarsawForces& Forces = GetDirector()->GetForces();
	for (int32 Index = 0; Index < FWarsawState::PocketCount; ++Index)
	{
		constexpr bool bIsGun = false;
		AddPosts(static_cast<EWarsawPocket>(Index), WarsawPolesPrivate::DefenderTag, Forces.PocketDefenders, bIsGun);
	}
	constexpr bool bIsGun = true;
	AddPosts(EWarsawPocket::Power, WarsawPolesPrivate::GunTag, Forces.PowerGuns, bIsGun);
}

void UWarsawPolesPart::AddPosts(const EWarsawPocket Pocket, const FName PointTag,
                                const TArray<TSoftClassPtr<AActor>>& Classes, const bool bIsGun)
{
	const AActor* const Actor = GetDirector()->FindTagged(UWarsawSitesPart::GetPocketTag(Pocket));
	const AWarsawPocketYard* const Yard = Cast<AWarsawPocketYard>(Actor);
	// The director reports a missing yard at the start.
	if (not IsValid(Yard))
	{
		return;
	}
	const TArray<FTransform> Places = Yard->GetPoints(PointTag);
	const int32 Count = FMath::Min(Places.Num(), Classes.Num());
	for (int32 Index = 0; Index < Count; ++Index)
	{
		FWarsawPolePost& Post = M_Posts.AddDefaulted_GetRef();
		Post.Pocket = Pocket;
		Post.Class = Classes[Index];
		// Points of a yard can be scaled; a unit must not be.
		Post.Place = FTransform(Places[Index].GetRotation(), Places[Index].GetLocation());
		Post.bIsGun = bIsGun;
	}
	UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW pole_posts pocket=%s point=%s places=%d classes=%d"),
	       *UEnum::GetValueAsString(Pocket), *PointTag.ToString(), Places.Num(), Classes.Num());
}

void UWarsawPolesPart::Match(const FWarsawState& State, const bool bInstant)
{
	for (int32 Index = 0; Index < M_Posts.Num(); ++Index)
	{
		MatchPost(Index);
	}
}

void UWarsawPolesPart::MatchPost(const int32 Index)
{
	FWarsawPolePost& Post = M_Posts[Index];
	const FWarsawPocketState& Pocket = GetDirector()->GetState().GetPocket(Post.Pocket);
	if (not GetIsPostWanted(Pocket, Post.bIsGun))
	{
		EmptyPost(Post);
		return;
	}
	if (Post.bIsComing || WarsawUnits::GetIsLiving(Post.Unit.Get()) || Post.Class.IsNull())
	{
		return;
	}
	// Step asks again.
	if (GetMayReplace(Pocket, Post.Wait) && not WarsawUnits::GetIsGroundUnfinished(*this))
	{
		RequestUnit(Index);
	}
}

void UWarsawPolesPart::EmptyPost(FWarsawPolePost& Post)
{
	if (AActor* const Unit = Post.Unit.Get(); WarsawUnits::GetIsLiving(Unit))
	{
		WarsawUnits::Remove(*Unit);
	}
	Post.Unit.Reset();
	Post.Wait = 0.f;
}

void UWarsawPolesPart::RequestUnit(const int32 Index)
{
	FWarsawPolePost& Post = M_Posts[Index];
	const FWarsawFighterNumbers& Numbers = GetDirector()->GetTuning().Fighters;
	// First, because a loaded class may answer at once. The wait counts for the next loss.
	Post.bIsComing = true;
	Post.bHasReach = false;
	Post.Wait = Post.bIsGun ? Numbers.PowerGunReplaceSeconds : Numbers.PoleReplaceSeconds;
	if (not Post.bIsGun)
	{
		// The post itself moves to the navmesh, or the squad would be sent back to a place it cannot reach.
		Post.Place.SetLocation(WarsawUnits::Project(*this, Post.Place.GetLocation()));
	}
	const FTransform Place = Post.Place;
	const TWeakObjectPtr<UWarsawPolesPart> WeakThis(this);
	WarsawUnits::RequestClass(*this, Post.Class, Place, UWarsawSitesPart::HumanPlayer, [WeakThis, Index](AActor* const Unit)
	{
		if (WeakThis.IsValid())
		{
			WeakThis->OnUnitArrived(Index, Unit);
		}
	});
}

void UWarsawPolesPart::OnUnitArrived(const int32 Index, AActor* const Unit)
{
	FWarsawPolePost& Post = M_Posts[Index];
	Post.bIsComing = false;
	if (not IsValid(Unit))
	{
		RTSFunctionLibrary::ReportError(TEXT("Warsaw: a Polish unit could not be made: ") + Post.Class.ToString());
		// Trying again would fail and report again for the whole match.
		Post.Class.Reset();
		return;
	}
	// The pocket may have fallen while it loaded.
	if (not GetIsPostWanted(GetDirector()->GetState().GetPocket(Post.Pocket), Post.bIsGun))
	{
		WarsawUnits::Remove(*Unit);
		return;
	}
	Post.Unit = Unit;
	constexpr bool bGoesAfterEnemies = false;
	WarsawUnits::SetStance(*Unit, bGoesAfterEnemies);
	WarsawUnits::KeepFromPlayer(*Unit);
	WarsawUnits::PutOnWalkableGround(*Unit);
	if (ASquadController* const Squad = Cast<ASquadController>(Unit))
	{
		Squad->SetAutomaticCoverBlocked(true);
	}
}

void UWarsawPolesPart::Step(const float Seconds)
{
	M_SecondsToWakeCheck -= Seconds;
	if (M_SecondsToWakeCheck <= 0.f)
	{
		M_SecondsToWakeCheck = WarsawPolesPrivate::WakeCheckSeconds;
		WakeWherePlayerIs();
		LetPocketsRest();
	}
	for (int32 Index = 0; Index < M_Posts.Num(); ++Index)
	{
		StepPost(Index, Seconds);
	}
}

void UWarsawPolesPart::WakeWherePlayerIs()
{
	const UGameUnitManager* const Manager = FRTS_Statics::GetGameUnitManager(this);
	if (not IsValid(Manager))
	{
		return;
	}
	const TArray<AActor*> PlayerUnits = SkirmishUnitOrders::GetCombatUnitsOfPlayer(*Manager, UWarsawSitesPart::HumanPlayer);
	for (int32 Index = 0; Index < FWarsawState::PocketCount; ++Index)
	{
		const EWarsawPocket Pocket = static_cast<EWarsawPocket>(Index);
		const bool bHasJoined = GetDirector()->GetState().GetPocket(Pocket).GetHasJoined();
		if (not GetIsAwake(Pocket) && (bHasJoined || GetIsPlayerNear(Pocket, PlayerUnits)))
		{
			Wake(Pocket);
		}
	}
}

bool UWarsawPolesPart::GetIsPlayerNear(const EWarsawPocket Pocket, const TArray<AActor*>& PlayerUnits) const
{
	const double Near = GetDirector()->GetTuning().Fighters.PoleWakeCm;
	const auto GetIsNearPost = [Near, &PlayerUnits, this](const FWarsawPolePost& Post)
	{
		return PlayerUnits.ContainsByPredicate([Near, &Post, this](AActor* const Unit)
		{
			// The defenders belong to the player too.
			return not GetIsPole(Unit) && FVector::Dist2D(SkirmishUnitOrders::GetUnitLocation(*Unit), Post.Place.GetLocation()) < Near;
		});
	};
	return M_Posts.ContainsByPredicate([Pocket, &GetIsNearPost](const FWarsawPolePost& Post)
	{
		return Post.Pocket == Pocket && not Post.bIsGun && GetIsNearPost(Post);
	});
}

bool UWarsawPolesPart::GetIsPole(const AActor* const Unit) const
{
	return M_Posts.ContainsByPredicate([Unit](const FWarsawPolePost& Post) { return Post.Unit.Get() == Unit; });
}

void UWarsawPolesPart::LetPocketsRest() const
{
	for (const FWarsawPolePost& Post : M_Posts)
	{
		if (not Post.bIsGun && not GetIsAwake(Post.Pocket))
		{
			LetRest(Post);
		}
	}
}

void UWarsawPolesPart::LetRest(const FWarsawPolePost& Post) const
{
	UGameUnitManager* const Manager = FRTS_Statics::GetGameUnitManager(this);
	if (not IsValid(Manager))
	{
		return;
	}
	for (ASquadUnit* const Man : WarsawPolesPrivate::GetMen(Post))
	{
		// The enemy looks for targets in the lists of the unit manager only.
		Manager->RemoveSquadUnitForPlayer(Man, UWarsawSitesPart::HumanPlayer);
		if (AInfantryWeaponMaster* const Weapon = Man->GetInfantryWeapon(); IsValid(Weapon))
		{
			Weapon->DisableWeaponSearch();
		}
	}
}

void UWarsawPolesPart::Wake(const EWarsawPocket Pocket)
{
	M_IsAwake[static_cast<int32>(Pocket)] = true;
	UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW poles_awake pocket=%s"), *UEnum::GetValueAsString(Pocket));
	UGameUnitManager* const Manager = FRTS_Statics::GetGameUnitManager(this);
	if (not IsValid(Manager))
	{
		return;
	}
	for (const FWarsawPolePost& Post : M_Posts)
	{
		if (Post.Pocket != Pocket || Post.bIsGun)
		{
			continue;
		}
		for (ASquadUnit* const Man : WarsawPolesPrivate::GetMen(Post))
		{
			Manager->AddSquadUnitForPlayer(Man, UWarsawSitesPart::HumanPlayer);
			if (AInfantryWeaponMaster* const Weapon = Man->GetInfantryWeapon(); IsValid(Weapon))
			{
				constexpr bool bUseLastTarget = false;
				Weapon->SetAutoEngageTargets(bUseLastTarget);
			}
		}
	}
}

void UWarsawPolesPart::WakeAll()
{
	for (int32 Index = 0; Index < FWarsawState::PocketCount; ++Index)
	{
		Wake(static_cast<EWarsawPocket>(Index));
	}
}

FString UWarsawPolesPart::Describe() const
{
	FString Text;
	for (int32 Index = 0; Index < FWarsawState::PocketCount; ++Index)
	{
		const EWarsawPocket Pocket = static_cast<EWarsawPocket>(Index);
		Text += FString::Printf(TEXT("%s awake=%d men="), *UEnum::GetValueAsString(Pocket), GetIsAwake(Pocket) ? 1 : 0);
		for (const FWarsawPolePost& Post : M_Posts)
		{
			Text += Post.Pocket == Pocket && not Post.bIsGun
				? FString::Printf(TEXT("%d+"), WarsawPolesPrivate::GetMen(Post).Num()) : FString();
		}
		Text += TEXT(" | ");
	}
	return Text;
}

void UWarsawPolesPart::StepPost(const int32 Index, const float Seconds)
{
	FWarsawPolePost& Post = M_Posts[Index];
	AActor* const Unit = Post.Unit.Get();
	if (WarsawUnits::GetIsLiving(Unit))
	{
		KeepAtPost(Post, *Unit, Seconds);
		return;
	}
	Post.Wait -= Post.bIsComing ? 0.f : Seconds;
	MatchPost(Index);
}

void UWarsawPolesPart::KeepAtPost(FWarsawPolePost& Post, AActor& Unit, const float Seconds) const
{
	WarsawUnits::KeepFromPlayer(Unit);
	if (Post.bIsGun)
	{
		GiveReach(Post, Unit);
		return;
	}
	Post.UntilOrder -= Seconds;
	const FWarsawFighterNumbers& Numbers = GetDirector()->GetTuning().Fighters;
	if (Post.UntilOrder > 0.f || not WarsawUnits::GetIsReady(Unit) || not WarsawUnits::GetIsIdle(Unit))
	{
		return;
	}
	Post.UntilOrder = Numbers.OrderSeconds;
	const FVector Place = SkirmishUnitOrders::GetUnitLocation(Unit);
	if (FVector::Dist2D(Place, Post.Place.GetLocation()) <= Numbers.PoleLeash)
	{
		return;
	}
	(void)SkirmishUnitOrders::IssueMove(Unit, Post.Place.GetLocation(), WarsawPolesPrivate::OrderExtent);
}

void UWarsawPolesPart::GiveReach(FWarsawPolePost& Post, AActor& Unit) const
{
	if (Post.bHasReach)
	{
		return;
	}
	const float Reach = GetDirector()->GetTuning().World.PowerGunRange;
	for (ACPPTurretsMaster* const Turret : WarsawUnits::GetTurrets(Unit))
	{
		// Copy: an upgrade makes the turret read its weapons again.
		const TArray<UWeaponState*> Weapons = IsValid(Turret) ? Turret->GetWeapons() : TArray<UWeaponState*>();
		for (UWeaponState* const Weapon : Weapons)
		{
			if (not IsValid(Weapon))
			{
				continue;
			}
			Post.bHasReach = true;
			FBehaviourWeaponAttributes Change;
			Change.Range = Reach - Weapon->GetRange();
			if (FMath::Abs(Change.Range) >= WarsawPolesPrivate::LeastReachChangeCm)
			{
				Weapon->Upgrade(Change);
			}
		}
	}
}
