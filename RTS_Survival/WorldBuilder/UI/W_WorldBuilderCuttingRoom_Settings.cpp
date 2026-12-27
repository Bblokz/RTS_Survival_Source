// Copyright (C) Bas Blokzijl - All rights reserved.

// The settings at the right of the cutting room, below the map: those of the shot, piece or flag that is chosen, or of the film.

#include "W_WorldBuilderCuttingRoom.h"

#include "Blueprint/WidgetTree.h"
#include "Components/HorizontalBox.h"
#include "Components/ScrollBox.h"
#include "Components/TextBlock.h"
#include "Framework/Application/SlateApplication.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderSoundList.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderFilmList.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderController.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderTitleText.h"
#include "RTS_Survival/WorldBuilder/Sounds/WorldBuilderSoundFinder.h"
#include "W_WorldBuilder.h"
#include "WorldBuilderControls.h"
#include "WorldBuilderPanelParts.h"
#include "WorldBuilderTimeline.h"

#define LOCTEXT_NAMESPACE "WorldBuilderCuttingRoomSettings"

namespace WorldBuilderCuttingRoomSettingsPrivate
{
	constexpr float FieldGap = 6.f;
	constexpr float CmPerMetre = 100.f;
	constexpr float SecondsStep = 0.1f;
	constexpr float ShareStep = 0.05f;
	constexpr float WholeStep = 1.f;
	// The slider ends here; longer pieces are pulled on the timeline.
	constexpr float LongestSlider = 30.f;
	constexpr float TextHeight = 78.f;
	constexpr float WholeTurn = 360.f;

	FText GetSeconds(const float Value)
	{
		return WorldBuilderFilmList::GetSecondsText(FMath::GridSnap(Value, SecondsStep));
	}

	/** @return The numbers of a view as they look in the settings. */
	FString GetViewKey(const FWorldBuilderView& View)
	{
		return FString::Printf(TEXT("%.1f %.1f %.0f"), View.Yaw, View.Pitch, View.DistanceCm);
	}

	FString GetClipKey(const FWorldBuilderFilmClip& Clip)
	{
		return FString::Printf(TEXT("%d %.2f %.2f %.2f %s %.2f %d %d %d %d %.0f %.0f %.2f %.2f "), static_cast<int32>(Clip.Track), Clip.Seconds,
		                       Clip.FadeIn, Clip.FadeOut, *Clip.SoundId, Clip.Volume, static_cast<int32>(Clip.Preset),
		                       static_cast<int32>(Clip.Effect), static_cast<int32>(Clip.ExplosionSize), static_cast<int32>(Clip.FireSize),
		                       Clip.SunYaw, Clip.SunHeight, Clip.SunBrightness, Clip.FogDensity) + Clip.Text + TEXT("|") + Clip.SecondText;
	}

	FString GetSoundNameKey(const FWorldBuilderFilmClip& Clip, const TArray<FWorldBuilderOwnSound>& OwnSounds)
	{
		const TOptional<FWorldBuilderFoundSound> Sound = WorldBuilderSoundFinder::Find(Clip.SoundId, nullptr, OwnSounds);
		return Sound ? Sound->Own->Name : FString();
	}
}

