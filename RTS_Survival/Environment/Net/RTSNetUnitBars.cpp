// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Environment/Net/RTSNetUnitBars.h"

#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/Environment/Net/RTSWorldTimers.h"
#include "RTS_Survival/Game/Net/Events/RTSNetCues.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventPlayers.h"
#include "RTS_Survival/Game/Net/Events/RTSNetFeedback.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/GameUI/Pooled_TimedProgressBars/Pooling/WorldSubSystem/RTSTimedProgressBarWorldSubsystem.h"
#include "RTS_Survival/Units/SquadController.h"

namespace RTSNetUnitBarsPrivate
{
	// The kinds below belong to FRTSWorldTimers: capture, scavenge and flag.
	constexpr uint8 FirstKind = 16;
	// The host repeats a running bar every second. Only draw it anew when it has drifted this far.
	constexpr float RedrawRatio = 0.04f;

	URTSNetUnitBars::FShow Shows[uint8(ERTSNetUnitBar::Count)] = {};

	URTSNetUnitBars* Find(const AActor* Actor)
	{
		const UWorld* const World = IsValid(Actor) ? Actor->GetWorld() : nullptr;
		return World ? World->GetSubsystem<URTSNetUnitBars>() : nullptr;
	}

	/** @brief A bar the guest leaves out looks the same as one that never came. Tell the two apart in a test. */
	void ProofSkipped(const AActor& Copy, const uint8 Kind, const TCHAR* const Reason, const float Ratio, const float Rate)
	{
		if (FRTSNetCues::GetIsProofOn())
		{
			FRTSNetCues::Proof(&Copy, TEXT("bar_skip"),
				FString::Printf(TEXT("%d/%s/%.2f/%.3f"), int32(Kind), Reason, Ratio, Rate));
		}
	}

	const bool Registered = []
	{
		FRTSNetLookFields::Register(ERTSNetLookField::Timer, URTSNetUnitBars::Read, URTSNetUnitBars::Apply);
		return true;
	}();
}

bool URTSNetUnitBars::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void URTSNetUnitBars::Register(const ERTSNetUnitBar Bar, const FShow Show)
{
	if (Bar < ERTSNetUnitBar::Count)
	{
		RTSNetUnitBarsPrivate::Shows[uint8(Bar)] = Show;
	}
}

void URTSNetUnitBars::Started(const AActor* Subject, const ERTSNetUnitBar Bar, const float Duration)
{
	auto* const Bars = RTSNetUnitBarsPrivate::Find(Subject);
	if (not Bars || Duration <= 0.f || not FRTSNetRole::GetIsNetworkedMatch(Subject->GetWorld())
		|| FRTSNetRole::GetIsConnectedClient(*Subject))
	{
		return;
	}
	Bars->ForgetGoneActors();
	Bars->M_HostBars.Add(Subject, FHostBar{Bar, Subject->GetWorld()->GetTimeSeconds(), Duration});
	FRTSNetCues::Proof(Subject, TEXT("bar_start"), FString::FromInt(int32(Bar)));
}

void URTSNetUnitBars::Stopped(const AActor* Subject, const ERTSNetUnitBar Bar)
{
	auto* const Bars = RTSNetUnitBarsPrivate::Find(Subject);
	FHostBar* const Running = Bars ? Bars->M_HostBars.Find(Subject) : nullptr;
	if (Running && Running->Bar == Bar)
	{
		// Keep the row: the guest must hear that the bar is gone.
		Running->Duration = 0;
	}
}

int32 URTSNetUnitBars::ReadHost(const AActor& Actor, const TArrayView<uint8> Out) const
{
	const FHostBar* const Running = M_HostBars.Find(&Actor);
	if (not Running)
	{
		return 0;
	}
	const double Elapsed = Actor.GetWorld()->GetTimeSeconds() - Running->StartSeconds;
	// An enemy that reaches the fog takes its bar along. It comes back when the guest sees the unit again.
	const bool bSeen = not FRTSPlayers::IsHostileToHuman(FRTSPlayers::GetOwningPlayerOfActor(&Actor))
		|| FRTSNetFeedback::Allowed(&Actor);
	const bool bRuns = bSeen && Running->Duration > 0.f && Elapsed < Running->Duration;
	const uint8 Kind = RTSNetUnitBarsPrivate::FirstKind + uint8(Running->Bar);
	return FRTSWorldTimers::Pack(Out, Kind, 0, bRuns ? float(Elapsed / Running->Duration) : 0.f,
	                             bRuns ? 1.f / Running->Duration : 0.f);
}

