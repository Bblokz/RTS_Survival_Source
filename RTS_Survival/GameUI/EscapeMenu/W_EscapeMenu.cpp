#include "RTS_Survival/GameUI/EscapeMenu/W_EscapeMenu.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/RichTextBlock.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/DamageType.h"
#include "TimerManager.h"
#include "RTS_Survival/GameUI/MainGameUI.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"

namespace EscapeMenuTexts
{
	/** The widget asset holds one text object in two buttons, which then always show the same label. */
	void GiveOwnTitle(UButton& Button, UWidgetTree& Tree, const FText& Title)
	{
		const URichTextBlock* const SharedText = Cast<URichTextBlock>(Button.GetContent());
		const UButtonSlot* const OldSlot = Cast<UButtonSlot>(Button.GetContentSlot());
		if (not IsValid(SharedText) || not IsValid(OldSlot))
		{
			RTSFunctionLibrary::ReportError(Button.GetName() + TEXT(" does not contain a rich text block."));
			return;
		}
		URichTextBlock* const OwnText = DuplicateObject<URichTextBlock>(SharedText, &Tree);
		// The copied slot is the other button's; adding the copy here would empty that button.
		OwnText->Slot = nullptr;
		OwnText->SetText(Title);
		const FMargin Padding = OldSlot->GetPadding();
		const EHorizontalAlignment Horizontal = OldSlot->GetHorizontalAlignment();
		const EVerticalAlignment Vertical = OldSlot->GetVerticalAlignment();
		if (UButtonSlot* const NewSlot = Cast<UButtonSlot>(Button.SetContent(OwnText)))
		{
			NewSlot->SetPadding(Padding);
			NewSlot->SetHorizontalAlignment(Horizontal);
			NewSlot->SetVerticalAlignment(Vertical);
		}
	}
}

void UW_EscapeMenu::SetPlayerController(ACPPController* NewPlayerController)
{
	if (not IsValid(NewPlayerController))
	{
		RTSFunctionLibrary::ReportError("Escape menu received an invalid player controller reference.");
		return;
	}

	M_PlayerController = NewPlayerController;
	M_MainGameUI = NewPlayerController->GetMainMenuUI();
}

void UW_EscapeMenu::NativeConstruct()
{
	Super::NativeConstruct();
	BindButtonCallbacks();
	HideRestartInNetworkedMatch();
}

void UW_EscapeMenu::HideRestartInNetworkedMatch() const
{
	// Restarting opens the map on this PC alone, which drops it out of the match.
	if (not FRTSNetRole::GetIsNetworkedMatch(GetWorld()))
	{
		return;
	}
	for (UButton* const Button : {M_ButtonRestartLevel.Get(), M_ButtonRestartWithNewDifficulty.Get()})
	{
		if (IsValid(Button))
		{
			Button->SetVisibility(ESlateVisibility::Collapsed);
		}
	}
}

void UW_EscapeMenu::NativePreConstruct()
{
	Super::NativePreConstruct();
	UpdateRestartWithNewDifficultyButtonText();
	if (IsValid(WidgetTree) && IsValid(M_ButtonRestartLevel) && IsValid(M_ButtonExitToMainMenu)
		&& M_ButtonRestartLevel->GetContent() == M_ButtonExitToMainMenu->GetContent())
	{
		const FText RestartTitle = NSLOCTEXT("RTSEscapeMenu", "RestartLevel", "<Text_Title>Restart level</>");
		const FText ExitTitle = NSLOCTEXT("RTSEscapeMenu", "ExitToMainMenu", "<Text_Title>Exit to main menu</>");
		EscapeMenuTexts::GiveOwnTitle(*M_ButtonExitToMainMenu, *WidgetTree, ExitTitle);
		EscapeMenuTexts::GiveOwnTitle(*M_ButtonRestartLevel, *WidgetTree, RestartTitle);
	}
	UpdateExitToMainMenuButtonText();
}

