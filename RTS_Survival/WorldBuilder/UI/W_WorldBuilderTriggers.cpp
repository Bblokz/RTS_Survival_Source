// Copyright (C) Bas Blokzijl - All rights reserved.

// The trigger screen: focus, keys and commands. The other parts are in W_WorldBuilderTriggers_*.cpp.

#include "W_WorldBuilderTriggers.h"

#include "Components/Image.h"
#include "Components/ScrollBox.h"
#include "Engine/Texture2D.h"
#include "Framework/Application/SlateApplication.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "Slate/SlateBrushAsset.h"
#include "W_WorldBuilder.h"
#include "WorldBuilderControls.h"

#define LOCTEXT_NAMESPACE "WorldBuilderTriggerScreen"

void UW_WorldBuilderTriggers::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	SetIsFocusable(true);
	M_Skin.Load();
	MakeCommands();
	BuildTree();
}

void UW_WorldBuilderTriggers::InitScreen(UW_WorldBuilder& Builder, UWorldBuilderEditor& Editor)
{
	M_Builder = &Builder;
	M_Editor = &Editor;
	ShowNewLog();
}

FWorldBuilderParts UW_WorldBuilderTriggers::Parts() const
{
	return FWorldBuilderParts{*WidgetTree, M_Skin};
}

bool UW_WorldBuilderTriggers::GetIsValidScreen() const
{
	if (IsValid(M_Editor) && M_Builder.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, TEXT("M_Editor"), TEXT("GetIsValidScreen"), this);
	return false;
}

FWorldBuilderTriggerEditor& UW_WorldBuilderTriggers::Triggers() const
{
	return M_Editor->GetMission().GetTriggers();
}

const FWorldBuilderDocument& UW_WorldBuilderTriggers::Document() const
{
	return *M_Editor->GetDocument();
}

const UWorldBuilderCatalog& UW_WorldBuilderTriggers::Catalog() const
{
	return *M_Editor->GetCatalog();
}

void UW_WorldBuilderTriggers::RunNextTick(TFunction<void()> Action)
{
	M_NextTick.Add(MoveTemp(Action));
}

void UW_WorldBuilderTriggers::NativeTick(const FGeometry& MyGeometry, const float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	UpdateDrag(InDeltaTime);
	UpdateWidgets();
}

void UW_WorldBuilderTriggers::UpdateWidgets()
{
	if (not GetIsValidScreen() || not M_Editor->GetIsReady())
	{
		return;
	}
	// Clicks change widgets here, never inside the clicked button's own event.
	const TArray<TFunction<void()>> Actions = MoveTemp(M_NextTick);
	M_NextTick.Reset();
	for (const TFunction<void()>& Action : Actions)
	{
		Action();
	}
	// A new list would take the button away while it is pressed, and new fields the text that the player writes.
	const bool bIsPressed = FSlateApplication::Get().GetPressedMouseButtons().Contains(EKeys::LeftMouseButton);
	const FString ShownBefore = M_Key;
	if (not bIsPressed && not GetIsTypingInDetail())
	{
		Refresh();
	}
	if (ShownBefore == M_Key)
	{
		ScrollToChosen();
	}
	KeepLinesInView();
	RefreshCheckBadge();
	KeepFocus();
}

void UW_WorldBuilderTriggers::RefreshCheckBadge()
{
	const EWorldBuilderCheckResult Result = M_Builder->GetCheckResult();
	if (Result != M_ShownCheck && IsValid(M_Widgets.CheckBadge))
	{
		M_ShownCheck = Result;
		M_Builder->ShowCheckBadge(*M_Widgets.CheckBadge);
	}
}

// ----------------------------------------------------------------------------------------------------------- Focus

bool UW_WorldBuilderTriggers::GetIsTyping() const
{
	return HasFocusedDescendants() && M_Builder.IsValid() && M_Builder->GetIsTyping();
}

bool UW_WorldBuilderTriggers::GetIsTypingInDetail() const
{
	// The comment of a trigger stands beside the other fields.
	const bool bIsInFields = IsValid(M_Widgets.Fields) && M_Widgets.Fields->HasFocusedDescendants();
	const bool bIsInAbout = IsValid(M_Widgets.About) && M_Widgets.About->HasFocusedDescendants();
	return GetIsTyping() && (bIsInFields || bIsInAbout);
}

