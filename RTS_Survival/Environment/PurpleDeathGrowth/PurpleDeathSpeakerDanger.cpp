// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PurpleDeathSpeaker.h"

#include "Algo/Sort.h"
#include "AudioDevice.h"
#include "Components/AudioComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "PurpleDeathField.h"
#include "PurpleDeathSpeakerLog.h"
#include "PurpleDeathTypes.h"
#include "Sound/SoundWave.h"

// What is only heard of a dangerous growth: spines, cords, eaten ruins, swallowed vehicles and the life of the cover.
namespace PurpleDeathDanger
{
	constexpr float FadeInSeconds = 0.8f;
	constexpr float FadeOutSeconds = 0.8f;
	constexpr float StopSeconds = 0.12f;

	// The silence before a surge: gone at SilentSeconds before it, back ReturnSeconds after it.
	constexpr float HushSeconds = 7.f;
	constexpr float SilentSeconds = 4.f;
	constexpr float ReturnSeconds = 4.f;
	// Largest change per update, so nothing jumps.
	constexpr float QuietStep = 0.12f;
	constexpr float DuckedShare = 0.4f;

	// The same thing at the same place again within this time is one sound: a machine gun on a spine, a squad on thorns.
	constexpr float SameSeconds = 0.4f;
	// Several tanks shoot at a nest at once; a groan for every shell would be a drum.
	constexpr float SameNestHitSeconds = 1.f;
	constexpr float SameCm = 250.f;
	constexpr float StopWithinCm = 800.f;
	constexpr float PitchSpread = 0.05f;

	// A grip is quiet and dull at first, loud and bright at the end.
	constexpr float FirstGripShare = 0.35f;
	constexpr float FirstGripPitch = 0.94f;
	constexpr float LastGripPitch = 1.06f;
	constexpr float FirstGripHz = 1400.f;
	constexpr float LastGripHz = 16000.f;

	constexpr float BreathSearchSeconds = 1.f;
	constexpr int32 BreathCellStep = 3;
	constexpr float LeastBreathArea = 400.f;
	constexpr float FullBreathArea = 8000.f;
	constexpr float FirstBreathPitch = 1.08f;
	constexpr float LastBreathPitch = 0.88f;
	constexpr float BreathStep = 0.05f;
	constexpr float LeastBreath = 0.02f;

	constexpr float CallArea = 1200.f;
	constexpr float AnswerArea = 5000.f;
	constexpr float DeepestCallArea = 15000.f;
	// Out of four stretches of time this many are silent.
	constexpr int32 SilentSlotsOfFour = 1;
	constexpr float CallAfterOpenSeconds = 25.f;
	constexpr float CallAfterSurgeSeconds = 10.f;
	constexpr float OldCallSeconds = 1.f;
	// A cord that is out of step starts again at most this often, like the beats of the bodies.
	constexpr double CordStartAgainSeconds = 10.0;

	uint32 MixSeed(const int32 Slot, const uint32 Salt)
	{
		return HashCombineFast(GetTypeHash(Slot), GetTypeHash(Salt * 7919u + 13u));
	}

	// 0 to 1, the same on every PC.
	float GetChance(const int32 Slot, const uint32 Salt)
	{
		return FRandomStream(int32(MixSeed(Slot, Salt))).GetFraction();
	}

	constexpr int32 KindsOfSpine = 4;

	// The four spines of one moment count the same.
	int32 GetRank(const EPurpleDeathCue Cue)
	{
		for (uint8 Moment = 0; Moment <= uint8(EPurpleDeathSpineMoment::Warning); ++Moment)
		{
			const int32 First = int32(PurpleDeathSounds::GetSpineCue(0, EPurpleDeathSpineMoment(Moment)));
			if (int32(Cue) >= First && int32(Cue) < First + KindsOfSpine)
			{
				return First;
			}
		}
		return int32(Cue);
	}

	bool GetIsWarning(const EPurpleDeathCue Cue)
	{
		return Cue >= EPurpleDeathCue::LancetWindUp && Cue < EPurpleDeathCue::Count;
	}

