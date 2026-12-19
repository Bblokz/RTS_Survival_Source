// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Game/Net/Smoke/RTSNetLaunchTrace.h"

#if RTS_WITH_MAP_TESTS
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeFight.h"
#include "UObject/ObjectKey.h"
#include "NiagaraSystem.h"

namespace RTSNetLaunchTracePrivate
{
	struct FCues
	{
		int32 Sounds = 0;
		int32 Effects = 0;
		TArray<FString> Assets;
		uint16 Awaiting = 0;
	};
	// Game thread only. Never carry an aborted shot into a later frame.
	static FRTSNetLaunchTrace* Active = nullptr;
	static TMap<FObjectKey, FCues> Pending;
	static uint64 Frame = 0;

	void Advance()
	{
		if (Frame != GFrameCounter)
		{
			Frame = GFrameCounter;
			Pending.Reset();
		}
	}

	void LogLaunch(const uint16 Shot, const int32 Sounds, const int32 Effects, const TArray<FString>& Assets,
		const TCHAR* Tag = TEXT("FIGHT_LAUNCH"))
	{
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE %s shot=%u sounds=%d requested=%d created=%d assets=%s"),
			Tag, uint32(Shot), Sounds, Assets.Num(), Effects, Assets.IsEmpty() ? TEXT("-") : *FString::Join(Assets, TEXT("|")));
	}
}

FRTSNetLaunchTrace::FRTSNetLaunchTrace(const UObject* Source)
{
	using namespace RTSNetLaunchTracePrivate;
	// On replay the enclosing Start owns all nested muzzle calls.
	if (Source && FRTSNetSmokeFight::Enabled() && not (Active && Active->M_Shot))
	{
		M_Previous = Active;
		M_Source = Source;
		Active = this;
	}
}

FRTSNetLaunchTrace::FRTSNetLaunchTrace(const uint16 Shot)
{
	using namespace RTSNetLaunchTracePrivate;
	if (FRTSNetSmokeFight::Enabled())
	{
		M_Previous = Active;
		M_Shot = Shot;
		Active = this;
	}
}

FRTSNetLaunchTrace::~FRTSNetLaunchTrace()
{
	using namespace RTSNetLaunchTracePrivate;
	if (Active != this)
	{
		return;
	}
	Active = M_Previous;
	if (not M_Source)
	{
		return;
	}
	Advance();
	const FObjectKey Key(M_Source);
	auto& Cues = Pending.FindOrAdd(Key);
	if (Cues.Awaiting)
	{
		LogLaunch(Cues.Awaiting, M_Sounds, M_Effects, M_Assets);
		Pending.Remove(Key);
		return;
	}
	Cues.Sounds += M_Sounds;
	Cues.Effects += M_Effects;
	Cues.Assets.Append(MoveTemp(M_Assets));
}

void FRTSNetLaunchTrace::Host(const UObject* Source, const uint16 Shot, const bool bBeforeMuzzle)
{
	using namespace RTSNetLaunchTracePrivate;
	if (not Shot || not FRTSNetSmokeFight::Enabled())
	{
		return;
	}
	Advance();
	FCues Cues;
	if (Source && bBeforeMuzzle)
	{
		Pending.FindOrAdd(FObjectKey(Source)).Awaiting = Shot;
		return;
	}
	if (Source)
	{
		Pending.RemoveAndCopyValue(FObjectKey(Source), Cues);
	}
	LogLaunch(Shot, Cues.Sounds, Cues.Effects, Cues.Assets);
}

void FRTSNetLaunchTrace::ThrowerDied(const uint16 Shot)
{
	if (Shot && FRTSNetSmokeFight::Enabled())
	{
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE FIGHT_THROWER_DIED shot=%u"), uint32(Shot));
	}
}

void FRTSNetLaunchTrace::Started() const
{
	if (M_Shot)
	{
		RTSNetLaunchTracePrivate::LogLaunch(M_Shot, M_Sounds, M_Effects, M_Assets);
	}
}

void FRTSNetLaunchTrace::Prepared() const
{
	if (M_Shot)
	{
		RTSNetLaunchTracePrivate::LogLaunch(M_Shot, M_Sounds, M_Effects, M_Assets, TEXT("FIGHT_PREP"));
	}
}

void FRTSNetLaunchTrace::Sound()
{
	if (auto* const Trace = RTSNetLaunchTracePrivate::Active)
	{
		++Trace->M_Sounds;
	}
}

void FRTSNetLaunchTrace::Request(const UNiagaraSystem* Asset)
{
	auto* const Trace = RTSNetLaunchTracePrivate::Active;
	if (Trace && Asset)
	{
		Trace->M_Assets.Add(Asset->GetPathName().Replace(TEXT(" "), TEXT("%20")));
	}
}

void FRTSNetLaunchTrace::Created(const UNiagaraComponent* Component)
{
	if (Component)
	{
		Effect();
	}
}

void FRTSNetLaunchTrace::Effect()
{
	if (auto* const Trace = RTSNetLaunchTracePrivate::Active)
	{
		++Trace->M_Effects;
	}
}
#endif
