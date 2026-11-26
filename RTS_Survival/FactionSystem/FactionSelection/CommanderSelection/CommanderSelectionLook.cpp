// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CommanderSelectionLook.h"

#include "Engine/Texture2D.h"

// The art is baked by Source/Tools/CommanderSelectionUI/make_commander_ui_art.py; the draw sizes below are its UI sizes
// and must stay in step with it. Image brushes are baked at 2 texels per UI unit. Box brushes are baked at 1: Slate draws
// a box brush's slices at the texture's own pixel size, whatever ImageSize says.
namespace CommanderSelectionLookPrivate
{
	const TCHAR* const ArtFolder = TEXT("/Game/RTS_Survival/Textures/GameUI/CommanderSelection/");

	const FVector2D TitlePlateSize(500.f, 76.f);
	const FVector2D NamePlateSize(500.f, 60.f);
	const FVector2D DescriptionWellSize(580.f, 70.f);
	const FMargin DescriptionWellSlice(14.f);
	const FVector2D CommanderPanelSize(392.f, 848.f);
	const FVector2D KitPanelSize(480.f, 848.f);
	const FVector2D PortraitFrameSize(468.f, 576.f);
	const FVector2D PortraitShadeSize(432.f, 540.f);
	const FVector2D ThumbFrameSize(16.f, 16.f);
	const FMargin ThumbFrameSlice(2.f);
	const FVector2D LampSize(26.f, 26.f);
	const FVector2D ButtonSize(256.f, 52.f);
	// The ends hold the rim lamps, so they never stretch.
	const FMargin ButtonSlice(24.f, 14.f, 24.f, 14.f);
	const FVector2D EntrySize(328.f, 55.f);
	const FVector2D AbilityRowSize(404.f, 100.f);
	// Wider than the cream hover outline, so the outline keeps its width when the row grows.
	const FMargin AbilityRowSlice(14.f);
	const FVector2D TierTagSize(54.f, 24.f);
	constexpr int32 PlateVariantCount = 4;
	constexpr int32 TierTagCount = 5;

	const FLinearColor MissingArtTint(0.05f, 0.055f, 0.06f, 0.95f);
	const FLinearColor ScrollTrackColor = FLinearColor(FColor(11, 12, 13));
	const FLinearColor ScrollThumbColor = FLinearColor(FColor(110, 113, 108));
	const FLinearColor ScrollThumbHoveredColor = FLinearColor(FColor(154, 156, 150));
	constexpr float ScrollBarThickness = 6.f;

	UTexture2D* LoadArt(const FString& Name, TArray<FString>& OutMissingTextures)
	{
		const FString Path = FString(ArtFolder) + Name + TEXT(".") + Name;
		UTexture2D* const Texture = TSoftObjectPtr<UTexture2D>(FSoftObjectPath(Path)).LoadSynchronous();
		if (not IsValid(Texture))
		{
			OutMissingTextures.Add(Path);
		}
		return Texture;
	}

	FSlateBrush MakeFlatBrush(const FLinearColor& Color, const float Thickness)
	{
		FSlateBrush Brush;
		Brush.DrawAs = ESlateBrushDrawType::Image;
		Brush.TintColor = FSlateColor(Color);
		Brush.ImageSize = FVector2D(Thickness, Thickness);
		return Brush;
	}
}

void FCommanderSelectionLook::Build(TArray<FString>& OutMissingTextures)
{
	using namespace CommanderSelectionLookPrivate;
	M_FallbackBrush = MakeImageBrush(nullptr, FVector2D::ZeroVector);
	M_FallbackButtonStyle = MakeButtonStyle(M_FallbackBrush, M_FallbackBrush, M_FallbackBrush);
	Build_Panels(OutMissingTextures);
	Build_Buttons(OutMissingTextures);
	Build_Rows(OutMissingTextures);
	Build_TierTagsAndScrollBar(OutMissingTextures);
}

