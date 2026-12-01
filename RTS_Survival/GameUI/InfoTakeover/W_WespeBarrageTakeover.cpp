// Copyright (C) Bas Blokzijl - All rights reserved.

#include "W_WespeBarrageTakeover.h"

#include "Engine/Texture2D.h"
#include "RTS_Survival/FactionSystem/Factions/Factions.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace WespeBarrageTakeoverPrivate
{
	const TCHAR* const ClipAtlasPath = TEXT(
		"/Game/RTS_Survival/Blueprints/GameUI/InfoTakeover/WespeBarrage/T_WespeBarrage_ClipAtlas."
		"T_WespeBarrage_ClipAtlas");
	const TCHAR* const BrummbarClipAtlasPath = TEXT(
		"/Game/RTS_Survival/Blueprints/GameUI/InfoTakeover/WespeBarrage/T_BrummbarBarrage_ClipAtlas."
		"T_BrummbarBarrage_ClipAtlas");
	// The Brummbar atlas from make_clip_atlas.py --clip BrummbarBarrage (see Source/Tools/InfoTakeover/BrummbarBarrage).
	constexpr int32 BrummbarClipColumns = 8;
	constexpr int32 BrummbarClipRows = 13;
	constexpr int32 BrummbarClipFrameCount = 104;
	constexpr float BrummbarClipFramesPerSecond = 12.f;
}

UW_WespeBarrageTakeover::UW_WespeBarrageTakeover(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	using namespace WespeBarrageTakeoverPrivate;
	M_ClipAtlas = TSoftObjectPtr<UTexture2D>(FSoftObjectPath(ClipAtlasPath));
	M_BrummbarClip.Atlas = TSoftObjectPtr<UTexture2D>(FSoftObjectPath(BrummbarClipAtlasPath));
	M_BrummbarClip.Columns = BrummbarClipColumns;
	M_BrummbarClip.Rows = BrummbarClipRows;
	M_BrummbarClip.FrameCount = BrummbarClipFrameCount;
	M_BrummbarClip.FramesPerSecond = BrummbarClipFramesPerSecond;
}

EBarrageTakeoverVehicle UW_WespeBarrageTakeover::GetBarrageVehicleForFaction(const ERTSFaction Faction)
{
	// As the intro reinforcements: the Strike Division gets the Wespe, every other division the Brummbar.
	return Faction == ERTSFaction::GerStrikeDivision ? EBarrageTakeoverVehicle::Wespe : EBarrageTakeoverVehicle::Brummbar;
}

EBarrageTakeoverVehicle UW_WespeBarrageTakeover::GetBarrageVehicleForPlayer(const UObject* WorldContextObject)
{
	return GetBarrageVehicleForFaction(FRTS_Statics::GetPlayerFaction(WorldContextObject));
}

FText UW_WespeBarrageTakeover::GetWespeBarrageTitle()
{
	return NSLOCTEXT("WespeBarrageTakeover", "Title", "Barrage");
}

FText UW_WespeBarrageTakeover::GetWespeBarrageSummary(const EBarrageTakeoverVehicle Vehicle)
{
	if (Vehicle == EBarrageTakeoverVehicle::Brummbar)
	{
		return NSLOCTEXT("WespeBarrageTakeover", "BrummbarArchiveSummary",
		                 "Barrage turns the Brummbär's 150 mm howitzer on one area instead of one target.\n\n"
		                 "Area: select the Brummbär, use the Barrage card and click the ground. For 15 seconds the "
		                 "crew shells the marked area, spread across it, whether or not they can see anything there.\n\n"
		                 "Rate: the crew loads far faster than normal but aims much worse, so the heavy shells scatter "
		                 "across the whole area.\n\n"
		                 "The catch: the Brummbär cannot move while the barrage runs, and the crew needs two minutes "
		                 "before they can fire another. Several Brummbärs on one area hit far harder than one.");
	}
	return NSLOCTEXT("WespeBarrageTakeover", "ArchiveSummary",
	                 "Barrage turns the Wespe's 105 mm howitzer on one area instead of one target.\n\n"
	                 "Area: select the Wespe, use the Barrage card and click the ground. For 20 seconds the crew "
	                 "shells the marked area, spread across it, whether or not they can see anything there.\n\n"
	                 "Rate: the crew reloads faster than normal but aims worse, so the shells scatter wider.\n\n"
	                 "The catch: the Wespe cannot move while the barrage runs, and the crew needs two minutes before "
	                 "they can fire another. Several Wespes on one area hit far harder than one.");
}

