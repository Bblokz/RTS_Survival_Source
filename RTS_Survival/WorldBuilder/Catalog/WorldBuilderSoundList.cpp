// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderSoundList.h"

#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"

#if WITH_EDITOR
#include "Sound/SoundCue.h"
#include "Sound/SoundNodeLooping.h"
#include "Sound/SoundNodeWavePlayer.h"
#include "Sound/SoundWave.h"
#include "UObject/GarbageCollection.h"
#include "UObject/StrongObjectPtr.h"
#endif

namespace WorldBuilderSoundListPrivate
{
	constexpr const TCHAR* AssetPath = TEXT("/Game/RTS_Survival/WorldBuilder/DA_WorldBuilderSounds.DA_WorldBuilderSounds");

#if WITH_EDITOR
	constexpr int32 SoundsPerCollection = 24;
	constexpr float PeakMaximum = 255.f;

	struct FCueWaves
	{
		USoundWave* FirstWave = nullptr;
		float LongestWaveSeconds = 0.f;
		bool bLoops = false;
	};

	bool GetHasDuration(const float Seconds)
	{
		return FMath::IsFinite(Seconds) && Seconds > 0.f && Seconds < INDEFINITELY_LOOPING_DURATION;
	}

	void AddWave(FCueWaves& Waves, USoundWave* const Wave)
	{
		if (not IsValid(Wave))
		{
			return;
		}
		if (not Waves.FirstWave)
		{
			Waves.FirstWave = Wave;
		}
		Waves.bLoops |= Wave->bLooping;
		if (GetHasDuration(Wave->Duration))
		{
			Waves.LongestWaveSeconds = FMath::Max(Waves.LongestWaveSeconds, Wave->Duration);
		}
	}

	USoundWave* GetPlayerWave(USoundNodeWavePlayer& Player)
	{
		USoundWave* const Wave = Player.GetSoundWave();
		if (IsValid(Wave))
		{
			return Wave;
		}
		Player.LoadAsset();
		return Player.GetSoundWave();
	}

	void VisitCue(USoundNode* const Node, FCueWaves& Waves, TSet<const USoundNode*>& Visited)
	{
		if (not IsValid(Node) || Visited.Contains(Node))
		{
			return;
		}
		Visited.Add(Node);

		if (USoundNodeWavePlayer* const Player = Cast<USoundNodeWavePlayer>(Node))
		{
			Waves.bLoops |= Player->bLooping;
			AddWave(Waves, GetPlayerWave(*Player));
		}
		if (const USoundNodeLooping* const Loop = Cast<USoundNodeLooping>(Node))
		{
			Waves.bLoops |= Loop->bLoopIndefinitely;
		}
		for (USoundNode* const Child : Node->ChildNodes)
		{
			VisitCue(Child, Waves, Visited);
		}
	}

	FCueWaves GetWaves(USoundBase* const Sound)
	{
		FCueWaves Waves;
		if (const USoundCue* const Cue = Cast<USoundCue>(Sound))
		{
			// A choice node has no single first wave until played. Use its first branch for a stable preview.
			TSet<const USoundNode*> Visited;
			VisitCue(Cue->FirstNode, Waves, Visited);
			return Waves;
		}
		AddWave(Waves, Cast<USoundWave>(Sound));
		return Waves;
	}

	int32 GetPeak(const uint8* const PCM, const int64 FirstSample, const int64 EndSample)
	{
		int32 Peak = 0;
		for (int64 SampleIndex = FirstSample; SampleIndex < EndSample; ++SampleIndex)
		{
			int16 Sample = 0;
			FMemory::Memcpy(&Sample, PCM + SampleIndex * sizeof(Sample), sizeof(Sample));
			Peak = FMath::Max(Peak, FMath::Abs(static_cast<int32>(Sample)));
		}
		return Peak;
	}