void UW_EscapeMenu::BindButtonCallbacks()
{
	BindResumeGameButton();
	BindSettingsButton();
	BindKeyBindingsButton();
	BindArchiveButton();
	BindRestartLevelButton();
	BindRestartWithNewDifficultyButton();
	BindExitToMainMenuButton();
}

void UW_EscapeMenu::BindResumeGameButton()
{
	const FString FunctionName = TEXT("UW_EscapeMenu::BindResumeGameButton");
	if (not EnsureButtonIsValid(M_ButtonResumeGame, TEXT("M_ButtonResumeGame"), FunctionName))
	{
		return;
	}

	M_ButtonResumeGame->OnClicked.RemoveAll(this);
	M_ButtonResumeGame->OnClicked.AddDynamic(this, &UW_EscapeMenu::HandleResumeGameClicked);
}

void UW_EscapeMenu::BindSettingsButton()
{
	const FString FunctionName = TEXT("UW_EscapeMenu::BindSettingsButton");
	if (not EnsureButtonIsValid(M_ButtonSettings, TEXT("M_ButtonSettings"), FunctionName))
	{
		return;
	}

	M_ButtonSettings->OnClicked.RemoveAll(this);
	M_ButtonSettings->OnClicked.AddDynamic(this, &UW_EscapeMenu::HandleSettingsClicked);
}

void UW_EscapeMenu::BindKeyBindingsButton()
{
	const FString FunctionName = TEXT("UW_EscapeMenu::BindKeyBindingsButton");
	if (not EnsureButtonIsValid(M_ButtonKeyBindings, TEXT("M_ButtonKeyBindings"), FunctionName))
	{
		return;
	}

	M_ButtonKeyBindings->OnClicked.RemoveAll(this);
	M_ButtonKeyBindings->OnClicked.AddDynamic(this, &UW_EscapeMenu::HandleKeyBindingsClicked);
}

void UW_EscapeMenu::BindArchiveButton()
{
	const FString FunctionName = TEXT("UW_EscapeMenu::BindArchiveButton");
	if (not EnsureButtonIsValid(M_ButtonArchive, TEXT("M_ButtonArchive"), FunctionName))
	{
		return;
	}

	M_ButtonArchive->OnClicked.RemoveAll(this);
	M_ButtonArchive->OnClicked.AddDynamic(this, &UW_EscapeMenu::HandleArchiveClicked);
}

void UW_EscapeMenu::BindRestartLevelButton()
{
	const FString FunctionName = TEXT("UW_EscapeMenu::BindRestartLevelButton");
	if (not EnsureButtonIsValid(M_ButtonRestartLevel, TEXT("M_ButtonRestartLevel"), FunctionName))
	{
		return;
	}

	M_ButtonRestartLevel->OnClicked.RemoveAll(this);
	M_ButtonRestartLevel->OnClicked.AddDynamic(this, &UW_EscapeMenu::HandleRestartLevelClicked);
}

void UW_EscapeMenu::BindRestartWithNewDifficultyButton()
{
	if (not GetIsValidRestartWithNewDifficultyButton())
	{
		return;
	}

	M_ButtonRestartWithNewDifficulty->OnClicked.RemoveAll(this);
	M_ButtonRestartWithNewDifficulty->OnClicked.AddDynamic(
		this,
		&UW_EscapeMenu::HandleRestartWithNewDifficultyClicked);
}

void UW_EscapeMenu::UpdateRestartWithNewDifficultyButtonText() const
{
	if (not GetIsValidRestartWithNewDifficultyButton())
	{
		return;
	}

	URichTextBlock* const ButtonText = Cast<URichTextBlock>(M_ButtonRestartWithNewDifficulty->GetContent());
	if (not IsValid(ButtonText))
	{
		RTSFunctionLibrary::ReportError(
			TEXT("Restart with new difficulty button does not contain a rich text block."));
		return;
	}

	ButtonText->SetText(NSLOCTEXT(
		"RTSEscapeMenu",
		"RestartWithNewDifficulty",
		"<Text_Title>Restart with new difficulty</>"));
}