void FCommanderSelectionLook::Build_Panels(TArray<FString>& OutMissingTextures)
{
	using namespace CommanderSelectionLookPrivate;
	TitlePlate = MakeImageBrush(LoadArt(TEXT("T_CmdSel_TitlePlate"), OutMissingTextures), TitlePlateSize);
	NamePlate = MakeImageBrush(LoadArt(TEXT("T_CmdSel_NamePlate"), OutMissingTextures), NamePlateSize);
	DescriptionWell = MakeBoxBrush(LoadArt(TEXT("T_CmdSel_DescriptionWell"), OutMissingTextures), DescriptionWellSize,
	                               DescriptionWellSlice);
	CommanderPanel = MakeImageBrush(LoadArt(TEXT("T_CmdSel_SidePanel_Left"), OutMissingTextures), CommanderPanelSize);
	KitPanel = MakeImageBrush(LoadArt(TEXT("T_CmdSel_SidePanel_Right"), OutMissingTextures), KitPanelSize);
	PortraitFrame = MakeImageBrush(LoadArt(TEXT("T_CmdSel_PortraitFrame"), OutMissingTextures), PortraitFrameSize);
	PortraitShade = MakeImageBrush(LoadArt(TEXT("T_CmdSel_PortraitShade"), OutMissingTextures), PortraitShadeSize);
	ThumbFrame = MakeBoxBrush(LoadArt(TEXT("T_CmdSel_ThumbFrame"), OutMissingTextures), ThumbFrameSize, ThumbFrameSlice);
	Lamp = MakeImageBrush(LoadArt(TEXT("T_CmdSel_Lamp"), OutMissingTextures), LampSize);
}

void FCommanderSelectionLook::Build_Buttons(TArray<FString>& OutMissingTextures)
{
	using namespace CommanderSelectionLookPrivate;
	const auto MakeButton = [&OutMissingTextures](const TCHAR* Prefix)
	{
		const auto LoadState = [&OutMissingTextures, Prefix](const TCHAR* State)
		{
			return MakeBoxBrush(LoadArt(FString::Printf(TEXT("%s_%s"), Prefix, State), OutMissingTextures), ButtonSize,
			                    ButtonSlice);
		};
		return MakeButtonStyle(LoadState(TEXT("n")), LoadState(TEXT("h")), LoadState(TEXT("p")));
	};
	BackButton = MakeButton(TEXT("T_CmdSel_Button"));
	ConfirmButton = MakeButton(TEXT("T_CmdSel_ButtonLit"));
}

void FCommanderSelectionLook::Build_Rows(TArray<FString>& OutMissingTextures)
{
	using namespace CommanderSelectionLookPrivate;
	const FSlateBrush EntryHovered = MakeImageBrush(LoadArt(TEXT("T_CmdSel_Entry_h"), OutMissingTextures), EntrySize);
	const FSlateBrush EntrySelectedBrush = MakeImageBrush(LoadArt(TEXT("T_CmdSel_Entry_s"), OutMissingTextures),
	                                                      EntrySize);
	EntrySelected = MakeButtonStyle(EntrySelectedBrush, EntrySelectedBrush, EntrySelectedBrush);
	const FSlateBrush RowHovered = MakeBoxBrush(LoadArt(TEXT("T_CmdSel_AbilityRow_h"), OutMissingTextures),
	                                            AbilityRowSize, AbilityRowSlice);
	const FSlateBrush RowPressed = MakeBoxBrush(LoadArt(TEXT("T_CmdSel_AbilityRow_p"), OutMissingTextures),
	                                            AbilityRowSize, AbilityRowSlice);
	M_EntryStyles.Reset();
	M_AbilityRowStyles.Reset();
	for (int32 Variant = 0; Variant < PlateVariantCount; ++Variant)
	{
		const FSlateBrush EntryNormal = MakeImageBrush(
			LoadArt(FString::Printf(TEXT("T_CmdSel_Entry_n%d"), Variant), OutMissingTextures), EntrySize);
		M_EntryStyles.Add(MakeButtonStyle(EntryNormal, EntryHovered, EntryHovered));
		const FSlateBrush RowNormal = MakeBoxBrush(
			LoadArt(FString::Printf(TEXT("T_CmdSel_AbilityRow_n%d"), Variant), OutMissingTextures), AbilityRowSize,
			AbilityRowSlice);
		M_AbilityRowStyles.Add(MakeButtonStyle(RowNormal, RowHovered, RowPressed));
	}
}

