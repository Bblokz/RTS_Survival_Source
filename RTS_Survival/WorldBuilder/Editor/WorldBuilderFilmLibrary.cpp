// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderFilmLibrary.h"

#include "Algo/Find.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderSoundList.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Sounds/WorldBuilderSoundFinder.h"

#define LOCTEXT_NAMESPACE "WorldBuilderFilmLibrary"

namespace WorldBuilderFilmLibraryPrivate
{
	constexpr float ShortTitleSeconds = 3.f;
	constexpr float StandardTitleSeconds = 4.f;
	constexpr float ReadingTitleSeconds = 5.f;
	constexpr float SubtitleSeconds = 6.f;
	constexpr float TitleFadeSeconds = 0.25f;
	constexpr float LoopSeconds = 10.f;
	constexpr float MusicFadeSeconds = 0.5f;
	constexpr float ExplosionSeconds = 1.f;
	constexpr float FireSeconds = 10.f;
	constexpr float LightSeconds = 3.f;
	constexpr float FogSeconds = 3.f;
	constexpr float ShakeSeconds = 1.f;
	constexpr float PictureFadeSeconds = 1.f;
	constexpr TCHAR FirstCombiningMark = 0x0300;
	constexpr TCHAR LastCombiningMark = 0x036f;
	constexpr EWorldBuilderFilmTrack SoundTracks[] =
	{
		EWorldBuilderFilmTrack::Voice,
		EWorldBuilderFilmTrack::Music,
		EWorldBuilderFilmTrack::Sound
	};

	enum class ENameMatch : uint8
	{
		Start,
		WordStart,
		Elsewhere,
		Count
	};

	void AddTitle(TArray<FWorldBuilderLibraryItem>& Items, const EWorldBuilderTitlePreset Preset, const FText& Text,
	              const FText& SecondText, const float Seconds, const TCHAR* const Words)
	{
		FWorldBuilderLibraryItem& Item = Items.AddDefaulted_GetRef();
		Item.Track = EWorldBuilderFilmTrack::Title;
		Item.Name = WorldBuilderFilmLibrary::GetPresetName(Preset);
		Item.Group = LOCTEXT("Titles", "Titles");
		Item.Words = Words;
		Item.Clip.Track = Item.Track;
		Item.Clip.Preset = Preset;
		Item.Clip.Text = Text.ToString();
		Item.Clip.SecondText = SecondText.ToString();
		Item.Clip.Seconds = Seconds;
		Item.Clip.FadeIn = TitleFadeSeconds;
		Item.Clip.FadeOut = TitleFadeSeconds;
	}

	void AddTitles(TArray<FWorldBuilderLibraryItem>& Items)
	{
		const FText& Empty = FText::GetEmpty();
		AddTitle(Items, EWorldBuilderTitlePreset::Caption, LOCTEXT("CaptionExample", "The road ahead"), Empty, ShortTitleSeconds,
		         TEXT("caption text shot heading"));
		AddTitle(Items, EWorldBuilderTitlePreset::Large, LOCTEXT("LargeExample", "Your title"), Empty, StandardTitleSeconds,
		         TEXT("heading text main opening centre center"));
		AddTitle(Items, EWorldBuilderTitlePreset::Chapter, LOCTEXT("ChapterExample", "The river crossing"),
		         LOCTEXT("ChapterNumberExample", "Chapter 1"), StandardTitleSeconds, TEXT("heading text section chapter"));
		AddTitle(Items, EWorldBuilderTitlePreset::PlaceAndDate, LOCTEXT("PlaceExample", "Berlin"),
		         LOCTEXT("DateExample", "14 April 1945"), ReadingTitleSeconds, TEXT("location place time date timestamp text"));
		AddTitle(Items, EWorldBuilderTitlePreset::Subtitle, LOCTEXT("SubtitleExample", "Hold the bridge until dawn."),
		         LOCTEXT("SpeakerExample", "Command"), SubtitleSeconds, TEXT("caption dialogue speech speaker text"));
		AddTitle(Items, EWorldBuilderTitlePreset::Order, LOCTEXT("OrderExample", "New orders"), Empty, StandardTitleSeconds,
		         TEXT("heading text instruction objective briefing typing"));
		AddTitle(Items, EWorldBuilderTitlePreset::Warning, LOCTEXT("WarningExample", "Enemy armour approaching"), Empty,
		         ShortTitleSeconds, TEXT("heading text alert danger"));
		AddTitle(Items, EWorldBuilderTitlePreset::Quote, LOCTEXT("QuoteExample", "The river was quiet until first light."),
		         LOCTEXT("QuoteAuthorExample", "Field diary"), ReadingTitleSeconds, TEXT("quotation text citation author epigraph"));
	}

