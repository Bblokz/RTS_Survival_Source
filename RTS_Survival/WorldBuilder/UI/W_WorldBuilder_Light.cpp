// Copyright (C) Bas Blokzijl - All rights reserved.

// The light panel of UW_WorldBuilder: sections that fold for the sun, the placed lights, the clouds, the local fog and the
// background sounds.

#include "W_WorldBuilder.h"

#include "Components/TextBlock.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderStatementTexts.h"
#include "WorldBuilderControls.h"
#include "WorldBuilderPanelParts.h"

#define LOCTEXT_NAMESPACE "WorldBuilderLight"

namespace WorldBuilderLightPanelPrivate
{
	constexpr float CmPerMetre = 100.f;
	constexpr float FullCircle = 360.f;
	constexpr int32 KindsPerRow = 2;
	constexpr float SectionGap = 8.f;

	/** One number of a light as a slider; Unit is how much of the number one step of the shown value is. */
	struct FLampSlider
	{
		FText Label;
		float FWorldBuilderLampLook::* Field;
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

	FText GetLampName(const EWorldBuilderLampKind Kind)
	{
		switch (Kind)
		{
		case EWorldBuilderLampKind::Searchlight: return LOCTEXT("Searchlight", "Searchlight");
		case EWorldBuilderLampKind::CampFire: return LOCTEXT("CampFire", "Camp fire");
		case EWorldBuilderLampKind::RadixiteGlow: return LOCTEXT("RadixiteGlow", "Radixite glow");
		case EWorldBuilderLampKind::AlarmLamp: return LOCTEXT("AlarmLamp", "Red alarm lamp");
		default: return LOCTEXT("StreetLamp", "Street lamp");
		}
	}