void FCommanderSelectionLook::Build_TierTagsAndScrollBar(TArray<FString>& OutMissingTextures)
{
	using namespace CommanderSelectionLookPrivate;
	M_TierTags.Reset();
	for (int32 TagIndex = 0; TagIndex < TierTagCount; ++TagIndex)
	{
		M_TierTags.Add(MakeImageBrush(LoadArt(FString::Printf(TEXT("T_CmdSel_TierTag_%d"), TagIndex),
		                                      OutMissingTextures), TierTagSize));
	}
	ScrollBar = FScrollBarStyle();
	const FSlateBrush Track = MakeFlatBrush(ScrollTrackColor, ScrollBarThickness);
	const FSlateBrush Thumb = MakeFlatBrush(ScrollThumbColor, ScrollBarThickness);
	const FSlateBrush ThumbHovered = MakeFlatBrush(ScrollThumbHoveredColor, ScrollBarThickness);
	ScrollBar.SetVerticalBackgroundImage(Track);
	ScrollBar.SetHorizontalBackgroundImage(Track);
	ScrollBar.SetVerticalTopSlotImage(Track);
	ScrollBar.SetVerticalBottomSlotImage(Track);
	ScrollBar.SetNormalThumbImage(Thumb);
	ScrollBar.SetHoveredThumbImage(ThumbHovered);
	ScrollBar.SetDraggedThumbImage(ThumbHovered);
	ScrollBar.SetThickness(ScrollBarThickness);
}

const FButtonStyle& FCommanderSelectionLook::GetEntryStyle(const int32 EntryIndex) const
{
	if (M_EntryStyles.IsEmpty())
	{
		return M_FallbackButtonStyle;
	}
	return M_EntryStyles[FMath::Abs(EntryIndex) % M_EntryStyles.Num()];
}

FButtonStyle FCommanderSelectionLook::GetAbilityRowStyle(const int32 SlotIndex, const bool bCanPreview) const
{
	if (M_AbilityRowStyles.IsEmpty())
	{
		return M_FallbackButtonStyle;
	}
	FButtonStyle RowStyle = M_AbilityRowStyles[FMath::Abs(SlotIndex) % M_AbilityRowStyles.Num()];
	if (not bCanPreview)
	{
		// Nothing to click: the row keeps its plain plate.
		RowStyle.SetHovered(RowStyle.Normal);
		RowStyle.SetPressed(RowStyle.Normal);
	}
	return RowStyle;
}

const FSlateBrush& FCommanderSelectionLook::GetTierTag(const EGlobalAbilityTier Tier, const bool bHasTemplate) const
{
	int32 TagIndex = 0;
	if (bHasTemplate)
	{
		switch (Tier)
		{
		case EGlobalAbilityTier::TierI:
			TagIndex = 1;
			break;
		case EGlobalAbilityTier::TierII:
			TagIndex = 2;
			break;
		case EGlobalAbilityTier::TierIII:
			TagIndex = 3;
			break;
		case EGlobalAbilityTier::TierIV:
			TagIndex = 4;
			break;
		default:
			break;
		}
	}
	return M_TierTags.IsValidIndex(TagIndex) ? M_TierTags[TagIndex] : M_FallbackBrush;
}

FSlateBrush FCommanderSelectionLook::MakeImageBrush(UTexture2D* Texture, const FVector2D& DrawSize)
{
	FSlateBrush Brush;
	Brush.DrawAs = ESlateBrushDrawType::Image;
	Brush.ImageSize = DrawSize;
	if (not IsValid(Texture))
	{
		Brush.TintColor = FSlateColor(CommanderSelectionLookPrivate::MissingArtTint);
		return Brush;
	}
	Brush.SetResourceObject(Texture);
	return Brush;
}

FSlateBrush FCommanderSelectionLook::MakeBoxBrush(UTexture2D* Texture, const FVector2D& DrawSize,
                                                  const FMargin& SliceUnits)
{
	FSlateBrush Brush = MakeImageBrush(Texture, DrawSize);
	if (not IsValid(Texture))
	{
		return Brush;
	}
	// Box margins are fractions of the image: the slices keep their UI size whatever the texel density.
	Brush.DrawAs = ESlateBrushDrawType::Box;
	Brush.Margin = FMargin(SliceUnits.Left / DrawSize.X, SliceUnits.Top / DrawSize.Y,
	                       SliceUnits.Right / DrawSize.X, SliceUnits.Bottom / DrawSize.Y);
	return Brush;
}

FButtonStyle FCommanderSelectionLook::MakeButtonStyle(const FSlateBrush& Normal, const FSlateBrush& Hovered,
                                                      const FSlateBrush& Pressed)
{
	FButtonStyle Style;
	Style.SetNormal(Normal);
	Style.SetHovered(Hovered);
	Style.SetPressed(Pressed);
	Style.SetDisabled(Normal);
	Style.SetNormalPadding(FMargin(0.f));
	Style.SetPressedPadding(FMargin(0.f));
	return Style;
}