int32 URTSNetUnitBars::Read(const AActor& Actor, const uint8 Field, TArrayView<uint8> Out)
{
	const auto* const Bars = RTSNetUnitBarsPrivate::Find(&Actor);
	if (not Bars)
	{
		return 0;
	}
	if (not FRTSNetRole::GetIsConnectedClient(Actor))
	{
		return Bars->ReadHost(Actor, Out);
	}
	const FShownBar* const Shown = Bars->M_ShownBars.Find(&Actor);
	if (not Shown || Shown->Received.Num() > Out.Num())
	{
		return 0;
	}
	FMemory::Memcpy(Out.GetData(), Shown->Received.GetData(), Shown->Received.Num());
	return Shown->Received.Num();
}

void URTSNetUnitBars::Apply(AActor& Actor, const TConstArrayView<uint8> Bytes, const float Late)
{
	using namespace RTSNetUnitBarsPrivate;
	auto* const Bars = Find(&Actor);
	if (not Bars || Bytes.Num() != FRTSWorldTimers::Size || Bytes[0] < FirstKind
		|| Bytes[0] >= FirstKind + uint8(ERTSNetUnitBar::Count) || not FRTSNetRole::GetIsConnectedClient(Actor))
	{
		return;
	}
	Bars->ForgetGoneActors();
	const float Rate = int16(RTSWorldEvent::Read16(Bytes, 3)) / FRTSWorldTimers::RateScale;
	const float Ratio = FRTSWorldTimers::Predict(float(Bytes[2]) / MAX_uint8, Rate, Late);
	FShownBar& Shown = Bars->M_ShownBars.FindOrAdd(&Actor);
	Shown.Received.Reset();
	Shown.Received.Append(Bytes.GetData(), Bytes.Num());
	// An enemy in the fog is hidden here, but its bar would float in the open. A squad is seen by its soldiers.
	const bool bUnseen = Actor.IsHidden() || (Actor.IsA<ASquadController>() && not FRTSNetFeedback::GuestAttachment(&Actor));
	if (Rate <= 0.f || Ratio >= 1.f || bUnseen)
	{
		const TCHAR* const Ended = Rate <= 0.f ? TEXT("stopped") : TEXT("over");
		ProofSkipped(Actor, Bytes[0] - FirstKind, bUnseen ? TEXT("unseen") : Ended, Ratio, Rate);
		Bars->Hide(Shown);
		return;
	}
	Bars->Show(Actor, Shown, Bytes[0] - FirstKind, Ratio, Rate);
}

void URTSNetUnitBars::Show(AActor& Copy, FShownBar& Shown, const uint8 Kind, const float Ratio, const float Rate)
{
	const double Now = Copy.GetWorld()->GetTimeSeconds();
	const float ShownRatio = Shown.Ratio + Shown.Rate * float(Now - Shown.RatioSeconds);
	if (Shown.ActivationId != INDEX_NONE && Shown.Kind == Kind
		&& FMath::Abs(ShownRatio - Ratio) < RTSNetUnitBarsPrivate::RedrawRatio)
	{
		return;
	}
	Hide(Shown);
	const FShow Draw = RTSNetUnitBarsPrivate::Shows[Kind];
	const int32 Drawn = Draw ? Draw(Copy, Ratio, (1.f - Ratio) / Rate) : INDEX_NONE;
	// The pool answers zero when it has no bar left.
	Shown.ActivationId = Drawn > 0 ? Drawn : INDEX_NONE;
	Shown.Kind = Kind;
	Shown.Ratio = Ratio;
	Shown.Rate = Rate;
	Shown.RatioSeconds = Now;
	if (Shown.ActivationId != INDEX_NONE)
	{
		FRTSNetCues::Proof(&Copy, TEXT("bar_start"), FString::FromInt(int32(Kind)));
		return;
	}
	RTSNetUnitBarsPrivate::ProofSkipped(Copy, Kind, Draw ? TEXT("not_drawn") : TEXT("no_drawer"), Ratio, Rate);
}

void URTSNetUnitBars::Hide(FShownBar& Shown) const
{
	if (Shown.ActivationId == INDEX_NONE)
	{
		return;
	}
	if (auto* const Pool = GetWorld()->GetSubsystem<URTSTimedProgressBarWorldSubsystem>())
	{
		Pool->ForceProgressBarDormant(Shown.ActivationId);
	}
	Shown.ActivationId = INDEX_NONE;
}

void URTSNetUnitBars::ForgetGoneActors()
{
	for (auto It = M_HostBars.CreateIterator(); It; ++It)
	{
		if (not It.Key().ResolveObjectPtr())
		{
			It.RemoveCurrent();
		}
	}
	for (auto It = M_ShownBars.CreateIterator(); It; ++It)
	{
		if (not It.Key().ResolveObjectPtr())
		{
			Hide(It.Value());
			It.RemoveCurrent();
		}
	}
}
