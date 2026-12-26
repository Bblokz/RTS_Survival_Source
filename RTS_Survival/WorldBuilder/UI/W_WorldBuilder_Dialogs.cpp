// Copyright (C) Bas Blokzijl - All rights reserved.

// The dialogs of UW_WorldBuilder.

#include "W_WorldBuilder.h"

#include "Algo/Count.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/ButtonSlot.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderMapLibrary.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderSession.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderCameraPawn.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderController.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderPreview.h"
#include "WorldBuilderControls.h"
#include "WorldBuilderTutorial.h"

#define LOCTEXT_NAMESPACE "WorldBuilderDialogs"

namespace WorldBuilderDialogsPrivate
{
	constexpr int32 DialogGaps = 5;
	// Of the map check; nobody reads more at once.
	constexpr int32 MaxShownIssues = 100;
	// Seconds without a change before the check runs by itself, and how many times longer than the check it rests.
	constexpr double CheckPause = 0.7;
	constexpr double CheckRest = 30.0;
	constexpr float IssueSign = 26.f;
	constexpr float IssueHeadingGap = 14.f;
	constexpr int32 SmallDialogTurns = 30;
	constexpr int32 NewDialogTurns = 70;
	constexpr int32 DetailsGaps = 6;
	constexpr int32 DetailsTurns = 126;
	constexpr float TypeRowHeight = 100.f;
	constexpr float TypePicture = 80.f;
	constexpr float TypeMark = 20.f;
	constexpr float LandscapePicture = 212.f;
	const FMargin TypeRowPadding(16.f, 8.f);
	const FMargin TypePicturePadding(16.f, 0.f);
	constexpr int32 LargeDialogTurns = 100;
	constexpr float RowPicture = 96.f;
	constexpr float RowGap = 8.f;
	constexpr int32 DialogZOrder = 10;
	const FLinearColor Shade(0.f, 0.f, 0.f, 0.55f);
	const FMargin RowPadding(8.f);
}

UVerticalBox* UW_WorldBuilder::OpenDialog(const FText& Title, const FVector2D& Size)
{
	using namespace WorldBuilderDialogsPrivate;
	CloseDialog();
	UBorder* const Cover = WidgetTree->ConstructWidget<UBorder>();
	Cover->SetBrushColor(Shade);
	Cover->SetHorizontalAlignment(HAlign_Center);
	Cover->SetVerticalAlignment(VAlign_Center);
	Cover->SetVisibility(ESlateVisibility::Visible);
	UVerticalBox* Body = nullptr;
	Cover->SetContent(Parts().Steel().MakePanel(Title, FText(), Size, Body));
	UCanvasPanelSlot* const CoverSlot = M_Canvas->AddChildToCanvas(Cover);
	CoverSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
	CoverSlot->SetOffsets(FMargin(0.f));
	CoverSlot->SetZOrder(DialogZOrder);
	M_Dialog = Cover;
	bM_IsDialogOpen = true;
	return Body;
}

void UW_WorldBuilder::CloseDialog()
{
	if (IsValid(M_Dialog))
	{
		M_Dialog->RemoveFromParent();
	}
	M_Dialog = nullptr;
	M_LandscapeList = nullptr;
	M_AfterEscape = nullptr;
	bM_IsDialogOpen = false;
	if (M_Controller.IsValid())
	{
		M_Controller->FocusGame();
	}
}