bool UW_WorldBuilderTriggers::GetIsCovered() const
{
	return M_Builder->GetIsDialogOpen() || M_Builder->GetIsLobbyOpen() || M_Builder->GetIsShowingShots();
}

void UW_WorldBuilderTriggers::KeepFocus()
{
	if (GetIsCovered() || GetIsTyping() || HasKeyboardFocus())
	{
		return;
	}
	SetKeyboardFocus();
}

void UW_WorldBuilderTriggers::FocusName()
{
	const FWorldBuilderTriggerEditor& Editor = Triggers();
	if (Editor.GetFocus() == EWorldBuilderTriggerFocus::Statement)
	{
		Triggers().SelectStatement(FWorldBuilderStatementPlace());
	}
	bM_FocusName = true;
	// Builds the detail again, also when nothing else has changed.
	M_Key.Reset();
}

void UW_WorldBuilderTriggers::FocusComment()
{
	Triggers().SelectStatement(FWorldBuilderStatementPlace());
	bM_FocusComment = true;
	M_Key.Reset();
}

// ------------------------------------------------------------------------------------------------------------ Keys

FReply UW_WorldBuilderTriggers::NativeOnPreviewKeyDown(const FGeometry& MyGeometry, const FKeyEvent& KeyEvent)
{
	if (not GetIsValidScreen() || GetIsCovered())
	{
		return Super::NativeOnPreviewKeyDown(MyGeometry, KeyEvent);
	}
	const FKey Key = KeyEvent.GetKey();
	if (GetIsDragging())
	{
		// The commands wait until the line is dropped.
		if (Key == EKeys::Escape)
		{
			StopDrag();
		}
		return FReply::Handled();
	}
	if (Key == EKeys::Escape)
	{
		RunNextTick([this] { HandleEscape(); });
		return FReply::Handled();
	}
	if (Key == EKeys::S && KeyEvent.IsControlDown() && not KeyEvent.IsShiftDown())
	{
		// Also works in the middle of a word; no text field has a use for this key.
		RunNextTick([this] { SaveMap(); });
		return FReply::Handled();
	}
	if (GetIsPopupOpen() && HandlePopupKey(Key))
	{
		return FReply::Handled();
	}
	if (GetIsTyping())
	{
		return Super::NativeOnPreviewKeyDown(MyGeometry, KeyEvent);
	}
	if (not GetIsPopupOpen())
	{
		RunCommandOfKey(KeyEvent);
	}
	// The map must not hear any of them.
	return FReply::Handled();
}

bool UW_WorldBuilderTriggers::HandlePopupKey(const FKey& Key)
{
	if (M_Picker.Rows.IsEmpty() || not IsValid(M_Widgets.PickerList))
	{
		return false;
	}
	if (Key == EKeys::Enter)
	{
		RunNextTick([this] { ConfirmPicker(); });
		return true;
	}
	if (Key == EKeys::Up || Key == EKeys::Down)
	{
		const int32 Step = Key == EKeys::Up ? -1 : 1;
		RunNextTick([this, Step] { MovePicker(Step); });
		return true;
	}
	return false;
}

bool UW_WorldBuilderTriggers::RunCommandOfKey(const FKeyEvent& KeyEvent)
{
	const FKey Key = KeyEvent.GetKey();
	// The key of the tool also goes back to the map. Held down, the press that opened the screen would close it again.
	const bool bHasModifier = KeyEvent.IsControlDown() || KeyEvent.IsShiftDown() || KeyEvent.IsAltDown();
	if (Key == EKeys::T && not bHasModifier && not KeyEvent.IsRepeat())
	{
		RunNextTick([this] { CloseScreen(); });
		return true;
	}
	const int32 Index = M_Commands.IndexOfByPredicate([&KeyEvent, &Key](const FWorldBuilderTriggerCommand& Command)
	{
		return Command.Key == Key && Command.bWithCtrl == KeyEvent.IsControlDown() && Command.bWithShift == KeyEvent.IsShiftDown();
	});
	if (not M_Commands.IsValidIndex(Index) || not M_Commands[Index].GetCanRun())
	{
		return false;
	}
	RunNextTick(M_Commands[Index].Run);
	return true;
}

