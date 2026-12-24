// Copyright (C) Bas Blokzijl - All rights reserved.

// The light function in the light panel of UW_WorldBuilder: which clouds throw shadows on the map, and their settings.

#include "W_WorldBuilder.h"

#include "Engine/Texture2D.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderCloudShadows.h"
#include "WorldBuilderControls.h"
#include "WorldBuilderPanelParts.h"

#define LOCTEXT_NAMESPACE "WorldBuilderClouds"

namespace WorldBuilderCloudPanelPrivate
{
	constexpr float CmPerMetre = 100.f;
	constexpr float FullCircle = 360.f;
	constexpr int32 KindsPerRow = 2;
	constexpr int32 MasksPerRow = 3;
	constexpr float MaskPictureSize = 78.f;
	constexpr int32 MaskNameLines = 1;

	FText FormatSpeed(const float Value)
	{
		FNumberFormattingOptions OneDecimal;
		OneDecimal.SetMinimumFractionalDigits(1).SetMaximumFractionalDigits(1);
		return FText::Format(LOCTEXT("Speed1", "{0} m/s"), FText::AsNumber(Value, &OneDecimal));
	}

	FText GetFunctionName(const EWorldBuilderLightFunction Kind)
	{
		switch (Kind)
		{
		case EWorldBuilderLightFunction::None: return LOCTEXT("None", "None");
		case EWorldBuilderLightFunction::Masks: return LOCTEXT("Masks", "Cloud masks");
		case EWorldBuilderLightFunction::DriftingClouds: return LOCTEXT("DriftingClouds", "Drifting clouds");
		case EWorldBuilderLightFunction::StormClouds: return LOCTEXT("StormClouds", "Storm clouds");
		case EWorldBuilderLightFunction::SmokePall: return LOCTEXT("SmokePall", "Smoke of Berlin");
		case EWorldBuilderLightFunction::Sunbreaks: return LOCTEXT("Sunbreaks", "Sunbreaks");
		case EWorldBuilderLightFunction::WideSunbreaks: return LOCTEXT("WideSunbreaks", "Wide sunbreaks");
		case EWorldBuilderLightFunction::GodRays: return LOCTEXT("GodRays", "Sun rays");
		default: return LOCTEXT("Landscape", "Of the landscape");
		}
	}

	FText GetMaskName(const EWorldBuilderCloudMask Mask)
	{
		switch (Mask)
		{
		case EWorldBuilderCloudMask::Puffy: return LOCTEXT("Puffy", "Puffy");
		case EWorldBuilderCloudMask::Patchy: return LOCTEXT("Patchy", "Patchy");
		case EWorldBuilderCloudMask::Smoky: return LOCTEXT("Smoky", "Smoky");
		case EWorldBuilderCloudMask::Wispy: return LOCTEXT("Wispy", "Wispy");
		case EWorldBuilderCloudMask::Veined: return LOCTEXT("Veined", "Veined");
		default: return LOCTEXT("Broad", "Broad");
		}
	}

	/** How a setting is shown; Unit is how much of the number one step of the shown value is. */
	struct FSettingLook
	{
		FText Label;
		float Unit;
		FText (*Format)(float);
	};

	FSettingLook GetLook(const EWorldBuilderCloudSetting Setting)
	{
		using namespace WorldBuilderPanelParts;
		switch (Setting)
		{
		case EWorldBuilderCloudSetting::Size: return {LOCTEXT("Size", "Size"), CmPerMetre, &FormatMetres};
		case EWorldBuilderCloudSetting::Strength: return {LOCTEXT("Strength", "Strength"), 1.f, &FormatPercent};
		case EWorldBuilderCloudSetting::Softness: return {LOCTEXT("Softness", "Softness"), 1.f, &FormatPercent};
		case EWorldBuilderCloudSetting::Cover: return {LOCTEXT("Cover", "Amount of clouds"), 1.f, &FormatPercent};
		case EWorldBuilderCloudSetting::Detail: return {LOCTEXT("Detail", "Detail"), 1.f, &FormatPercent};
		case EWorldBuilderCloudSetting::DetailSize: return {LOCTEXT("DetailSize", "Size of the detail"), CmPerMetre, &FormatMetres};
		case EWorldBuilderCloudSetting::Drift: return {LOCTEXT("Drift", "Drift speed"), CmPerMetre, &FormatSpeed};
		default: return {LOCTEXT("DriftYaw", "Drift direction"), 1.f, &FormatDegrees};
		}
	}
}

