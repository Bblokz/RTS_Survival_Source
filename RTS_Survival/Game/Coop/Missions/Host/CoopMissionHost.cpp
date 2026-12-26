#include "CoopMissionHost.h"
#include "RTS_Survival/Game/Coop/Contracts/CoopCosts.h"

namespace CoopHost
{
	using Stage = EBerlinStage;
	using Action = EBerlinAction;
	using Status = ECoopStageState;
	constexpr uint32 MaxDelay = 3600000;
	constexpr uint32 CueLifetime = 30000;
	constexpr uint32 PingLifetime = 8000;
	constexpr uint32 Both = 3;

	bool Living(const ECoopHome Home)
	{
		return Home == ECoopHome::Deployed || Home == ECoopHome::Mobile;
	}
}

bool FBerlinRules::Valid() const
{
	using namespace CoopHost;
	for (const uint32 Delay : Completion)
	{
		if (Delay > MaxDelay)
		{
			return false;
		}
	}
	return RelayDuration && RelayDuration <= MaxDelay && Prep && Prep <= MaxDelay && RailGap && RailGap <= MaxDelay
		&& RailRepeat <= MaxDelay && Waves && Waves <= CoopBerlin::MaxWaves && PatrolDelay <= MaxDelay && FinishDelay <= MaxDelay
		&& BaseHold <= MaxDelay && Sabotage <= MaxDelay && ReliefDelay <= MaxDelay && IntelDelay <= MaxDelay
		&& DropDelay <= MaxDelay && SecondSquad <= MaxDelay && Factories && Factories <= MAX_uint16 && Guns <= MAX_uint8;
}

bool FCoopMissionHost::Start(const uint64 Generation, const FBerlinRules& Rules)
{
	if (M_Generation || not Generation || not Rules.Valid())
	{
		return false;
	}
	M_Generation = Generation;
	M_Rules = Rules;
	M_Trains.SetNum(Rules.Waves);
	for (uint32 Id = 1; Id <= FBerlinRules::StageCount; ++Id)
	{
		M_Stages[Id].State = ECoopStageState::Armed;
		M_Stages[Id].bHidden = (Rules.Hidden & CoopBerlin::Bit(EBerlinStage(Id))) != 0;
	}
	return true;
}

bool FCoopMissionHost::Step(const FBerlinMissionFrame& Frame, TArray<FBerlinEffect>& Effects, CoopMissionWire::FParts& Out)
{
	RTS_COOP_COST(Mission);
	using namespace CoopHost;
	Effects.Reset();
	Out.Reset();
	if (not M_Generation || M_Generation != Frame.Generation || M_Result != ECoopResult::Running || bM_Error
		|| (bM_Started && Frame.Tick <= M_Tick) || Frame.Now < M_Now || Frame.Now > CoopBerlin::MaxStamp)
	{
		return false;
	}
	const uint32 Delta = Frame.Now - M_Now;
	M_Now = Frame.Now;
	M_Tick = Frame.Tick;
	Observe(Frame);
	if (not bM_Started)
	{
		bM_Started = true;
		Activate(Stage::Arrival);
		Emit(Stage::Arrival, Action::Deploy, 1, 1);
		Emit(Stage::Arrival, Action::Deploy, 1, 2);
		Emit(Stage::Arrival, Action::RequestFilm, CoopBerlin::Opening);
		Activate(Stage::Patrols);
		Schedule(Stage::Patrols, EJob::Patrol, M_Rules.PatrolDelay);
	}
	Drain();
	Films(Frame);
	Story(Frame);
	Discovery(Frame);
	Runners(Frame);
	Alarm(Frame);
	Relay(Frame, Delta);
	Trains(Frame);
	Presentation(Frame);
	Drain();
	if (M_Homes[0] == ECoopHome::Destroyed || M_Homes[1] == ECoopHome::Destroyed)
	{
		M_Request = ECoopResult::HQDestroyed;
	}
	if (M_Request != ECoopResult::Running)
	{
		End(M_Request);
	}
	Publish();
	Effects = MoveTemp(M_Effects);
	return not bM_Error && M_Journal.Flush(M_Now, Out);
}