void UW_WorldBuilder::RunAfterSaveQuestion(TFunction<void()> Action)
{
	using namespace WorldBuilderDialogsPrivate;
	if (not M_Editor->GetHasUnsavedChanges())
	{
		Action();
		return;
	}
	UVerticalBox* const Body = OpenDialog(LOCTEXT("UnsavedTitle", "Save your changes?"),
	                                      RTSSteel::PanelSize(DialogGaps, SmallDialogTurns));
	Parts().AddNote(*Body, FText::Format(LOCTEXT("UnsavedText", "{0} has changes that are not saved yet."),
	                                     FText::FromString(M_Editor->GetDocument()->Header.Name)));
	Parts().AddButtonRow(*Body, {
		Parts().MakeButton(LOCTEXT("SaveChanges", "Save"), true, [this, Action]
		{
			RunNextTick([this, Action]
			{
				CloseDialog();
				if (Save())
				{
					Action();
				}
			});
		}),
		Parts().MakeButton(LOCTEXT("DropChanges", "Do not save"), false, [this, Action]
		{
			RunNextTick([this, Action]
			{
				CloseDialog();
				Action();
			});
		}),
		Parts().MakeButton(LOCTEXT("Cancel", "Cancel"), false, [this] { RunNextTick([this] { CloseDialog(); }); })
	});
}

void UW_WorldBuilder::AskNewMap()
{
	RunAfterSaveQuestion([this] { OpenNewMapDialog(); });
}

void UW_WorldBuilder::AskOpenMap()
{
	RunAfterSaveQuestion([this] { OpenLoadDialog(); });
}

void UW_WorldBuilder::AskChangeToSkirmish()
{
	using namespace WorldBuilderDialogsPrivate;
	const FWorldBuilderMission& Mission = M_Editor->GetDocument()->Mission;
	UVerticalBox* const Body = OpenDialog(LOCTEXT("ToSkirmishTitle", "Change to a skirmish map?"),
	                                      RTSSteel::PanelSize(DialogGaps, SmallDialogTurns));
	Parts().AddNote(*Body, FText::Format(
		LOCTEXT("ToSkirmishText", "This map has {0} {0}|plural(one=force,other=forces), {1} "
		        "{1}|plural(one=objective,other=objectives), {3} {3}|plural(one=trigger,other=triggers), {4} camera "
		        "{4}|plural(one=shot,other=shots). A skirmish map does not use them. They stay in the file and work again when "
		        "you change the kind back.\n\nThe {2} {2}|plural(one=building or unit,other=buildings and units) of the enemy "
		        "will belong to the player at Start 2 as long as this is a skirmish map."),
		Mission.Groups.Num(), Mission.Objectives.Num(), CountEnemyBuildings(), Mission.Triggers.Num(), Mission.Shots.Num()));
	Parts().AddButtonRow(*Body, {
		Parts().MakeButton(LOCTEXT("ChangeKind", "Change the kind"), true, [this]
		{
			RunNextTick([this]
			{
				CloseDialog();
				ApplyMapType(EWorldBuilderMapType::Skirmish);
			});
		}),
		Parts().MakeButton(LOCTEXT("KeepKind", "Cancel"), false, [this] { RunNextTick([this] { CloseDialog(); }); })
	});
}

void UW_WorldBuilder::OpenNewMapDialog()
{
	M_NewName = LOCTEXT("NewName", "New map").ToString();
	M_NewLandscape = M_Editor->GetDocument()->Header.LandscapeId;
	M_NewType = M_Editor->GetDocument()->Header.Type;
	M_NewFaction = M_Editor->GetDocument()->Mission.EnemyAI.Faction;
	BuildMapTypeDialog();
}

void UW_WorldBuilder::ShowNewMapFaction(const EWorldBuilderEnemyFaction Faction)
{
	constexpr bool bIsNewMap = true;
	M_NewType = EWorldBuilderMapType::Coop;
	M_NewFaction = Faction;
	BuildFactionDialog(bIsNewMap);
}

void UW_WorldBuilder::ShowNewMapDetails(const EWorldBuilderMapType Type)
{
	M_NewType = Type;
	BuildNewMapDialog();
}