FString UW_WorldBuilderCuttingRoom::MakeSettingsKey() const
{
	using namespace WorldBuilderCuttingRoomSettingsPrivate;
	if (const FWorldBuilderOwnSound* const Sound = GetSelectedOwnSound())
	{
		const int32 Uses = WorldBuilderOwnSounds::CountUses(Mission(), Sound->Id);
		return FString::Printf(TEXT("%s %d %.3f %d %s"), *Sound->Id, static_cast<int32>(Sound->Track), Sound->Volume, Uses, *Sound->Name);
	}
	const FWorldBuilderFilmItem& Item = Film().GetSelected();
	FString Key = FString::Printf(TEXT("%d %d %d %d "), Film().GetFilm(), static_cast<int32>(Item.Kind), Item.Index,
		M_Builder->GetHasTriggerReturn());
	switch (Item.Kind)
	{
	case EWorldBuilderFilmItem::Shot:
		{
			const FWorldBuilderShot& Shot = Mission().Shots[Item.Index];
			return Key + FString::Printf(TEXT("%.2f %.2f %d "), Shot.Seconds, Shot.BlendSeconds, bM_EditsEnd) + GetViewKey(WorldBuilderShots::GetStartView(Shot)) + TEXT(" ")
				+ GetViewKey(WorldBuilderShots::GetEndView(Shot)) + Shot.Caption;
		}
	case EWorldBuilderFilmItem::Clip:
		{
			const FWorldBuilderFilmClip& Clip = Mission().FilmClips[Item.Index];
			return Key + GetClipKey(Clip) + TEXT("|") + GetSoundNameKey(Clip, Mission().OwnSounds);
		}
	case EWorldBuilderFilmItem::Marker:
		return Key + FString::FromInt(static_cast<int32>(Mission().FilmMarkers[Item.Index].Color)) + Mission().FilmMarkers[Item.Index].Note;
	default:
		return Key + FString::FromInt(M_Editor->GetHistory().GetRevision());
	}
}

bool UW_WorldBuilderCuttingRoom::GetIsUsingSettings() const
{
	const FSlateApplication& Slate = FSlateApplication::Get();
	const bool bIsPressed = Slate.GetPressedMouseButtons().Contains(EKeys::LeftMouseButton)
		&& M_Widgets.Settings->GetCachedGeometry().IsUnderLocation(Slate.GetCursorPos());
	return bIsPressed || (M_Widgets.Settings->HasFocusedDescendants() && M_Builder->GetIsTyping());
}

void UW_WorldBuilderCuttingRoom::RefreshSettings()
{
	if (not WorldBuilderFilmTimeline::GetIsValid(Mission(), Film().GetSelected()))
	{
		Film().CheckSelection();
	}
	const FString Key = MakeSettingsKey();
	if (Key.Equals(M_SettingsKey, ESearchCase::CaseSensitive))
	{
		return;
	}
	// The same piece with other values: what the player holds or types in stays. Another piece always gets its own settings.
	const FWorldBuilderFilmItem Item = Film().GetSelected();
	const FWorldBuilderOwnSound* const OwnSound = GetSelectedOwnSound();
	const FString SoundId = OwnSound ? OwnSound->Id : FString();
	const bool bIsSame = Item == M_SettingsItem && M_SettingsSoundId.Equals(SoundId, ESearchCase::CaseSensitive);
	if (bIsSame && GetIsUsingSettings())
	{
		return;
	}
	const float Scroll = bIsSame ? M_Widgets.Settings->GetScrollOffset() : 0.f;
	M_SettingsKey = Key;
	M_SettingsItem = Item;
	M_SettingsSoundId = SoundId;
	M_Widgets.Settings->ClearChildren();
	M_Widgets.TitleText = nullptr;
	M_Widgets.SettingsNote->SetText(FText());
	UPanelWidget& Body = *M_Widgets.Settings;
	M_Builder->AddTriggerReturn(Body);
	if (Item.Kind == EWorldBuilderFilmItem::Shot)
	{
		BuildShotSettings(Body, Mission().Shots[Item.Index]);
	}
	else if (const FWorldBuilderFilmMarker* const Marker = Film().GetMarker())
	{
		BuildMarkerSettings(Body, *Marker);
	}
	else if (const FWorldBuilderFilmClip* const Clip = Film().GetClip())
	{
		BuildClipSettings(Body, *Clip);
	}
	else if (OwnSound)
	{
		BuildOwnSoundSettings(Body, *OwnSound);
	}
	else
	{
		BuildFilmSettings(Body);
	}
	M_Widgets.Settings->SetScrollOffset(Scroll);
}

void UW_WorldBuilderCuttingRoom::BuildClipSettings(UPanelWidget& Body, const FWorldBuilderFilmClip& Clip)
{
	M_Widgets.SettingsNote->SetText(WorldBuilderFilmLibrary::GetTrackName(Clip.Track));
	if (Clip.Track == EWorldBuilderFilmTrack::Title)
	{
		BuildTitleSettings(Body, Clip);
		return;
	}
	if (Clip.Track == EWorldBuilderFilmTrack::World)
	{
		BuildEffectSettings(Body, Clip);
		return;
	}
	BuildSoundSettings(Body, Clip);
}