void FCoopMissionHost::Observe(const FBerlinMissionFrame& Frame)
{
	const ECoopHome Homes[] = {Frame.HostHQ, Frame.GuestHQ};
	for (uint32 Index = 0; Index < CoopBerlin::Seats; ++Index)
	{
		if (M_Homes[Index] != ECoopHome::Destroyed && Homes[Index] != ECoopHome::Pending)
		{
			M_Homes[Index] = Homes[Index];
		}
	}
	M_Phase = FMath::Max(M_Phase, uint32(Frame.Phase));
	if (Frame.SupplyCapture > M_Supply)
	{
		Cue(EBerlinCue::Supply);
		M_Supply = Frame.SupplyCapture;
	}
	M_Factories = FMath::Max(M_Factories, Frame.FactoriesLost);
	M_Salvage |= Frame.Salvaged & CoopHost::Both;
	if (not M_Forge && Frame.ForgeLost)
	{
		Cue(EBerlinCue::CrewLost);
		bM_Engaged = true;
	}
	if (not bM_Engaged && Frame.bEngaged)
	{
		Cue(EBerlinCue::CrewEngaged);
		bM_Engaged = true;
	}
	constexpr uint32 StationMask = 7;
	M_Forge |= Frame.ForgeLost & StationMask;
	M_Ended |= Frame.SourcesEnded & StationMask;
}

void FCoopMissionHost::Emit(const EBerlinStage Stage, const EBerlinAction Action, const uint32 Occurrence, const uint32 Owner)
{
	M_Effects.Add(FBerlinEffect{Stage, Action, M_Now, Occurrence, Owner});
}

void FCoopMissionHost::Cue(const EBerlinCue CueId)
{
	using namespace CoopHost;
	const bool bPing = CueId >= EBerlinCue::PingCellar && CueId <= EBerlinCue::PingHospital;
	const uint32 Kind = bPing ? 2u : (CueId == EBerlinCue::Siren ? 3u : 1u);
	const uint32 Key = uint32(CueId);
	bM_Error |= not M_Journal.Cue({ECoopRow::Cue, 1,
		{Kind, Key, Key, Key, M_Now, M_Now + (bPing ? PingLifetime : CueLifetime)}});
}

void FCoopMissionHost::Grant(const EBerlinStage Stage, const EBerlinGrant GrantId)
{
	const uint32 Bit = 1u << uint32(GrantId);
	if (M_Grants & Bit)
	{
		return;
	}
	uint32 Owner = M_Stages[uint32(Stage)].Owner;
	if (GrantId == EBerlinGrant::Train || GrantId == EBerlinGrant::Forge)
	{
		const bool bFirst = CoopHost::Living(M_Homes[0]);
		const bool bSecond = CoopHost::Living(M_Homes[1]);
		if (not bFirst && not bSecond)
		{
			Schedule(Stage, GrantId == EBerlinGrant::Train ? EJob::Relief : EJob::Drop, 1, true);
			return;
		}
		Owner = bFirst && (not bSecond || M_Relief[0] <= M_Relief[1]) ? 1 : 2;
		++M_Relief[Owner - 1];
		Cue(GrantId == EBerlinGrant::Train ? EBerlinCue::TrainRelief : EBerlinCue::ForgeDrop);
	}
	M_Grants |= Bit;
	bM_Error |= not M_Journal.Put({ECoopRow::Grant, uint32(GrantId), {Owner, M_Now, uint32(GrantId)}});
	Emit(Stage, EBerlinAction::Grant, uint32(GrantId), Owner);
}

void FCoopMissionHost::Timer(const EBerlinStage Stage, const uint32 Duration, const uint32 Elapsed, const bool bHeld)
{
	const uint32 Id = uint32(Stage);
	bM_Error |= not M_Journal.Put({ECoopRow::Timer, Id, {Id, M_Now, Duration, Elapsed,
		CoopMissionWire::NormalRate, uint32(bHeld), bHeld ? CoopMissionWire::MaxTime : M_Now + Duration - Elapsed}});
}