	EWorldBuilderFilmTrack GetSoundTrack(const EWorldBuilderSoundKind Kind)
	{
		switch (Kind)
		{
		case EWorldBuilderSoundKind::Voice: return EWorldBuilderFilmTrack::Voice;
		case EWorldBuilderSoundKind::Music: return EWorldBuilderFilmTrack::Music;
		default: return EWorldBuilderFilmTrack::Sound;
		}
	}

	void SetSoundClip(FWorldBuilderLibraryItem& Item, const FString& Id, const FWorldBuilderFoundSound& Sound)
	{
		Item.SoundSeconds = Sound.GetSeconds();
		Item.Clip.Track = Item.Track;
		Item.Clip.SoundId = Id;
		Item.Clip.Seconds = Sound.GetLoops() ? LoopSeconds : FMath::Clamp(
			Item.SoundSeconds, WorldBuilderFilmLimits::MinClipSeconds, WorldBuilderFilmLimits::MaxClipSeconds);
		const float Fade = Item.Track == EWorldBuilderFilmTrack::Music ? FMath::Min(MusicFadeSeconds, Item.Clip.Seconds) : 0.f;
		Item.Clip.FadeIn = Fade;
		Item.Clip.FadeOut = Fade;
	}

	void AddOwnSounds(TArray<FWorldBuilderLibraryItem>& Items, const TArray<FWorldBuilderOwnSound>& Sounds,
	                  const EWorldBuilderFilmTrack Track)
	{
		for (const FWorldBuilderOwnSound& Sound : Sounds)
		{
			if (Sound.Track != Track)
			{
				continue;
			}
			const FWorldBuilderFoundSound Found{nullptr, &Sound};
			FWorldBuilderLibraryItem& Item = Items.AddDefaulted_GetRef();
			Item.Track = Track;
			Item.Name = Found.GetName();
			Item.Group = LOCTEXT("MySounds", "My sounds");
			SetSoundClip(Item, Sound.Id, Found);
		}
	}

	void AddGameSounds(TArray<FWorldBuilderLibraryItem>& Items, const UWorldBuilderSoundList* const Sounds,
	                   const EWorldBuilderFilmTrack Track)
	{
		if (not IsValid(Sounds))
		{
			return;
		}
		for (const FWorldBuilderSound& Sound : Sounds->GetSounds())
		{
			if (GetSoundTrack(Sound.Kind) != Track)
			{
				continue;
			}
			FWorldBuilderLibraryItem& Item = Items.AddDefaulted_GetRef();
			Item.Track = Track;
			Item.Name = Sound.Name;
			Item.Group = Sound.Group;
			Item.Words = Sound.Words;
			SetSoundClip(Item, Sound.Id, {&Sound, nullptr});
		}
	}

	bool GetHasSameTrack(TConstArrayView<FWorldBuilderLibraryItem> Items, const TArray<FWorldBuilderOwnSound>& OwnSounds,
	                     const EWorldBuilderFilmTrack Track)
	{
		int32 Index = 0;
		for (const FWorldBuilderOwnSound& Sound : OwnSounds)
		{
			if (Sound.Track != Track)
			{
				continue;
			}
			if (not Items.IsValidIndex(Index) || Items[Index].Track != Track
				|| not Items[Index].Clip.SoundId.Equals(Sound.Id, ESearchCase::CaseSensitive)
				|| not Items[Index].Name.ToString().Equals(Sound.Name, ESearchCase::CaseSensitive))
			{
				return false;
			}
			++Index;
		}
		return not Items.IsValidIndex(Index) || Items[Index].Track != Track || not WorldBuilderOwnSounds::GetIsOwnId(Items[Index].Clip.SoundId);
	}

