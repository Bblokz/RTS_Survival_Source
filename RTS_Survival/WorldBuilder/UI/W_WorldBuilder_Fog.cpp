// Copyright (C) Bas Blokzijl - All rights reserved.

// The local fog in the light panel of UW_WorldBuilder.

#include "W_WorldBuilder.h"

#include "Blueprint/WidgetTree.h"
#include "Components/ButtonSlot.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "WorldBuilderControls.h"
#include "WorldBuilderPanelParts.h"

#define LOCTEXT_NAMESPACE "WorldBuilderFog"

namespace WorldBuilderFogPanelPrivate
{
	constexpr float CmPerMetre = 100.f;
	constexpr float FullCircle = 360.f;
	constexpr int32 KindsPerRow = 2;
	constexpr int32 SwatchesPerRow = 5;
	constexpr float SwatchHeight = 22.f;
	constexpr float SwatchPadding = 4.f;

	/** One number of a look as a slider; Unit is how much of the number one step of the shown value is. */
	struct FLookSlider
	{
		FText Label;
		float FWorldBuilderFogLook::* Field;
		float Min;
		float Max;
		float Unit;
		FText (*Format)(float);
	};

	FText FormatOneDecimal(const FText& Pattern, const float Value)
	{
		FNumberFormattingOptions OneDecimal;
		OneDecimal.SetMinimumFractionalDigits(1).SetMaximumFractionalDigits(1);
		return FText::Format(Pattern, FText::AsNumber(Value, &OneDecimal));
	}

	FText FormatHeight(const float Value) { return FormatOneDecimal(LOCTEXT("Height1", "{0} m"), Value); }
	FText FormatSpeed(const float Value) { return FormatOneDecimal(LOCTEXT("Speed1", "{0} m/s"), Value); }

	FText GetFogName(const EWorldBuilderFogKind Kind)
	{
		switch (Kind)
		{
		case EWorldBuilderFogKind::MorningMist: return LOCTEXT("MorningMist", "Morning mist");
		case EWorldBuilderFogKind::BlackSmoke: return LOCTEXT("BlackSmoke", "Black smoke");
		case EWorldBuilderFogKind::RadixiteHaze: return LOCTEXT("RadixiteHaze", "Radixite haze");
		case EWorldBuilderFogKind::Dust: return LOCTEXT("Dust", "Dust");
		case EWorldBuilderFogKind::ThickFog: return LOCTEXT("ThickFog", "Thick fog");
		default: return LOCTEXT("CityHaze", "City haze");
		}
	}

	/** Greys from white to soot, then the coloured ones. */
	TArray<FLinearColor> GetSwatches()
	{
		return {
			FLinearColor(0.75f, 0.78f, 0.8f), FLinearColor(0.42f, 0.45f, 0.48f), FLinearColor(0.27f, 0.26f, 0.24f),
			FLinearColor(0.12f, 0.12f, 0.12f), FLinearColor(0.055f, 0.053f, 0.05f), FLinearColor(0.34f, 0.25f, 0.16f),
			FLinearColor(0.5f, 0.2f, 0.07f), FLinearColor(0.6f, 0.52f, 0.12f), FLinearColor(0.2f, 0.62f, 0.15f),
			FLinearColor(0.16f, 0.3f, 0.6f)
		};
	}
}

FText UW_WorldBuilder::GetFogHint() const
{
	if (M_Editor->GetFog().GetIsPlacing())
	{
		return LOCTEXT("HintPlacing", "Click: place the fog   Shift + click: place more   R, < / >: rotate   Right mouse: stop");
	}
	return M_Editor->GetFog().GetSelected()
		       ? LOCTEXT("HintSelected", "Drag: move, or pull a side or corner   R, < / >: rotate   Ctrl + D: copy   Del: delete")
		       : LOCTEXT("HintFog", "Click a light or a fog square on the map: select it");
}

FString UW_WorldBuilder::MakeFogKey() const
{
	const FWorldBuilderFogEditor& Fog = M_Editor->GetFog();
	return FString::Printf(TEXT("|%d|%d%d"), Fog.GetSelected() ? Fog.GetSelected()->Key : INDEX_NONE, Fog.GetIsPlacing(),
	                       Fog.GetIsFull());
}

