// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PurpleDeathSpeaker.h"

#include "AudioDevice.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "PurpleDeathField.h"
#include "PurpleDeathOrganism.h"
#include "PurpleDeathSpeakerLog.h"
#include "PurpleDeathTypes.h"
#include "Sound/SoundWave.h"

DEFINE_LOG_CATEGORY(LogPurpleDeathSound);

namespace PurpleDeathSpeaker
{
	constexpr float UpdateSeconds = 0.1f;
	constexpr float CrawlSearchSeconds = 0.4f;
	constexpr float BeatFadeInSeconds = 0.6f;
	constexpr float BeatFadeOutSeconds = 0.5f;
	constexpr float CrawlFadeInSeconds = 1.f;
	constexpr float CrawlFadeOutSeconds = 1.2f;

	// A warning starts as a murmur and is loudest just before the burst.
	constexpr float FirstWarningShare = 0.3f;
	// What is left of a beat in the silence before a surge.
	constexpr float LeastBeatShare = 0.3f;

	// Cells that get covered within this time are the moving edge; the front needs 4 s for a cell.
	constexpr float FrontSeconds = 5.f;
	constexpr float CrawlApartCm = 1500.f;
	constexpr float CrawlCmPerSecond = 1200.f;

	constexpr double InStepSeconds = 0.08;
	constexpr double MostPitchChange = 0.03;
	constexpr double PitchChangePerSecond = 0.1;

	// Further off than this it starts again at the right moment, once shortly after the start and seldom after that.
	constexpr double FarOffSeconds = 0.3;
	constexpr double FirstStartAgainSeconds = 1.0;
	constexpr double StartAgainSeconds = 10.0;
}