void UW_WespeBarrageTakeover::SetupWespeBarrage(const EBarrageTakeoverVehicle Vehicle)
{
	// Set first: BuildClipBody reads it through GetPageClip, MakeFacts and GetClipCaption.
	M_Vehicle = Vehicle;
	const bool bIsBrummbar = Vehicle == EBarrageTakeoverVehicle::Brummbar;
	SetKindLabel(bIsBrummbar
		             ? NSLOCTEXT("WespeBarrageTakeover", "BrummbarKindLabel", "BRUMMBÄR  -  ARTILLERY ABILITY")
		             : NSLOCTEXT("WespeBarrageTakeover", "KindLabel", "WESPE  -  ARTILLERY ABILITY"));
	SetTitleText(GetWespeBarrageTitle());
	SetDescriptionText(bIsBrummbar
		                   ? NSLOCTEXT("WespeBarrageTakeover", "BrummbarDescription",
		                               "The Brummbär shells an area instead of one target. Select the Brummbär, "
		                               "use the Barrage card and click the ground where the shells should fall.")
		                   : NSLOCTEXT("WespeBarrageTakeover", "Description",
		                               "The Wespe shells an area instead of one target. Select the Wespe, use the "
		                               "Barrage card and click the ground where the shells should fall."));
	BuildClipBody();
}

FClipTakeoverClip UW_WespeBarrageTakeover::GetPageClip(const int32 PageIndex) const
{
	return M_Vehicle == EBarrageTakeoverVehicle::Brummbar ? M_BrummbarClip : Super::GetPageClip(PageIndex);
}

TArray<FClipTakeoverFact> UW_WespeBarrageTakeover::MakeFacts() const
{
	return M_Vehicle == EBarrageTakeoverVehicle::Brummbar ? MakeBrummbarFacts() : MakeWespeFacts();
}

TArray<FClipTakeoverFact> UW_WespeBarrageTakeover::MakeWespeFacts() const
{
	// From the Wespe's BarrageAimAbility (UTankAimAbilityComponent, HeArtilleryBarrage, 2026-11-15): behaviour
	// Beh_Aim_WespeBarrage for 20 s (reload x0.6, accuracy x0.5), Move and Reverse Move removed while it runs, target
	// radius 1500, cooldown 120 s. The leFH 18 reloads in 8 s, so one Wespe fires about four shells per barrage. Kept
	// qualitative where a balance pass would make a number wrong.
	TArray<FClipTakeoverFact> Facts;
	FClipTakeoverFact& AreaFact = Facts.AddDefaulted_GetRef();
	AreaFact.Label = NSLOCTEXT("WespeBarrageTakeover", "AreaLabel", "AREA");
	AreaFact.Title = NSLOCTEXT("WespeBarrageTakeover", "AreaTitle", "Shell the ground, not a unit");
	AreaFact.Body = NSLOCTEXT("WespeBarrageTakeover", "AreaBody",
	                          "For 20 seconds the crew fires at the marked area, even where they cannot see. Use it on "
	                          "positions, crossings and massed infantry.");

	FClipTakeoverFact& RateFact = Facts.AddDefaulted_GetRef();
	RateFact.Label = NSLOCTEXT("WespeBarrageTakeover", "RateLabel", "RATE");
	RateFact.Title = NSLOCTEXT("WespeBarrageTakeover", "RateTitle", "Faster and looser");
	RateFact.Body = NSLOCTEXT("WespeBarrageTakeover", "RateBody",
	                          "The crew reloads faster than normal but aims worse, so the shells scatter across the "
	                          "area. Several Wespes on one spot hit far harder.");

	FClipTakeoverFact& CatchFact = Facts.AddDefaulted_GetRef();
	CatchFact.Label = NSLOCTEXT("WespeBarrageTakeover", "CatchLabel", "THE CATCH");
	CatchFact.Title = NSLOCTEXT("WespeBarrageTakeover", "CatchTitle", "Dug in until it ends");
	CatchFact.Body = NSLOCTEXT("WespeBarrageTakeover", "CatchBody",
	                           "The Wespe cannot move while the barrage runs, and the crew needs two minutes before "
	                           "they can fire another.");
	return Facts;
}