void FCoopMissionHost::Schedule(const EBerlinStage Stage, const EJob Kind, const uint32 Delay, const bool bContinue)
{
	const bool bExists = M_Jobs.ContainsByPredicate([Stage, Kind](const FJob& Job)
	{
		return Job.Stage == Stage && Job.Kind == Kind;
	});
	if (not bExists)
	{
		M_Jobs.Add(FJob{Stage, Kind, M_Now + Delay, bContinue});
	}
}

void FCoopMissionHost::Drain()
{
	while (not M_Jobs.IsEmpty())
	{
		M_Jobs.Sort([](const FJob& First, const FJob& Second)
		{
			if (First.Due != Second.Due)
			{
				return First.Due < Second.Due;
			}
			return First.Stage == Second.Stage ? First.Kind < Second.Kind : First.Stage < Second.Stage;
		});
		const FJob Job = M_Jobs[0];
		if (Job.Due > M_Now)
		{
			return;
		}
		M_Jobs.RemoveAt(0, 1, EAllowShrinking::No);
		if (Job.bContinue || State(Job.Stage) == ECoopStageState::Active)
		{
			Execute(Job);
		}
	}
}

void FCoopMissionHost::StartPatrols()
{
	for (uint32 Source = 1; Source <= CoopBerlin::PatrolCount; ++Source)
	{
		Emit(EBerlinStage::Patrols, EBerlinAction::StartSource, Source);
	}
}

void FCoopMissionHost::Execute(const FJob& Job)
{
	using namespace CoopHost;
	switch (Job.Kind)
	{
	case EJob::Patrol:
		StartPatrols();
		break;
	case EJob::Finish:
		Finish(Job.Stage);
		break;
	case EJob::Intel:
		Cue(EBerlinCue::Intel);
		Emit(Job.Stage, Action::Lore);
		Schedule(Job.Stage, EJob::Drop, M_Rules.DropDelay, true);
		break;
	case EJob::Drop:
		Grant(Job.Stage, EBerlinGrant::Forge);
		break;
	case EJob::Medic:
		Grant(Job.Stage, EBerlinGrant::HospitalSecond);
		Schedule(Job.Stage, EJob::Finish, M_Rules.Completion[uint32(Job.Stage)]);
		break;
	case EJob::Relief:
		Grant(Job.Stage, EBerlinGrant::Train);
		break;
	case EJob::Rail:
		SendTrain();
		break;
	case EJob::RailRepeat:
		RepeatTrain();
		break;
	}
}

void FCoopMissionHost::Activate(const EBerlinStage Stage, const uint32 Owner)
{
	FStage& Entry = M_Stages[uint32(Stage)];
	if (Entry.State != ECoopStageState::Armed)
	{
		return;
	}
	Entry.State = ECoopStageState::Active;
	Entry.Owner = Owner;
	M_Active |= CoopBerlin::Bit(Stage);
	M_Discovered |= CoopBerlin::Bit(Stage);
	Emit(Stage, EBerlinAction::Activate, 1, Owner);
}

void FCoopMissionHost::Finish(const EBerlinStage Stage, const bool bFailed)
{
	using namespace CoopHost;
	if (State(Stage) != Status::Active)
	{
		return;
	}
	M_Stages[uint32(Stage)].State = bFailed ? Status::Failed : Status::Completed;
	M_Active &= ~CoopBerlin::Bit(Stage);
	M_Journal.Exit(uint32(Stage));
	M_Jobs.RemoveAll([Stage](const FJob& Job)
	{
		return Job.Stage == Stage && not Job.bContinue;
	});
	Emit(Stage, bFailed ? Action::Fail : Action::Complete);
	if (not bFailed && Stage == EBerlinStage::HoldRelay)
	{
		M_Request = ECoopResult::Relay;
	}
	if (not bFailed && Stage == EBerlinStage::Counterattack && M_Rules.bRailVictory && M_Request == ECoopResult::Running)
	{
		M_Request = ECoopResult::Rail;
	}
}