APurpleDeathSpeaker::APurpleDeathSpeaker()
{
	PrimaryActorTick.bCanEverTick = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void APurpleDeathSpeaker::Setup(UPurpleDeathSoundSet& Sounds)
{
	M_Sounds = &Sounds;
	AddVoices(NumBeatVoices, M_BeatComponents);
	AddVoices(NumCrawlVoices, M_CrawlComponents);
	AddVoices(NumCueVoices, M_CueComponents);
	for (UAudioComponent* const Component : M_BeatComponents)
	{
		// Has to be bound before the first Play: the engine asks once whether anybody listens.
		(void)Component->OnAudioPlaybackPercentNative.AddUObject(this, &APurpleDeathSpeaker::OnBeatHeard);
	}
}

void APurpleDeathSpeaker::AddVoices(const int32 Count, TArray<TObjectPtr<UAudioComponent>>& OutVoices)
{
	for (int32 Index = 0; Index < Count; ++Index)
	{
		UAudioComponent* const Component = NewObject<UAudioComponent>(this);
		Component->bAutoActivate = false;
		Component->bAutoDestroy = false;
		Component->SetupAttachment(GetRootComponent());
		Component->SetUsingAbsoluteLocation(true);
		Component->RegisterComponent();
		OutVoices.Add(Component);
	}
}

float APurpleDeathSpeaker::GetRange(const FPurpleDeathSound& Entry)
{
	return IsValid(Entry.Sound) ? Entry.Sound->GetMaxDistance() : 0.f;
}

bool APurpleDeathSpeaker::FindEar(FVector& OutEar) const
{
	const APlayerController* const Controller = GetWorld()->GetFirstPlayerController();
	if (not IsValid(Controller) || not Controller->IsLocalController())
	{
		return false;
	}
	// The ground ear of URTSAudioMixSubsystem, else the camera (films).
	if (not Controller->GetAudioListenerAttenuationOverridePosition(OutEar))
	{
		FVector Front;
		FVector Right;
		Controller->GetAudioListenerPosition(OutEar, Front, Right);
	}
	return true;
}

void APurpleDeathSpeaker::Update(const TConstArrayView<FPurpleDeathBody> Bodies, const FPurpleDeathField& Field,
                                 const float Time)
{
	using namespace PurpleDeathSpeaker;
	// The clock of a guest can jump back to the host's.
	const bool bJumpedBack = Time < M_Time;
	const float LastTime = M_Time;
	M_Time = Time;
	if (not bJumpedBack && Time < M_NextUpdateTime)
	{
		return;
	}
	M_NextUpdateTime = Time + UpdateSeconds;
	FVector Ear;
	if (not IsValid(M_Sounds) || not FindEar(Ear))
	{
		return;
	}
	UpdateQuiet(Bodies);
	UpdateBeats(Bodies, Ear);
	if (bJumpedBack || Time >= M_NextCrawlTime)
	{
		M_NextCrawlTime = Time + CrawlSearchSeconds;
		UpdateCrawl(Field, Ear);
	}
	MoveCrawl(FMath::Max(Time - LastTime, UpdateSeconds));
	UpdateDanger(Bodies, Field, Ear);
}

// ---- Beats ----

const FPurpleDeathBeatLoop* APurpleDeathSpeaker::FindLoop(const FPurpleDeathBody& Body) const
{
	const bool bIsWarning = Body.OpenTime >= PurpleDeath::Never && Body.WarnTime < PurpleDeath::Never;
	if (bIsWarning)
	{
		return &M_Sounds->Warning;
	}
	if (not Body.GetIsAlive() || Body.Kind == EPurpleDeathBodyKind::Artery)
	{
		return nullptr;
	}
	return Body.Kind == EPurpleDeathBodyKind::Heart ? &M_Sounds->HeartBeat : &M_Sounds->NestBeat;
}

void APurpleDeathSpeaker::UpdateBeats(const TConstArrayView<FPurpleDeathBody> Bodies, const FVector& Ear)
{
	struct FNear
	{
		const FPurpleDeathBody* Body = nullptr;
		const FPurpleDeathBeatLoop* Loop = nullptr;
		float Distance = 0.f;
	};
	TArray<FNear, TInlineAllocator<8>> Nearest;
	for (const FPurpleDeathBody& Body : Bodies)
	{
		const FPurpleDeathBeatLoop* const Loop = FindLoop(Body);
		const float Distance = Loop != nullptr
			? FVector::Distance(Ear, Body.Location + FVector(0.f, 0.f, Loop->HeightCm)) : MAX_flt;
		if (Loop != nullptr && Distance < GetRange(*Loop))
		{
			Nearest.Add({&Body, Loop, Distance});
		}
	}
	Nearest.Sort([](const FNear& A, const FNear& B) { return A.Distance < B.Distance; });
	Nearest.SetNum(FMath::Min(Nearest.Num(), NumBeatVoices));

	for (int32 Index = 0; Index < NumBeatVoices; ++Index)
	{
		FBeatVoice& Voice = M_Beats[Index];
		const int32 Kept = Nearest.IndexOfByPredicate([&Voice](const FNear& Near)
		{
			return Near.Body->Id == Voice.BodyId && Near.Loop == Voice.Loop;
		});
		if (Voice.Loop != nullptr && Kept == INDEX_NONE)
		{
			StopBeat(Index);
		}
		if (Kept == INDEX_NONE)
		{
			continue;
		}
		const FPurpleDeathBody& Body = *Nearest[Kept].Body;
		if (Voice.bUsesGrowthClock)
		{
			const float Warned = FMath::Clamp((M_Time - Body.WarnTime) / FMath::Max(Body.WarnSeconds, 1.f), 0.f, 1.f);
			M_BeatComponents[Index]->SetVolumeMultiplier(
				Voice.Loop->Volume * FMath::Lerp(PurpleDeathSpeaker::FirstWarningShare, 1.f, Warned));
		}
		else if (GetIsDangerReady())
		{
			M_BeatComponents[Index]->SetVolumeMultiplier(
				Voice.Loop->Volume * FMath::Lerp(PurpleDeathSpeaker::LeastBeatShare, 1.f, M_Hush));
		}
		// Not playing: the engine took the voice for something louder.
		const bool bIsSilent = GetWorld()->GetAudioDevice().IsValid() && not M_BeatComponents[Index]->IsPlaying();
		if (bIsSilent || Voice.bHasToStartAgain)
		{
			StartBeat(Index, Body, *Voice.Loop);
			Voice.MayStartAgainTime = GetWorld()->GetTimeSeconds() + PurpleDeathSpeaker::StartAgainSeconds;
		}
		Nearest.RemoveAtSwap(Kept);
	}
	for (const FNear& Near : Nearest)
	{
		for (int32 Index = 0; Index < NumBeatVoices; ++Index)
		{
			if (M_Beats[Index].Loop == nullptr)
			{
				StartBeat(Index, *Near.Body, *Near.Loop);
				break;
			}
		}
	}
}

void APurpleDeathSpeaker::StartBeat(const int32 Index, const FPurpleDeathBody& Body, const FPurpleDeathBeatLoop& Loop)
{
	PlayBeat(M_Beats[Index], *M_BeatComponents[Index], Body, Loop, Body.Location);
}

void APurpleDeathSpeaker::PlayBeat(FBeatVoice& Voice, UAudioComponent& Component, const FPurpleDeathBody& Body,
                                   const FPurpleDeathBeatLoop& Loop, const FVector& Street)
{
	const float LoopSeconds = FMath::Max(Loop.Sound->Duration, 1.f);
	const int32 Beats = FMath::Max(Loop.Beats, 1);
	Voice.BodyId = Body.Id;
	Voice.Loop = &Loop;
	Voice.bUsesGrowthClock = &Loop == &M_Sounds->Warning;
	Voice.ClockStart = Voice.bUsesGrowthClock ? Body.WarnTime : 0.f;
	// The shocks of a warning have a fixed length, the beat of a body is in its material.
	const float BeatsPerSecond = not Voice.bUsesGrowthClock && Body.Organism.IsValid()
		? Body.Organism->GetBeatsPerSecond() : 0.f;
	Voice.LoopsPerSecond = BeatsPerSecond > 0.f ? double(BeatsPerSecond) / Beats : 1.0 / LoopSeconds;
	Voice.bHasToStartAgain = false;
	Voice.MayStartAgainTime = GetWorld()->GetTimeSeconds() + PurpleDeathSpeaker::FirstStartAgainSeconds;

	Component.SetWorldLocation(Street + FVector(0.f, 0.f, Loop.HeightCm));
	Component.SetSound(Loop.Sound);
	Component.SetVolumeMultiplier(Loop.Volume * (Voice.bUsesGrowthClock ? PurpleDeathSpeaker::FirstWarningShare : 1.f));
	Component.SetPitchMultiplier(float(Voice.LoopsPerSecond * LoopSeconds));
	Component.FadeIn(PurpleDeathSpeaker::BeatFadeInSeconds, 1.f, float(GetWantedShare(Voice) * LoopSeconds));
}

void APurpleDeathSpeaker::StopBeat(const int32 Index)
{
	M_Beats[Index] = FBeatVoice();
	M_BeatComponents[Index]->FadeOut(PurpleDeathSpeaker::BeatFadeOutSeconds, 0.f);
}

double APurpleDeathSpeaker::GetWantedShare(const FBeatVoice& Voice) const
{
	// The material beats with the world time, the shocks run with the growth.
	const double Clock = Voice.bUsesGrowthClock ? double(M_Time) - Voice.ClockStart : GetWorld()->GetTimeSeconds();
	return FMath::Frac(FMath::Max(Clock, 0.0) * Voice.LoopsPerSecond);
}

double APurpleDeathSpeaker::GetSecondsAhead(const double HeardShare, const double WantedShare, const int32 Beats,
                                            const float LoopSeconds)
{
	const double AheadInBeats = (HeardShare - WantedShare) * Beats;
	return (AheadInBeats - FMath::RoundToDouble(AheadInBeats)) * LoopSeconds / Beats;
}

float APurpleDeathSpeaker::GetCatchUpPitch(const double HeardShare, const double WantedShare, const int32 Beats,
                                           const float LoopSeconds)
{
	using namespace PurpleDeathSpeaker;
	const double AheadSeconds = GetSecondsAhead(HeardShare, WantedShare, Beats, LoopSeconds);
	if (FMath::Abs(AheadSeconds) < InStepSeconds)
	{
		return 1.f;
	}
	return float(1.0 - FMath::Clamp(AheadSeconds * PitchChangePerSecond, -MostPitchChange, MostPitchChange));
}

void APurpleDeathSpeaker::OnBeatHeard(const UAudioComponent* Component, const USoundWave* Wave, const float Share)
{
	const int32 Index = M_BeatComponents.IndexOfByPredicate([Component](const TObjectPtr<UAudioComponent>& Beat)
	{
		return Beat.Get() == Component;
	});
	if (Index == INDEX_NONE || GetBeatVoice(Index).Loop == nullptr || Wave != GetBeatVoice(Index).Loop->Sound)
	{
		return;
	}
	FBeatVoice& Voice = GetBeatVoice(Index);
	const int32 Beats = FMath::Max(Voice.Loop->Beats, 1);
	const double Heard = FMath::Frac(double(Share));
	const double Wanted = GetWantedShare(Voice);
	const float CatchUp = GetCatchUpPitch(Heard, Wanted, Beats, Wave->Duration);
	const bool bIsFarOff = FMath::Abs(GetSecondsAhead(Heard, Wanted, Beats, Wave->Duration))
		> PurpleDeathSpeaker::FarOffSeconds;
	Voice.bHasToStartAgain = bIsFarOff && GetWorld()->GetTimeSeconds() >= Voice.MayStartAgainTime;
	const float Pitch = float(Voice.LoopsPerSecond * Wave->Duration) * CatchUp;
	if (not FMath::IsNearlyEqual(M_BeatComponents[Index]->PitchMultiplier, Pitch))
	{
		M_BeatComponents[Index]->SetPitchMultiplier(Pitch);
	}
	UE_LOG(LogPurpleDeathSound, VeryVerbose, TEXT("PD_BEAT %s heard %.3f wanted %.3f s, pitch %.4f"),
	       *Voice.BodyId.ToString(), Heard * Wave->Duration, Wanted * Wave->Duration, CatchUp);
}

// ---- Crawl ----

TArray<FVector> APurpleDeathSpeaker::FindFrontNear(const FPurpleDeathField& Field, const float Time, const FVector& Ear,
                                                   const float RangeCm)
{
	using namespace PurpleDeathSpeaker;
	TArray<FVector> Front;
	const FIntPoint Size = Field.GetSize();
	const FIntPoint Middle(FMath::FloorToInt(Ear.X / PurpleDeath::CellCm) - Field.GetMinCell().X,
	                       FMath::FloorToInt(Ear.Y / PurpleDeath::CellCm) - Field.GetMinCell().Y);
	const int32 Radius = FMath::CeilToInt(RangeCm / PurpleDeath::CellCm);
	for (int32 Y = FMath::Max(Middle.Y - Radius, 0); Y <= FMath::Min(Middle.Y + Radius, Size.Y - 1); ++Y)
	{
		for (int32 X = FMath::Max(Middle.X - Radius, 0); X <= FMath::Min(Middle.X + Radius, Size.X - 1); ++X)
		{
			const int32 Index = Y * Size.X + X;
			const FPurpleDeathCell& Cell = Field.GetCell(Index);
			const bool bIsFront = Cell.Arrival > Time && Cell.Arrival < Time + FrontSeconds;
			const FVector Place(Field.GetCellCentre(Index), Cell.Height);
			if (bIsFront && FVector::Distance(Place, Ear) < RangeCm)
			{
				Front.Add(Place);
			}
		}
	}
	Front.Sort([&Ear](const FVector& A, const FVector& B)
	{
		return FVector::DistSquared(A, Ear) < FVector::DistSquared(B, Ear);
	});
	TArray<FVector> Places;
	for (const FVector& Place : Front)
	{
		if (Places.IsEmpty() || FVector::Dist2D(Places[0], Place) > CrawlApartCm)
		{
			Places.Add(Place);
		}
		if (Places.Num() == NumCrawlVoices)
		{
			break;
		}
	}
	return Places;
}

void APurpleDeathSpeaker::UpdateCrawl(const FPurpleDeathField& Field, const FVector& Ear)
{
	using namespace PurpleDeathSpeaker;
	const FPurpleDeathSound& Crawl = M_Sounds->Crawl;
	TArray<FVector> Places;
	if (IsValid(Crawl.Sound) && not Field.GetIsEmpty())
	{
		Places = FindFrontNear(Field, M_Time, Ear, GetRange(Crawl));
	}
	for (int32 Index = 0; Index < NumCrawlVoices; ++Index)
	{
		UAudioComponent* const Component = M_CrawlComponents[Index];
		if (Places.IsEmpty())
		{
			if (M_CrawlIsOn[Index])
			{
				Component->FadeOut(CrawlFadeOutSeconds, 0.f);
			}
			M_CrawlIsOn[Index] = false;
			continue;
		}
		// A voice stays with the piece of front it was at.
		int32 Best = 0;
		for (int32 Place = 1; M_CrawlIsOn[Index] && Place < Places.Num(); ++Place)
		{
			const FVector Here = Component->GetComponentLocation();
			Best = FVector::DistSquared(Places[Place], Here) < FVector::DistSquared(Places[Best], Here) ? Place : Best;
		}
		M_CrawlTargets[Index] = Places[Best] + FVector(0.f, 0.f, Crawl.HeightCm);
		Places.RemoveAt(Best);
		if (M_CrawlIsOn[Index])
		{
			continue;
		}
		M_CrawlIsOn[Index] = true;
		Component->SetWorldLocation(M_CrawlTargets[Index]);
		Component->SetSound(Crawl.Sound);
		Component->SetVolumeMultiplier(Crawl.Volume);
		// Two voices never play the same moment of the loop.
		Component->FadeIn(CrawlFadeInSeconds, 1.f, Crawl.Sound->Duration * Index / NumCrawlVoices);
	}
}

void APurpleDeathSpeaker::MoveCrawl(const float Seconds)
{
	for (int32 Index = 0; Index < NumCrawlVoices; ++Index)
	{
		if (M_CrawlIsOn[Index])
		{
			UAudioComponent* const Component = M_CrawlComponents[Index];
			Component->SetWorldLocation(FMath::VInterpConstantTo(Component->GetComponentLocation(), M_CrawlTargets[Index],
			                                                     Seconds, PurpleDeathSpeaker::CrawlCmPerSecond));
			if (GetIsDangerReady())
			{
				Component->SetVolumeMultiplier(M_Sounds->Crawl.Volume * M_Hush * M_Duck);
			}
		}
	}
}

// ---- Single sounds ----

bool APurpleDeathSpeaker::PlayCue(const EPurpleDeathCue Cue, const FVector& Street, const float AgeSeconds, const float Volume)
{
	FVector Ear;
	if (not IsValid(M_Sounds) || not FindEar(Ear))
	{
		return false;
	}
	if (Cue >= EPurpleDeathCue::FirstDanger)
	{
		return PlayDangerCue(Cue, Street, AgeSeconds, Volume, Ear);
	}
	const FPurpleDeathSound& Entry = M_Sounds->GetCue(Cue);
	const bool bIsInRange = FVector::Distance(Ear, Street + FVector(0.f, 0.f, Entry.HeightCm)) < GetRange(Entry);
	return bIsInRange && PlayBodySound(Cue, Entry, Street, 1.f);
}

bool APurpleDeathSpeaker::PlayBodySound(const EPurpleDeathCue Cue, const FPurpleDeathSound& Entry, const FVector& Street,
                                        const float Pitch)
{
	const FVector Location = Street + FVector(0.f, 0.f, Entry.HeightCm);
	int32 Chosen = 0;
	for (int32 Index = 0; Index < NumCueVoices; ++Index)
	{
		const bool bIsFree = M_Cues[Index].EndTime <= M_Time;
		if (bIsFree)
		{
			Chosen = Index;
			break;
		}
		Chosen = M_Cues[Index].Cue < M_Cues[Chosen].Cue ? Index : Chosen;
	}
	FCueVoice& Voice = M_Cues[Chosen];
	if (Voice.EndTime > M_Time && Voice.Cue > Cue)
	{
		return false;
	}
	Voice.Cue = Cue;
	Voice.EndTime = M_Time + Entry.Sound->Duration / Pitch;
	++M_NumCuesPlayed;
	UAudioComponent* const Component = M_CueComponents[Chosen];
	Component->SetWorldLocation(Location);
	Component->SetSound(Entry.Sound);
	Component->SetVolumeMultiplier(Entry.Volume);
	Component->SetPitchMultiplier(Pitch);
	Component->Play();
	UE_LOG(LogPurpleDeathSound, Verbose, TEXT("PD_CUE %s at %s"), *Entry.Sound->GetName(), *Location.ToCompactString());
	return true;
}

int32 APurpleDeathSpeaker::GetNumBeats() const
{
	int32 Count = 0;
	for (const FBeatVoice& Voice : M_Beats)
	{
		Count += Voice.Loop != nullptr ? 1 : 0;
	}
	return Count;
}

int32 APurpleDeathSpeaker::GetNumCrawls() const
{
	int32 Count = 0;
	for (const bool bIsOn : M_CrawlIsOn)
	{
		Count += bIsOn ? 1 : 0;
	}
	return Count;
}

int32 APurpleDeathSpeaker::GetNumCues() const
{
	int32 Count = 0;
	for (const FCueVoice& Voice : M_Cues)
	{
		Count += Voice.EndTime > M_Time ? 1 : 0;
	}
	return Count;
}