void UW_WorldBuilderTriggers::HandleEscape()
{
	if (GetIsPopupOpen())
	{
		ClosePopup();
		return;
	}
	if (Triggers().GetStep() != INDEX_NONE)
	{
		Triggers().SelectStep(INDEX_NONE);
		SetKeyboardFocus();
		return;
	}
	const bool bIsTyping = GetIsTyping();
	const bool bIsInDetail = GetIsTypingInDetail();
	if (bIsTyping)
	{
		Triggers().FinishEdit();
		SetKeyboardFocus();
	}
	if (not bIsInDetail && GetIsSearching())
	{
		ClearSearch();
		return;
	}
	if (not bIsTyping)
	{
		CloseScreen();
	}
}

void UW_WorldBuilderTriggers::SaveMap()
{
	Triggers().FinishEdit();
	M_Builder->Save();
}

void UW_WorldBuilderTriggers::CloseScreen()
{
	Triggers().FinishEdit();
	M_Builder->CloseTriggerScreen();
}

FReply UW_WorldBuilderTriggers::NativeOnPreviewMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (GetIsDragging())
	{
		return FReply::Handled();
	}
	const bool bIsForMenu = MouseEvent.GetEffectingButton() == EKeys::RightMouseButton && not GetIsPopupOpen();
	if (not bIsForMenu || not GetIsValidScreen() || GetIsCovered())
	{
		return Super::NativeOnPreviewMouseButtonDown(MyGeometry, MouseEvent);
	}
	const FVector2D Mouse(MouseEvent.GetScreenSpacePosition());
	const FWorldBuilderTriggerLine* const Line = M_Lines.FindByPredicate([&Mouse](const FWorldBuilderTriggerLine& Each)
	{
		// A line that is scrolled out of view keeps its old place, so the place alone is not enough.
		return Each.Widget.IsValid() && Each.Widget->IsHovered() && Each.Widget->GetCachedGeometry().IsUnderLocation(Mouse);
	});
	const FVector2D Place = MyGeometry.AbsoluteToLocal(Mouse);
	RunNextTick([this, Place, Select = Line ? Line->Select : TFunction<void()>()]
	{
		if (Select)
		{
			Select();
		}
		OpenMenu(Place);
	});
	return FReply::Handled();
}

// -------------------------------------------------------------------------------------------------------- Commands

void UW_WorldBuilderTriggers::MakeCommands()
{
	MakeAddCommands();
	MakeChangeCommands();
	MakeMapCommands();
}

void UW_WorldBuilderTriggers::MakeAddCommands()
{
	using ERole = EWorldBuilderStatementRole;
	constexpr bool bCtrl = true;
	constexpr bool bMenu = true;
	const auto GetHasRoom = [this]
	{
		return Document().Mission.Triggers.Num() < WorldBuilderTriggerLimits::MaxTriggers;
	};
	const auto GetHasTrigger = [this] { return Triggers().GetTrigger() != nullptr; };
	const auto CanAdd = [this](const ERole Role) { return [this, Role] { return Triggers().GetCanAdd(Role); }; };
	const auto Ask = [this](const ERole Role) { return [this, Role] { OpenStatementPicker(Role); }; };
	M_Commands.Add({TEXT("TriggerNew"), LOCTEXT("NewTrigger", "New trigger"), LOCTEXT("KeyT", "Ctrl + T"), EKeys::T, bCtrl, false,
		bMenu, false, GetHasRoom, [this] { ClearSearch(); Triggers().AddTrigger(); FocusName(); }});
	M_Commands.Add({TEXT("TriggerFolder"), LOCTEXT("NewFolder", "New folder"), LOCTEXT("KeyG", "Ctrl + G"), EKeys::G, bCtrl, false,
		bMenu, false, [this] { return Document().Mission.TriggerFolders.Num() < WorldBuilderTriggerLimits::MaxFolders; },
		[this] { ClearSearch(); Triggers().AddFolder(); FocusName(); }});
	M_Commands.Add({TEXT("TriggerComment"), LOCTEXT("Comment", "Write a comment"), LOCTEXT("KeySlash", "Ctrl + /"), EKeys::Slash, bCtrl,
		false, bMenu, false, GetHasTrigger, [this] { FocusComment(); }});
	M_Commands.Add({TEXT("TriggerEvent"), LOCTEXT("NewEvent", "New event"), LOCTEXT("KeyE", "Ctrl + E"), EKeys::E, bCtrl, false, bMenu,
		true, CanAdd(ERole::Event), Ask(ERole::Event)});
	M_Commands.Add({TEXT("TriggerCondition"), LOCTEXT("NewCondition", "New condition"), LOCTEXT("KeyK", "Ctrl + K"), EKeys::K, bCtrl,
		false, bMenu, false, CanAdd(ERole::Condition), Ask(ERole::Condition)});
	M_Commands.Add({TEXT("TriggerAction"), LOCTEXT("NewAction", "New action"), LOCTEXT("KeyR", "Ctrl + R"), EKeys::R, bCtrl, false,
		bMenu, false, CanAdd(ERole::Action), Ask(ERole::Action)});
	M_Commands.Add({TEXT("TriggerVariable"), LOCTEXT("NewVariable", "New variable"), LOCTEXT("KeyB", "Ctrl + B"), EKeys::B, bCtrl, false,
		bMenu, false, [this] { return Triggers().GetCanAddVariable(); }, [this] { OpenVariablePicker(); }});
	M_Commands.Add({TEXT("TriggerTemplates"), LOCTEXT("Templates", "Templates"), FText(), EKeys::Invalid,
		false, false, false, false, GetHasRoom, [this] { OpenTemplatePicker(); }});
}