	void MeasurePeaks(USoundWave* const Wave, TArray<uint8>& Peaks)
	{
		if (not IsValid(Wave))
		{
			return;
		}
		TArray<uint8> PCM;
		uint32 SampleRate = 0;
		uint16 Channels = 0;
		if (not Wave->GetImportedSoundWaveData(PCM, SampleRate, Channels) || Channels == 0)
		{
			return;
		}
		const int64 Frames = PCM.Num() / (Channels * sizeof(int16));
		if (Frames == 0)
		{
			return;
		}

		int32 RawPeaks[UWorldBuilderSoundList::PeakCount];
		int32 Loudest = 0;
		for (int32 Part = 0; Part < UWorldBuilderSoundList::PeakCount; ++Part)
		{
			const int64 Start = Frames * Part / UWorldBuilderSoundList::PeakCount;
			const int64 End = FMath::Max(Start + 1, Frames * (Part + 1) / UWorldBuilderSoundList::PeakCount);
			const int32 Peak = GetPeak(PCM.GetData(), Start * Channels, End * Channels);
			RawPeaks[Part] = Peak;
			Loudest = FMath::Max(Loudest, Peak);
		}

		Peaks.Reserve(UWorldBuilderSoundList::PeakCount);
		for (const int32 Peak : RawPeaks)
		{
			const float Level = Loudest > 0 ? static_cast<float>(Peak) / Loudest : 0.f;
			Peaks.Add(static_cast<uint8>(FMath::RoundToInt(FMath::Sqrt(Level) * PeakMaximum)));
		}
	}

	bool MeasureSound(FWorldBuilderSound& Entry)
	{
		Entry.Seconds = 0.f;
		Entry.bLoops = false;
		Entry.Peaks.Reset();

		USoundBase* const Sound = Entry.Sound.LoadSynchronous();
		if (not IsValid(Sound))
		{
			return false;
		}

		const float Duration = Sound->GetDuration();
		const FCueWaves Waves = GetWaves(Sound);
		Entry.bLoops = Duration >= INDEFINITELY_LOOPING_DURATION || Waves.bLoops;
		Entry.Seconds = Entry.bLoops && Waves.LongestWaveSeconds > 0.f ? Waves.LongestWaveSeconds : Duration;
		if (not GetHasDuration(Entry.Seconds))
		{
			Entry.Seconds = 0.f;
		}
		MeasurePeaks(Waves.FirstWave, Entry.Peaks);
		const bool bNeedsWaveform = Waves.FirstWave || Sound->IsA<USoundCue>();
		return Entry.Seconds > 0.f && (not bNeedsWaveform || not Entry.Peaks.IsEmpty());
	}
#endif
}

const UWorldBuilderSoundList* UWorldBuilderSoundList::Get()
{
	return LoadObject<UWorldBuilderSoundList>(nullptr, WorldBuilderSoundListPrivate::AssetPath, nullptr, LOAD_NoWarn);
}

const FWorldBuilderSound* UWorldBuilderSoundList::Find(const FString& Id) const
{
	if (Id.IsEmpty())
	{
		return nullptr;
	}
	const int32* const Index = M_PlaceOfId.Find(Id);
	if (Index && Sounds.IsValidIndex(*Index) && Sounds[*Index].Id.Equals(Id, ESearchCase::CaseSensitive))
	{
		return &Sounds[*Index];
	}
	const int32 Found = Sounds.IndexOfByPredicate([&Id](const FWorldBuilderSound& Entry)
	{
		return Entry.Id.Equals(Id, ESearchCase::CaseSensitive);
	});
	if (Found == INDEX_NONE)
	{
		return nullptr;
	}
	M_PlaceOfId.Add(Id, Found);
	return &Sounds[Found];
}

UNiagaraSystem* UWorldBuilderSoundList::LoadExplosion(const int32 Size) const
{
	return Explosions.IsValidIndex(Size) ? Explosions[Size].LoadSynchronous() : nullptr;
}

UNiagaraSystem* UWorldBuilderSoundList::LoadFire(const int32 Size) const
{
	return Fires.IsValidIndex(Size) ? Fires[Size].LoadSynchronous() : nullptr;
}

TArray<FString> UWorldBuilderSoundList::Measure()
{
	TArray<FString> Failed;
#if WITH_EDITOR
	using namespace WorldBuilderSoundListPrivate;

	const TStrongObjectPtr<UWorldBuilderSoundList> KeepList(this);
	M_PlaceOfId.Reset();
	for (int32 Index = 0; Index < Sounds.Num(); ++Index)
	{
		if (Index > 0 && Index % SoundsPerCollection == 0)
		{
			// Only the list needs to survive between batches of imported audio.
			CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);
		}
		FWorldBuilderSound& Entry = Sounds[Index];
		if (not MeasureSound(Entry))
		{
			Failed.Add(Entry.Id);
		}
	}
	MarkPackageDirty();
#endif
	return Failed;
}