void UW_WorldBuilder::BuildMapTypeDialog()
{
	using namespace WorldBuilderDialogsPrivate;
	UVerticalBox* const Body = OpenDialog(LOCTEXT("NewTypeTitle", "New map"), RTSSteel::PanelSize(DialogGaps, NewDialogTurns));
	Parts().AddHeading(*Body, LOCTEXT("ChooseType", "What kind of map do you want to make?"));
	AddMapTypeRow(*Body, EWorldBuilderMapType::Skirmish,
	              LOCTEXT("SkirmishAbout", "Two to four sides, each with its own base. For one player, or two over the network, with AI commanders."));
	AddMapTypeRow(*Body, EWorldBuilderMapType::Coop,
	              LOCTEXT("CoopAbout", "Two players together against an enemy base. You decide how the enemy AI behaves."));
	AddMapTypeRow(*Body, EWorldBuilderMapType::Mission,
	              LOCTEXT("MissionAbout", "One player against enemy forces that you place, with your own objectives."));
	Parts().AddSpaced(*Body, *WidgetTree->ConstructWidget<USizeBox>(), RowGap);
	constexpr bool bCanClick = false;
	Parts().AddButtonRow(*Body, {
		Parts().MakeButton(LOCTEXT("BackType", "Back"), false, [] {}, bCanClick),
		Parts().MakeButton(LOCTEXT("Next", "Next"), true, [this]
		{
			RunNextTick([this]
			{
				constexpr bool bIsNewMap = true;
				M_NewType == EWorldBuilderMapType::Coop ? BuildFactionDialog(bIsNewMap) : BuildNewMapDialog();
			});
		}),
		Parts().MakeButton(LOCTEXT("CancelType", "Cancel"), false, [this] { RunNextTick([this] { CloseDialog(); }); })
	});
}

void UW_WorldBuilder::AddMapTypeRow(UPanelWidget& Body, const EWorldBuilderMapType Type, const FText& About)
{
	AddChoiceRow(Body, {GetKindName(Type), About, LoadKindIcon(Type), Type == M_NewType, [this, Type]
	{
		M_NewType = Type;
		RunNextTick([this] { BuildMapTypeDialog(); });
	}});
}

void UW_WorldBuilder::AddChoiceRow(UPanelWidget& Body, const FWorldBuilderChoiceRow& Choice)
{
	using namespace WorldBuilderDialogsPrivate;
	UHorizontalBox* const Row = WidgetTree->ConstructWidget<UHorizontalBox>();
	const FLinearColor Gold(1.f, 0.72f, 0.1f);
	FSlateBrush Mark = RTSSteel::RoundedBrush(Choice.bIsChosen ? Gold : RTSSteel::PlainFill, FLinearColor(0.7f, 0.7f, 0.65f));
	Mark.OutlineSettings.RoundingType = ESlateBrushRoundingType::HalfHeightRadius;
	Row->AddChildToHorizontalBox(Parts().MakeSized(*Parts().Steel().MakeImage(Mark), TypeMark, TypeMark))
	   ->SetVerticalAlignment(VAlign_Center);
	UImage* const Image = Parts().Steel().MakeImage(Choice.Picture ? RTSSteel::WholeBrush(Choice.Picture) : RTSSteel::EmptyBrush());
	UHorizontalBoxSlot* const PictureSlot = Row->AddChildToHorizontalBox(Parts().MakeSized(*Image, TypePicture, TypePicture));
	PictureSlot->SetVerticalAlignment(VAlign_Center);
	PictureSlot->SetPadding(TypePicturePadding);
	UVerticalBox* const Texts = WidgetTree->ConstructWidget<UVerticalBox>();
	UHorizontalBoxSlot* const TextsSlot = Row->AddChildToHorizontalBox(Texts);
	TextsSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	TextsSlot->SetVerticalAlignment(VAlign_Center);
	Texts->AddChildToVerticalBox(Parts().Steel().MakeText(Choice.Name, RTSSteel::StatusSize, M_Skin.Bright(), true));
	Parts().AddNote(*Texts, Choice.About);

	UWorldBuilderPictureButton* const Button = WidgetTree->ConstructWidget<UWorldBuilderPictureButton>();
	constexpr bool bHasFrame = true;
	constexpr bool bCanClick = true;
	Button->InitLook(bHasFrame);
	Button->ShowState(Choice.bIsChosen, bCanClick);
	UWidget* const Sized = Parts().MakeSized(*Row, 0.f, TypeRowHeight - TypeRowPadding.GetTotalSpaceAlong<Orient_Vertical>());
	Button->SetContent(Sized);
	if (UButtonSlot* RowSlot = Cast<UButtonSlot>(Sized->Slot))
	{
		RowSlot->SetPadding(TypeRowPadding);
		RowSlot->SetHorizontalAlignment(HAlign_Fill);
	}
	Button->InitAction(Choice.Choose);
	Parts().AddSpaced(Body, *Button, RowGap);
}