void UW_WorldBuilderTriggers::MakeChangeCommands()
{
	constexpr bool bCtrl = true;
	constexpr bool bShift = true;
	constexpr bool bMenu = true;
	constexpr bool bGroup = true;
	const auto GetHasTrigger = [this] { return Triggers().GetTrigger() != nullptr; };
	const auto GetHasAny = [this] { return Triggers().GetFocus() != EWorldBuilderTriggerFocus::Nothing; };
	M_Commands.Add({TEXT("TriggerCut"), LOCTEXT("Cut", "Cut"), LOCTEXT("KeyX", "Ctrl + X"), EKeys::X, bCtrl, false, bMenu, bGroup,
		GetHasTrigger, [this] { CutChosen(); }});
	M_Commands.Add({TEXT("Copy"), LOCTEXT("Copy", "Copy"), LOCTEXT("KeyC", "Ctrl + C"), EKeys::C, bCtrl, false, bMenu, false,
		GetHasTrigger, [this] { Triggers().Copy(); }});
	M_Commands.Add({TEXT("TriggerPaste"), LOCTEXT("Paste", "Paste"), LOCTEXT("KeyV", "Ctrl + V"), EKeys::V, bCtrl, false, bMenu, false,
		[this] { return Triggers().GetCanPaste(); }, [this] { PasteCopy(); }});
	M_Commands.Add({TEXT(""), LOCTEXT("Duplicate", "Duplicate"), LOCTEXT("KeyD", "Ctrl + D"), EKeys::D, bCtrl, false, bMenu, false,
		GetHasTrigger, [this] { DuplicateChosen(); }});
	M_Commands.Add({TEXT("Delete"), LOCTEXT("Delete", "Delete"), LOCTEXT("KeyDel", "Del"), EKeys::Delete, false, false, bMenu, false,
		GetHasAny, [this] { DeleteChosen(); }});
	M_Commands.Add({TEXT(""), LOCTEXT("Rename", "Rename"), LOCTEXT("KeyF2", "F2"), EKeys::F2, false, false, bMenu, bGroup, GetHasAny,
		[this] { FocusName(); }});
	M_Commands.Add({TEXT("TriggerEnable"), LOCTEXT("Enable", "Enable or disable"), LOCTEXT("KeyI", "Ctrl + I"), EKeys::I, bCtrl, false,
		bMenu, bGroup, GetHasTrigger, [this] { Triggers().ToggleEnabled(); }});
	M_Commands.Add({TEXT(""), LOCTEXT("Initially", "On or off at the start"), LOCTEXT("KeyShiftI", "Ctrl + Shift + I"),
		EKeys::I, bCtrl, bShift, bMenu, false, GetHasTrigger, [this] { Triggers().ToggleInitiallyOn(); }});
	M_Commands.Add({TEXT("TriggerUp"), LOCTEXT("MoveUp", "Move up"), LOCTEXT("KeyUp", "Ctrl + Up"), EKeys::Up, bCtrl, false, bMenu,
		false, GetHasAny, [this] { Triggers().MoveSelected(-1); }});
	M_Commands.Add({TEXT("TriggerDown"), LOCTEXT("MoveDown", "Move down"), LOCTEXT("KeyDown", "Ctrl + Down"), EKeys::Down, bCtrl, false,
		bMenu, false, GetHasAny, [this] { Triggers().MoveSelected(1); }});
}