	/** Lamp light from warm to cold, then the coloured ones. */
	TArray<FLinearColor> GetLampColors()
	{
		return {
			FLinearColor(1.f, 0.5f, 0.17f), FLinearColor(1.f, 0.72f, 0.38f), FLinearColor(1.f, 0.9f, 0.72f),
			FLinearColor(0.85f, 0.92f, 1.f), FLinearColor(0.35f, 0.55f, 1.f), FLinearColor(1.f, 0.06f, 0.03f),
			FLinearColor(1.f, 0.82f, 0.08f), FLinearColor(0.42f, 1.f, 0.3f), FLinearColor(0.1f, 0.9f, 0.8f),
			FLinearColor(0.7f, 0.25f, 1.f)
		};
	}
}

// -------------------------------------------------------------------------------------------------------- Sections

void UW_WorldBuilder::BuildLightPanel(UPanelWidget& Body)
{
	OpenSectionOfSelection();
	const FWorldBuilderDocument& Document = *M_Editor->GetDocument();
	const FText CountPattern = LOCTEXT("SectionCount", "{0}   {1} / {2}");
	if (AddLightSection(Body, EWorldBuilderLightSection::Sun, LOCTEXT("SunSection", "Sun and fog")))
	{
		AddSunSettings(Body);
	}
	if (AddLightSection(Body, EWorldBuilderLightSection::Lamps, FText::Format(CountPattern, LOCTEXT("LampSection", "Lights"),
		Document.Lamps.Num(), WorldBuilderLampLimits::MaxLamps)))
	{
		AddLampSection(Body);
	}
	if (AddLightSection(Body, EWorldBuilderLightSection::Clouds, LOCTEXT("CloudSection", "Light Function (fake clouds)")))
	{
		AddCloudSection(Body);
	}
	if (AddLightSection(Body, EWorldBuilderLightSection::Fog, FText::Format(CountPattern, LOCTEXT("FogSection", "Local fog"),
		Document.Fog.Num(), WorldBuilderFogLimits::MaxSquares)))
	{
		BuildFogPanel(Body);
	}
	if (AddLightSection(Body, EWorldBuilderLightSection::Sounds, LOCTEXT("SoundSection", "Background sounds")))
	{
		AddSoundSection(Body);
	}
}

void UW_WorldBuilder::AddSoundSection(UPanelWidget& Body)
{
	TArray<UWorldBuilderButton*> Buttons;
	for (int32 Index = 0; Index < static_cast<int32>(EWorldBuilderAmbience::Count); ++Index)
	{
		const EWorldBuilderAmbience Ambience = static_cast<EWorldBuilderAmbience>(Index);
		const bool bIsChosen = M_Editor->GetDocument()->Ambience == Ambience;
		Buttons.Add(Parts().MakeButton(WorldBuilderStatementTexts::GetAmbienceName(Ambience), bIsChosen, [this, Ambience]
		{
			M_Editor->SetAmbience(Ambience);
		}));
	}
	WorldBuilderPanelParts::AddButtonGrid(Parts(), Body, Buttons, WorldBuilderLightPanelPrivate::KindsPerRow);
}

void UW_WorldBuilder::OpenSectionOfSelection()
{
	const FWorldBuilderLamp* const Lamp = M_Editor->GetLamps().GetSelected();
	const FWorldBuilderFog* const Square = M_Editor->GetFog().GetSelected();
	const int32 Selected = Lamp ? Lamp->Key : Square ? Square->Key : INDEX_NONE;
	// Only when something else was selected: the player may fold the section of the present selection.
	if (Selected == M_LightSelection)
	{
		return;
	}
	M_LightSelection = Selected;
	if (Selected != INDEX_NONE)
	{
		M_LightSection = Lamp ? EWorldBuilderLightSection::Lamps : EWorldBuilderLightSection::Fog;
	}
}

bool UW_WorldBuilder::AddLightSection(UPanelWidget& Body, const EWorldBuilderLightSection Section, const FText& Label)
{
	const bool bIsOpen = M_LightSection == Section;
	Parts().AddSpaced(Body, *Parts().MakeDropdown(Label, [this, Section]
	{
		// What waits for a click on the map belongs to the section that closes.
		M_Editor->SetIsPlacingFog(false);
		M_LightSection = M_LightSection == Section ? EWorldBuilderLightSection::None : Section;
		bM_NeedsRefresh = true;
	}), WorldBuilderLightPanelPrivate::SectionGap);
	return bIsOpen;
}

FString UW_WorldBuilder::MakeLightKey() const
{
	const FWorldBuilderLampEditor& Lamps = M_Editor->GetLamps();
	const FWorldBuilderLamp* const Lamp = Lamps.GetSelected();
	return FString::Printf(TEXT("|%d|%d|%d%d|%d"), static_cast<int32>(M_LightSection), Lamp ? Lamp->Key : INDEX_NONE,
	                       Lamps.GetIsPlacing(), Lamps.GetIsFull(), static_cast<int32>(M_PlacedLamp));
}

FText UW_WorldBuilder::GetLightHint() const
{
	const FWorldBuilderLampEditor& Lamps = M_Editor->GetLamps();
	if (Lamps.GetIsPlacing())
	{
		return LOCTEXT("HintPlacing", "Click: place the light   Shift + click: place more   Right mouse: stop");
	}
	const FWorldBuilderLamp* const Lamp = Lamps.GetSelected();
	if (not Lamp)
	{
		return GetFogHint();
	}
	return Lamp->Look.Shape == EWorldBuilderLampShape::Spot
		       ? LOCTEXT("HintSpot", "Drag: move   Drag the ring: aim   R, < / >: rotate   Ctrl + D: copy   Del: delete")
		       : LOCTEXT("HintLamp", "Drag: move   Ctrl + D: copy   Del: delete");
}

// ------------------------------------------------------------------------------------------------------------- Sun

void UW_WorldBuilder::AddSunSettings(UPanelWidget& Body)
{
	using namespace WorldBuilderPanelParts;
	using namespace WorldBuilderLightLimits;
	const FWorldBuilderLighting Lighting = M_Editor->GetShownLighting();
	const auto Set = [this](float FWorldBuilderLighting::* Field)
	{
		return [this, Field](const float Value, const bool bIsFinal)
		{
			M_Editor->ChangeLighting([&](FWorldBuilderLighting& Changed) { Changed.*Field = Value; }, bIsFinal);
		};
	};

	Parts().AddSlider(Body, {LOCTEXT("SunDirection", "Sun direction"), 0.f, WorldBuilderLightPanelPrivate::FullCircle,
		Lighting.SunYaw, &FormatDegrees, Set(&FWorldBuilderLighting::SunYaw)});
	Parts().AddSlider(Body, {LOCTEXT("SunHeight", "Sun height"), MinHeight, MaxHeight, Lighting.SunHeight, &FormatDegrees,
		Set(&FWorldBuilderLighting::SunHeight)});
	Parts().AddSlider(Body, {LOCTEXT("SunBrightness", "Brightness"), MinBrightness, MaxBrightness, Lighting.SunBrightness,
		&FormatPercent, Set(&FWorldBuilderLighting::SunBrightness)});
	Parts().AddSlider(Body, {LOCTEXT("MapFog", "Fog"), 0.f, MaxFog, Lighting.FogDensity, &FormatPercent,
		Set(&FWorldBuilderLighting::FogDensity)});
	if (not Lighting.bIsCustom)
	{
		return;
	}
	UWorldBuilderButton* const Reset = Parts().MakeButton(LOCTEXT("ResetLight", "Reset"), false, [this]
	{
		constexpr bool bIsFinal = true;
		M_Editor->SetLighting(FWorldBuilderLighting(), bIsFinal);
	});
	Parts().AddTip(*Reset, LOCTEXT("ResetLightTip", "Back to the light of the landscape"));
	Parts().AddButtonRow(Body, {Reset});
}

// ---------------------------------------------------------------------------------------------------------- Lights

void UW_WorldBuilder::AddLampSection(UPanelWidget& Body)
{
	using namespace WorldBuilderLightPanelPrivate;
	const FWorldBuilderLampEditor& Lamps = M_Editor->GetLamps();
	TArray<UWorldBuilderButton*> Buttons;
	for (int32 Index = 0; Index < static_cast<int32>(EWorldBuilderLampKind::Count); ++Index)
	{
		const EWorldBuilderLampKind Kind = static_cast<EWorldBuilderLampKind>(Index);
		const bool bIsActive = Lamps.GetIsPlacing() && M_PlacedLamp == Kind;
		Buttons.Add(Parts().MakeButton(GetLampName(Kind), bIsActive, [this, Kind, bIsActive]
		{
			M_PlacedLamp = Kind;
			bIsActive ? M_Editor->GetLamps().StopPlacing() : M_Editor->StartPlacingLamp(Kind);
			bM_NeedsRefresh = true;
		}, not Lamps.GetIsFull()));
	}
	WorldBuilderPanelParts::AddButtonGrid(Parts(), Body, Buttons, KindsPerRow);
	if (Lamps.GetSelected())
	{
		AddLampSettings(Body);
	}
}

void UW_WorldBuilder::AddLampSettings(UPanelWidget& Body)
{
	Parts().AddHeading(Body, LOCTEXT("SelectedLamp", "Selected light"));
	Parts().AddButtonRow(Body, {
		Parts().MakePictureTextButton(LOCTEXT("CopyLamp", "Copy"), LoadIcon(TEXT("Copy")), false, [this]
		{
			M_Editor->GetLamps().DuplicateSelected();
		}),
		Parts().MakePictureTextButton(LOCTEXT("DeleteLamp", "Delete"), LoadIcon(TEXT("Delete")), false, [this]
		{
			M_Editor->GetLamps().DeleteSelected();
		})
	});
	const FWorldBuilderLampLook& Look = M_Editor->GetLamps().GetShown().Look;
	const auto MakeShape = [this, &Look](const FText& Label, const EWorldBuilderLampShape Shape)
	{
		return Parts().MakeButton(Label, Look.Shape == Shape, [this, Shape]
		{
			ChangeLamp([Shape](FWorldBuilderLamp& Lamp) { Lamp.Look.Shape = Shape; });
		});
	};
	Parts().AddButtonRow(Body, {MakeShape(LOCTEXT("ShapePoint", "All around"), EWorldBuilderLampShape::Point),
		MakeShape(LOCTEXT("ShapeSpot", "Spotlight"), EWorldBuilderLampShape::Spot)});
	const auto MakeRhythm = [this, &Look](const FText& Label, const EWorldBuilderLampRhythm Rhythm)
	{
		return Parts().MakeButton(Label, Look.Rhythm == Rhythm, [this, Rhythm]
		{
			ChangeLamp([Rhythm](FWorldBuilderLamp& Lamp) { Lamp.Look.Rhythm = Rhythm; });
		});
	};
	Parts().AddButtonRow(Body, {MakeRhythm(LOCTEXT("RhythmSteady", "Steady"), EWorldBuilderLampRhythm::Steady),
		MakeRhythm(LOCTEXT("RhythmFlicker", "Flicker"), EWorldBuilderLampRhythm::Flicker),
		MakeRhythm(LOCTEXT("RhythmPulse", "Pulse"), EWorldBuilderLampRhythm::Pulse)});
	const bool bIsOff = M_Editor->GetLamps().GetShown().bIsOffAtStart;
	AddWaitCheck(Body, LOCTEXT("LampOff", "Off at the start"), LOCTEXT("LampOffTip", "A trigger can turn it on. In the builder it stays on."),
		bIsOff, [this, bIsOff]
		{
			ChangeLamp([bIsOff](FWorldBuilderLamp& Lamp) { Lamp.bIsOffAtStart = not bIsOff; });
		});
	AddColorSwatches(Body, WorldBuilderLightPanelPrivate::GetLampColors(), Look.Color, [this](const FLinearColor& Color)
	{
		ChangeLamp([&Color](FWorldBuilderLamp& Lamp) { Lamp.Look.Color = Color; });
	});
	AddLampSliders(Body);
}

void UW_WorldBuilder::AddWaitCheck(UPanelWidget& Body, const FText& Label, const FText& Tip, const bool bIsOn, TFunction<void()> Toggle)
{
	if (M_Editor->GetDocument()->Header.Type != EWorldBuilderMapType::Skirmish)
	{
		Parts().AddCheck(Body, Label, bIsOn, MoveTemp(Toggle), Tip);
	}
}

void UW_WorldBuilder::ChangeLamp(const TFunctionRef<void(FWorldBuilderLamp&)> Change, const bool bIsFinal)
{
	M_Editor->GetLamps().ChangeShown(Change, bIsFinal);
}

void UW_WorldBuilder::AddLampSliders(UPanelWidget& Body)
{
	using namespace WorldBuilderLightPanelPrivate;
	using namespace WorldBuilderLampLimits;
	using namespace WorldBuilderPanelParts;
	using FLook = FWorldBuilderLampLook;
	const FWorldBuilderLamp& Lamp = M_Editor->GetLamps().GetShown();
	TArray<FLampSlider> Sliders = {
		{LOCTEXT("LampBrightness", "Brightness"), &FLook::Brightness, MinBrightness, MaxBrightness, 1.f, &FormatPercent},
		{LOCTEXT("LampRadius", "Reach"), &FLook::RadiusCm, MinRadiusCm / CmPerMetre, MaxRadiusCm / CmPerMetre, CmPerMetre,
			&FormatMetres},
		{LOCTEXT("LampHeight", "Height above the ground"), &FLook::HeightCm, MinHeightCm / CmPerMetre, MaxHeightCm / CmPerMetre,
			CmPerMetre, &FormatHeight}
	};
	const bool bIsSpot = Lamp.Look.Shape == EWorldBuilderLampShape::Spot;
	if (bIsSpot)
	{
		Sliders.Add({LOCTEXT("LampTilt", "Tilt"), &FLook::Tilt, MinTilt, MaxTilt, 1.f, &FormatDegrees});
		Sliders.Add({LOCTEXT("LampCone", "Cone"), &FLook::Cone, MinCone, MaxCone, 1.f, &FormatDegrees});
	}
	for (const FLampSlider& Slider : Sliders)
	{
		Parts().AddSlider(Body, {Slider.Label, Slider.Min, Slider.Max, Lamp.Look.*Slider.Field / Slider.Unit, Slider.Format,
			[this, Field = Slider.Field, Unit = Slider.Unit](const float Value, const bool bIsFinal)
			{
				ChangeLamp([&](FWorldBuilderLamp& Changed) { Changed.Look.*Field = Value * Unit; }, bIsFinal);
			}});
	}
	if (bIsSpot)
	{
		Parts().AddSlider(Body, {LOCTEXT("LampYaw", "Direction"), 0.f, FullCircle, FRotator3f::ClampAxis(Lamp.Yaw), &FormatDegrees,
			[this](const float Value, const bool bIsFinal)
			{
				ChangeLamp([Value](FWorldBuilderLamp& Changed) { Changed.Yaw = Value; }, bIsFinal);
			}});
	}
}

#undef LOCTEXT_NAMESPACE