void UW_WorldBuilder::BuildNewMapDialog()
{
	using namespace WorldBuilderDialogsPrivate;
	const FText Title = M_NewType == EWorldBuilderMapType::Skirmish ? LOCTEXT("NewSkirmish", "New skirmish map")
		                    : M_NewType == EWorldBuilderMapType::Coop ? LOCTEXT("NewCoop", "New co-op map")
		                    : LOCTEXT("NewMission", "New mission map");
	const float Scroll = IsValid(M_LandscapeList) ? M_LandscapeList->GetScrollOffset() : 0.f;
	UVerticalBox* const Body = OpenDialog(Title, RTSSteel::PanelSize(DetailsGaps, DetailsTurns));
	Parts().AddHeading(*Body, LOCTEXT("NewMapName", "Name"));
	UWorldBuilderField* const Field = Parts().MakeField(FText::FromString(M_NewName));
	Field->InitAction(WorldBuilderLimits::MaxNameLength, [this](const FText& Text) { M_NewName = Text.ToString(); }, nullptr);
	Field->SetSelectAllTextWhenFocused(true);
	Parts().AddSpaced(*Body, *Field, RowGap);
	Parts().AddHeading(*Body, LOCTEXT("NewSize", "Size"));
	const TPair<int32, FText> Sizes[] = {
		{WorldBuilderLimits::SmallMapComponents, LOCTEXT("Small", "Small, 504² m")},
		{WorldBuilderLimits::MediumMapComponents, LOCTEXT("Medium", "Medium, 756² m")},
		{WorldBuilderLimits::LargeMapComponents, LOCTEXT("Large", "Large, 1008² m")}
	};
	TArray<UWorldBuilderButton*> SizeButtons;
	for (const TPair<int32, FText>& Size : Sizes)
	{
		const int32 Components = Size.Key;
		SizeButtons.Add(Parts().MakeButton(Size.Value, Components == M_NewComponents, [this, Components]
		{
			M_NewComponents = Components;
			RunNextTick([this] { BuildNewMapDialog(); });
		}));
	}
	Parts().AddButtonRow(*Body, SizeButtons);
	Parts().AddHeading(*Body, LOCTEXT("NewLandscape", "Landscape"));
	M_LandscapeList = WidgetTree->ConstructWidget<UScrollBox>();
	Body->AddChildToVerticalBox(M_LandscapeList)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	AddLandscapeCards(*M_LandscapeList, M_NewLandscape, LandscapePicture, [this](const FName Id)
	{
		M_NewLandscape = Id;
		BuildNewMapDialog();
	});
	M_LandscapeList->SetScrollOffset(Scroll);
	Parts().AddSpaced(*Body, *WidgetTree->ConstructWidget<USizeBox>(), RowGap);
	Parts().AddButtonRow(*Body, {
		Parts().MakeButton(LOCTEXT("Back", "Back"), false, [this]
		{
			RunNextTick([this]
			{
				constexpr bool bIsNewMap = true;
				M_NewType == EWorldBuilderMapType::Coop ? BuildFactionDialog(bIsNewMap) : BuildMapTypeDialog();
			});
		}),
		Parts().MakeButton(LOCTEXT("Create", "Create map"), true, [this] { RunNextTick([this] { CreateNewMap(); }); }),
		Parts().MakeButton(LOCTEXT("CancelNew", "Cancel"), false, [this] { RunNextTick([this] { CloseDialog(); }); })
	});
}

