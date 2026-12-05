// Copyright (C) Bas Blokzijl - All rights reserved.

#include "W_RepairTakeover.h"

#include "Engine/Texture2D.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace RepairTakeoverPrivate
{
	const TCHAR* const ClipAtlasPath = TEXT(
		"/Game/RTS_Survival/Blueprints/GameUI/InfoTakeover/Repair/T_Repair_ClipAtlas.T_Repair_ClipAtlas");
	const TCHAR* const RepairButtonIconPath = TEXT(
		"/Game/RTS_Survival/Textures/GameUI/ActionUI/T_AB_Repair.T_AB_Repair");
	// Must match make_clip_atlas.py's output for the clip (Source/Tools/InfoTakeover/Repair/README.md).
	constexpr int32 ClipColumns = 8;
	constexpr int32 ClipRows = 12;
	constexpr int32 ClipFrameCount = 96;
}

UW_RepairTakeover::UW_RepairTakeover(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	using namespace RepairTakeoverPrivate;
	M_ClipAtlas = TSoftObjectPtr<UTexture2D>(FSoftObjectPath(ClipAtlasPath));
	M_ClipColumns = ClipColumns;
	M_ClipRows = ClipRows;
	M_ClipFrameCount = ClipFrameCount;
	M_RepairButtonIcon = TSoftObjectPtr<UTexture2D>(FSoftObjectPath(RepairButtonIconPath));
}

FText UW_RepairTakeover::GetRepairTitle()
{
	return NSLOCTEXT("RepairTakeover", "Title", "Repair");
}

FText UW_RepairTakeover::GetRepairSummary()
{
	return NSLOCTEXT("RepairTakeover", "ArchiveSummary",
	                 "Scavengers can repair damaged vehicles.\n\n"
	                 "Repair: select the Scavengers, press the Repair button and click a damaged vehicle. Right "
	                 "clicking a damaged vehicle with the squad selected does the same.\n\n"
	                 "At work: the men gather around the vehicle and put their rifles away; they do not fight while "
	                 "they repair.\n\n"
	                 "Done: the health bar fills up and damaged parts are fixed as well. The squad stops when the "
	                 "vehicle is fully repaired and follows it if it drives off. Two squads repair twice as fast.");
}

void UW_RepairTakeover::SetupRepair()
{
	SetKindLabel(NSLOCTEXT("RepairTakeover", "KindLabel", "SCAVENGERS  -  FIELD REPAIRS"));
	SetTitleText(GetRepairTitle());
	SetDescriptionText(NSLOCTEXT("RepairTakeover", "Description", "Scavengers can repair damaged vehicles."));
	BuildClipBody();
}

TArray<FClipTakeoverFact> UW_RepairTakeover::MakeFacts() const
{
	// The rules behind the text: ACPPController::IssueOrderRepairAlly (right click) and ActionButtonRepair (button,
	// then a click) both end in ICommands::RepairActor; URepairComponent walks each man to his spot around the target,
	// disables his weapon while he works, heals every tick (vehicle modules count the same HP as finishing work), walks
	// back after a target that moved out of range and stops at full health (OnRepairTargetFullyRepaired). Every man
	// adds his own HP per tick, so a second squad doubles the rate. No numbers in the text.
	TArray<FClipTakeoverFact> Facts;
	FClipTakeoverFact& OrderFact = Facts.AddDefaulted_GetRef();
	OrderFact.Title = NSLOCTEXT("RepairTakeover", "OrderTitle", "Repair ability");
	OrderFact.Body = NSLOCTEXT("RepairTakeover", "OrderBody",
	                           "Select the Scavengers, press the Repair button and click a damaged vehicle. Right "
	                           "clicking a damaged vehicle with the squad selected does the same.");
	OrderFact.Icon = M_RepairButtonIcon.LoadSynchronous();
	if (not IsValid(OrderFact.Icon))
	{
		RTSFunctionLibrary::ReportError(TEXT("Repair takeover: the Repair button icon could not be loaded: ")
			+ M_RepairButtonIcon.ToString());
	}

	FClipTakeoverFact& WorkFact = Facts.AddDefaulted_GetRef();
	WorkFact.Title = NSLOCTEXT("RepairTakeover", "WorkTitle", "At work");
	WorkFact.Body = NSLOCTEXT("RepairTakeover", "WorkBody",
	                          "The men gather around the vehicle and put their rifles away: they do not fight while "
	                          "they repair.");

	FClipTakeoverFact& DoneFact = Facts.AddDefaulted_GetRef();
	DoneFact.Title = NSLOCTEXT("RepairTakeover", "DoneTitle", "Done");
	DoneFact.Body = NSLOCTEXT("RepairTakeover", "DoneBody",
	                          "The health bar fills up and damaged parts are fixed as well. The squad stops when the "
	                          "vehicle is fully repaired and follows it if it drives off. Two squads repair twice as "
	                          "fast.");
	return Facts;
}

FText UW_RepairTakeover::GetClipCaption() const
{
	return NSLOCTEXT("RepairTakeover", "ClipCaption",
	                 "Two Scavenger squads repair a damaged Panther until its health bar is full (sped up).");
}