	FText GetExplosionName(const EWorldBuilderExplosionSize Size)
	{
		switch (Size)
		{
		case EWorldBuilderExplosionSize::Small: return LOCTEXT("SmallExplosion", "Small explosion");
		case EWorldBuilderExplosionSize::Medium: return LOCTEXT("MediumExplosion", "Medium explosion");
		case EWorldBuilderExplosionSize::Large: return LOCTEXT("LargeExplosion", "Large explosion");
		case EWorldBuilderExplosionSize::Huge: return LOCTEXT("HugeExplosion", "Huge explosion");
		default: return WorldBuilderFilmLibrary::GetEffectName(EWorldBuilderFilmEffect::Explosion);
		}
	}

	FText GetFireName(const EWorldBuilderFireSize Size)
	{
		switch (Size)
		{
		case EWorldBuilderFireSize::Small: return LOCTEXT("SmallFire", "Small fire");
		case EWorldBuilderFireSize::Medium: return LOCTEXT("MediumFire", "Medium fire");
		case EWorldBuilderFireSize::Large: return LOCTEXT("LargeFire", "Large fire");
		default: return WorldBuilderFilmLibrary::GetEffectName(EWorldBuilderFilmEffect::Fire);
		}
	}

	FWorldBuilderFilmClip& AddEffect(TArray<FWorldBuilderLibraryItem>& Items, const EWorldBuilderFilmEffect Effect, const FText& Name,
	                                const FText& Group, const float Seconds, const TCHAR* const Words)
	{
		FWorldBuilderLibraryItem& Item = Items.AddDefaulted_GetRef();
		Item.Track = EWorldBuilderFilmTrack::World;
		Item.Name = Name;
		Item.Group = Group;
		Item.Words = Words;
		Item.Clip.Track = Item.Track;
		Item.Clip.Effect = Effect;
		Item.Clip.Seconds = Seconds;
		return Item.Clip;
	}

	void AddExplosionsAndFires(TArray<FWorldBuilderLibraryItem>& Items)
	{
		const FText Explosions = LOCTEXT("Explosions", "Explosions");
		for (uint8 Index = 0; Index < static_cast<uint8>(EWorldBuilderExplosionSize::Count); ++Index)
		{
			const EWorldBuilderExplosionSize Size = static_cast<EWorldBuilderExplosionSize>(Index);
			AddEffect(Items, EWorldBuilderFilmEffect::Explosion, GetExplosionName(Size), Explosions, ExplosionSeconds,
			          TEXT("blast detonation bomb")).ExplosionSize = Size;
		}
		const FText Fires = LOCTEXT("Fires", "Fire");
		for (uint8 Index = 0; Index < static_cast<uint8>(EWorldBuilderFireSize::Count); ++Index)
		{
			const EWorldBuilderFireSize Size = static_cast<EWorldBuilderFireSize>(Index);
			AddEffect(Items, EWorldBuilderFilmEffect::Fire, GetFireName(Size), Fires, FireSeconds,
			          TEXT("flames burning blaze")).FireSize = Size;
		}
	}

	void AddLighting(TArray<FWorldBuilderLibraryItem>& Items)
	{
		struct FLightPreset
		{
			FText Name;
			const TCHAR* Words;
			float Yaw;
			float Height;
			float Brightness;
		};

		const FLightPreset Presets[] =
		{
			{LOCTEXT("Dawn", "Dawn"), TEXT("sunrise morning daybreak"), 90.f, 12.f, 0.65f},
			{LOCTEXT("Midday", "Midday"), TEXT("noon sunlight daylight bright"), 180.f, 68.f, 1.4f},
			{LOCTEXT("Evening", "Evening"), TEXT("sunset dusk twilight"), -90.f, 16.f, 0.55f},
			{LOCTEXT("Night", "Night"), TEXT("dark moonlight midnight"), -145.f, 24.f, WorldBuilderLightLimits::MinBrightness}
		};
		const FText Group = LOCTEXT("LightGroup", "Light");
		for (const FLightPreset& Preset : Presets)
		{
			FWorldBuilderFilmClip& Clip = AddEffect(Items, EWorldBuilderFilmEffect::Light, Preset.Name, Group, LightSeconds, Preset.Words);
			Clip.SunYaw = Preset.Yaw;
			Clip.SunHeight = Preset.Height;
			Clip.SunBrightness = Preset.Brightness;
		}
	}

