// Copyright (C) Bas Blokzijl - All rights reserved.


#include "W_ControlGroups.h"

#include "Components/HorizontalBox.h"
#include "Components/TextBlock.h"
#include "ControlGroupImage/W_ControlGroupImage.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "RTS_Survival/Game/Net/Start/RTSStartGate.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PlayerQuickSelect/PlayerQuickSelectComponent.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "TimerManager.h"

namespace ControlGroupBar
{
	constexpr float RefreshIntervalSeconds = 0.25f;
	constexpr int32 SecondsPerMinute = 60;
	constexpr int32 SecondsPerHour = 3600;

	FText GetQuickSelectTooltip(const EUnitQuickSelect QuickSelect)
	{
		switch (QuickSelect)
		{
		case EUnitQuickSelect::Scavengers:
			return NSLOCTEXT("ControlGroups", "SelectScavengers", "Select all Scavenger squads");
		case EUnitQuickSelect::CombatUnits:
			return NSLOCTEXT("ControlGroups", "SelectCombatUnits", "Select all combat units");
		case EUnitQuickSelect::IdleHarvesters:
			return NSLOCTEXT("ControlGroups", "SelectIdleHarvesters", "Select all idle harvesters");
		case EUnitQuickSelect::IdleNomadicTrucks:
			return NSLOCTEXT("ControlGroups", "SelectIdleTrucks", "Select all idle nomadic trucks");
		default:
			return FText::GetEmpty();
		}
	}
}

UW_ControlGroups::UW_ControlGroups(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	M_QuickSelectIconUnits = {
		FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_Ger_Scavengers)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_PzIV_H)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_PzI_Harvester)),
		FTrainingOption(EAllUnitType::UNType_Nomadic, static_cast<uint8>(ENomadicSubtype::Nomadic_GerBarracks))
	};
}

FText UW_ControlGroups::GetMatchTimeText(const int32 TotalSeconds)
{
	using namespace ControlGroupBar;
	const int32 Hours = TotalSeconds / SecondsPerHour;
	const int32 Minutes = TotalSeconds % SecondsPerHour / SecondsPerMinute;
	const int32 Seconds = TotalSeconds % SecondsPerMinute;
	return FText::FromString(Hours > 0
		                         ? FString::Printf(TEXT("%d:%02d:%02d"), Hours, Minutes, Seconds)
		                         : FString::Printf(TEXT("%02d:%02d"), Minutes, Seconds));
}

void UW_ControlGroups::NativeConstruct()
{
	Super::NativeConstruct();
	RefreshMatchTime();
	UWorld* const World = GetWorld();
	if (not IsValid(World) || IsDesignTime())
	{
		return;
	}
	World->GetTimerManager().SetTimer(M_RefreshTimerHandle, this, &UW_ControlGroups::RefreshBar,
	                                  ControlGroupBar::RefreshIntervalSeconds, true);
}

void UW_ControlGroups::NativeDestruct()
{
	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_RefreshTimerHandle);
	}
	Super::NativeDestruct();
}

void UW_ControlGroups::RefreshBar()
{
	RefreshMatchTime();
	for (UW_ControlGroupImage* const QuickSelectWidget : M_QuickSelectWidgets)
	{
		if (IsValid(QuickSelectWidget))
		{
			QuickSelectWidget->RefreshQuickSelectCount();
		}
	}
}

void UW_ControlGroups::RefreshMatchTime()
{
	const UWorld* const World = GetWorld();
	// Optional: a bar without the text has no timer.
	if (not IsValid(M_MatchTimeText) || not IsValid(World))
	{
		return;
	}
	if (not GetIsMatchRunning())
	{
		M_MatchStartWorldSeconds = World->GetTimeSeconds();
	}
	const int32 MatchSeconds = FMath::Max(0, FMath::FloorToInt32(World->GetTimeSeconds() - M_MatchStartWorldSeconds));
	if (MatchSeconds == M_ShownMatchSeconds)
	{
		return;
	}
	M_ShownMatchSeconds = MatchSeconds;
	M_MatchTimeText->SetText(GetMatchTimeText(MatchSeconds));
}

bool UW_ControlGroups::GetIsMatchRunning() const
{
	if (FRTSStartGate::Matches && FRTSStartGate::Held(GetWorld()))
	{
		return false;
	}
	const APlayerController* const PlayerController = GetOwningPlayer();
	const UPlayerStartGameControl* const StartGameControl = IsValid(PlayerController)
		? PlayerController->FindComponentByClass<UPlayerStartGameControl>()
		: nullptr;
	return not IsValid(StartGameControl) || not StartGameControl->GetIsWaitingForPlayerToStart();
}