	// These end at a moment that is seen, so their length may not change.
	bool GetHasFixedLength(const EPurpleDeathCue Cue)
	{
		return GetIsWarning(Cue) || Cue == EPurpleDeathCue::RuinStrains || Cue == EPurpleDeathCue::VehicleTaken;
	}

	bool GetIsNestHit(const EPurpleDeathCue Cue)
	{
		return Cue == EPurpleDeathCue::NestShielded || Cue == EPurpleDeathCue::NestWound;
	}

	bool GetIsClench(const EPurpleDeathCue Cue)
	{
		return Cue == EPurpleDeathCue::NestClench || Cue == EPurpleDeathCue::NestClenchDeep;
	}

	float StepTo(const float Now, const float Wanted, const float Step)
	{
		return Now + FMath::Clamp(Wanted - Now, -Step, Step);
	}
}

void APurpleDeathSpeaker::SetScene(const TConstArrayView<FPurpleDeathGrip> Grips, const float CoveredSquareMetres)
{
	M_Grips = Grips;
	M_CoveredSquareMetres = CoveredSquareMetres;
	if (not GetIsDangerReady())
	{
		LoadDanger();
	}
}

void APurpleDeathSpeaker::LoadDanger()
{
	if (not IsValid(M_Sounds) || M_Sounds->Danger.IsNull())
	{
		return;
	}
	if (not M_DangerLoad.IsValid())
	{
		M_DangerLoad = UAssetManager::GetStreamableManager().RequestAsyncLoad(M_Sounds->Danger.ToSoftObjectPath());
	}
	if (AddDangerVoice())
	{
		return;
	}
	UPurpleDeathDangerSoundSet* const Loaded = M_DangerLoad.IsValid()
		? Cast<UPurpleDeathDangerSoundSet>(M_DangerLoad->GetLoadedAsset()) : nullptr;
	if (not IsValid(Loaded))
	{
		return;
	}
	M_Danger = Loaded;
	UE_LOG(LogPurpleDeathSound, Verbose, TEXT("PD_DANGER ready, growth time %.2f"), M_Time);
}

bool APurpleDeathSpeaker::AddDangerVoice()
{
	if (M_DangerComponents.Num() < NumDangerCueVoices)
	{
		AddVoices(1, M_DangerComponents);
		return true;
	}
	if (M_GripComponents.Num() < NumGripVoices)
	{
		AddVoices(1, M_GripComponents);
		return true;
	}
	if (M_BreathComponents.Num() < NumBreathVoices)
	{
		AddVoices(1, M_BreathComponents);
		return true;
	}
	if (M_BeatComponents.Num() < NumBeatVoices + NumCordVoices)
	{
		AddVoices(1, M_BeatComponents);
		(void)M_BeatComponents.Last()->OnAudioPlaybackPercentNative.AddUObject(this, &APurpleDeathSpeaker::OnBeatHeard);
		return true;
	}
	return false;
}

void APurpleDeathSpeaker::UpdateDanger(const TConstArrayView<FPurpleDeathBody> Bodies, const FPurpleDeathField& Field,
                                       const FVector& Ear)
{
	if (not GetIsDangerReady())
	{
		return;
	}
	UpdateCord(Bodies, Ear);
	UpdateGrips(Ear);
	UpdateBreath(Field, Ear);
	UpdateCalls(Bodies, Ear);
}

// ---- Silence ----

float APurpleDeathSpeaker::GetWantedHush(const TConstArrayView<FPurpleDeathBody> Bodies, const float Time)
{
	using namespace PurpleDeathDanger;
	float Hush = 1.f;
	for (const FPurpleDeathBody& Body : Bodies)
	{
		if (not Body.GetIsAlive())
		{
			continue;
		}
		if (Body.NextSurgeTime < PurpleDeath::Never)
		{
			const float Left = Body.NextSurgeTime - Time;
			Hush = FMath::Min(Hush, FMath::Clamp((Left - SilentSeconds) / (HushSeconds - SilentSeconds), 0.f, 1.f));
		}
		if (Body.LastSurgeTime <= Time)
		{
			Hush = FMath::Min(Hush, FMath::Clamp((Time - Body.LastSurgeTime) / ReturnSeconds, 0.f, 1.f));
		}
	}
	return Hush;
}