	void AddFogAndPicture(TArray<FWorldBuilderLibraryItem>& Items)
	{
		constexpr float ThickFog = 4.f;
		constexpr float ThinMist = 0.5f;
		constexpr float Clear = 0.f;
		const FText Fog = LOCTEXT("FogGroup", "Fog");
		AddEffect(Items, EWorldBuilderFilmEffect::Fog, LOCTEXT("ThickFog", "Thick fog"), Fog, FogSeconds,
		          TEXT("mist haze dense weather")).FogDensity = ThickFog;
		AddEffect(Items, EWorldBuilderFilmEffect::Fog, LOCTEXT("ThinMist", "Thin mist"), Fog, FogSeconds,
		          TEXT("haze light weather")).FogDensity = ThinMist;
		AddEffect(Items, EWorldBuilderFilmEffect::Fog, LOCTEXT("NoFog", "No fog"), Fog, FogSeconds,
		          TEXT("clear weather visibility")).FogDensity = Clear;

		const FText Picture = LOCTEXT("Picture", "Picture");
		AddEffect(Items, EWorldBuilderFilmEffect::Shake, WorldBuilderFilmLibrary::GetEffectName(EWorldBuilderFilmEffect::Shake),
		          Picture, ShakeSeconds, TEXT("rumble tremor camera"));
		AddEffect(Items, EWorldBuilderFilmEffect::FadeOut, WorldBuilderFilmLibrary::GetEffectName(EWorldBuilderFilmEffect::FadeOut),
		          Picture, PictureFadeSeconds, TEXT("fade out blackout transition"));
		AddEffect(Items, EWorldBuilderFilmEffect::FadeIn, WorldBuilderFilmLibrary::GetEffectName(EWorldBuilderFilmEffect::FadeIn),
		          Picture, PictureFadeSeconds, TEXT("fade in reveal transition"));
	}

	FString Fold(const FString& Text)
	{
		struct FLetterGroup
		{
			const TCHAR* Accented;
			TCHAR Letter;
		};

		constexpr FLetterGroup Groups[] =
		{
			{TEXT("\u00e0\u00e1\u00e2\u00e3\u00e4\u00e5\u0101\u0103\u0105"
			      "\u00c0\u00c1\u00c2\u00c3\u00c4\u00c5\u0100\u0102\u0104"), TEXT('a')},
			{TEXT("\u00e7\u0107\u0109\u010b\u010d"
			      "\u00c7\u0106\u0108\u010a\u010c"), TEXT('c')},
			{TEXT("\u010f\u0111\u00f0"
			      "\u010e\u0110\u00d0"), TEXT('d')},
			{TEXT("\u00e8\u00e9\u00ea\u00eb\u0113\u0117\u0119\u011b"
			      "\u00c8\u00c9\u00ca\u00cb\u0112\u0116\u0118\u011a"), TEXT('e')},
			{TEXT("\u011f\u0123"
			      "\u011e\u0122"), TEXT('g')},
			{TEXT("\u00ec\u00ed\u00ee\u00ef\u012b\u012f\u0131"
			      "\u00cc\u00cd\u00ce\u00cf\u012a\u012e\u0049\u0130"), TEXT('i')},
			{TEXT("\u0142\u013a\u013c\u013e"
			      "\u0141\u0139\u013b\u013d"), TEXT('l')},
			{TEXT("\u00f1\u0144\u0146\u0148"
			      "\u00d1\u0143\u0145\u0147"), TEXT('n')},
			{TEXT("\u00f2\u00f3\u00f4\u00f5\u00f6\u00f8\u014d\u0151"
			      "\u00d2\u00d3\u00d4\u00d5\u00d6\u00d8\u014c\u0150"), TEXT('o')},
			{TEXT("\u0155\u0159"
			      "\u0154\u0158"), TEXT('r')},
			{TEXT("\u015b\u015f\u0161"
			      "\u015a\u015e\u0160"), TEXT('s')},
			{TEXT("\u0163\u0165"
			      "\u0162\u0164"), TEXT('t')},
			{TEXT("\u00f9\u00fa\u00fb\u00fc\u016b\u016f\u0171\u0173"
			      "\u00d9\u00da\u00db\u00dc\u016a\u016e\u0170\u0172"), TEXT('u')},
			{TEXT("\u00fd\u00ff"
			      "\u00dd\u0178"), TEXT('y')},
			{TEXT("\u017a\u017c\u017e"
			      "\u0179\u017b\u017d"), TEXT('z')}
		};

		FString Folded;
		Folded.Reserve(Text.Len());
		for (const TCHAR Character : Text.ToLower())
		{
			if (Character >= FirstCombiningMark && Character <= LastCombiningMark)
			{
				continue;
			}
			const FLetterGroup* const Group = Algo::FindByPredicate(Groups, [Character](const FLetterGroup& Candidate)
			{
				return FCString::Strchr(Candidate.Accented, Character) != nullptr;
			});
			Folded.AppendChar(Group ? Group->Letter : Character);
		}
		return Folded;
	}

