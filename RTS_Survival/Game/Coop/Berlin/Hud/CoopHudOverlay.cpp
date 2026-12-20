#include "CoopHudOverlay.h"

#include "Blueprint/WidgetLayoutLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Texture2D.h"
#include "Styling/CoreStyle.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "RTS_Survival/Game/Net/Lobby/RTSLobbyService.h"

namespace CoopHudOverlay
{
	const FName Caption(TEXT("CoopCaption"));
	constexpr float Centre = 0.5f;

	UTextBlock* Label(UWidgetTree& Tree, const FText& Text, const int32 Size, const FName Name = NAME_None)
	{
		auto* Block = Tree.ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), Name);
		Block->SetFont(FCoreStyle::GetDefaultFontStyle("Bold", Size));
		Block->SetJustification(ETextJustify::Center);
		Block->SetShadowColorAndOpacity(FLinearColor::Black);
		Block->SetShadowOffset(FVector2D::UnitVector);
		Block->SetText(Text);
		return Block;
	}

	FText Outcome(const ECoopResult Result)
	{
		if (Result == ECoopResult::BothDestroyed)
		{
			return NSLOCTEXT("CoopHud", "Lost", "DEFEAT  /  Both headquarters destroyed");
		}
		return Result == ECoopResult::Rail
			? NSLOCTEXT("CoopHud", "Rail", "VICTORY  /  Rail assault repelled")
			: NSLOCTEXT("CoopHud", "Relay", "VICTORY  /  Relay secured");
	}
}

void UCoopHudOverlay::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	using namespace CoopHudOverlay;
	auto* Canvas = WidgetTree->ConstructWidget<UCanvasPanel>();
	WidgetTree->RootWidget = Canvas;
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	Canvas->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	constexpr int32 SubtitleSize = 18;
	constexpr float WrapWidth = 740.f;
	constexpr float AboveControls = 0.73f;
	auto* Block = Label(*WidgetTree, FText::GetEmpty(), SubtitleSize, Caption);
	Block->SetVisibility(ESlateVisibility::HitTestInvisible);
	Block->SetWrapTextAt(WrapWidth);
	auto* Placement = Canvas->AddChildToCanvas(Block);
	Placement->SetAnchors(FAnchors(Centre, AboveControls));
	Placement->SetAlignment(FVector2D(Centre, 1.f));
	Placement->SetAutoSize(true);
}

void UCoopHudOverlay::SetSubtitle(const FText& Subtitle)
{
	auto* Block = Cast<UTextBlock>(GetWidgetFromName(CoopHudOverlay::Caption));
	if (IsValid(Block) && not Block->GetText().EqualTo(Subtitle))
	{
		Block->SetText(Subtitle);
	}
}

void UCoopHudOverlay::SetIcon(const uint32 Id, const FVector& Location, UTexture2D* Texture)
{
	auto* Canvas = Cast<UCanvasPanel>(WidgetTree->RootWidget);
	if (not IsValid(Canvas) || not IsValid(Texture))
	{
		return;
	}
	M_Locations.Add(Id, Location);
	auto* Icon = M_Images.FindRef(Id).Get();
	if (not IsValid(Icon))
	{
		Icon = WidgetTree->ConstructWidget<UImage>();
		Icon->SetVisibility(ESlateVisibility::HitTestInvisible);
		constexpr float IconSize = 36.f;
		auto* Placement = Canvas->AddChildToCanvas(Icon);
		Placement->SetAlignment(FVector2D(CoopHudOverlay::Centre, 1.f));
		Placement->SetSize(FVector2D(IconSize, IconSize));
		M_Images.Add(Id, Icon);
	}
	Icon->SetBrushFromTexture(Texture);
}

void UCoopHudOverlay::MoveIcon(const uint32 Id, const FVector& Location)
{
	M_Locations.Add(Id, Location);
}

void UCoopHudOverlay::RemoveIcon(const uint32 Id)
{
	if (auto* Icon = M_Images.FindRef(Id).Get(); IsValid(Icon))
	{
		Icon->RemoveFromParent();
	}
	M_Locations.Remove(Id);
	M_Images.Remove(Id);
}

void UCoopHudOverlay::NativeTick(const FGeometry& Geometry, const float DeltaTime)
{
	Super::NativeTick(Geometry, DeltaTime);
	auto* Viewer = GetOwningPlayer();
	if (not IsValid(Viewer))
	{
		return;
	}
	for (const auto& Pair : M_Locations)
	{
		auto* Icon = M_Images.FindRef(Pair.Key).Get();
		auto* Placement = IsValid(Icon) ? Cast<UCanvasPanelSlot>(Icon->Slot) : nullptr;
		if (not IsValid(Placement))
		{
			continue;
		}
		FVector2D Screen = FVector2D::ZeroVector;
		const bool bProjected = UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(
			Viewer, Pair.Value, Screen, false);
		Icon->SetVisibility(bProjected ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		Placement->SetPosition(Screen);
	}
}

void UCoopHudOverlay::ShowResult(const ECoopResult Result)
{
	using namespace CoopHudOverlay;
	auto* Canvas = Cast<UCanvasPanel>(WidgetTree->RootWidget);
	auto* Viewer = GetOwningPlayer();
	if (not IsValid(Canvas) || not IsValid(Viewer))
	{
		return;
	}
	constexpr int32 HeadingSize = 30;
	constexpr int32 ButtonSize = 19;
	constexpr float Gap = 24.f;
	constexpr int32 AboveIcons = 1;
	auto* Shade = WidgetTree->ConstructWidget<UBorder>();
	Shade->SetBrushColor(FLinearColor(FColor::FromHex(TEXT("101820EB"))));
	Shade->SetHorizontalAlignment(HAlign_Center);
	Shade->SetVerticalAlignment(VAlign_Center);
	auto* Placement = Canvas->AddChildToCanvas(Shade);
	Placement->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
	Placement->SetOffsets(FMargin(0.f));
	Placement->SetZOrder(AboveIcons);
	auto* Panel = WidgetTree->ConstructWidget<UVerticalBox>();
	Shade->SetContent(Panel);
	Panel->AddChildToVerticalBox(Label(*WidgetTree, Outcome(Result), HeadingSize));
	auto* Button = WidgetTree->ConstructWidget<UButton>();
	Button->SetBackgroundColor(FLinearColor(FColor::FromHex(TEXT("445568FF"))));
	Button->SetContent(Label(*WidgetTree, NSLOCTEXT("CoopHud", "Menu", "Back to menu"), ButtonSize));
	Button->OnClicked.AddUniqueDynamic(this, &UCoopHudOverlay::BackToMenu);
	auto* ButtonSlot = Panel->AddChildToVerticalBox(Button);
	ButtonSlot->SetPadding(FMargin(Gap));
	ButtonSlot->SetHorizontalAlignment(HAlign_Center);
	Viewer->SetShowMouseCursor(true);
	Viewer->SetInputMode(FInputModeUIOnly().SetWidgetToFocus(Button->TakeWidget()));
}

void UCoopHudOverlay::BackToMenu()
{
	if (auto* Lobby = URTSLobbyService::Active(GetWorld()))
	{
		Lobby->Leave(TEXT("Match left"));
	}
}
