// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderMenuTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Blueprint/UserWidget.h"
#include "Components/Button.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderSession.h"
#include "RTS_Survival/WorldBuilder/UI/W_WorldBuilder.h"
#include "UObject/UObjectIterator.h"
#include "WorldBuilderTestChecks.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSWorldBuilderMenuTest, Log, All);

namespace WorldBuilderMenuTestPrivate
{
	const TCHAR* const TestSwitch = TEXT("RTSWorldBuilderMenuTest");
	const FName ButtonName(TEXT("ButtonWorldBuilder"));

	constexpr double SettleSeconds = 12.0;
	constexpr double PictureSeconds = 3.0;

	enum class EStage : uint8
	{
		Menu,
		Builder,
		MenuAgain,
		Done
	};

	// Every level has its own subsystem, so the progress lives here.
	EStage GStage = EStage::Menu;
	int32 GFailedChecks = 0;

	FString GetPictureName()
	{
		return GStage == EStage::Menu ? TEXT("1_menu") : GStage == EStage::Builder ? TEXT("2_builder") : TEXT("3_menu_again");
	}
}

bool UWorldBuilderMenuTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* const World = Cast<UWorld>(Outer);
	return IsValid(World) && World->IsGameWorld()
		&& FParse::Param(FCommandLine::Get(), WorldBuilderMenuTestPrivate::TestSwitch);
}

TStatId UWorldBuilderMenuTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UWorldBuilderMenuTestSubsystem, STATGROUP_Tickables);
}

void UWorldBuilderMenuTestSubsystem::Tick(const float DeltaTime)
{
	using namespace WorldBuilderMenuTestPrivate;
	if (bM_IsLeft || not GetWorld()->HasBegunPlay())
	{
		return;
	}
	const double Now = FPlatformTime::Seconds();
	M_FirstTickSeconds = M_FirstTickSeconds > 0.0 ? M_FirstTickSeconds : Now;
	if (not bM_IsChecked && Now - M_FirstTickSeconds > SettleSeconds)
	{
		bM_IsChecked = true;
		M_CheckedSeconds = Now;
		CheckLevel();
		return;
	}
	if (bM_IsChecked && Now - M_CheckedSeconds > PictureSeconds)
	{
		bM_IsLeft = true;
		LeaveLevel();
	}
}

UButton* UWorldBuilderMenuTestSubsystem::FindMenuButton() const
{
	for (TObjectIterator<UUserWidget> It; It; ++It)
	{
		if (It->GetWorld() != GetWorld() || not It->IsInViewport())
		{
			continue;
		}
		UButton* const Button = Cast<UButton>(It->GetWidgetFromName(WorldBuilderMenuTestPrivate::ButtonName));
		if (IsValid(Button) && Button->IsVisible() && Button->GetIsEnabled())
		{
			return Button;
		}
	}
	return nullptr;
}

bool UWorldBuilderMenuTestSubsystem::GetIsBuilderOnScreen() const
{
	for (TObjectIterator<UW_WorldBuilder> It; It; ++It)
	{
		if (It->GetWorld() == GetWorld() && It->IsInViewport())
		{
			return true;
		}
	}
	return false;
}

void UWorldBuilderMenuTestSubsystem::CheckLevel()
{
	using namespace WorldBuilderMenuTestPrivate;
	if (GStage == EStage::Builder)
	{
		Check(GetIsBuilderOnScreen(), TEXT("button_opens_the_builder"));
	}
	else
	{
		UButton* const Button = FindMenuButton();
		Check(IsValid(Button), GStage == EStage::Menu ? TEXT("menu_shows_the_button") : TEXT("builder_returns_to_the_menu"));
		Check(IsValid(Button) && Button->OnClicked.IsBound(), TEXT("button_is_connected"));
	}
	WorldBuilderTestChecks::TakePicture(GetPictureName());
}

void UWorldBuilderMenuTestSubsystem::LeaveLevel()
{
	using namespace WorldBuilderMenuTestPrivate;
	UButton* const Button = FindMenuButton();
	const UWorldBuilderSession* const Session = UWorldBuilderSession::Get(this);
	if (GStage == EStage::Menu && IsValid(Button))
	{
		GStage = EStage::Builder;
		Button->OnClicked.Broadcast();
		return;
	}
	if (GStage == EStage::Builder && GetIsBuilderOnScreen() && IsValid(Session))
	{
		GStage = EStage::MenuAgain;
		Session->ReturnToMainMenu();
		return;
	}
	Finish();
}

void UWorldBuilderMenuTestSubsystem::Check(const bool bCondition, const FString& Name)
{
	WorldBuilderMenuTestPrivate::GFailedChecks += bCondition ? 0 : 1;
	UE_LOG(LogRTSWorldBuilderMenuTest, Display, TEXT("RTS_WORLDBUILDER_MENU_TEST check %s %s | %s"),
	       bCondition ? TEXT("ok") : TEXT("FAILED"), *Name, *GetWorld()->GetName());
}

void UWorldBuilderMenuTestSubsystem::Finish()
{
	using namespace WorldBuilderMenuTestPrivate;
	const bool bIsPassed = GFailedChecks == 0 && GStage == EStage::MenuAgain;
	GStage = EStage::Done;
	UE_LOG(LogRTSWorldBuilderMenuTest, Display, TEXT("RTS_WORLDBUILDER_MENU_TEST RESULT %s failed_checks=%d"),
	       bIsPassed ? TEXT("PASS") : TEXT("FAIL"), GFailedChecks);
	FPlatformMisc::RequestExit(false);
}

#else

bool UWorldBuilderMenuTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return false;
}

void UWorldBuilderMenuTestSubsystem::Tick(const float DeltaTime)
{
}

TStatId UWorldBuilderMenuTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UWorldBuilderMenuTestSubsystem, STATGROUP_Tickables);
}

#endif