void UW_WorldBuilder::CreateNewMap()
{
	UWorldBuilderSession* const Session = UWorldBuilderSession::Get(this);
	if (not IsValid(Session))
	{
		return;
	}
	const FString Name = M_NewName.TrimStartAndEnd();
	const TSharedRef<FWorldBuilderDocument> Document = FWorldBuilderDocument::MakeNew(
		Name.IsEmpty() ? LOCTEXT("Unnamed", "New map").ToString() : Name, M_NewLandscape, M_NewComponents);
	Document->Header.Type = M_NewType;
	if (M_NewType == EWorldBuilderMapType::Coop)
	{
		Document->Mission.EnemyAI.Faction = M_NewFaction;
	}
	Session->SettleChanges();
	Session->OpenBuilder(Document);
}

void UW_WorldBuilder::OpenLoadDialog()
{
	BuildLoadDialog();
}

void UW_WorldBuilder::BuildLoadDialog()
{
	using namespace WorldBuilderDialogsPrivate;
	UVerticalBox* const Body = OpenDialog(LOCTEXT("OpenTitle", "Open a map"), RTSSteel::PanelSize(DialogGaps, LargeDialogTurns));
	const TArray<FWorldBuilderMapFile> Maps = WorldBuilderMapLibrary::ListMaps();
	UScrollBox* const List = WidgetTree->ConstructWidget<UScrollBox>();
	Body->AddChildToVerticalBox(List)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	if (Maps.IsEmpty())
	{
		Parts().AddNote(*List, LOCTEXT("NoMaps", "You have no saved maps yet."));
	}
	for (const FWorldBuilderMapFile& Map : Maps)
	{
		AddMapRow(*List, Map);
	}
	if (const int32 Unreadable = WorldBuilderMapLibrary::CountUnreadable(); Unreadable > 0)
	{
		Parts().AddNote(*List, FText::Format(LOCTEXT("Unreadable", "{0} {0}|plural(one=file,other=files) in the folder cannot be opened: damaged, "
			"or made with a newer version of the game."), Unreadable));
	}
	Parts().AddNote(*Body, FText::Format(LOCTEXT("MapFolder", "To share a map, copy its file from {0}"),
	                                     FText::FromString(FPaths::ConvertRelativePathToFull(WorldBuilderMapLibrary::GetFolder()))));
	Parts().AddButtonRow(*Body, {
		Parts().MakeButton(LOCTEXT("CancelOpen", "Cancel"), false, [this] { RunNextTick([this] { CloseDialog(); }); })
	});
}