void UW_WorldBuilderCuttingRoom::BuildFilmSettings(UPanelWidget& Body)
{
	const bool bIsEmpty = Film().GetFilmSeconds() <= 0.f;
	Parts().AddButtonRow(Body, {Parts().MakeButton(LOCTEXT("AddShot", "Add a shot from this view"), bIsEmpty,
	                                               [this] { RunNextTick([this] { AddShotFromView(); }); })});
	if (Film().GetFilm() != WorldBuilderFilmList::Intro)
	{
		M_Builder->AddTriggerUsers(Body, EWorldBuilderField::Film, Film().GetFilm());
	}
}

// ------------------------------------------------------------------------------------------------------------ Shots

void UW_WorldBuilderCuttingRoom::BuildShotSettings(UPanelWidget& Body, const FWorldBuilderShot& Shot)
{
	using namespace WorldBuilderCuttingRoomSettingsPrivate;
	const int32 Number = WorldBuilderShots::GetNumberInFilm(Mission().Shots, Film().GetSelected().Index);
	M_Widgets.SettingsNote->SetText(FText::Format(LOCTEXT("ShotNumber", "Shot {0}"), Number));
	AddShotViewSettings(Body, bM_EditsEnd ? WorldBuilderShots::GetEndView(Shot) : WorldBuilderShots::GetStartView(Shot));
	const auto AddSeconds = [this, &Body](const FText& Label, const FVector2f& Range, float FWorldBuilderShot::* const Value, const float Now)
	{
		Parts().AddSlider(Body, {Label, Range.X, Range.Y, Now, &GetSeconds, [this, Value, Label](const float Seconds, const bool bIsFinal)
		{
			Film().EditShot(Label, [Value, Seconds](FWorldBuilderShot& Changed)
			{
				Changed.*Value = FMath::GridSnap(Seconds, SecondsStep);
			}, bIsFinal);
		}});
	};
	AddSeconds(LOCTEXT("Length", "Length"), {WorldBuilderShotLimits::MinSeconds, FMath::Max(LongestSlider, Shot.Seconds)},
	           &FWorldBuilderShot::Seconds,
	           Shot.Seconds);
	if (Number > 1)
	{
		AddSeconds(LOCTEXT("ComeOver", "Move over from the shot before"), {0.f, WorldBuilderShotLimits::MaxBlendSeconds},
		           &FWorldBuilderShot::BlendSeconds, Shot.BlendSeconds);
	}
	UWorldBuilderField* const Caption = Parts().MakeField(FText::FromString(Shot.Caption));
	Caption->SetHintText(LOCTEXT("CaptionHint", "Caption"));
	Caption->InitAction(WorldBuilderShotLimits::MaxCaptionLength, [this](const FText& Text)
	{
		constexpr bool bIsFinal = false;
		Film().EditShot(LOCTEXT("EditCaption", "Caption of the shot"), [&Text](FWorldBuilderShot& Changed)
		{
			Changed.Caption = Text.ToString();
		}, bIsFinal);
	}, [this] { M_Editor->GetMission().FinishEdit(); });
	Parts().AddSpaced(Body, *Caption, FieldGap);
}

