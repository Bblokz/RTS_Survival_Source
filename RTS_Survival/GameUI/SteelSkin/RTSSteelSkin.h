#pragma once

#include "CoreMinimal.h"
#include "Components/SlateWrapperTypes.h"
#include "Layout/Margin.h"
#include "Styling/SlateBrush.h"
#include "Styling/SlateTypes.h"
#include "RTSSteelSkin.generated.h"

class UImage;
class UMaterialInterface;
class USurvivalUiStyleAsset;
class UTextBlock;
class UTexture2D;
class UUserWidget;
class UVerticalBox;
class UWidget;
class UWidgetTree;
struct FSurvivalUiStyle;

/** @brief The four drawn states of one button kind. */
USTRUCT()
struct FRTSSteelButtonSkin
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UMaterialInterface> Normal;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> Hovered;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> Pressed;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> Disabled;
};

/**
 * @brief The riveted steel plates of the co-op screens and the skirmish lobby, made by
 * UISkins/13_Frontstahl_Gunmetal/CoopLobby. A missing one falls back to a plain box.
 */
USTRUCT()
struct FRTSSteelSkin
{
	GENERATED_BODY()

	// Text colours, the screen shade and the heading font only.
	UPROPERTY()
	TObjectPtr<USurvivalUiStyleAsset> StyleAsset;

	UPROPERTY()
	TObjectPtr<UTexture2D> Backdrop;

	// The stamped check on a chosen picture (concept A of check_concepts.py, without its plate).
	UPROPERTY()
	TObjectPtr<UTexture2D> CheckMark;

	UPROPERTY()
	FRTSSteelButtonSkin Button;

	UPROPERTY()
	FRTSSteelButtonSkin ConfirmButton;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> Panel;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> Title;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> Band;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> MapFrame;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> Row;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> RowOwn;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> Combo;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> ComboHovered;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> ComboPressed;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> Field;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> FieldFocused;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> Menu;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> OptionHovered;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> OptionSelected;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> StripeChannel;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> StripeEnamel;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> StripeShine;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> StripeGlass;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> IconFrame;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> IconGlass;

	void Load();

	const FSurvivalUiStyle* Style() const;
	FSlateColor Bright() const;
	FSlateColor Muted() const;
	// The info takeover widgets' signal red.
	FSlateColor Accent() const;
	FSlateColor Warning() const;
	FSlateColor Accept() const;
};

// Sizes are on the 1920x1080 layout. Every steel part keeps a few units of shadow room inside its own size.
namespace RTSSteel
{
	constexpr float BandHeight = 46.f;
	constexpr float FieldHeight = 38.f;
	constexpr float FieldTextLeft = 12.f;
	// Clear of the arrow drawn into the field.
	constexpr float FieldTextRight = 38.f;
	constexpr float ButtonHeight = 54.f;
	constexpr float SectionGap = 10.f;
	constexpr float StripeWidth = 24.f;
	constexpr float DividerWidth = 2.f;
	// The map frame is one fixed picture of MapPictureSize plus the padding on both sides.
	constexpr float MapPictureSize = 436.f;
	constexpr float MapFramePadding = 30.f;
	constexpr int32 ValueSize = 15;
	constexpr int32 SmallSize = 14;
	constexpr int32 StatusSize = 16;
	const FMargin OptionPadding(12.f, 6.f, 14.f, 6.f);
	const FMargin PopupPadding(16.f);
	const FMargin ButtonPadding(8.f, 0.f);
	const FLinearColor DividerColour = FLinearColor::FromSRGBColor(FColor(0x4b, 0x4b, 0x46));
	const FLinearColor MenuShade(0.f, 0.01f, 0.015f, 0.32f);
	const FLinearColor PlainFill(0.02f, 0.025f, 0.03f, 0.95f);
	const FLinearColor PlainRim(0.2f, 0.2f, 0.19f, 1.f);

	FSlateBrush EmptyBrush();
	FSlateBrush RoundedBrush(const FLinearColor& Fill, const FLinearColor& Outline);
	// Stretched over the widget once. The glass pane needs this too: it reads plain 0 to 1 coordinates.
	FSlateBrush WholeBrush(UObject* Resource);
	// One of the nine-slice materials of the skin.
	FSlateBrush SliceBrush(UMaterialInterface* Material, const FLinearColor& Tint = FLinearColor::White);
	FButtonStyle ButtonLook(const FSlateBrush& Normal, const FSlateBrush& Hovered, const FSlateBrush& Pressed);
	FButtonStyle ButtonLook(const FRTSSteelButtonSkin& Skin);
	FSlateFontInfo SpacedFont(int32 Size);

	/**
	 * @brief The panel size whose rails hold a whole number of rivet gaps and rope turns, so no seam shows.
	 * @param RivetGaps Gaps along the top and bottom rail.
	 * @param RopeTurns Turns down the side rails.
	 */
	FVector2D PanelSize(int32 RivetGaps, int32 RopeTurns);
}

/** @brief Builds the steel parts for one widget; create it where it is needed, it holds nothing of its own. */
struct FRTSSteelParts
{
	UWidgetTree& Tree;
	const FRTSSteelSkin& Skin;

	UTextBlock* MakeText(const FText& Text, int32 Size, const FSlateColor& Colour, bool bBold = false) const;
	UImage* MakeImage(const FSlateBrush& Brush) const;

	/**
	 * @brief Pictures drawn over each other that never take the mouse.
	 * @param Layers Bottom first.
	 * @param Size A height of zero follows the slot the result is placed in.
	 */
	UWidget* MakeLayers(const TArray<UWidget*>& Layers, const FVector2D& Size) const;

	/**
	 * @brief The team colour as enamel under glass.
	 * @param Colour A transparent one leaves the stripe bare steel.
	 * @param bShine The painted highlight; it needs a card of two or more lines to fit.
	 */
	UWidget* MakeStripe(const FLinearColor& Colour, bool bShine = true) const;

	/**
	 * @brief The plate over a screen.
	 * @param Title Big line.
	 * @param OutSubtitle Receives the empty accent line below it.
	 */
	UWidget* MakeTitlePlate(const FText& Title, UTextBlock*& OutTitle, UTextBlock*& OutSubtitle) const;

	/**
	 * @brief A steel panel with a caption band.
	 * @param Caption Band text.
	 * @param Note Right side of the band.
	 * @param Size Panel size; see RTSSteel::PanelSize for the sizes its rivets and rope fit.
	 * @param OutBody Receives the column under the band.
	 * @param OutCaption Receives the band text when the caller changes it later.
	 * @param OutNote Receives the text on the right when the caller changes it later.
	 * @return The panel to place.
	 */
	UWidget* MakePanel(const FText& Caption, const FText& Note, const FVector2D& Size, UVerticalBox*& OutBody,
		UTextBlock** OutCaption = nullptr, UTextBlock** OutNote = nullptr) const;

	// The fixed-size screwed frame round a square map picture.
	UWidget* MakeMapFrame(UWidget& Picture, float PictureSize = RTSSteel::MapPictureSize) const;

private:
	UWidget* MakeBand(const FText& Caption, const FText& Note, UTextBlock** OutCaption, UTextBlock** OutNote) const;
};

/** Hides the menus under a steel screen, which would show between its panels, and puts them back afterwards. */
struct FRTSHiddenMenus
{
	void Hide(UUserWidget& Screen);
	void Restore();

private:
	TMap<TWeakObjectPtr<UUserWidget>, ESlateVisibility> M_Hidden;
};