void UW_WorldBuilder::AddMapRow(UPanelWidget& Parent, const FWorldBuilderMapFile& Map)
{
	using namespace WorldBuilderDialogsPrivate;
	UBorder* const Frame = WidgetTree->ConstructWidget<UBorder>();
	Frame->SetBrush(RTSSteel::RoundedBrush(RTSSteel::PlainFill, RTSSteel::PlainRim));
	Frame->SetPadding(RowPadding);
	UHorizontalBox* const Row = WidgetTree->ConstructWidget<UHorizontalBox>();
	Frame->SetContent(Row);

	UTexture2D* const Picture = WorldBuilderPreview::MakeTexture(Map.Header.PreviewPng);
	USizeBox* const PictureBox = WidgetTree->ConstructWidget<USizeBox>();
	PictureBox->SetWidthOverride(RowPicture);
	PictureBox->SetHeightOverride(RowPicture);
	PictureBox->SetContent(Parts().Steel().MakeImage(Picture ? RTSSteel::WholeBrush(Picture) : RTSSteel::EmptyBrush()));
	Row->AddChildToHorizontalBox(PictureBox);

	UVerticalBox* const Texts = WidgetTree->ConstructWidget<UVerticalBox>();
	UHorizontalBoxSlot* const TextsSlot = Row->AddChildToHorizontalBox(Texts);
	TextsSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	TextsSlot->SetPadding(FMargin(RowGap, 0.f));
	Texts->AddChildToVerticalBox(Parts().Steel().MakeText(FText::FromString(Map.Header.Name), RTSSteel::StatusSize,
	                                                      M_Skin.Bright(), true));
	const FWorldBuilderLandscapeTheme* const Landscape = M_Editor->GetCatalog()->FindLandscape(Map.Header.LandscapeId);
	Parts().AddNote(*Texts, FText::Format(LOCTEXT("MapFacts", "{0}, {1} {1}|plural(one=start,other=starts), saved {2}"),
	                                      Landscape ? Landscape->DisplayName : FText::FromName(Map.Header.LandscapeId),
	                                      Map.Header.Starts.Num(), FText::AsDateTime(Map.Header.SavedAt)));
	const FString FilePath = Map.FilePath;
	const FGuid Id = Map.Header.Id;
	const FText Name = FText::FromString(Map.Header.Name);
	Row->AddChildToHorizontalBox(Parts().MakeButton(LOCTEXT("OpenMap", "Open"), true, [this, FilePath]
	{
		RunNextTick([this, FilePath] { OpenMap(FilePath); });
	}))->SetVerticalAlignment(VAlign_Center);
	Row->AddChildToHorizontalBox(Parts().MakeButton(LOCTEXT("DeleteMap", "Delete"), false, [this, Id, Name]
	{
		RunNextTick([this, Id, Name] { AskDelete(Id, Name); });
	}))->SetVerticalAlignment(VAlign_Center);
	Parts().AddSpaced(Parent, *Frame, RowGap);
}

void UW_WorldBuilder::OpenMap(const FString& FilePath)
{
	FText Error;
	const TSharedPtr<FWorldBuilderDocument> Document = WorldBuilderMapLibrary::Load(FilePath, Error);
	UWorldBuilderSession* const Session = UWorldBuilderSession::Get(this);
	if (not Document.IsValid() || not IsValid(Session))
	{
		CloseDialog();
		ShowMessage(Error, true);
		return;
	}
	if (not Session->OpenBuilder(Document.ToSharedRef()))
	{
		CloseDialog();
		ShowMessage(LOCTEXT("NoLandscape", "This map uses a landscape that this version of the game does not have."), true);
		return;
	}
	// The player answered the question about the changes of the map before this one.
	Session->SettleChanges();
}

void UW_WorldBuilder::AskDelete(const FGuid& Id, const FText& Name)
{
	using namespace WorldBuilderDialogsPrivate;
	UVerticalBox* const Body = OpenDialog(LOCTEXT("DeleteTitle", "Delete this map?"),
	                                      RTSSteel::PanelSize(DialogGaps, SmallDialogTurns));
	const int32 Files = static_cast<int32>(Algo::CountIf(WorldBuilderMapLibrary::ListFiles(), [&Id](const FWorldBuilderMapFile& File)
	{
		return File.Header.Id == Id;
	}));
	Parts().AddNote(*Body, FText::Format(LOCTEXT("DeleteText", "{0} is deleted from your computer. You cannot undo this."), Name));
	if (Files > 1)
	{
		Parts().AddNote(*Body, FText::Format(LOCTEXT("DeleteFiles", "The folder has {0} versions of this map. All of them are deleted."), Files));
	}
	Parts().AddButtonRow(*Body, {
		Parts().MakeButton(LOCTEXT("ConfirmDelete", "Delete map"), false, [this, Id]
		{
			RunNextTick([this, Id]
			{
				const bool bIsDeleted = WorldBuilderMapLibrary::Delete(Id);
				BuildLoadDialog();
				if (not bIsDeleted)
				{
					ShowMessage(LOCTEXT("NotDeleted", "The map could not be deleted. Another program may be using its file"), true);
				}
			});
		}),
		Parts().MakeButton(LOCTEXT("KeepMap", "Keep map"), true, [this] { RunNextTick([this] { BuildLoadDialog(); }); })
	});
}