void APurpleDeathSpeaker::UpdateQuiet(const TConstArrayView<FPurpleDeathBody> Bodies)
{
	using namespace PurpleDeathDanger;
	if (not GetIsDangerReady())
	{
		return;
	}
	const float Wanted = GetWantedHush(Bodies, M_Time);
	if (Wanted <= 0.f && M_Hush > 0.f && M_Hush <= QuietStep)
	{
		UE_LOG(LogPurpleDeathSound, Verbose, TEXT("PD_HUSH %.2f silent"), M_Time);
	}
	M_Hush = StepTo(M_Hush, Wanted, QuietStep);
	bool bIsWarned = false;
	for (const FDangerVoice& Voice : M_DangerCues)
	{
		bIsWarned |= Voice.EndTime > M_Time && GetIsWarning(Voice.Cue);
	}
	M_Duck = StepTo(M_Duck, bIsWarned ? DuckedShare : 1.f, QuietStep);
}

// ---- Cord ----

const FPurpleDeathGrip* APurpleDeathSpeaker::FindNearestCord(const TConstArrayView<FPurpleDeathBody> Bodies,
                                                             const FVector& Ear) const
{
	const FPurpleDeathGrip* Nearest = nullptr;
	float Best = GetRange(M_Danger->Cord);
	for (const FPurpleDeathGrip& Grip : M_Grips)
	{
		const float Distance = FVector::Distance(Grip.Location, Ear);
		if (Grip.Kind != EPurpleDeathGripKind::RootCord || Distance >= Best)
		{
			continue;
		}
		const bool bIsNestAlive = Bodies.ContainsByPredicate([&Grip](const FPurpleDeathBody& Body)
		{
			return Body.Id == Grip.Body && Body.GetIsAlive();
		});
		if (bIsNestAlive)
		{
			Nearest = &Grip;
			Best = Distance;
		}
	}
	return Nearest;
}

void APurpleDeathSpeaker::UpdateCord(const TConstArrayView<FPurpleDeathBody> Bodies, const FVector& Ear)
{
	UAudioComponent& Component = *M_BeatComponents[NumBeatVoices];
	const FPurpleDeathGrip* const Cord = FindNearestCord(Bodies, Ear);
	if (Cord == nullptr)
	{
		if (M_Cord.Loop != nullptr)
		{
			M_Cord = FBeatVoice();
			M_CordKey = INDEX_NONE;
			Component.FadeOut(PurpleDeathDanger::FadeOutSeconds, 0.f);
		}
		return;
	}
	// The cords of one nest pull at the same moment: the voice only moves over. Another nest has another beat.
	const bool bIsSilent = GetWorld()->GetAudioDevice().IsValid() && not Component.IsPlaying();
	const bool bIsNew = M_Cord.Loop == nullptr || M_Cord.BodyId != Cord->Body;
	const bool bHasToStart = bIsNew || bIsSilent || M_Cord.bHasToStartAgain;
	if (bHasToStart)
	{
		const FPurpleDeathBody* const Nest = Bodies.FindByPredicate([Cord](const FPurpleDeathBody& Body)
		{
			return Body.Id == Cord->Body;
		});
		PlayBeat(M_Cord, Component, *Nest, M_Danger->Cord, Cord->Location);
		if (not bIsNew)
		{
			M_Cord.MayStartAgainTime = GetWorld()->GetTimeSeconds() + PurpleDeathDanger::CordStartAgainSeconds;
		}
		UE_LOG(LogPurpleDeathSound, Verbose, TEXT("PD_CORD %.2f %s"), M_Time, *Cord->Body.ToString());
	}
	M_CordKey = Cord->Key;
	Component.SetWorldLocation(Cord->Location + FVector(0.f, 0.f, M_Danger->Cord.HeightCm));
	Component.SetVolumeMultiplier(M_Danger->Cord.Volume * M_Hush * M_Duck);
}