	ENameMatch GetNameMatch(const FString& Name, const FString& Query)
	{
		if (Name.StartsWith(Query, ESearchCase::CaseSensitive))
		{
			return ENameMatch::Start;
		}
		int32 Start = 0;
		while ((Start = Name.Find(Query, ESearchCase::CaseSensitive, ESearchDir::FromStart, Start + 1)) != INDEX_NONE)
		{
			if (not FChar::IsAlnum(Name[Start - 1]))
			{
				return ENameMatch::WordStart;
			}
		}
		return ENameMatch::Elsewhere;
	}

	bool GetHasEveryWord(const FString& Haystack, const TArray<FString>& Words)
	{
		for (const FString& Word : Words)
		{
			if (not Haystack.Contains(Word, ESearchCase::CaseSensitive))
			{
				return false;
			}
		}
		return true;
	}
}

TArray<FWorldBuilderLibraryItem> WorldBuilderFilmLibrary::MakeAll(const UWorldBuilderSoundList* const Sounds,
                                                                const TArray<FWorldBuilderOwnSound>& OwnSounds)
{
	using namespace WorldBuilderFilmLibraryPrivate;

	TArray<FWorldBuilderLibraryItem> Items;
	AddTitles(Items);
	for (const EWorldBuilderFilmTrack Track : SoundTracks)
	{
		AddOwnSounds(Items, OwnSounds, Track);
		AddGameSounds(Items, Sounds, Track);
	}
	AddExplosionsAndFires(Items);
	AddLighting(Items);
	AddFogAndPicture(Items);
	return Items;
}

bool WorldBuilderFilmLibrary::GetHasSameOwnSounds(const TArray<FWorldBuilderLibraryItem>& Items,
                                                 const TArray<FWorldBuilderOwnSound>& OwnSounds)
{
	using namespace WorldBuilderFilmLibraryPrivate;
	TConstArrayView<FWorldBuilderLibraryItem> Remaining = Items;
	for (const EWorldBuilderFilmTrack Track : SoundTracks)
	{
		while (not Remaining.IsEmpty() && Remaining[0].Track < Track)
		{
			Remaining.RightChopInline(1);
		}
		if (not GetHasSameTrack(Remaining, OwnSounds, Track))
		{
			return false;
		}
	}
	return true;
}

TArray<int32> WorldBuilderFilmLibrary::Search(const TArray<FWorldBuilderLibraryItem>& Items, const FString& Text,
                                             const TOptional<EWorldBuilderFilmTrack>& Track)
{
	using namespace WorldBuilderFilmLibraryPrivate;

	TArray<FString> Words;
	Fold(Text).ParseIntoArrayWS(Words);
	const FString Query = FString::Join(Words, TEXT(" "));
	TArray<int32> Matches[static_cast<uint8>(ENameMatch::Count)];
	for (int32 Index = 0; Index < Items.Num(); ++Index)
	{
		const FWorldBuilderLibraryItem& Item = Items[Index];
		if (Track.IsSet() && Item.Track != Track.GetValue())
		{
			continue;
		}
		if (Words.IsEmpty())
		{
			Matches[static_cast<uint8>(ENameMatch::Start)].Add(Index);
			continue;
		}
		const FString Name = Fold(Item.Name.ToString());
		const FString Searchable = Name + TEXT(" ") + Fold(Item.Group.ToString() + TEXT(" ") + Item.Words + TEXT(" ")
			+ GetTrackName(Item.Track).ToString());
		if (GetHasEveryWord(Searchable, Words))
		{
			Matches[static_cast<uint8>(GetNameMatch(Name, Query))].Add(Index);
		}
	}
	TArray<int32> Result;
	for (TArray<int32>& Rank : Matches)
	{
		Result.Append(MoveTemp(Rank));
	}
	return Result;
}

