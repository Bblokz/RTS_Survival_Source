// Copyright (C) 2020-2025 Bas Blokzijl - All rights reserved.

#include "TeamWeaponCrewMontages.h"

#include "Animation/AnimMontage.h"

FTeamWeaponCrewMontageEntry FTeamWeaponCrewMontageEntry::GetEntryForSide(const bool bIsOnWeaponRightSide) const
{
	FTeamWeaponCrewMontageEntry SideEntry = *this;
	if (not bIsOnWeaponRightSide && LeftSideMontage != nullptr)
	{
		SideEntry.Montage = LeftSideMontage;
	}
	if (not bIsOnWeaponRightSide && LeftSideIdleLoopMontage != nullptr)
	{
		SideEntry.IdleLoopMontage = LeftSideIdleLoopMontage;
	}
	return SideEntry;
}

const FTeamWeaponCrewMontageEntry& FTeamWeaponCrewMontage::ResolveEntry(
	const ESquadSubtype TeamWeaponSquadSubtype) const
{
	for (const FTeamWeaponCrewMontageOverride& Override : Overrides)
	{
		if (Override.GetAppliesToSubtype(TeamWeaponSquadSubtype))
		{
			return Override.Entry;
		}
	}
	return Base;
}

FTeamWeaponCrewMontages::FTeamWeaponCrewMontages()
{
	// Loaders are expected to react to the weapon reloading instead of looping.
	Loader.Base.bReactToWeaponFire = true;
	AdditionalLoader.Base.bReactToWeaponFire = true;
}

const FTeamWeaponCrewMontageEntry* FTeamWeaponCrewMontages::ResolveEntry(
	const ECrewPositionType CrewRole,
	const ESquadSubtype TeamWeaponSquadSubtype) const
{
	const FTeamWeaponCrewMontage* CrewMontage = GetMontageForRole(CrewRole);
	if (CrewMontage == nullptr)
	{
		return nullptr;
	}
	return &CrewMontage->ResolveEntry(TeamWeaponSquadSubtype);
}

const FTeamWeaponCrewMontage* FTeamWeaponCrewMontages::GetMontageForRole(const ECrewPositionType CrewRole) const
{
	switch (CrewRole)
	{
	case ECrewPositionType::Gunner:
		return &Gunner;
	case ECrewPositionType::Loader:
		return &Loader;
	case ECrewPositionType::Spotter:
		return &Spotter;
	case ECrewPositionType::AdditionalLoader:
		return &AdditionalLoader;
	case ECrewPositionType::Commander:
		return &Commander;
	case ECrewPositionType::None:
		break;
	}
	return nullptr;
}

UAnimMontage* FTeamWeaponCrewTransitionSideMontages::GetMontageForSide(const bool bIsOnWeaponRightSide) const
{
	if (not bIsOnWeaponRightSide && LeftSideMontage != nullptr)
	{
		return LeftSideMontage;
	}
	return RightSideMontage;
}

const FTeamWeaponCrewTransitionSideMontages& FTeamWeaponCrewTransitionMontageSet::GetSideMontages(
	const ETeamWeaponCrewTransition Transition) const
{
	return Transition == ETeamWeaponCrewTransition::Deploy ? Deploy : Pack;
}

UAnimMontage* FTeamWeaponCrewTransitionMontageSet::GetMontage(
	const ETeamWeaponCrewTransition Transition,
	const ECrewPositionType CrewRole,
	const bool bIsOnWeaponRightSide) const
{
	if (const FTeamWeaponCrewTransitionRoleMontages* RoleEntry = RoleMontages.Find(CrewRole))
	{
		return Transition == ETeamWeaponCrewTransition::Deploy ? RoleEntry->Deploy : RoleEntry->Pack;
	}
	return GetSideMontages(Transition).GetMontageForSide(bIsOnWeaponRightSide);
}

const FTeamWeaponCrewTransitionMontageSet& FTeamWeaponCrewTransitionMontages::ResolveSet(
	const ESquadSubtype TeamWeaponSquadSubtype) const
{
	for (const FTeamWeaponCrewTransitionMontageOverride& Override : Overrides)
	{
		if (Override.GetAppliesToSubtype(TeamWeaponSquadSubtype))
		{
			return Override.MontageSet;
		}
	}
	return Base;
}