void UW_WorldBuilder::BuildFogPanel(UPanelWidget& Body)
{
	const FWorldBuilderFogEditor& Fog = M_Editor->GetFog();
	Parts().AddButtonRow(Body, {
		Parts().MakePictureTextButton(LOCTEXT("PlaceFog", "Place fog"), LoadIcon(TEXT("LocalFog")), Fog.GetIsPlacing(), [this]
		{
			M_Editor->SetIsPlacingFog(not M_Editor->GetFog().GetIsPlacing());
			bM_NeedsRefresh = true;
		})
	});
	if (Fog.GetIsFull())
	{
		constexpr bool bIsWarning = true;
		Parts().AddNote(Body, FText::Format(LOCTEXT("FogFull", "A map can have {0} squares of fog."),
		                                    WorldBuilderFogLimits::MaxSquares), bIsWarning);
	}
	AddFogKinds(Body);
	if (Fog.GetSelected())
	{
		AddFogSettings(Body);
	}
}

void UW_WorldBuilder::AddFogKinds(UPanelWidget& Body)
{
	using namespace WorldBuilderFogPanelPrivate;
	TArray<UWorldBuilderButton*> Buttons;
	for (int32 Index = 0; Index < static_cast<int32>(EWorldBuilderFogKind::Count); ++Index)
	{
		const EWorldBuilderFogKind Kind = static_cast<EWorldBuilderFogKind>(Index);
		const bool bIsActive = M_Editor->GetFog().GetLook() == WorldBuilderFogs::MakeLook(Kind);
		Buttons.Add(Parts().MakeButton(GetFogName(Kind), bIsActive, [this, Kind]
		{
			constexpr bool bIsFinal = true;
			M_Editor->GetFog().SetLook(WorldBuilderFogs::MakeLook(Kind), bIsFinal);
			// Without a selected square nothing on the map changes, so the panel would not notice; it is rebuilt here.
			M_PanelKey.Reset();
			bM_NeedsRefresh = true;
		}));
	}
	WorldBuilderPanelParts::AddButtonGrid(Parts(), Body, Buttons, KindsPerRow);
}

void UW_WorldBuilder::AddFogSettings(UPanelWidget& Body)
{
	using namespace WorldBuilderFogPanelPrivate;
	const FWorldBuilderFog Square = *M_Editor->GetFog().GetSelected();
	Parts().AddHeading(Body, LOCTEXT("SelectedFog", "Selected fog"));
	Parts().AddButtonRow(Body, {
		Parts().MakePictureTextButton(LOCTEXT("CopyFog", "Copy"), LoadIcon(TEXT("Copy")), false, [this]
		{
			M_Editor->GetFog().DuplicateSelected();
		}),
		Parts().MakePictureTextButton(LOCTEXT("DeleteFog", "Delete"), LoadIcon(TEXT("Delete")), false, [this]
		{
			M_Editor->GetFog().DeleteSelected();
		})
	});
	const bool bIsHidden = Square.bIsHiddenAtStart;
	AddWaitCheck(Body, LOCTEXT("FogHidden", "Hidden at the start"),
		LOCTEXT("FogHiddenTip", "A trigger can show it. In the builder it stays visible."), bIsHidden, [this, bIsHidden]
		{
			constexpr bool bIsFinal = true;
			M_Editor->GetFog().ChangeSelected([bIsHidden](FWorldBuilderFog& Fog) { Fog.bIsHiddenAtStart = not bIsHidden; }, bIsFinal);
		});
	AddFogColors(Body);
	AddFogLook(Body);
	constexpr float MinSize = WorldBuilderFogLimits::MinSizeCm / CmPerMetre;
	constexpr float MaxSize = WorldBuilderFogLimits::MaxSizeCm / CmPerMetre;
	const auto AddSize = [&](const FText& Label, const int32 Side)
	{
		Parts().AddSlider(Body, {Label, MinSize, MaxSize, static_cast<float>(Square.SizeCm[Side]) / CmPerMetre,
			&WorldBuilderPanelParts::FormatMetres,
			[this, Side](const float Value, const bool bIsFinal)
			{
				M_Editor->GetFog().ChangeSelected([&](FWorldBuilderFog& Fog) { Fog.SizeCm[Side] = Value * CmPerMetre; }, bIsFinal);
			}});
	};
	AddSize(LOCTEXT("Length", "Length"), 0);
	AddSize(LOCTEXT("Width", "Width"), 1);
	Parts().AddSlider(Body, {LOCTEXT("Turn", "Direction"), 0.f, FullCircle, FRotator3f::ClampAxis(Square.Yaw),
		&WorldBuilderPanelParts::FormatDegrees,
		[this](const float Value, const bool bIsFinal)
		{
			M_Editor->GetFog().ChangeSelected([Value](FWorldBuilderFog& Fog) { Fog.Yaw = Value; }, bIsFinal);
		}});
}