// ---- Ruins and vehicles ----

const FPurpleDeathSound& APurpleDeathSpeaker::GetGripSound(const EPurpleDeathGripKind Kind) const
{
	return Kind == EPurpleDeathGripKind::CoatedVehicle ? M_Danger->VehicleClimb : M_Danger->RuinGnaw;
}

TArray<FPurpleDeathGrip> APurpleDeathSpeaker::ChooseGrips(const FVector& Ear) const
{
	// The nearest vehicle, the nearest ruin, then whatever is next.
	TArray<FPurpleDeathGrip> Chosen;
	TArray<const FPurpleDeathGrip*> Near;
	for (const FPurpleDeathGrip& Grip : M_Grips)
	{
		const bool bIsInRange = Grip.Kind != EPurpleDeathGripKind::RootCord &&
			FVector::Distance(Grip.Location, Ear) < GetRange(GetGripSound(Grip.Kind));
		if (bIsInRange)
		{
			Near.Add(&Grip);
		}
	}
	Algo::Sort(Near, [&Ear](const FPurpleDeathGrip* A, const FPurpleDeathGrip* B)
	{
		return FVector::DistSquared(A->Location, Ear) < FVector::DistSquared(B->Location, Ear);
	});
	const auto TakeFirst = [&Near, &Chosen](const TFunctionRef<bool(const FPurpleDeathGrip*)> Fits)
	{
		const int32 Index = Near.IndexOfByPredicate(Fits);
		if (Index != INDEX_NONE && Chosen.Num() < NumGripVoices)
		{
			Chosen.Add(*Near[Index]);
			Near.RemoveAt(Index);
		}
	};
	TakeFirst([](const FPurpleDeathGrip* Grip) { return Grip->Kind == EPurpleDeathGripKind::CoatedVehicle; });
	TakeFirst([](const FPurpleDeathGrip* Grip) { return Grip->Kind == EPurpleDeathGripKind::EatenRuin; });
	TakeFirst([](const FPurpleDeathGrip*) { return true; });
	return Chosen;
}

void APurpleDeathSpeaker::UpdateGrips(const FVector& Ear)
{
	TArray<FPurpleDeathGrip> Chosen = ChooseGrips(Ear);
	const bool bCanBeSilent = GetWorld()->GetAudioDevice().IsValid();
	// First the voices that go on, so nobody loses one that is still wanted.
	bool bIsServed[NumGripVoices] = {};
	for (int32 Index = 0; Index < NumGripVoices; ++Index)
	{
		const FGripVoice& Voice = M_GripVoices[Index];
		const int32 Kept = Chosen.IndexOfByPredicate([&Voice](const FPurpleDeathGrip& Grip)
		{
			return Voice.bIsOn && Grip.Kind == Voice.Kind && Grip.Key == Voice.Key;
		});
		if (Kept == INDEX_NONE)
		{
			continue;
		}
		if (bCanBeSilent && not M_GripComponents[Index]->IsPlaying())
		{
			StartGrip(Index, Chosen[Kept]);
		}
		SetGripTone(Index, Chosen[Kept]);
		Chosen.RemoveAt(Kept);
		bIsServed[Index] = true;
	}
	for (int32 Index = 0; Index < NumGripVoices; ++Index)
	{
		if (bIsServed[Index])
		{
			continue;
		}
		if (not Chosen.IsEmpty())
		{
			StartGrip(Index, Chosen[0]);
			Chosen.RemoveAt(0);
		}
		else if (M_GripVoices[Index].bIsOn)
		{
			M_GripComponents[Index]->FadeOut(PurpleDeathDanger::FadeOutSeconds, 0.f);
			M_GripVoices[Index] = FGripVoice();
		}
	}
}