TArray<FClipTakeoverFact> UW_WespeBarrageTakeover::MakeBrummbarFacts() const
{
	// From the Brummbar's TankAimAbility (UTankAimAbilityComponent, PanzerIVArtilleryExplosiveShot, read 2026-12-01 with
	// Source/Tools/InfoTakeover/BrummbarBarrage/dump_brummbar_barrage.py): behaviour Beh_Aim_BrumbarBarrage for 15 s
	// (reload x0.15, accuracy x0.01), Move and Reverse Move removed while it runs, target radius 1500, cooldown 120 s.
	// The StuH 43 reloads in 17.2 s, so in a barrage a Brummbar fires about every 2.6 s. Kept qualitative where a
	// balance pass would make a number wrong.
	TArray<FClipTakeoverFact> Facts;
	FClipTakeoverFact& AreaFact = Facts.AddDefaulted_GetRef();
	AreaFact.Label = NSLOCTEXT("WespeBarrageTakeover", "AreaLabel", "AREA");
	AreaFact.Title = NSLOCTEXT("WespeBarrageTakeover", "AreaTitle", "Shell the ground, not a unit");
	AreaFact.Body = NSLOCTEXT("WespeBarrageTakeover", "BrummbarAreaBody",
	                          "For 15 seconds the crew fires at the marked area, even where they cannot see. Use it on "
	                          "positions, crossings and massed infantry.");

	FClipTakeoverFact& RateFact = Facts.AddDefaulted_GetRef();
	RateFact.Label = NSLOCTEXT("WespeBarrageTakeover", "RateLabel", "RATE");
	RateFact.Title = NSLOCTEXT("WespeBarrageTakeover", "BrummbarRateTitle", "Heavy shells, fast and wild");
	RateFact.Body = NSLOCTEXT("WespeBarrageTakeover", "BrummbarRateBody",
	                          "The crew loads its 150 mm shells far faster than normal but aims much worse, so they "
	                          "scatter across the whole area. Several Brummbärs on one spot hit far harder.");

	FClipTakeoverFact& CatchFact = Facts.AddDefaulted_GetRef();
	CatchFact.Label = NSLOCTEXT("WespeBarrageTakeover", "CatchLabel", "THE CATCH");
	CatchFact.Title = NSLOCTEXT("WespeBarrageTakeover", "CatchTitle", "Dug in until it ends");
	CatchFact.Body = NSLOCTEXT("WespeBarrageTakeover", "BrummbarCatchBody",
	                           "The Brummbär cannot move while the barrage runs, and the crew needs two minutes "
	                           "before they can fire another.");
	return Facts;
}

FText UW_WespeBarrageTakeover::GetClipCaption() const
{
	if (M_Vehicle == EBarrageTakeoverVehicle::Brummbar)
	{
		return NSLOCTEXT("WespeBarrageTakeover", "BrummbarClipCaption",
		                 "Three Brummbärs fire a barrage; the shells fall on a T-26 and a rifle squad far away.");
	}
	return NSLOCTEXT("WespeBarrageTakeover", "ClipCaption",
	                 "Three Wespes fire a barrage; the shells fall on a T-26 and a rifle squad far away.");
}