void UW_WorldBuilderCuttingRoom::AddShotViewSettings(UPanelWidget& Body, const FWorldBuilderView& View)
{
	using namespace WorldBuilderCuttingRoomSettingsPrivate;
	const auto Choose = [this](const bool bForEnd)
	{
		RunNextTick([this, bForEnd]
		{
			bM_EditsEnd = bForEnd;
			if (const FWorldBuilderShot* const Shot = M_Editor->GetMission().GetShot())
			{
				ShowView(bForEnd ? WorldBuilderShots::GetEndView(*Shot) : WorldBuilderShots::GetStartView(*Shot));
			}
		});
	};
	Parts().AddButtonRow(Body, {
		Parts().MakeButton(LOCTEXT("Start", "Start"), not bM_EditsEnd, [Choose] { Choose(false); }),
		Parts().MakeButton(LOCTEXT("End", "End"), bM_EditsEnd, [Choose] { Choose(true); })
	});
	UWorldBuilderButton* const Take = Parts().MakeButton(
		bM_EditsEnd ? LOCTEXT("EndHere", "End with this view") : LOCTEXT("StartHere", "Start with this view"),
	                                                     false, [this] { RunNextTick([this] { TakeView(bM_EditsEnd); }); });
	Parts().AddTip(*Take, LOCTEXT("TakeTip", "Move the camera in the picture first. Keys: [ for the start and ] for the end"));
	Parts().AddButtonRow(Body, {Take});
	Parts().AddSlider(Body, {LOCTEXT("Direction", "Direction"), 0.f, WholeTurn, FRotator3f::ClampAxis(View.Yaw),
		&WorldBuilderPanelParts::FormatDegrees,
		[this](const float Value, const bool bIsFinal)
		{
			EditView([Value](FWorldBuilderView& Changed) { Changed.Yaw = FRotator::NormalizeAxis(FMath::RoundToFloat(Value)); }, bIsFinal);
		}});
	Parts().AddSlider(Body, {LOCTEXT("Distance", "Distance"), WorldBuilderShotLimits::MinDistanceCm / CmPerMetre,
		WorldBuilderShotLimits::MaxDistanceCm / CmPerMetre, View.DistanceCm / CmPerMetre, &WorldBuilderPanelParts::FormatMetres,
		[this](const float Value, const bool bIsFinal)
		{
			EditView([Value](FWorldBuilderView& Changed) { Changed.DistanceCm = FMath::RoundToFloat(Value) * CmPerMetre; }, bIsFinal);
		}});
	Parts().AddSlider(Body, {LOCTEXT("Tilt", "Tilt"), -WorldBuilderShotLimits::MaxPitch, -WorldBuilderShotLimits::MinPitch, -View.Pitch,
		&WorldBuilderPanelParts::FormatDegrees, [this](const float Value, const bool bIsFinal)
		{
			EditView([Value](FWorldBuilderView& Changed) { Changed.Pitch = -FMath::RoundToFloat(Value); }, bIsFinal);
		}});
}

void UW_WorldBuilderCuttingRoom::EditView(const TFunctionRef<void(FWorldBuilderView&)> Change, const bool bIsFinal)
{
	const bool bForEnd = bM_EditsEnd;
	Film().EditShot(LOCTEXT("EditView", "View of the shot"), [&Change, bForEnd](FWorldBuilderShot& Shot)
	{
		WorldBuilderShots::MakeWhole(Shot);
		Change(bForEnd ? Shot.To : Shot.From);
	}, bIsFinal);
	if (const FWorldBuilderShot* const Shot = M_Editor->GetMission().GetShot())
	{
		ShowView(bForEnd ? Shot->To : Shot->From);
	}
}

void UW_WorldBuilderCuttingRoom::TakeView(const bool bForEnd)
{
	if (not M_Editor->GetMission().GetShot())
	{
		return;
	}
	bM_EditsEnd = bForEnd;
	const FWorldBuilderView Seen = M_Controller->GetCameraView();
	constexpr bool bIsFinal = true;
	EditView([&Seen](FWorldBuilderView& View) { View = Seen.GetClamped(); }, bIsFinal);
	// Says so when a match cannot show this view.
	ShowView(Seen);
}

// ----------------------------------------------------------------------------------------------------------- Pieces

void UW_WorldBuilderCuttingRoom::ShowClip()
{
	const FWorldBuilderFilmClip* const Clip = Film().GetClip();
	if (not Clip)
	{
		return;
	}
	const float Playhead = Film().GetPlayhead();
	const bool bIsSeen = Playhead > Clip->Start && Playhead < Clip->GetEnd();
	StopPlaying();
	FollowFilm();
	if (not bIsSeen)
	{
		constexpr float Middle = 0.5f;
		Film().SetPlayhead(Clip->Start + Clip->Seconds * Middle);
	}
}