void UW_WorldBuilderTriggers::MakeMapCommands()
{
	constexpr bool bCtrl = true;
	constexpr bool bShift = true;
	constexpr bool bGroup = true;
	const auto GetIsReady = [this] { return M_Editor->GetIsReady(); };
	const auto GetCanRedo = [this] { return M_Editor->GetHistory().GetCanRedo(); };
	const auto Redo = [this] { M_Editor->Redo(); };
	M_Commands.Add({TEXT("Undo"), LOCTEXT("Undo", "Undo"), LOCTEXT("KeyZ", "Ctrl + Z"), EKeys::Z, bCtrl, false, false, bGroup,
		[this] { return M_Editor->GetHistory().GetCanUndo(); }, [this] { M_Editor->Undo(); }});
	M_Commands.Add({TEXT("Redo"), LOCTEXT("Redo", "Redo"), LOCTEXT("KeyY", "Ctrl + Y"), EKeys::Y, bCtrl, false, false, false,
		GetCanRedo, Redo});
	M_Commands.Add({TEXT(""), LOCTEXT("RedoAgain", "Redo"), FText(), EKeys::Z, bCtrl, bShift, false, false, GetCanRedo, Redo});
	M_Commands.Add({TEXT("Save"), LOCTEXT("Save", "Save the map"), LOCTEXT("KeyS", "Ctrl + S"), EKeys::S, bCtrl, false, false, bGroup,
		GetIsReady, [this] { SaveMap(); }});
	constexpr bool bHasCheckBadge = true;
	M_Commands.Add({TEXT("Check"), LOCTEXT("Check", "Check the map for problems"), FText(), EKeys::Invalid, false, false, false, false,
		GetIsReady, [this] { M_Builder->OpenCheckDialog(); }, bHasCheckBadge});
	M_Commands.Add({TEXT("Play"), LOCTEXT("Test", "Save and play the map"), FText(),
		EKeys::Invalid, false, false, false, false, GetIsReady, [this] { Triggers().FinishEdit(); M_Builder->TestPlay(); }});
	constexpr bool bMenu = true;
	M_Commands.Add({TEXT(""), LOCTEXT("PlayFrom", "Play, starting with this trigger"), FText(), EKeys::Invalid, false, false, bMenu, bGroup,
		[this] { return GetCanPlayFrom(); }, [this] { PlayFromTrigger(); }});
	M_Commands.Add({TEXT("Tutorial"), LOCTEXT("Tutorial", "Tutorial: how triggers work"), FText(), EKeys::Invalid, false, false, false, bGroup,
		GetIsReady, [this] { OpenTutorial(); }});
	M_Commands.Add({TEXT("Exit"), LOCTEXT("Close", "Back to the map"), LOCTEXT("KeyEsc", "Esc or T"), EKeys::Invalid, false, false, false,
		bGroup, GetIsReady, [this] { CloseScreen(); }});
}

// -------------------------------------------------------------------------------------------------------- Pictures

UTexture2D* UW_WorldBuilderTriggers::LoadIcon(const TCHAR* const Name)
{
	if (*Name == TEXT('\0'))
	{
		return nullptr;
	}
	const FString Short = FString::Printf(TEXT("T_WB_%s"), Name);
	const FSoftObjectPath Path(FString::Printf(TEXT("/Game/RTS_Survival/WorldBuilder/EditorIcons/%s.%s"), *Short, *Short));
	const TObjectPtr<UObject>* const Known = M_Pictures.Find(Path);
	return Cast<UTexture2D>(Known ? Known->Get() : M_Pictures.Add(Path, Path.TryLoad()).Get());
}

FSlateBrush UW_WorldBuilderTriggers::LoadBrush(const FSoftObjectPath& Path)
{
	if (Path.IsNull())
	{
		return RTSSteel::EmptyBrush();
	}
	const TObjectPtr<UObject>* const Known = M_Pictures.Find(Path);
	UObject* const Picture = Known ? Known->Get() : M_Pictures.Add(Path, Path.TryLoad()).Get();
	if (const USlateBrushAsset* const Asset = Cast<USlateBrushAsset>(Picture))
	{
		return Asset->Brush;
	}
	return Picture ? RTSSteel::WholeBrush(Picture) : RTSSteel::EmptyBrush();
}

#undef LOCTEXT_NAMESPACE
