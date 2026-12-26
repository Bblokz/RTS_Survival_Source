// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopParisTypes.h"

namespace CoopParisNames
{
	const FString NestPrefix(TEXT("Nest_"));
	const FString ArteryPrefix(TEXT("Artery_"));

	FName Make(const TCHAR* const Prefix, const ECoopParisCrown Crown)
	{
		return FName(FString(Prefix) + CoopParis::Name(Crown));
	}
}

const TCHAR* CoopParis::Name(const ECoopParisCrown Crown)
{
	switch (Crown)
	{
	case ECoopParisCrown::Arc: return TEXT("Arc");
	case ECoopParisCrown::Invalides: return TEXT("Invalides");
	default: return TEXT("Tower");
	}
}

FName CoopParis::NestId(const ECoopParisCrown Crown)
{
	return CoopParisNames::Make(*CoopParisNames::NestPrefix, Crown);
}

FName CoopParis::ArteryId(const ECoopParisCrown Crown)
{
	return CoopParisNames::Make(*CoopParisNames::ArteryPrefix, Crown);
}

FName CoopParis::HeartId()
{
	return FName(TEXT("Heart"));
}

TOptional<ECoopParisCrown> CoopParis::FindCrown(const FName GrowthId)
{
	for (int32 Index = 0; Index < CrownCount; ++Index)
	{
		const ECoopParisCrown Crown = CrownAt(Index);
		if (GrowthId == NestId(Crown) || GrowthId == ArteryId(Crown))
		{
			return Crown;
		}
	}
	return {};
}

bool CoopParis::GetIsNest(const FName GrowthId)
{
	return GrowthId.ToString().StartsWith(CoopParisNames::NestPrefix);
}

FName CoopParis::CrownTag(const ECoopParisCrown Crown)
{
	return CoopParisNames::Make(TEXT("Coop.Paris.Crown."), Crown);
}

FName CoopParis::NestTag(const ECoopParisCrown Crown)
{
	return CoopParisNames::Make(TEXT("Coop.Paris.Nest."), Crown);
}

FName CoopParis::WeakSpotTag(const ECoopParisCrown Crown)
{
	return CoopParisNames::Make(TEXT("Coop.Paris.Artery."), Crown);
}

FName CoopParis::ArteryPointTag(const ECoopParisCrown Crown, const int32 Number)
{
	return FName(FString::Printf(TEXT("Coop.Paris.ArteryPoint.%s.%d"), Name(Crown), Number));
}

FName CoopParis::HeavyBridgeTag(const int32 Number)
{
	return FName(FString::Printf(TEXT("Coop.Paris.Bridge.Heavy.%d"), Number));
}

FName CoopParis::StartTag(const uint8 Player)
{
	return FName(FString::Printf(TEXT("Coop.Start.%d"), Player));
}