void UW_WorldBuilder::ShowPlace(const FVector2D& Place)
{
	CloseDialog();
	if (M_Editor->GetSettings().Tool == EWorldBuilderTool::Triggers)
	{
		M_Editor->GetMission().GetTriggers().StartLook();
		bM_NeedsRefresh = true;
	}
	AWorldBuilderCameraPawn* const Camera =
		M_Controller.IsValid() ? Cast<AWorldBuilderCameraPawn>(M_Controller->GetPawn()) : nullptr;
	if (IsValid(Camera))
	{
		Camera->LookAt(Place);
	}
}

bool UW_WorldBuilder::GetIsCheckFresh() const
{
	// The kind of map is no step that undo can take back, so the history does not know of it.
	return M_MapCheck.Revision.IsSet() && M_MapCheck.Revision.GetValue() == M_Editor->GetHistory().GetRevision()
		&& M_MapCheck.Type == M_Editor->GetDocument()->Header.Type;
}

void UW_WorldBuilder::TickCheck()
{
	using namespace WorldBuilderDialogsPrivate;
	if (not GetIsValidEditor() || not M_Editor->GetIsReady() || GetIsCheckFresh())
	{
		return;
	}
	const double Now = FPlatformTime::Seconds();
	const uint32 Revision = M_Editor->GetHistory().GetRevision();
	if (Revision != M_MapCheck.SeenRevision || M_MapCheck.SeenAt == 0.0)
	{
		M_MapCheck.SeenRevision = Revision;
		M_MapCheck.SeenAt = Now;
	}
	// Not in the middle of the work: the check of a large map can take longer than a frame.
	const bool bIsBusy = M_Editor->GetIsInStroke() || FSlateApplication::Get().GetPressedMouseButtons().Num() > 0;
	if (bIsBusy || Now < M_MapCheck.SeenAt + CheckPause || Now < M_MapCheck.NextAt)
	{
		return;
	}
	KeepCheckResult(FindIssues());
	const double Took = FPlatformTime::Seconds() - Now;
	M_MapCheck.NextAt = Now + Took * CheckRest;
}

void UW_WorldBuilder::KeepCheckResult(const TArray<FWorldBuilderIssue>& Issues)
{
	M_MapCheck.Revision = M_Editor->GetHistory().GetRevision();
	M_MapCheck.Type = M_Editor->GetDocument()->Header.Type;
	M_MapCheck.Result = WorldBuilderValidation::GetResult(Issues);
	if (IsValid(M_CheckBadge))
	{
		ShowCheckBadge(*M_CheckBadge);
	}
}

void UW_WorldBuilder::ShowCheckBadge(UImage& Badge)
{
	const bool bIsFine = M_MapCheck.Result == EWorldBuilderCheckResult::Fine;
	Badge.SetVisibility(bIsFine ? ESlateVisibility::Hidden : ESlateVisibility::HitTestInvisible);
	if (bIsFine)
	{
		return;
	}
	const bool bIsCritical = M_MapCheck.Result == EWorldBuilderCheckResult::Critical;
	UTexture2D* const Picture = LoadIcon(bIsCritical ? TEXT("BadgeCritical") : TEXT("BadgeError"));
	Badge.SetBrush(IsValid(Picture) ? RTSSteel::WholeBrush(Picture) : RTSSteel::EmptyBrush());
}