void UW_WorldBuilderCuttingRoom::AddClipSlider(UPanelWidget& Body, const FText& Label, const FVector2f& Range,
                                               float FWorldBuilderFilmClip::* const Value, TFunction<FText(float)> Format, const float Step)
{
	const FWorldBuilderFilmClip& Clip = *Film().GetClip();
	Parts().AddSlider(Body, {Label, Range.X, FMath::Max(Range.Y, Clip.*Value), Clip.*Value, MoveTemp(Format),
		[this, Label, Value, Step](const float Number, const bool bIsFinal)
		{
			Film().EditClip(Label, [Value, Number, Step](FWorldBuilderFilmClip& Changed)
			{
				Changed.*Value = FMath::GridSnap(Number, Step);
			}, bIsFinal);
		}});
}

void UW_WorldBuilderCuttingRoom::AddFades(UPanelWidget& Body, const FWorldBuilderFilmClip& Clip)
{
	using namespace WorldBuilderCuttingRoomSettingsPrivate;
	const float Longest = FMath::Clamp(Clip.Seconds, SecondsStep, WorldBuilderFilmLimits::MaxFadeSeconds);
	AddClipSlider(Body, LOCTEXT("FadeIn", "Fade in"), {0.f, Longest}, &FWorldBuilderFilmClip::FadeIn, &GetSeconds, SecondsStep);
	AddClipSlider(Body, LOCTEXT("FadeOut", "Fade out"), {0.f, Longest}, &FWorldBuilderFilmClip::FadeOut, &GetSeconds, SecondsStep);
}

void UW_WorldBuilderCuttingRoom::BuildTitleSettings(UPanelWidget& Body, const FWorldBuilderFilmClip& Clip)
{
	using namespace WorldBuilderCuttingRoomSettingsPrivate;
	UWorldBuilderButton* const Presets = Parts().MakeDropdown(WorldBuilderFilmLibrary::GetPresetName(Clip.Preset), {});
	Presets->InitAction([this, Button = TWeakObjectPtr<UWidget>(Presets)]
	{
		RunNextTick([this, Button]
		{
			if (Button.IsValid())
			{
				OpenPresetList(*Button);
			}
		});
	});
	Parts().AddSpaced(Body, *Presets, FieldGap);
	// The words of a new title are an example: the first letter that the player types takes their place.
	const FText Words = FText::FromString(Clip.Text);
	M_Widgets.TitleText = Parts().MakeTextArea(bM_FocusesTitle ? FText() : Words, bM_FocusesTitle ? Words : LOCTEXT("TextHint", "Text"));
	Parts().AddTip(*M_Widgets.TitleText, LOCTEXT("TextTip", "Words between *stars* get a colour"));
	M_Widgets.TitleText->InitAction(WorldBuilderFilmLimits::MaxTextLength, [this](const FText& Text)
	{
		constexpr bool bIsFinal = false;
		ShowClip();
		Film().EditClip(LOCTEXT("EditText", "Text of a title"), [&Text](FWorldBuilderFilmClip& Changed)
		{
			Changed.Text = Text.ToString();
		}, bIsFinal);
	}, [this] { M_Editor->GetMission().FinishEdit(); });
	Parts().AddSpaced(Body, *Parts().MakeSized(*M_Widgets.TitleText, 0.f, TextHeight), FieldGap);
	const FText SecondLabel = WorldBuilderTitleText::GetSecondLabel(Clip.Preset);
	if (not SecondLabel.IsEmpty())
	{
		UWorldBuilderField* const Second = Parts().MakeField(FText::FromString(Clip.SecondText));
		Second->SetHintText(SecondLabel);
		Second->InitAction(WorldBuilderFilmLimits::MaxSecondTextLength, [this](const FText& Text)
		{
			constexpr bool bIsFinal = false;
			ShowClip();
			Film().EditClip(LOCTEXT("EditSecond", "Second line of a title"),
			                [&Text](FWorldBuilderFilmClip& Changed) { Changed.SecondText = Text.ToString(); }, bIsFinal);
		}, [this] { M_Editor->GetMission().FinishEdit(); });
		Parts().AddSpaced(Body, *Second, FieldGap);
	}
	AddClipSlider(Body, LOCTEXT("Length", "Length"), {WorldBuilderFilmLimits::MinClipSeconds, LongestSlider}, &FWorldBuilderFilmClip::Seconds,
	              &GetSeconds, SecondsStep);
	AddFades(Body, Clip);
	if (bM_FocusesTitle)
	{
		bM_FocusesTitle = false;
		M_Widgets.TitleText->SetKeyboardFocus();
	}
}