void UW_EscapeMenu::UpdateExitToMainMenuButtonText() const
{
	const FString FunctionName = TEXT("UW_EscapeMenu::UpdateExitToMainMenuButtonText");
	if (not EnsureButtonIsValid(M_ButtonExitToMainMenu, TEXT("M_ButtonExitToMainMenu"), FunctionName))
	{
		return;
	}

	URichTextBlock* const ButtonText = Cast<URichTextBlock>(M_ButtonExitToMainMenu->GetContent());
	if (not IsValid(ButtonText))
	{
		RTSFunctionLibrary::ReportError(TEXT("Exit to main menu button does not contain a rich text block."));
		return;
	}

	ButtonText->SetText(NSLOCTEXT(
		"RTSEscapeMenu",
		"ExitToMainMenu",
		"<Text_Title>Exit to main menu</>"));
}

void UW_EscapeMenu::BindExitToMainMenuButton()
{
	const FString FunctionName = TEXT("UW_EscapeMenu::BindExitToMainMenuButton");
	if (not EnsureButtonIsValid(M_ButtonExitToMainMenu, TEXT("M_ButtonExitToMainMenu"), FunctionName))
	{
		return;
	}

	M_ButtonExitToMainMenu->OnClicked.RemoveAll(this);
	M_ButtonExitToMainMenu->OnClicked.AddDynamic(this, &UW_EscapeMenu::HandleExitToMainMenuClicked);
}

bool UW_EscapeMenu::GetIsValidPlayerController() const
{
	if (M_PlayerController.IsValid())
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this,
		TEXT("M_PlayerController"),
		TEXT("UW_EscapeMenu::GetIsValidPlayerController"),
		this
	);
	return false;
}

bool UW_EscapeMenu::GetIsValidMainGameUI() const
{
	if (M_MainGameUI.IsValid())
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this,
		TEXT("M_MainGameUI"),
		TEXT("UW_EscapeMenu::GetIsValidMainGameUI"),
		this
	);
	return false;
}

bool UW_EscapeMenu::GetIsValidRestartWithNewDifficultyButton() const
{
	if (IsValid(M_ButtonRestartWithNewDifficulty))
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this,
		TEXT("M_ButtonRestartWithNewDifficulty"),
		TEXT("UW_EscapeMenu::GetIsValidRestartWithNewDifficultyButton"),
		this
	);
	return false;
}

void UW_EscapeMenu::HandleResumeGameClicked()
{
	if (not GetIsValidMainGameUI())
	{
		return;
	}

	M_MainGameUI->OnEscapeMenuResumeGame();
}

void UW_EscapeMenu::HandleSettingsClicked()
{
	if (not GetIsValidMainGameUI())
	{
		return;
	}

	M_MainGameUI->OnEscapeMenuOpenSettings();
}

void UW_EscapeMenu::HandleKeyBindingsClicked()
{
	if (not GetIsValidMainGameUI())
	{
		return;
	}

	M_MainGameUI->OnEscapeMenuOpenKeyBindings();
}

void UW_EscapeMenu::HandleArchiveClicked()
{
	if (not GetIsValidMainGameUI())
	{
		return;
	}

	M_MainGameUI->OnEscapeMenuOpenArchive();
}

void UW_EscapeMenu::HandleRestartLevelClicked()
{
	if (not GetIsValidMainGameUI())
	{
		return;
	}

	M_MainGameUI->OnEscapeMenuRestartLevel();
}

void UW_EscapeMenu::HandleRestartWithNewDifficultyClicked()
{
	if (not GetIsValidMainGameUI())
	{
		return;
	}

	M_MainGameUI->OnEscapeMenuRestartWithNewDifficulty();
}

void UW_EscapeMenu::HandleExitToMainMenuClicked()
{
	if (not GetIsValidMainGameUI())
	{
		return;
	}

	M_MainGameUI->OnEscapeMenuExitToMainMenu();
}

bool UW_EscapeMenu::EnsureButtonIsValid(
	const UButton* ButtonToCheck,
	const FString& ButtonName,
	const FString& FunctionName) const
{
	if (ButtonToCheck)
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, ButtonName, FunctionName, this);
	return false;
}