void UW_WorldBuilder::AddCloudSection(UPanelWidget& Body)
{
	using namespace WorldBuilderCloudPanelPrivate;
	const FWorldBuilderLightFunction& Function = M_Editor->GetDocument()->LightFunction;
	TArray<UWorldBuilderButton*> Buttons;
	for (int32 Index = 0; Index < static_cast<int32>(EWorldBuilderLightFunction::Count); ++Index)
	{
		const EWorldBuilderLightFunction Kind = static_cast<EWorldBuilderLightFunction>(Index);
		Buttons.Add(Parts().MakeButton(GetFunctionName(Kind), Function.Kind == Kind, [this, Kind]
		{
			constexpr bool bIsFinal = true;
			M_Editor->SetLightFunction(WorldBuilderLightFunctions::Make(Kind), bIsFinal);
		}));
	}
	WorldBuilderPanelParts::AddButtonGrid(Parts(), Body, Buttons, KindsPerRow);
	if (Function.Kind == EWorldBuilderLightFunction::Masks)
	{
		AddCloudMasks(Body, Function);
	}
	for (const FWorldBuilderCloudRange& Range : WorldBuilderLightFunctions::GetRanges(Function.Kind))
	{
		const FSettingLook Look = GetLook(Range.Setting);
		Parts().AddSlider(Body, {Look.Label, Range.Min / Look.Unit, Range.Max / Look.Unit, Function.Get(Range.Setting) / Look.Unit,
			Look.Format, [this, Setting = Range.Setting, Unit = Look.Unit](const float Value, const bool bIsFinal)
			{
				ChangeClouds([&](FWorldBuilderLightFunction& Changed) { Changed.Set(Setting, Value * Unit); }, bIsFinal);
			}});
	}
	for (int32 Layer = 0; Layer < Function.Layers.Num(); ++Layer)
	{
		AddCloudLayer(Body, Function.Layers[Layer], Layer);
	}
}

void UW_WorldBuilder::ChangeClouds(const TFunctionRef<void(FWorldBuilderLightFunction&)> Change, const bool bIsFinal)
{
	FWorldBuilderLightFunction Changed = M_Editor->GetDocument()->LightFunction;
	Change(Changed);
	M_Editor->SetLightFunction(Changed, bIsFinal);
}

void UW_WorldBuilder::AddCloudMasks(UPanelWidget& Body, const FWorldBuilderLightFunction& Function)
{
	using namespace WorldBuilderCloudPanelPrivate;
	Parts().AddHeading(Body, FText::Format(LOCTEXT("MaskHeading", "Masks   {0} / {1}"), Function.Layers.Num(),
	                                       WorldBuilderCloudLimits::MaxMasks));
	TArray<UWorldBuilderButton*> Tiles;
	for (int32 Index = 0; Index < static_cast<int32>(EWorldBuilderCloudMask::Count); ++Index)
	{
		const EWorldBuilderCloudMask Mask = static_cast<EWorldBuilderCloudMask>(Index);
		const bool bIsOn = Function.FindLayer(Mask) != nullptr;
		Tiles.Add(Parts().MakeTile(GetMaskName(Mask), WorldBuilderCloudShadows::LoadMask(Mask), MaskPictureSize, bIsOn, [this, Mask]
		{
			ChangeClouds([Mask](FWorldBuilderLightFunction& Changed) { WorldBuilderLightFunctions::ToggleMask(Changed, Mask); });
		}, MaskNameLines));
	}
	WorldBuilderPanelParts::AddButtonGrid(Parts(), Body, Tiles, MasksPerRow);
}

void UW_WorldBuilder::AddCloudLayer(UPanelWidget& Body, const FWorldBuilderCloudLayer& Layer, const int32 Index)
{
	using namespace WorldBuilderCloudPanelPrivate;
	using namespace WorldBuilderCloudLimits;
	const auto Add = [this, &Body, &Layer, Index](const EWorldBuilderCloudSetting Setting, float FWorldBuilderCloudLayer::* Field,
	                                              const float Min, const float Max)
	{
		const FSettingLook Look = GetLook(Setting);
		Parts().AddSlider(Body, {Look.Label, Min / Look.Unit, Max / Look.Unit, Layer.*Field / Look.Unit, Look.Format,
			[this, Index, Field, Unit = Look.Unit](const float Value, const bool bIsFinal)
			{
				ChangeClouds([&](FWorldBuilderLightFunction& Changed)
				{
					if (Changed.Layers.IsValidIndex(Index))
					{
						Changed.Layers[Index].*Field = Value * Unit;
					}
				}, bIsFinal);
			}});
	};
	Parts().AddHeading(Body, GetMaskName(Layer.Mask));
	Add(EWorldBuilderCloudSetting::Size, &FWorldBuilderCloudLayer::SizeCm, MinSizeCm, MaxSizeCm);
	Add(EWorldBuilderCloudSetting::Drift, &FWorldBuilderCloudLayer::DriftCm, 0.f, MaxDriftCm);
	Add(EWorldBuilderCloudSetting::DriftYaw, &FWorldBuilderCloudLayer::DriftYaw, 0.f, FullCircle);
}

#undef LOCTEXT_NAMESPACE
