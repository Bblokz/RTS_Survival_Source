// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertGunRoads.h"

#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"

#include "RTS_Survival/Missions/Velbert/Data/VelbertData.h"
#include "RTS_Survival/Missions/Velbert/Director/VelbertDirector.h"
#include "RTS_Survival/Missions/Velbert/Enemy/VelbertUnits.h"
#include "RTS_Survival/Missions/Velbert/Guns/VelbertGunsRules.h"

namespace VelbertGunRoadsPrivate
{
	FName MakeName(const TCHAR* const Kind, const int32 Number)
	{
		return FName(*FString::Printf(TEXT("%s_%d"), Kind, Number));
	}

	FName GetPlaceName(const int32 GunPlace)
	{
		return MakeName(TEXT("guns"), GunPlace + 1);
	}

	FVelbertGunPost FindFreePost(const AVelbertDirector& Director, const FVector& Wanted, const double Yaw)
	{
		FVelbertGunPost Post;
		Post.Place = VelbertUnits::Project(Director, Wanted);
		Post.Yaw = Yaw;
		return Post;
	}
}

FVelbertGunPost VelbertGunRoads::FindPlace(const AVelbertDirector& Director, const int32 GunPlace)
{
	const FName Name = VelbertGunRoadsPrivate::GetPlaceName(GunPlace);
	const TArray<FVector2D>& Places = Director.GetRules().GetNumbers().Places;
	constexpr int32 Workshop = static_cast<int32>(EVelbertPlace::Workshop);
	FVelbertGunPost Post;
	if (not Director.TryGetGround(Name, Post.Place))
	{
		return Post;
	}
	const float* const Yaw = Director.GetLayout().Yaws.Find(Name);
	const FVector Enemy = Places.IsValidIndex(Workshop) ? FVector(Places[Workshop], 0.0) : FVector::ZeroVector;
	Post.Yaw = Yaw ? static_cast<double>(*Yaw) : VelbertGunsRules::GetYawTo(Post.Place, Enemy);
	return Post;
}

FVelbertGunPost VelbertGunRoads::FindUnloading(const AVelbertDirector& Director, const int32 GunPlace)
{
	using namespace VelbertGunRoadsPrivate;
	const FVelbertGunPost Middle = FindPlace(Director, GunPlace);
	const FVector Forward = FRotator(0.0, Middle.Yaw, 0.0).Vector();
	return FindFreePost(Director, Middle.Place - Forward * Director.GetTuning().Fighters.UnloadingBehindCm, Middle.Yaw);
}

TArray<FVector> VelbertGunRoads::FindRoad(const AVelbertDirector& Director, const int32 FromPlace, const int32 ToPlace)
{
	TArray<FVector> Road;
	for (int32 Move = FromPlace + 1; Move <= ToPlace; ++Move)
	{
		Road.Append(Director.GetGroundPath(VelbertGunRoadsPrivate::MakeName(TEXT("guns_move"), Move)));
	}
	return Road;
}

TArray<FVelbertGunPost> VelbertGunRoads::FindPosts(const AVelbertDirector& Director, const int32 GunPlace, const int32 Guns,
                                                   const int32 Escort)
{
	using namespace VelbertGunRoadsPrivate;
	const FVelbertGunPost Middle = FindPlace(Director, GunPlace);
	const FVelbertPosts* const Drawn = Director.GetForces().Posts.Find(GetPlaceName(GunPlace));
	const FVector Forward = FRotator(0.0, Middle.Yaw, 0.0).Vector();
	const FVelbertFighterNumbers& Numbers = Director.GetTuning().Fighters;
	TArray<FVelbertGunPost> Posts;
	for (int32 Index = 0; Index < Guns + Escort; ++Index)
	{
		if (Drawn && Drawn->Posts.IsValidIndex(Index))
		{
			const FVelbertPost& Post = Drawn->Posts[Index];
			Posts.Add({Director.GetGround(Post.At), static_cast<double>(Post.Yaw)});
			continue;
		}
		const bool bIsGun = Index < Guns;
		const FVector Aside = bIsGun
			? VelbertGunsRules::GetRowOffset(Index, Guns, Numbers.GunGapCm, Middle.Yaw)
			: VelbertGunsRules::GetRowOffset(Index - Guns, Escort, Numbers.EscortGapCm, Middle.Yaw) - Forward * Numbers.EscortBehindCm;
		Posts.Add(FindFreePost(Director, Middle.Place + Aside, Middle.Yaw));
	}
	return Posts;
}