void UW_WorldBuilder::AddFogColors(UPanelWidget& Body)
{
	AddColorSwatches(Body, WorldBuilderFogPanelPrivate::GetSwatches(), M_Editor->GetFog().GetLook().Color,
	                 [this](const FLinearColor& Color)
	                 {
		                 FWorldBuilderFogLook Look = M_Editor->GetFog().GetLook();
		                 Look.Color = Color;
		                 constexpr bool bIsFinal = true;
		                 M_Editor->GetFog().SetLook(Look, bIsFinal);
	                 });
}

void UW_WorldBuilder::AddColorSwatches(UPanelWidget& Body, const TArray<FLinearColor>& Colors, const FLinearColor& Chosen,
                                       TFunction<void(const FLinearColor&)> Choose)
{
	using namespace WorldBuilderFogPanelPrivate;
	TArray<UWorldBuilderButton*> Buttons;
	for (const FLinearColor& Color : Colors)
	{
		UWorldBuilderPictureButton* const Button = WidgetTree->ConstructWidget<UWorldBuilderPictureButton>();
		constexpr bool bHasFrame = true;
		constexpr bool bCanClick = true;
		Button->InitLook(bHasFrame);
		Button->ShowState(Chosen.Equals(Color), bCanClick);
		UWidget* const Swatch = Parts().Steel().MakeImage(RTSSteel::RoundedBrush(Color, RTSSteel::PlainRim));
		UWidget* const Sized = Parts().MakeSized(*Swatch, 0.f, SwatchHeight);
		Button->SetContent(Sized);
		if (UButtonSlot* const SwatchSlot = Cast<UButtonSlot>(Sized->Slot))
		{
			SwatchSlot->SetPadding(FMargin(SwatchPadding));
			SwatchSlot->SetHorizontalAlignment(HAlign_Fill);
		}
		Button->InitAction([Choose, Color] { Choose(Color); });
		Buttons.Add(Button);
	}
	WorldBuilderPanelParts::AddButtonGrid(Parts(), Body, Buttons, SwatchesPerRow);
}

void UW_WorldBuilder::AddFogLook(UPanelWidget& Body)
{
	using namespace WorldBuilderFogPanelPrivate;
	using namespace WorldBuilderFogLimits;
	using FLook = FWorldBuilderFogLook;
	const FLookSlider Sliders[] = {
		{LOCTEXT("Density", "Density"), &FLook::Density, 0.f, 1.f, 1.f, &WorldBuilderPanelParts::FormatPercent},
		{LOCTEXT("Gaps", "Gaps"), &FLook::Gaps, 0.f, 1.f, 1.f, &WorldBuilderPanelParts::FormatPercent},
		{LOCTEXT("CloudSize", "Size of the clouds"), &FLook::CloudSizeCm, MinCloudSizeCm / CmPerMetre,
			MaxCloudSizeCm / CmPerMetre, CmPerMetre, &WorldBuilderPanelParts::FormatMetres},
		{LOCTEXT("SoftEdge", "Soft edge"), &FLook::SoftEdge, 0.f, 1.f, 1.f, &WorldBuilderPanelParts::FormatPercent},
		{LOCTEXT("Height", "Height above the ground"), &FLook::HeightCm, MinHeightCm / CmPerMetre, MaxHeightCm / CmPerMetre,
			CmPerMetre, &FormatHeight},
		{LOCTEXT("Brightness", "Brightness"), &FLook::Brightness, MinBrightness, MaxBrightness, 1.f,
			&WorldBuilderPanelParts::FormatPercent},
		{LOCTEXT("Glow", "Glow"), &FLook::Glow, 0.f, 1.f, 1.f, &WorldBuilderPanelParts::FormatPercent},
		{LOCTEXT("Drift", "Wind"), &FLook::DriftCm, 0.f, MaxDriftCm / CmPerMetre, CmPerMetre, &FormatSpeed},
		{LOCTEXT("DriftYaw", "Wind direction"), &FLook::DriftYaw, 0.f, FullCircle, 1.f, &WorldBuilderPanelParts::FormatDegrees}
	};
	for (const FLookSlider& Slider : Sliders)
	{
		const float Shown = M_Editor->GetFog().GetLook().*Slider.Field / Slider.Unit;
		Parts().AddSlider(Body, {Slider.Label, Slider.Min, Slider.Max, Shown, Slider.Format,
			[this, Field = Slider.Field, Unit = Slider.Unit](const float Value, const bool bIsFinal)
			{
				FWorldBuilderFogLook Look = M_Editor->GetFog().GetLook();
				Look.*Field = Value * Unit;
				M_Editor->GetFog().SetLook(Look, bIsFinal);
			}});
	}
}

#undef LOCTEXT_NAMESPACE
