// Copyright (C) Bas Blokzijl - All rights reserved.

#include "W_CapturableBunkersTakeover.h"

#include "Engine/Texture2D.h"

namespace CapturableBunkersTakeoverPrivate
{
	const TCHAR* const ClipAtlasPath = TEXT(
		"/Game/RTS_Survival/Blueprints/GameUI/InfoTakeover/CapturableBunkers/T_CapturableBunkers_ClipAtlas."
		"T_CapturableBunkers_ClipAtlas");
	// Must match make_clip_atlas.py's output for the clip (Source/Tools/InfoTakeover/CapturableBunkers/README.md).
	constexpr int32 ClipColumns = 8;
	constexpr int32 ClipRows = 12;
	constexpr int32 ClipFrameCount = 96;
}

UW_CapturableBunkersTakeover::UW_CapturableBunkersTakeover(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	using namespace CapturableBunkersTakeoverPrivate;
	M_ClipAtlas = TSoftObjectPtr<UTexture2D>(FSoftObjectPath(ClipAtlasPath));
	M_ClipColumns = ClipColumns;
	M_ClipRows = ClipRows;
	M_ClipFrameCount = ClipFrameCount;
}

FText UW_CapturableBunkersTakeover::GetCapturableBunkersTitle()
{
	return NSLOCTEXT("CapturableBunkersTakeover", "Title", "Capturable Bunkers");
}

FText UW_CapturableBunkersTakeover::GetCapturableBunkersSummary()
{
	return NSLOCTEXT("CapturableBunkersTakeover", "ArchiveSummary",
	                 "Infantry can capture abandoned buildings and vehicles when they have the right amount of men in "
	                 "their squad.\n\n"
	                 "Enter: right click the building with the squad selected; the squad will enter it automatically.\n\n"
	                 "Progress bar: the capture progress takes some time and a progress bar shows how long remains "
	                 "before you can use the object.\n\n"
	                 "Control: the squad now controls the object and you no longer have access to it.");
}

void UW_CapturableBunkersTakeover::SetupCapturableBunkers()
{
	SetKindLabel(NSLOCTEXT("CapturableBunkersTakeover", "KindLabel", "INFANTRY  -  ABANDONED POSITIONS"));
	SetTitleText(GetCapturableBunkersTitle());
	SetDescriptionText(NSLOCTEXT("CapturableBunkersTakeover", "Description",
	                             "Infantry can capture abandoned buildings and vehicles when they have the right "
	                             "amount of men in their squad."));
	BuildClipBody();
}

TArray<FClipTakeoverFact> UW_CapturableBunkersTakeover::MakeFacts() const
{
	// The owner's text (2026-11-29), no red labels. The rules behind it: ASquadController::ExecuteCaptureCommand
	// refuses a squad with fewer living men than GetCaptureUnitAmountNeeded; on arrival those men leave the squad
	// (RemoveCaptureUnitsFromSquad) and ACaptureActor::OnCaptureByPlayer runs the timed progress bar for
	// CaptureDuration. Kept free of the per-object numbers (the Flak 88 bunker needs 4 men for 25 s).
	TArray<FClipTakeoverFact> Facts;
	FClipTakeoverFact& EnterFact = Facts.AddDefaulted_GetRef();
	EnterFact.Title = NSLOCTEXT("CapturableBunkersTakeover", "EnterTitle", "Enter");
	EnterFact.Body = NSLOCTEXT("CapturableBunkersTakeover", "EnterBody",
	                           "Right click the building with the squad selected; the squad will enter it "
	                           "automatically.");

	FClipTakeoverFact& ProgressFact = Facts.AddDefaulted_GetRef();
	ProgressFact.Title = NSLOCTEXT("CapturableBunkersTakeover", "ProgressTitle", "Progress bar");
	ProgressFact.Body = NSLOCTEXT("CapturableBunkersTakeover", "ProgressBody",
	                              "The capture progress takes some time and a progress bar shows how long remains "
	                              "before you can use the object.");

	FClipTakeoverFact& ControlFact = Facts.AddDefaulted_GetRef();
	ControlFact.Title = NSLOCTEXT("CapturableBunkersTakeover", "ControlTitle", "Control");
	ControlFact.Body = NSLOCTEXT("CapturableBunkersTakeover", "ControlBody",
	                             "The squad now controls the object and you no longer have access to it.");
	return Facts;
}

FText UW_CapturableBunkersTakeover::GetClipCaption() const
{
	return NSLOCTEXT("CapturableBunkersTakeover", "ClipCaption",
	                 "A squad enters the abandoned Flak 88 bunker; when the bar is full, the bunker and its gun are "
	                 "manned.");
}