void APurpleDeathSpeaker::StartGrip(const int32 Index, const FPurpleDeathGrip& Grip)
{
	const FPurpleDeathSound& Entry = GetGripSound(Grip.Kind);
	M_GripVoices[Index] = {Grip.Kind, Grip.Key, true};
	UAudioComponent* const Component = M_GripComponents[Index];
	Component->SetSound(Entry.Sound);
	SetGripTone(Index, Grip);
	Component->FadeIn(PurpleDeathDanger::FadeInSeconds, 1.f, Entry.Sound->Duration * Index / NumGripVoices);
	UE_LOG(LogPurpleDeathSound, Verbose, TEXT("PD_GRIP %.2f %s key %d share %.2f"), M_Time, *Entry.Sound->GetName(),
	       Grip.Key, Grip.Share);
}

void APurpleDeathSpeaker::SetGripTone(const int32 Index, const FPurpleDeathGrip& Grip) const
{
	using namespace PurpleDeathDanger;
	const FPurpleDeathSound& Entry = GetGripSound(Grip.Kind);
	const float Share = FMath::Clamp(Grip.Share, 0.f, 1.f);
	UAudioComponent* const Component = M_GripComponents[Index];
	Component->SetWorldLocation(Grip.Location + FVector(0.f, 0.f, Entry.HeightCm));
	Component->SetVolumeMultiplier(Entry.Volume * FMath::Lerp(FirstGripShare, 1.f, Share) * M_Hush * M_Duck);
	Component->SetPitchMultiplier(FMath::Lerp(FirstGripPitch, LastGripPitch, Share));
	Component->SetLowPassFilterEnabled(true);
	Component->SetLowPassFilterFrequency(FirstGripHz * FMath::Pow(LastGripHz / FirstGripHz, Share));
}

// ---- Life of the cover ----

void APurpleDeathSpeaker::FindBreath(const FPurpleDeathField& Field, const FVector& Ear)
{
	using namespace PurpleDeathDanger;
	const FIntPoint Size = Field.GetSize();
	const FIntPoint Middle(FMath::FloorToInt(Ear.X / PurpleDeath::CellCm) - Field.GetMinCell().X,
	                       FMath::FloorToInt(Ear.Y / PurpleDeath::CellCm) - Field.GetMinCell().Y);
	const float RangeCm = GetRange(M_Danger->Breath);
	const int32 Radius = FMath::CeilToInt(RangeCm / PurpleDeath::CellCm);
	int32 NumAsked = 0;
	int32 NumCovered = 0;
	FVector Sum = FVector::ZeroVector;
	for (int32 Y = Middle.Y - Radius; Y <= Middle.Y + Radius; Y += BreathCellStep)
	{
		for (int32 X = Middle.X - Radius; X <= Middle.X + Radius; X += BreathCellStep)
		{
			++NumAsked;
			if (X < 0 || Y < 0 || X >= Size.X || Y >= Size.Y)
			{
				continue;
			}
			const int32 Index = Y * Size.X + X;
			const FPurpleDeathCell& Cell = Field.GetCell(Index);
			if (FPurpleDeathField::GetIsCellCovered(Cell, M_Time))
			{
				++NumCovered;
				Sum += FVector(Field.GetCellCentre(Index), Cell.Height);
			}
		}
	}
	const float Area = FMath::Clamp((M_CoveredSquareMetres - LeastBreathArea) / (FullBreathArea - LeastBreathArea), 0.f, 1.f);
	M_BreathShare = NumCovered > 0 ? Area * FMath::Sqrt(float(NumCovered) / NumAsked) : 0.f;
	if (NumCovered > 0)
	{
		M_BreathComponents[0]->SetWorldLocation(Sum / NumCovered + FVector(0.f, 0.f, M_Danger->Breath.HeightCm));
	}
}