void UW_WorldBuilder::AddIssueHeading(UPanelWidget& List, const bool bIsCritical)
{
	using namespace WorldBuilderDialogsPrivate;
	UHorizontalBox* const Row = WidgetTree->ConstructWidget<UHorizontalBox>();
	UTexture2D* const Picture = LoadIcon(bIsCritical ? TEXT("BadgeCritical") : TEXT("BadgeError"));
	UImage* const Sign = Parts().Steel().MakeImage(IsValid(Picture) ? RTSSteel::WholeBrush(Picture) : RTSSteel::EmptyBrush());
	UHorizontalBoxSlot* const SignSlot = Row->AddChildToHorizontalBox(Parts().MakeSized(*Sign, IssueSign, IssueSign));
	SignSlot->SetVerticalAlignment(VAlign_Center);
	SignSlot->SetPadding(FMargin(0.f, 0.f, RowGap, 0.f));
	const FText Words = bIsCritical ? LOCTEXT("Critical", "Must be fixed") : LOCTEXT("NotCritical", "Other problems");
	Row->AddChildToHorizontalBox(Parts().Steel().MakeText(Words, RTSSteel::ValueSize, M_Skin.Bright(), true))
	   ->SetVerticalAlignment(VAlign_Center);
	Parts().AddSpaced(List, *Row, IssueHeadingGap);
}

void UW_WorldBuilder::OpenTutorial(const TOptional<int32> Chapter)
{
	const TArray<FWorldBuilderTutorialChapter> Chapters = WorldBuilderTutorials::MakeForEditor();
	const int32 Shown = Chapter.Get(WorldBuilderTutorials::FindChapter(Chapters, M_Editor->GetSettings().Tool));
	UVerticalBox* const Body = OpenDialog(LOCTEXT("TutorialTitle", "Tutorial"), FWorldBuilderTutorialView::GetWindowSize());
	const FWorldBuilderParts Controls = Parts();
	const auto FindIcon = [this](const TCHAR* const Name) { return LoadIcon(Name); };
	const FWorldBuilderTutorialView View{
		Controls, FindIcon,
		[this](const int32 Other) { RunNextTick([this, Other] { OpenTutorial(Other); }); },
		[this] { RunNextTick([this] { CloseDialog(); }); }
	};
	View.Build(*Body, Chapters, Shown);
}

void UW_WorldBuilder::OpenCheckDialog()
{
	using namespace WorldBuilderDialogsPrivate;
	const TArray<FWorldBuilderIssue> Issues = FindIssues();
	KeepCheckResult(Issues);
	UVerticalBox* const Body = OpenDialog(LOCTEXT("CheckTitle", "Map check"), RTSSteel::PanelSize(DialogGaps, LargeDialogTurns));
	const bool bCanPlay = WorldBuilderValidation::GetCanPlay(Issues);
	Parts().AddHeading(*Body, bCanPlay ? LOCTEXT("CanPlay", "The map can be played")
		                          : LOCTEXT("CannotPlay", "The map cannot be played yet"));
	UScrollBox* const List = WidgetTree->ConstructWidget<UScrollBox>();
	Body->AddChildToVerticalBox(List)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	TOptional<bool> WasCritical;
	int32 Shown = 0;
	for (const FWorldBuilderIssue& Issue : Issues)
	{
		if (++Shown > MaxShownIssues)
		{
			Parts().AddNote(*List, FText::Format(LOCTEXT("MoreIssues", "and {0} more"), Issues.Num() - MaxShownIssues));
			break;
		}
		if (WasCritical != Issue.bIsCritical)
		{
			AddIssueHeading(*List, Issue.bIsCritical);
			WasCritical = Issue.bIsCritical;
		}
		Parts().AddNote(*List, Issue.Text, Issue.bIsError);
		if (not Issue.Place.IsSet())
		{
			continue;
		}
		const FVector2D Place = Issue.Place.GetValue();
		Parts().AddButtonRow(*List, {Parts().MakeButton(LOCTEXT("ShowPlace", "Show on the map"), false, [this, Place]
		{
			RunNextTick([this, Place] { ShowPlace(Place); });
		})});
	}
	Parts().AddButtonRow(*Body, {
		Parts().MakeButton(LOCTEXT("CloseCheck", "Close"), true, [this] { RunNextTick([this] { CloseDialog(); }); })
	});
}

#undef LOCTEXT_NAMESPACE