void FCoopMissionHost::End(const ECoopResult Reason)
{
	M_Result = Reason;
	M_Jobs.Reset();
	for (uint32 Id = 1; Id <= FBerlinRules::StageCount; ++Id)
	{
		Finish(EBerlinStage(Id), Reason == ECoopResult::HQDestroyed || EBerlinStage(Id) != EBerlinStage::KeepHQ);
	}
	M_Journal.Exit(0);
	constexpr uint32 MaxLoops = 32;
	for (uint32 Id = 1; Id <= MaxLoops; ++Id)
	{
		M_Journal.Remove(ECoopRow::Loop, Id);
	}
	if (M_Film)
	{
		M_Journal.Remove(ECoopRow::Film, M_Film);
	}
	for (uint32 Source = 1; Source <= CoopBerlin::PatrolCount; ++Source)
	{
		Emit(EBerlinStage::Patrols, EBerlinAction::StopSource, Source);
	}
	Emit(EBerlinStage::None, EBerlinAction::StopMatch, uint32(Reason));
}

void FCoopMissionHost::Presentation(const FBerlinMissionFrame& Frame)
{
	for (const FCoopRow& Row : Frame.Presentation)
	{
		if (not Row.Valid())
		{
			bM_Error = true;
			return;
		}
		const bool bRemove = Row.Kind == ECoopRow::Remove;
		const ECoopRow Kind = bRemove ? ECoopRow(Row.Fields[0]) : Row.Kind;
		if (Kind != ECoopRow::Objective && Kind != ECoopRow::Marker && Kind != ECoopRow::Loop)
		{
			bM_Error = true;
			return;
		}
		if (bRemove)
		{
			M_Journal.Remove(Kind, Row.Id);
			continue;
		}
		if (Kind != ECoopRow::Loop && Row.Fields[0] && State(EBerlinStage(Row.Fields[0])) != ECoopStageState::Active)
		{
			continue;
		}
		bM_Error |= not M_Journal.Put(Row);
	}
}

void FCoopMissionHost::Publish()
{
	const bool bDone = M_Result != ECoopResult::Running;
	const uint32 ResultCode = M_Result == ECoopResult::HQDestroyed ? 2 : uint32(bDone);
	const FCoopRow* Previous = M_Journal.Rows().Find(uint64(ECoopRow::Match) << 32 | 1);
	const uint32 Watermark = Previous ? Previous->Fields[FCoopRow::Watermark] : 0;
	bM_Error |= not M_Journal.Put({ECoopRow::Match, 1, {M_Active, uint32(M_Homes[0]), uint32(M_Homes[1]),
		M_Alarm, M_AlarmMs, M_Phase, ResultCode, uint32(M_Result), bDone ? M_Tick : 0,
		bDone ? M_Journal.Revision() + 1 : 0, Watermark, M_Discovered}});
	for (uint32 Id = 1; Id <= FBerlinRules::StageCount; ++Id)
	{
		const FStage& Entry = M_Stages[Id];
		const bool bShow = Entry.State == ECoopStageState::Active && not Entry.bHidden;
		const uint32 Progress = EBerlinStage(Id) == EBerlinStage::HoldRelay ? 0u : Entry.Progress;
		const FCoopRow* Existing = M_Journal.Rows().Find((uint64(ECoopRow::Stage) << 32) | Id);
		if (Existing && Existing->Fields[FCoopRow::State] == uint32(Entry.State)
			&& Existing->Fields[FCoopRow::Visible] == uint32(bShow) && Existing->Fields[FCoopRow::Progress] == Progress
			&& Existing->Fields[FCoopRow::Target] == Entry.Target && Existing->Fields[FCoopRow::Description] == Entry.Detail)
		{
			continue;
		}
		bM_Error |= not M_Journal.Put({ECoopRow::Stage, Id,
			{0, Id, uint32(Entry.State), uint32(bShow), Id, Entry.Detail, Progress, Entry.Target}});
	}
}

const FCoopMissionJournal& FCoopMissionHost::Journal() const
{
	return M_Journal;
}

ECoopResult FCoopMissionHost::Result() const
{
	return M_Result;
}

ECoopStageState FCoopMissionHost::State(const EBerlinStage Id) const
{
	return Id < EBerlinStage::Count ? M_Stages[uint32(Id)].State : ECoopStageState::Dormant;
}