void APurpleDeathSpeaker::UpdateBreath(const FPurpleDeathField& Field, const FVector& Ear)
{
	using namespace PurpleDeathDanger;
	const FPurpleDeathSound& Breath = M_Danger->Breath;
	if (not IsValid(Breath.Sound) || Field.GetIsEmpty())
	{
		return;
	}
	if (M_Time >= M_NextBreathSearch || M_NextBreathSearch > M_Time + BreathSearchSeconds)
	{
		M_NextBreathSearch = M_Time + BreathSearchSeconds;
		FindBreath(Field, Ear);
	}
	UAudioComponent* const Component = M_BreathComponents[0];
	if (M_BreathShare < LeastBreath)
	{
		if (bM_IsBreathing)
		{
			Component->FadeOut(FadeOutSeconds, 0.f);
		}
		bM_IsBreathing = false;
		return;
	}
	const float Now = bM_IsBreathing ? Component->VolumeMultiplier : 0.f;
	Component->SetVolumeMultiplier(StepTo(Now, Breath.Volume * M_BreathShare * M_Hush * M_Duck, BreathStep));
	const float Area = FMath::Clamp(M_CoveredSquareMetres / FullBreathArea, 0.f, 1.f);
	Component->SetPitchMultiplier(FMath::Lerp(FirstBreathPitch, LastBreathPitch, Area));
	const bool bIsSilent = GetWorld()->GetAudioDevice().IsValid() && not Component->IsPlaying();
	if (bM_IsBreathing && not bIsSilent)
	{
		return;
	}
	bM_IsBreathing = true;
	Component->SetSound(Breath.Sound);
	// The growth clock: both PCs hear the same breath.
	Component->FadeIn(FadeInSeconds, 1.f, FMath::Fmod(FMath::Max(M_Time, 0.f), Breath.Sound->Duration));
	UE_LOG(LogPurpleDeathSound, Verbose, TEXT("PD_BREATH %.2f share %.2f"), M_Time, M_BreathShare);
}

TArray<APurpleDeathSpeaker::FCall> APurpleDeathSpeaker::PlanCalls(const TConstArrayView<FPurpleDeathBody> Bodies,
                                                                  const int32 Slot, const float CoveredSquareMetres)
{
	using namespace PurpleDeathDanger;
	enum ESalt : uint32 { SaltSilent = 1, SaltTime, SaltWho, SaltAnswer };
	constexpr int32 SlotsInTurn = 4;
	constexpr float Edge = 0.1f;
	constexpr float FirstAnswerSeconds = 5.f;
	constexpr float AnswerSpread = 4.f;
	TArray<FCall> Calls;
	const bool bIsSilentSlot = GetChance(Slot, SaltSilent) * SlotsInTurn < SilentSlotsOfFour;
	if (CoveredSquareMetres < CallArea || bIsSilentSlot)
	{
		return Calls;
	}
	const float Time = (Slot + FMath::Lerp(Edge, 1.f - 2.f * Edge, GetChance(Slot, SaltTime))) * CallSlotSeconds;
	TArray<FName> Callers;
	for (const FPurpleDeathBody& Body : Bodies)
	{
		const bool bCanCall = Body.GetIsAlive() && Body.Kind != EPurpleDeathBodyKind::Artery &&
			Time > Body.OpenTime + CallAfterOpenSeconds;
		if (bCanCall)
		{
			Callers.Add(Body.Id);
		}
	}
	if (Callers.IsEmpty())
	{
		return Calls;
	}
	// A guest that came back may hold the bodies in another order.
	Callers.Sort(FNameLexicalLess());
	const int32 First = FMath::Min(int32(GetChance(Slot, SaltWho) * Callers.Num()), Callers.Num() - 1);
	Calls.Add({Callers[First], Time, false});
	if (CoveredSquareMetres >= AnswerArea && Callers.Num() > 1)
	{
		const FName Other = Callers[(First + 1) % Callers.Num()];
		Calls.Add({Other, Time + FirstAnswerSeconds + AnswerSpread * GetChance(Slot, SaltAnswer), true});
	}
	return Calls;
}

void APurpleDeathSpeaker::UpdateCalls(const TConstArrayView<FPurpleDeathBody> Bodies, const FVector& Ear)
{
	const int32 Slot = FMath::FloorToInt(M_Time / CallSlotSeconds);
	if (Slot != M_LastCallSlot)
	{
		M_LastCallSlot = Slot;
		M_DueCalls = PlanCalls(Bodies, Slot, M_CoveredSquareMetres);
	}
	for (int32 Index = M_DueCalls.Num() - 1; Index >= 0; --Index)
	{
		const FCall Call = M_DueCalls[Index];
		if (M_Time < Call.Time)
		{
			continue;
		}
		M_DueCalls.RemoveAt(Index);
		const FPurpleDeathBody* const Body = Bodies.FindByPredicate([&Call](const FPurpleDeathBody& Other)
		{
			return Other.Id == Call.Body && Other.GetIsAlive();
		});
		if (Body != nullptr && M_Time - Call.Time < PurpleDeathDanger::OldCallSeconds)
		{
			PlayCall(Call, *Body, Ear);
		}
	}
}

