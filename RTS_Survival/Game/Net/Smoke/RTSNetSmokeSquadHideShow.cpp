// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSNetSmokeSquadHideShow.h"

#if RTS_WITH_MAP_TESTS

#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSNetSmokeSquadHideShow, Log, All);

namespace RTSNetSmokeSquadHideShowPrivate
{
	const TCHAR* const HideShowSwitch = TEXT("NetSmokeDriveHideShow");
	// From the first tick in which the client was told of the soldier: the soldier has been drawn there for a
	// while and has an epoch to carry on.
	constexpr double HideAfterSentSeconds = 12.0;
	// Longer than the second between two SQUAD lines: both sides write the hidden state once or more.
	constexpr double HiddenSeconds = 2.0;

	enum class EStep : uint8
	{
		Waiting,
		Hidden,
		Done
	};

	struct FHideShowState
	{
		TWeakObjectPtr<const ASquadController> Squad;
		TWeakObjectPtr<ASquadUnit> Soldier;
		FRTSNetSquadSlotId SlotId;
		double FirstSentSeconds = 0.0;
		double HiddenAtSeconds = 0.0;
		EStep Step = EStep::Waiting;
		bool bHadCollision = true;
	};

	FHideShowState& GetState(const ASquadController& Squad)
	{
		static FHideShowState State;
		if (State.Squad.Get() != &Squad)
		{
			State = FHideShowState();
			State.Squad = &Squad;
		}
		return State;
	}

	/** @return The last soldier of the squad the client was told of, with its slot; null when there is none. */
	ASquadUnit* FindSentSoldier(const ARTSNetStateChannel& Channel, const ASquadController& Squad,
	                            FRTSNetSquadSlotId& OutSlotId)
	{
		ASquadUnit* Found = nullptr;
		for (ASquadUnit* const Soldier : Squad.GetSquadUnitsForNetRoster())
		{
			FRTSNetSquadSlotId SlotId;
			bool bIsSent = false;
			if (IsValid(Soldier) && Channel.GetHostSquads().FindSlotOfSoldier(Soldier, SlotId, bIsSent) && bIsSent)
			{
				Found = Soldier;
				OutSlotId = SlotId;
			}
		}
		return Found;
	}

	void Hide(const ARTSNetStateChannel& Channel, FHideShowState& State, const ASquadController& Squad,
	          const double NowSeconds)
	{
		FRTSNetSquadSlotId SlotId;
		ASquadUnit* const Soldier = FindSentSoldier(Channel, Squad, SlotId);
		if (Soldier == nullptr)
		{
			return;
		}
		State.FirstSentSeconds = State.FirstSentSeconds > 0.0 ? State.FirstSentSeconds : NowSeconds;
		if (NowSeconds - State.FirstSentSeconds < HideAfterSentSeconds)
		{
			return;
		}
		State.Soldier = Soldier;
		State.SlotId = SlotId;
		State.bHadCollision = Soldier->GetActorEnableCollision();
		State.HiddenAtSeconds = NowSeconds;
		State.Step = EStep::Hidden;
		Soldier->SetActorHiddenInGame(true);
		Soldier->SetActorEnableCollision(false);
		UE_LOG(LogRTSNetSmokeSquadHideShow, Display, TEXT("RTS_NET_SMOKE SQUADDRIVE hide lt=%.3f squad=%u slot=%d unit=%s"),
		       NowSeconds, SlotId.SquadId, static_cast<int32>(SlotId.Slot), *Soldier->GetName());
	}

	void Show(FHideShowState& State, const double NowSeconds)
	{
		if (NowSeconds - State.HiddenAtSeconds < HiddenSeconds)
		{
			return;
		}
		State.Step = EStep::Done;
		ASquadUnit* const Soldier = State.Soldier.Get();
		if (not IsValid(Soldier))
		{
			UE_LOG(LogRTSNetSmokeSquadHideShow, Display,
			       TEXT("RTS_NET_SMOKE SQUADDRIVE show_failed lt=%.3f squad=%u slot=%d reason=the_soldier_is_gone"),
			       NowSeconds, State.SlotId.SquadId, static_cast<int32>(State.SlotId.Slot));
			return;
		}
		// Whether the game undid the hiding by itself in between: the step then proved nothing.
		const bool bWasStillHidden = Soldier->IsHidden() && not Soldier->GetActorEnableCollision();
		Soldier->SetActorHiddenInGame(false);
		Soldier->SetActorEnableCollision(State.bHadCollision);
		UE_LOG(LogRTSNetSmokeSquadHideShow, Display,
		       TEXT("RTS_NET_SMOKE SQUADDRIVE show lt=%.3f squad=%u slot=%d unit=%s was_still_hidden=%d"),
		       NowSeconds, State.SlotId.SquadId, static_cast<int32>(State.SlotId.Slot), *Soldier->GetName(),
		       bWasStillHidden ? 1 : 0);
	}
}

void RTSNetSmoke::TickSquadHideShow(const ARTSNetStateChannel* Channel, const ASquadController* Squad,
                                    const double NowSeconds)
{
	using namespace RTSNetSmokeSquadHideShowPrivate;
	static const bool bIsSwitchedOn = FParse::Param(FCommandLine::Get(), HideShowSwitch);
	if (not bIsSwitchedOn || Channel == nullptr || not IsValid(Squad))
	{
		return;
	}
	FHideShowState& State = GetState(*Squad);
	if (State.Step == EStep::Waiting)
	{
		Hide(*Channel, State, *Squad, NowSeconds);
		return;
	}
	if (State.Step == EStep::Hidden)
	{
		Show(State, NowSeconds);
	}
}

#endif // RTS_WITH_MAP_TESTS