void UW_ControlGroups::InitQuickSelectSlots(ULocalPlayer* OwningLocalPlayer)
{
	// Optional: a bar without the row only has the control groups.
	if (not IsValid(M_QuickSelectRow))
	{
		return;
	}
	constexpr int32 QuickSelectCount = static_cast<int32>(EUnitQuickSelect::Count);
	if (M_QuickSelectRow->GetChildrenCount() != QuickSelectCount || M_QuickSelectIconUnits.Num() != QuickSelectCount)
	{
		RTSFunctionLibrary::ReportError("UW_ControlGroups: the quick select row needs " +
			FString::FromInt(QuickSelectCount) + " slots and icon units.");
		return;
	}
	M_QuickSelectWidgets.Reset();
	for (int32 SlotIndex = 0; SlotIndex < QuickSelectCount; ++SlotIndex)
	{
		UW_ControlGroupImage* const SlotWidget = Cast<UW_ControlGroupImage>(M_QuickSelectRow->GetChildAt(SlotIndex));
		if (not IsValid(SlotWidget))
		{
			RTSFunctionLibrary::ReportError("UW_ControlGroups: the quick select row has a child that is no slot.");
			continue;
		}
		const EUnitQuickSelect QuickSelect = static_cast<EUnitQuickSelect>(SlotIndex);
		SlotWidget->InitQuickSelectSlot(OwningLocalPlayer, QuickSelect, M_QuickSelectIconUnits[SlotIndex],
		                                ControlGroupBar::GetQuickSelectTooltip(QuickSelect));
		M_QuickSelectWidgets.Add(SlotWidget);
	}
}

void UW_ControlGroups::UpdateMostFrequentUnitInGroup(const int32 GroupIndex, const FTrainingOption TrainingOption,
                                                     const int32 UnitCount)
{
	if (not M_ControlGroupWidgets.IsValidIndex(GroupIndex))
	{
		RTSFunctionLibrary::ReportError(
			"Invalid group index provided for the UW_ControlGroups widget! Expected a valid index, got " +
			FString::FromInt(GroupIndex) + " in function: UW_ControlGroups::UpdateMostFrequentUnitInGroup");
		return;
	}
	M_ControlGroupWidgets[GroupIndex]->UpdateControlGroup(TrainingOption, UnitCount);
}

void UW_ControlGroups::OnControlGroupRecalled(const int32 GroupIndex)
{
	if (not M_ControlGroupWidgets.IsValidIndex(GroupIndex) || not IsValid(M_ControlGroupWidgets[GroupIndex]))
	{
		return;
	}
	M_ControlGroupWidgets[GroupIndex]->PlayRecallFlash();
}

void UW_ControlGroups::InitControlGroups(const TArray<UW_ControlGroupImage*> ControlGroupWidgets)
{
	constexpr int32 ExpectedControlGroupCount = 10;
	if (ControlGroupWidgets.Num() != ExpectedControlGroupCount)
	{
		RTSFunctionLibrary::ReportError(
			"Not enough control groups provided for the UW_ControlGroups widget! Expected " +
			FString::FromInt(ExpectedControlGroupCount) + ", got " + FString::FromInt(ControlGroupWidgets.Num()) +
			" in function: UW_ControlGroups::InitControlGroups");
		return;
	}

	ULocalPlayer* OwningLocalPlayer = GetOwningLocalPlayer();
	if (not IsValid(OwningLocalPlayer))
	{
		RTSFunctionLibrary::ReportError("UW_ControlGroups could not resolve an owning local player.");
		return;
	}

	M_ControlGroupWidgets = ControlGroupWidgets;
	for (int32 GroupIndex = 0; GroupIndex < M_ControlGroupWidgets.Num(); ++GroupIndex)
	{
		if (not IsValid(M_ControlGroupWidgets[GroupIndex]))
		{
			RTSFunctionLibrary::ReportError(
				"UW_ControlGroups found a null control group widget at index " + FString::FromInt(GroupIndex));
			continue;
		}

		M_ControlGroupWidgets[GroupIndex]->InitControlGroupImage(OwningLocalPlayer, GroupIndex);
	}
	InitQuickSelectSlots(OwningLocalPlayer);
}