void APurpleDeathSpeaker::PlayCall(const FCall& Call, const FPurpleDeathBody& Body, const FVector& Ear)
{
	using namespace PurpleDeathDanger;
	constexpr float AnswerPitch = 0.92f;
	const bool bIsJustAfterSurge = Body.LastSurgeTime <= M_Time && M_Time - Body.LastSurgeTime < CallAfterSurgeSeconds;
	if (M_Danger->Calls.IsEmpty() || M_Hush < 1.f || M_Duck < 1.f || bIsJustAfterSurge)
	{
		return;
	}
	const float Depth = FMath::Clamp((M_CoveredSquareMetres - CallArea) / (DeepestCallArea - CallArea), 0.f, 1.f);
	const int32 Last = M_Danger->Calls.Num() - 1;
	const FPurpleDeathSound& Entry = M_Danger->Calls[FMath::Min(int32(Depth * M_Danger->Calls.Num()), Last)];
	if (FVector::Distance(Ear, Body.Location) >= GetRange(Entry))
	{
		return;
	}
	if (PlayBodySound(EPurpleDeathCue::DistantCall, Entry, Body.Location, Call.bIsAnswer ? AnswerPitch : 1.f))
	{
		++M_NumCalls;
	}
}

// ---- Single sounds ----

bool APurpleDeathSpeaker::GetHasJustPlayed(const EPurpleDeathCue Cue, const FVector& Street) const
{
	using namespace PurpleDeathDanger;
	const bool bIsNestHit = GetIsNestHit(Cue);
	const float Seconds = bIsNestHit ? SameNestHitSeconds : SameSeconds;
	for (const FDangerVoice& Voice : M_DangerCues)
	{
		const bool bIsSame = Voice.Cue == Cue && M_Time >= Voice.StartTime && M_Time - Voice.StartTime < Seconds &&
			FVector::DistSquared(Voice.Street, Street) < FMath::Square(SameCm);
		// A nest that cramps does not groan for every hit as well.
		const bool bIsCramped = bIsNestHit && GetIsClench(Voice.Cue) && Voice.EndTime > M_Time &&
			FVector::DistSquared(Voice.Street, Street) < FMath::Square(SameCm);
		if (bIsSame || bIsCramped)
		{
			return true;
		}
	}
	return false;
}

int32 APurpleDeathSpeaker::FindDangerVoice(const EPurpleDeathCue Cue, const FVector& Street, const FVector& Ear) const
{
	using namespace PurpleDeathDanger;
	int32 Chosen = INDEX_NONE;
	int32 LeastRank = GetRank(Cue);
	float Furthest = FVector::DistSquared(Street, Ear);
	for (int32 Index = 0; Index < NumDangerCueVoices; ++Index)
	{
		const FDangerVoice& Voice = M_DangerCues[Index];
		if (Voice.EndTime <= M_Time)
		{
			return Index;
		}
		// The least important goes; among equals the furthest, and only for something nearer.
		const int32 Rank = GetRank(Voice.Cue);
		const float Distance = FVector::DistSquared(Voice.Street, Ear);
		if (Rank < LeastRank || (Rank == LeastRank && Distance > Furthest))
		{
			Chosen = Index;
			LeastRank = Rank;
			Furthest = Distance;
		}
	}
	return Chosen;
}

