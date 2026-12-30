// Copyright (C) Bas Blokzijl - All rights reserved.

#include "UnitDescriptionPictureSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SlateWrapperTypes.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMeshSocket.h"
#include "Engine/World.h"
#include "UObject/Class.h"
#include "GameFramework/DamageType.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Components/Widget.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/GameUI/BuildingExpansion/BxpDescriptionWidget/W_BxpDescription.h"
#include "RTS_Survival/GameUI/MainGameUI.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingDescription/W_TrainingDescription.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingRequirementWidget/W_TrainingRequirement.h"
#include "RTS_Survival/GameUI/UnitDescription/UnitDescriptionCatalog.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "UnrealClient.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSUnitDescriptionPictures, Log, All);

namespace UnitDescriptionPicturesPrivate
{
	const TCHAR* const FileSwitch = TEXT("UnitDescriptionPictures=");
	// "Field_BTX_GerFlak88Pit" shows the expansion as the training menu does.
	const TCHAR* const FieldDefensePrefix = TEXT("Field_");
	// "Locked_Train_Tank_TigerH1" shows the option with the requirement panel.
	const TCHAR* const LockedPrefix = TEXT("Locked_");
	const FName PlateName(TEXT("Border_56"));
	constexpr float StartDelaySeconds = 25.f;
	constexpr float FirstPictureSeconds = 0.8f;
	// The weapon switches after 4 seconds.
	constexpr float SwitchedPictureSeconds = 4.6f;
	constexpr float AfterPictureSeconds = 0.4f;
	constexpr int32 MaxSubtype = 254;

	FTrainingOption FindOption(const FName Key)
	{
		for (const EAllUnitType UnitType : {EAllUnitType::UNType_Tank, EAllUnitType::UNType_Squad,
		                                    EAllUnitType::UNType_Nomadic, EAllUnitType::UNType_Aircraft,
		                                    EAllUnitType::UNType_BuildingExpansion})
		{
			for (int32 Subtype = 1; Subtype <= MaxSubtype; ++Subtype)
			{
				const FTrainingOption Option(UnitType, static_cast<uint8>(Subtype));
				if (UUnitDescriptionCatalog::GetNotesKey(Option) == Key)
				{
					return Option;
				}
			}
		}
		return FTrainingOption();
	}
}

bool UUnitDescriptionPictureSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
#if RTS_WITH_MAP_TESTS
	const UWorld* const OuterWorld = Cast<UWorld>(Outer);
	FString FilePath;
	return IsValid(OuterWorld) && OuterWorld->IsGameWorld()
		&& FParse::Value(FCommandLine::Get(), UnitDescriptionPicturesPrivate::FileSwitch, FilePath);
#else
	return false;
#endif
}

TStatId UUnitDescriptionPictureSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UUnitDescriptionPictureSubsystem, STATGROUP_Tickables);
}

void UUnitDescriptionPictureSubsystem::Tick(const float DeltaTime)
{
	Super::Tick(DeltaTime);
	const UMainGameUI* const Hud = TryGetHud();
	if (not IsValid(Hud))
	{
		return;
	}
	if (M_JobIndex == INDEX_NONE)
	{
		ReadJobs();
		StartNextJob();
		return;
	}
	if (not M_Jobs.IsValidIndex(M_JobIndex))
	{
		return;
	}
	using namespace UnitDescriptionPicturesPrivate;
	const FPictureJob& Job = M_Jobs[M_JobIndex];
	const float Elapsed = GetWorld()->GetRealTimeSeconds() - M_JobStartSeconds;
	if (M_PicturesTaken == 0 && Elapsed >= FirstPictureSeconds)
	{
		TakePicture(Job, TEXT(""));
		++M_PicturesTaken;
	}
	if (M_PicturesTaken == 1 && Job.bAlsoAfterSwitch && Elapsed >= SwitchedPictureSeconds)
	{
		TakePicture(Job, TEXT("_switched"));
		++M_PicturesTaken;
	}
	const float LastPictureSeconds = Job.bAlsoAfterSwitch ? SwitchedPictureSeconds : FirstPictureSeconds;
	if (Elapsed >= LastPictureSeconds + AfterPictureSeconds)
	{
		StartNextJob();
	}
}

UMainGameUI* UUnitDescriptionPictureSubsystem::TryGetHud() const
{
	const UWorld* const World = GetWorld();
	if (not IsValid(World) || not World->HasBegunPlay())
	{
		return nullptr;
	}
	ACPPController* const Controller = Cast<ACPPController>(World->GetFirstPlayerController());
	if (not IsValid(Controller))
	{
		return nullptr;
	}
	UPlayerStartGameControl* const StartControl = Controller->FindComponentByClass<UPlayerStartGameControl>();
	if (IsValid(StartControl) && StartControl->GetIsWaitingForPlayerToStart())
	{
		StartControl->PlayerStartedGame();
	}
	if (Controller->GetIsGameOnPause())
	{
		Controller->PauseGame(ERTSPauseGameOptions::ForceUnpause);
	}
	return World->GetTimeSeconds() > UnitDescriptionPicturesPrivate::StartDelaySeconds
		       ? Controller->GetMainMenuUI()
		       : nullptr;
}