void UW_WorldBuilderCuttingRoom::BuildSoundSettings(UPanelWidget& Body, const FWorldBuilderFilmClip& Clip)
{
	using namespace WorldBuilderCuttingRoomSettingsPrivate;
	const UWorldBuilderSoundList* const Sounds = UWorldBuilderSoundList::Get();
	const TArray<FWorldBuilderOwnSound>& OwnSounds = Mission().OwnSounds;
	const TOptional<FWorldBuilderFoundSound> Sound = WorldBuilderSoundFinder::Find(Clip.SoundId, Sounds, OwnSounds);
	Parts().AddHeading(Body, WorldBuilderFilmLibrary::GetClipName(Clip, Sounds, OwnSounds), not Sound);
	if (Sound && Sound->Own)
	{
		const FString Id = Clip.SoundId;
		UHorizontalBox* const Row = WidgetTree->ConstructWidget<UHorizontalBox>();
		Row->AddChildToHorizontalBox(Parts().MakeButton(LOCTEXT("EditSound", "Edit sound"), false,
			[this, Id] { RunNextTick([this, Id] { OpenSoundWindow(Id); }); }));
		Body.AddChild(Row);
	}
	const FWorldBuilderSound* const OfGame = Sound ? Sound->OfGame : nullptr;
	if (OfGame && OfGame->Kind == EWorldBuilderSoundKind::Voice && not OfGame->Words.IsEmpty())
	{
		Parts().AddNote(Body, FText::FromString(OfGame->Words));
	}
	AddClipSlider(Body, LOCTEXT("Volume", "Volume"), {0.f, WorldBuilderFilmLimits::MaxVolume}, &FWorldBuilderFilmClip::Volume,
	              &WorldBuilderPanelParts::FormatPercent, ShareStep);
	AddFades(Body, Clip);
}

// ---------------------------------------------------------------------------------------------------------- Effects

void UW_WorldBuilderCuttingRoom::BuildEffectSettings(UPanelWidget& Body, const FWorldBuilderFilmClip& Clip)
{
	using namespace WorldBuilderCuttingRoomSettingsPrivate;
	Parts().AddHeading(Body, WorldBuilderFilmLibrary::GetEffectName(Clip.Effect));
	const auto AddSizes = [this, &Body](const TArray<FText>& Names, const int32 Chosen, const TFunction<void(FWorldBuilderFilmClip&, int32)>& Choose)
	{
		TArray<UWorldBuilderButton*> Buttons;
		for (int32 Index = 0; Index < Names.Num(); ++Index)
		{
			Buttons.Add(Parts().MakeButton(Names[Index], Index == Chosen, [this, Index, Choose]
			{
				Film().EditClip(LOCTEXT("EffectSize", "Size of an effect"), [Index, &Choose](FWorldBuilderFilmClip& Changed)
				{
					Choose(Changed, Index);
				});
			}));
		}
		constexpr int32 PerRow = 4;
		WorldBuilderPanelParts::AddButtonGrid(Parts(), Body, Buttons, PerRow);
	};
	TArray<FText> Sizes = {LOCTEXT("Small", "Small"), LOCTEXT("Medium", "Medium"), LOCTEXT("Large", "Large"), LOCTEXT("Huge", "Huge")};
	if (Clip.Effect == EWorldBuilderFilmEffect::Explosion)
	{
		AddSizes(Sizes, static_cast<int32>(Clip.ExplosionSize), [](FWorldBuilderFilmClip& Changed, const int32 Size)
		{
			Changed.ExplosionSize = static_cast<EWorldBuilderExplosionSize>(Size);
		});
		return;
	}
	if (Clip.Effect == EWorldBuilderFilmEffect::Fire)
	{
		Sizes.SetNum(static_cast<int32>(EWorldBuilderFireSize::Count));
		AddSizes(Sizes, static_cast<int32>(Clip.FireSize), [](FWorldBuilderFilmClip& Changed, const int32 Size)
		{
			Changed.FireSize = static_cast<EWorldBuilderFireSize>(Size);
		});
	}
	AddClipSlider(Body, LOCTEXT("Length", "Length"), {WorldBuilderFilmLimits::MinClipSeconds, LongestSlider}, &FWorldBuilderFilmClip::Seconds,
	              &GetSeconds, SecondsStep);
	AddLightSettings(Body, Clip);
}

