// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderOwner.h"

#include "WorldBuilderMission.h"

#define LOCTEXT_NAMESPACE "WorldBuilderOwner"

TConstArrayView<EWorldBuilderOwner> WorldBuilderOwners::Get(const EWorldBuilderMapType Type)
{
	static const EWorldBuilderOwner Skirmish[] = {
		EWorldBuilderOwner::Player1, EWorldBuilderOwner::Player2, EWorldBuilderOwner::Player3, EWorldBuilderOwner::Player4
	};
	static const EWorldBuilderOwner Mission[] = {EWorldBuilderOwner::Player1, EWorldBuilderOwner::Enemy};
	static const EWorldBuilderOwner Coop[] = {
		EWorldBuilderOwner::Player1, EWorldBuilderOwner::Player2, EWorldBuilderOwner::Enemy
	};
	switch (Type)
	{
	case EWorldBuilderMapType::Mission: return MakeArrayView(Mission);
	case EWorldBuilderMapType::Coop: return MakeArrayView(Coop);
	default: return MakeArrayView(Skirmish);
	}
}

EWorldBuilderOwner WorldBuilderOwners::Fit(const EWorldBuilderOwner Owner, const EWorldBuilderMapType Type)
{
	if (Owner == EWorldBuilderOwner::None || Get(Type).Contains(Owner))
	{
		return Owner;
	}
	// The opponent of a skirmish starts at the second place; the other way round every opponent is the enemy.
	return Type == EWorldBuilderMapType::Skirmish ? EWorldBuilderOwner::Player2 : EWorldBuilderOwner::Enemy;
}

int32 WorldBuilderOwners::GetStart(const EWorldBuilderOwner Owner)
{
	return GetIsPlayer(Owner) ? static_cast<int32>(Owner) - static_cast<int32>(EWorldBuilderOwner::Player1) : INDEX_NONE;
}

bool WorldBuilderOwners::GetIsPlayer(const EWorldBuilderOwner Owner)
{
	return Owner >= EWorldBuilderOwner::Player1 && Owner <= EWorldBuilderOwner::Player4;
}

FText WorldBuilderOwners::GetName(const EWorldBuilderOwner Owner, const EWorldBuilderMapType Type)
{
	if (Owner == EWorldBuilderOwner::None)
	{
		return LOCTEXT("Nobody", "Nobody");
	}
	if (Owner == EWorldBuilderOwner::Enemy)
	{
		return LOCTEXT("Enemy", "Enemy");
	}
	return GetStartName(GetStart(Owner), Type);
}

FText WorldBuilderOwners::GetStartName(const int32 Start, const EWorldBuilderMapType Type)
{
	const bool bIsMission = Type == EWorldBuilderMapType::Mission;
	const int32 EnemyStart = bIsMission ? 1 : 2;
	if (Type == EWorldBuilderMapType::Skirmish)
	{
		return FText::Format(LOCTEXT("Start", "Start {0}"), Start + 1);
	}
	if (Start == 0)
	{
		return bIsMission ? LOCTEXT("Player", "Player") : LOCTEXT("FirstPlayer", "First player");
	}
	if (Start == EnemyStart)
	{
		return LOCTEXT("EnemyBase", "Enemy base");
	}
	return Start < EnemyStart ? LOCTEXT("SecondPlayer", "Second player") : LOCTEXT("Unused", "Not used");
}

EWorldBuilderOwner WorldBuilderOwners::GetStartOwner(const int32 Start, const EWorldBuilderMapType Type)
{
	const TConstArrayView<EWorldBuilderOwner> Owners = Get(Type);
	return Owners.IsValidIndex(Start) ? Owners[Start] : EWorldBuilderOwner::None;
}

FLinearColor WorldBuilderOwners::GetColor(const EWorldBuilderOwner Owner)
{
	switch (Owner)
	{
	case EWorldBuilderOwner::Player1: return FLinearColor(0.1f, 0.45f, 1.f);
	case EWorldBuilderOwner::Player2: return FLinearColor(0.15f, 0.9f, 0.2f);
	case EWorldBuilderOwner::Player3: return FLinearColor(1.f, 0.65f, 0.05f);
	case EWorldBuilderOwner::Player4: return FLinearColor(0.7f, 0.25f, 1.f);
	case EWorldBuilderOwner::Enemy: return FLinearColor(1.f, 0.1f, 0.05f);
	default: return FLinearColor(0.6f, 0.6f, 0.6f);
	}
}

#undef LOCTEXT_NAMESPACE
