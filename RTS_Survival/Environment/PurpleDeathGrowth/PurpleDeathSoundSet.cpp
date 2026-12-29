// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PurpleDeathSoundSet.h"

#include "Sound/SoundWave.h"

EPurpleDeathCue PurpleDeathSounds::GetSpineCue(const int32 SpineKind, const EPurpleDeathSpineMoment Moment)
{
	constexpr int32 LastKind = 3;
	const auto Pick = [SpineKind](const EPurpleDeathCue Lancet)
	{
		return EPurpleDeathCue(uint8(Lancet) + uint8(FMath::Clamp(SpineKind, 0, LastKind)));
	};
	switch (Moment)
	{
	case EPurpleDeathSpineMoment::Death: return Pick(EPurpleDeathCue::LancetDeath);
	case EPurpleDeathSpineMoment::BreakOut: return Pick(EPurpleDeathCue::LancetBreakOut);
	case EPurpleDeathSpineMoment::Strike: return Pick(EPurpleDeathCue::LancetStrike);
	case EPurpleDeathSpineMoment::WindUp: return Pick(EPurpleDeathCue::LancetWindUp);
	case EPurpleDeathSpineMoment::Warning: return Pick(EPurpleDeathCue::LancetWarning);
	default: return Pick(EPurpleDeathCue::LancetHurt);
	}
}

USoundWave* FPurpleDeathTakes::GetTake(const uint32 Random) const
{
	const uint32 Take = Random % uint32(OtherTakes.Num() + 1);
	const bool bIsOther = Take > 0 && IsValid(OtherTakes[Take - 1]);
	return bIsOther ? OtherTakes[Take - 1].Get() : Sound.Get();
}

const FPurpleDeathTakes& FPurpleDeathSpineSounds::Get(const EPurpleDeathSpineMoment Moment) const
{
	switch (Moment)
	{
	case EPurpleDeathSpineMoment::Death: return Death;
	case EPurpleDeathSpineMoment::BreakOut: return BreakOut;
	case EPurpleDeathSpineMoment::Strike: return Strike;
	case EPurpleDeathSpineMoment::WindUp: return WindUp;
	case EPurpleDeathSpineMoment::Warning: return Warning;
	default: return Hurt;
	}
}

const FPurpleDeathTakes* UPurpleDeathDangerSoundSet::FindCue(const EPurpleDeathCue Cue) const
{
	switch (Cue)
	{
	case EPurpleDeathCue::NestShielded: return &NestShielded;
	case EPurpleDeathCue::NestWound: return &NestWound;
	case EPurpleDeathCue::NestClench: return &NestClench;
	case EPurpleDeathCue::NestClenchDeep: return &NestClenchDeep;
	case EPurpleDeathCue::RuinWrapped: return &RuinWrapped;
	case EPurpleDeathCue::RuinStrains: return &RuinStrains;
	case EPurpleDeathCue::CordSnap: return &CordSnap;
	case EPurpleDeathCue::VehicleCaught: return &VehicleCaught;
	case EPurpleDeathCue::VehicleGroan: return &VehicleGroan;
	case EPurpleDeathCue::VehicleTaken: return &VehicleTaken;
	case EPurpleDeathCue::VehicleFreed: return &VehicleFreed;
	default: break;
	}
	const FPurpleDeathSpineSounds* const Spines[] = {&Lancet, &Tusk, &Scythe, &Quill};
	for (uint8 Moment = 0; Moment <= uint8(EPurpleDeathSpineMoment::Warning); ++Moment)
	{
		const EPurpleDeathSpineMoment Asked = EPurpleDeathSpineMoment(Moment);
		const int32 Kind = int32(Cue) - int32(PurpleDeathSounds::GetSpineCue(0, Asked));
		if (Kind >= 0 && Kind < UE_ARRAY_COUNT(Spines))
		{
			return &Spines[Kind]->Get(Asked);
		}
	}
	return nullptr;
}

const FPurpleDeathSound& UPurpleDeathSoundSet::GetCue(const EPurpleDeathCue Cue) const
{
	switch (Cue)
	{
	case EPurpleDeathCue::Surge: return Surge;
	case EPurpleDeathCue::NestDeath: return NestDeath;
	case EPurpleDeathCue::NestBurst: return NestBurst;
	case EPurpleDeathCue::HeartBurst: return HeartBurst;
	case EPurpleDeathCue::HeartDeath: return HeartDeath;
	default: return WeakSpotBurst;
	}
}