void UW_WorldBuilderCuttingRoom::AddLightSettings(UPanelWidget& Body, const FWorldBuilderFilmClip& Clip)
{
	using namespace WorldBuilderCuttingRoomSettingsPrivate;
	if (Clip.Effect == EWorldBuilderFilmEffect::Fog)
	{
		AddClipSlider(Body, LOCTEXT("Fog", "Fog"), {0.f, WorldBuilderLightLimits::MaxFog}, &FWorldBuilderFilmClip::FogDensity,
		              &WorldBuilderPanelParts::FormatPercent, ShareStep);
	}
	if (Clip.Effect != EWorldBuilderFilmEffect::Light)
	{
		return;
	}
	AddClipSlider(Body, LOCTEXT("SunYaw", "Direction of the sun"), {0.f, WholeTurn}, &FWorldBuilderFilmClip::SunYaw,
	              &WorldBuilderPanelParts::FormatDegrees, WholeStep);
	AddClipSlider(Body, LOCTEXT("SunHeight", "Height of the sun"), {WorldBuilderLightLimits::MinHeight, WorldBuilderLightLimits::MaxHeight},
	              &FWorldBuilderFilmClip::SunHeight, &WorldBuilderPanelParts::FormatDegrees, WholeStep);
	AddClipSlider(Body, LOCTEXT("SunBrightness", "Brightness"), {WorldBuilderLightLimits::MinBrightness, WorldBuilderLightLimits::MaxBrightness},
	              &FWorldBuilderFilmClip::SunBrightness, &WorldBuilderPanelParts::FormatPercent, ShareStep);
}

// ------------------------------------------------------------------------------------------------------------ Flags

void UW_WorldBuilderCuttingRoom::BuildMarkerSettings(UPanelWidget& Body, const FWorldBuilderFilmMarker& Marker)
{
	using namespace WorldBuilderCuttingRoomSettingsPrivate;
	M_Widgets.SettingsNote->SetText(LOCTEXT("Flag", "Flag"));
	UWorldBuilderField* const Note = Parts().MakeField(FText::FromString(Marker.Note));
	Note->SetHintText(LOCTEXT("NoteHint", "Note"));
	Note->InitAction(WorldBuilderFilmLimits::MaxNoteLength, [this](const FText& Text)
	{
		constexpr bool bIsFinal = false;
		Film().EditMarker(LOCTEXT("EditNote", "Note of a flag"), [&Text](FWorldBuilderFilmMarker& Changed)
		{
			Changed.Note = Text.ToString();
		}, bIsFinal);
	}, [this] { M_Editor->GetMission().FinishEdit(); });
	Parts().AddSpaced(Body, *Note, FieldGap);
	AddMarkerColors(Body, Marker);
}

void UW_WorldBuilderCuttingRoom::AddMarkerColors(UPanelWidget& Body, const FWorldBuilderFilmMarker& Marker)
{
	TArray<FLinearColor> Colors;
	for (int32 Index = 0; Index < static_cast<int32>(EWorldBuilderMarkerColor::Count); ++Index)
	{
		Colors.Add(UWorldBuilderTimeline::GetMarkerColor(static_cast<EWorldBuilderMarkerColor>(Index)));
	}
	M_Builder->AddColorSwatches(Body, Colors, UWorldBuilderTimeline::GetMarkerColor(Marker.Color), [this, Colors](const FLinearColor& Chosen)
	{
		const int32 Color = Colors.Find(Chosen);
		Film().EditMarker(LOCTEXT("ColorFlag", "Colour of a flag"), [Color](FWorldBuilderFilmMarker& Changed)
		{
			Changed.Color = static_cast<EWorldBuilderMarkerColor>(FMath::Max(Color, 0));
		});
	});
}

#undef LOCTEXT_NAMESPACE