bool APurpleDeathSpeaker::PlayDangerCue(const EPurpleDeathCue Cue, const FVector& Street, const float AgeSeconds,
                                        const float Volume, const FVector& Ear)
{
	using namespace PurpleDeathDanger;
	const FPurpleDeathTakes* const Entry = GetIsDangerReady() ? M_Danger->FindCue(Cue) : nullptr;
	if (Entry == nullptr || not IsValid(Entry->Sound))
	{
		return false;
	}
	const int32 DyingSpine = int32(Cue) - int32(EPurpleDeathCue::LancetDeath);
	if (DyingSpine >= 0 && DyingSpine < KindsOfSpine)
	{
		// It will not strike any more.
		StopCue(PurpleDeathSounds::GetSpineCue(DyingSpine, EPurpleDeathSpineMoment::WindUp), Street);
	}
	if (GetIsClench(Cue))
	{
		StopCue(EPurpleDeathCue::NestShielded, Street);
		StopCue(EPurpleDeathCue::NestWound, Street);
	}
	const FVector Location = Street + FVector(0.f, 0.f, Entry->HeightCm);
	if (FVector::Distance(Ear, Location) >= GetRange(*Entry) || GetHasJustPlayed(Cue, Street))
	{
		return false;
	}
	const int32 Chosen = FindDangerVoice(Cue, Street, Ear);
	// From the time and place of the event, so both PCs play the same take.
	const uint32 Seed = HashCombineFast(GetTypeHash(FMath::RoundToInt((M_Time - AgeSeconds) * 2.f)),
	                                    GetTypeHash(FIntPoint(FMath::RoundToInt(Street.X / 100.f), FMath::RoundToInt(Street.Y / 100.f))));
	USoundWave* const Take = Entry->GetTake(Seed);
	const float Age = FMath::Max(AgeSeconds, 0.f);
	if (Chosen == INDEX_NONE || Age >= Take->Duration)
	{
		return false;
	}
	const float Pitch = GetHasFixedLength(Cue)
		? 1.f : 1.f + PitchSpread * FRandomStream(int32(Seed)).FRandRange(-1.f, 1.f);
	M_DangerCues[Chosen] = {Cue, Street, M_Time, M_Time + (Take->Duration - Age) / Pitch};
	++M_NumCuesPlayed;
	UAudioComponent* const Component = M_DangerComponents[Chosen];
	Component->SetWorldLocation(Location);
	Component->SetSound(Take);
	Component->SetVolumeMultiplier(Entry->Volume * Volume);
	Component->SetPitchMultiplier(Pitch);
	Component->Play(Age);
	UE_LOG(LogPurpleDeathSound, Verbose, TEXT("PD_CUE %s at %s, growth time %.2f, age %.2f, voice %d, volume %.2f"), *Take->GetName(),
	       *Location.ToCompactString(), M_Time, Age, Chosen, Volume);
	return true;
}

void APurpleDeathSpeaker::StopCue(const EPurpleDeathCue Cue, const FVector& Street)
{
	using namespace PurpleDeathDanger;
	for (int32 Index = 0; Index < NumDangerCueVoices; ++Index)
	{
		FDangerVoice& Voice = M_DangerCues[Index];
		const bool bIsIt = Voice.Cue == Cue && Voice.EndTime > M_Time &&
			FVector::DistSquared(Voice.Street, Street) < FMath::Square(StopWithinCm);
		if (bIsIt)
		{
			M_DangerComponents[Index]->FadeOut(StopSeconds, 0.f);
			Voice.EndTime = M_Time;
		}
	}
}

int32 APurpleDeathSpeaker::GetNumDangerCues() const
{
	int32 Count = 0;
	for (const FDangerVoice& Voice : M_DangerCues)
	{
		Count += Voice.EndTime > M_Time ? 1 : 0;
	}
	return Count;
}

int32 APurpleDeathSpeaker::GetNumGrips() const
{
	int32 Count = 0;
	for (const FGripVoice& Voice : M_GripVoices)
	{
		Count += Voice.bIsOn ? 1 : 0;
	}
	return Count;
}

bool APurpleDeathSpeaker::GetIsPlaying(const EPurpleDeathCue Cue) const
{
	for (const FDangerVoice& Voice : M_DangerCues)
	{
		if (Voice.Cue == Cue && Voice.EndTime > M_Time)
		{
			return true;
		}
	}
	return false;
}