void UUnitDescriptionPictureSubsystem::ReadJobs()
{
	FString FilePath;
	FParse::Value(FCommandLine::Get(), UnitDescriptionPicturesPrivate::FileSwitch, FilePath);
	TArray<FString> Lines;
	FFileHelper::LoadFileToStringArray(Lines, *FilePath);
	for (FString Line : Lines)
	{
		Line.TrimStartAndEndInline();
		FPictureJob Job;
		Job.bAlsoAfterSwitch = Line.RemoveFromStart(TEXT("*"));
		if (Line.IsEmpty())
		{
			continue;
		}
		Job.Key = *Line;
		Job.bIsLocked = Line.RemoveFromStart(UnitDescriptionPicturesPrivate::LockedPrefix);
		const bool bIsFieldDefense = Line.RemoveFromStart(UnitDescriptionPicturesPrivate::FieldDefensePrefix);
		Job.Option = UnitDescriptionPicturesPrivate::FindOption(*Line);
		Job.bInTrainingMenu = bIsFieldDefense || Job.Option.UnitType != EAllUnitType::UNType_BuildingExpansion;
		if (Job.Option.IsNone())
		{
			UE_LOG(LogRTSUnitDescriptionPictures, Warning, TEXT("UNITDESC_PIC unknown %s"), *Line);
			continue;
		}
		M_Jobs.Add(Job);
	}
}

void UUnitDescriptionPictureSubsystem::StartNextJob()
{
	if (M_Jobs.IsValidIndex(M_JobIndex))
	{
		SetShown(M_Jobs[M_JobIndex], false);
	}
	++M_JobIndex;
	M_PicturesTaken = 0;
	M_JobStartSeconds = GetWorld()->GetRealTimeSeconds();
	if (M_Jobs.IsValidIndex(M_JobIndex))
	{
		SetShown(M_Jobs[M_JobIndex], true);
		return;
	}
	UE_LOG(LogRTSUnitDescriptionPictures, Display, TEXT("UNITDESC_PIC done %d"), M_Jobs.Num());
	FPlatformMisc::RequestExit(false, TEXT("UnitDescriptionPictures"));
}

TArray<UUserWidget*> UUnitDescriptionPictureSubsystem::FindDescriptions(const FPictureJob& Job) const
{
	TArray<UUserWidget*> Widgets;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(
		GetWorld(), Widgets, Job.bInTrainingMenu ? UW_TrainingDescription::StaticClass() : UW_BxpDescription::StaticClass(), false);
	return Widgets;
}

void UUnitDescriptionPictureSubsystem::SetShown(const FPictureJob& Job, const bool bIsShown) const
{
	TArray<UUserWidget*> RequirementPanels;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(GetWorld(), RequirementPanels, UW_TrainingRequirement::StaticClass(), false);
	for (UUserWidget* const RequirementPanel : RequirementPanels)
	{
		RequirementPanel->SetVisibility(bIsShown && Job.bIsLocked ? ESlateVisibility::Visible : ESlateVisibility::Hidden);
	}
	for (UUserWidget* const Widget : FindDescriptions(Job))
	{
		if (UW_BxpDescription* const Expansion = Cast<UW_BxpDescription>(Widget))
		{
			constexpr bool bIsBuilt = false;
			Expansion->SetBxpDescriptionVisibility(
				bIsShown, static_cast<EBuildingExpansionType>(Job.Option.SubtypeValue), bIsBuilt);
		}
		else if (UW_TrainingDescription* const Training = Cast<UW_TrainingDescription>(Widget))
		{
			FTrainingWidgetState State;
			State.ItemID = Job.Option;
			State.TotalTrainingTime = 30;
			State.TrainingStatus = Job.bIsLocked ? ETrainingItemStatus::TS_LockedByTech : ETrainingItemStatus::TS_Unlocked;
			Training->SetTrainingDescriptionVisibility(bIsShown, State);
		}
	}
}

void UUnitDescriptionPictureSubsystem::TakePicture(const FPictureJob& Job, const TCHAR* const Suffix) const
{
	const FString FilePath = FPaths::ConvertRelativePathToFull(
		FPaths::ProjectSavedDir() / TEXT("UnitDescriptions/pictures") / (Job.Key.ToString() + Suffix + TEXT(".png")));
	constexpr bool bShowUI = true;
	constexpr bool bAddFilenameSuffix = false;
	FScreenshotRequest::RequestScreenshot(FilePath, bShowUI, bAddFilenameSuffix);

	for (const UUserWidget* const Widget : FindDescriptions(Job))
	{
		const UWidget* const Plate = Widget->GetWidgetFromName(UnitDescriptionPicturesPrivate::PlateName);
		if (not IsValid(Plate) || not Widget->IsVisible())
		{
			continue;
		}
		const FGeometry& Geometry = Plate->GetCachedGeometry();
		const FVector2D TopLeft = Geometry.GetAbsolutePosition();
		const FVector2D Size = Geometry.GetAbsoluteSize();
		UE_LOG(LogRTSUnitDescriptionPictures, Display, TEXT("UNITDESC_PIC %s%s x=%.0f y=%.0f w=%.0f h=%.0f"),
		       *Job.Key.ToString(), Suffix, TopLeft.X, TopLeft.Y, Size.X, Size.Y);
	}
}