FText WorldBuilderFilmLibrary::GetTrackName(const EWorldBuilderFilmTrack Track)
{
	switch (Track)
	{
	case EWorldBuilderFilmTrack::Title: return LOCTEXT("TitleTrack", "Titles");
	case EWorldBuilderFilmTrack::Voice: return LOCTEXT("VoiceTrack", "Voices");
	case EWorldBuilderFilmTrack::Music: return LOCTEXT("MusicTrack", "Music");
	case EWorldBuilderFilmTrack::Sound: return LOCTEXT("SoundTrack", "Sounds");
	case EWorldBuilderFilmTrack::World: return LOCTEXT("WorldTrack", "World");
	default: return FText::GetEmpty();
	}
}

FText WorldBuilderFilmLibrary::GetPresetName(const EWorldBuilderTitlePreset Preset)
{
	switch (Preset)
	{
	case EWorldBuilderTitlePreset::Caption: return LOCTEXT("Caption", "Caption");
	case EWorldBuilderTitlePreset::Large: return LOCTEXT("LargeTitle", "Large title");
	case EWorldBuilderTitlePreset::Chapter: return LOCTEXT("Chapter", "Chapter");
	case EWorldBuilderTitlePreset::PlaceAndDate: return LOCTEXT("PlaceAndDate", "Place and date");
	case EWorldBuilderTitlePreset::Subtitle: return LOCTEXT("Subtitle", "Subtitle");
	case EWorldBuilderTitlePreset::Order: return LOCTEXT("Order", "Order");
	case EWorldBuilderTitlePreset::Warning: return LOCTEXT("Warning", "Warning");
	case EWorldBuilderTitlePreset::Quote: return LOCTEXT("Quote", "Quote");
	default: return LOCTEXT("Title", "Title");
	}
}

FText WorldBuilderFilmLibrary::GetEffectName(const EWorldBuilderFilmEffect Effect)
{
	switch (Effect)
	{
	case EWorldBuilderFilmEffect::Explosion: return LOCTEXT("Explosion", "Explosion");
	case EWorldBuilderFilmEffect::Fire: return LOCTEXT("Fire", "Fire");
	case EWorldBuilderFilmEffect::Light: return LOCTEXT("Light", "Light");
	case EWorldBuilderFilmEffect::Fog: return LOCTEXT("Fog", "Fog");
	case EWorldBuilderFilmEffect::Shake: return LOCTEXT("CameraShake", "Camera shake");
	case EWorldBuilderFilmEffect::FadeOut: return LOCTEXT("FadeOut", "Fade to black");
	case EWorldBuilderFilmEffect::FadeIn: return LOCTEXT("FadeIn", "Fade from black");
	default: return LOCTEXT("Effect", "Effect");
	}
}

FText WorldBuilderFilmLibrary::GetClipName(const FWorldBuilderFilmClip& Clip, const UWorldBuilderSoundList* const Sounds,
                                          const TArray<FWorldBuilderOwnSound>& OwnSounds)
{
	using namespace WorldBuilderFilmLibraryPrivate;

	if (Clip.Track == EWorldBuilderFilmTrack::Title)
	{
		const FString& Text = Clip.Text.IsEmpty() ? Clip.SecondText : Clip.Text;
		return Text.IsEmpty() ? GetPresetName(Clip.Preset) : FText::FromString(Text);
	}
	if (Clip.Track == EWorldBuilderFilmTrack::World)
	{
		switch (Clip.Effect)
		{
		case EWorldBuilderFilmEffect::Explosion: return GetExplosionName(Clip.ExplosionSize);
		case EWorldBuilderFilmEffect::Fire: return GetFireName(Clip.FireSize);
		default: return GetEffectName(Clip.Effect);
		}
	}
	const TOptional<FWorldBuilderFoundSound> Sound = WorldBuilderSoundFinder::Find(Clip.SoundId, Sounds, OwnSounds);
	return Sound ? Sound->GetName() : LOCTEXT("MissingSound", "Missing sound");
}

#undef LOCTEXT_NAMESPACE
