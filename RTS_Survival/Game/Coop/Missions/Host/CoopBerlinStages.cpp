#include "CoopMissionHost.h"

namespace CoopStory
{
	using Stage = EBerlinStage;
	using Action = EBerlinAction;
	using Status = ECoopStageState;
	using CueId = EBerlinCue;
	constexpr uint32 AllPatrols = 7;
	constexpr uint32 BothTargets = 3;
	constexpr uint32 ForgeTargets = 3;
	constexpr uint32 SalvageCount = 2;

	uint32 Seat(const uint8 Mask)
	{
		return Mask & 1 ? 1 : (Mask & 2 ? 2 : 0);
	}
}

void FCoopMissionHost::Films(const FBerlinMissionFrame& Frame)
{
	using namespace CoopStory;
	if (Frame.FilmChanged.IsSet())
	{
		const FCoopRow& Row = Frame.FilmChanged.GetValue();
		if (Row.Kind != ECoopRow::Film || not Row.Valid())
		{
			bM_Error = true;
			return;
		}
		if (Row.Id > M_LastFilm && (not M_Film || M_Film == Row.Id))
		{
			M_Film = Row.Id;
			M_FilmKey = Row.Fields[FCoopRow::FilmKey];
			bM_Error |= not M_Journal.Put(Row);
		}
	}
	if (not M_Film || Frame.Finished != M_Film)
	{
		return;
	}
	M_Journal.Remove(ECoopRow::Film, M_Film);
	M_LastFilm = M_Film;
	M_Film = 0;
	if (M_FilmKey == CoopBerlin::Opening)
	{
		bM_OpeningDone = true;
	}
	if (M_FilmKey != CoopBerlin::Reichstag || bM_ResponseDone || State(Stage::ResponseForce) != Status::Active)
	{
		return;
	}
	bM_ResponseDone = true;
	Cue(State(Stage::ReachLeitturm) == Status::Completed ? CueId::RelayAlarm : CueId::Alarm);
	const bool bDelayed = State(Stage::RailYard) == Status::Completed;
	if (bDelayed)
	{
		Cue(CueId::SabotageDelay);
	}
	M_Stages[uint32(Stage::ResponseForce)].Detail = bDelayed ? CoopDetail::ResponseDelayed : CoopDetail::ResponseComing;
	const uint32 Duration = M_Rules.BaseHold + (bDelayed ? M_Rules.Sabotage : 0);
	Timer(Stage::ResponseForce, Duration);
	Schedule(Stage::ResponseForce, EJob::Finish, Duration);
}

void FCoopMissionHost::Story(const FBerlinMissionFrame& Frame)
{
	using namespace CoopStory;
	if (State(Stage::Arrival) == Status::Active && bM_OpeningDone && Frame.bOpeningReady)
	{
		Finish(Stage::Arrival);
		Activate(Stage::KeepHQ);
		Activate(Stage::StayUndetected);
		Emit(Stage::StayUndetected, Action::ArmWatch);
		Activate(Stage::ReachLeitturm);
		Emit(Stage::ReachLeitturm, Action::RoofGuns, M_Rules.Guns);
	}
	if (State(Stage::ReachLeitturm) == Status::Active && Seat(Frame.Near[uint32(Stage::ReachLeitturm)]))
	{
		Cue(CueId::Approach);
		Finish(Stage::ReachLeitturm);
		Activate(Stage::HoldRelay);
	}
	if (State(Stage::StayUndetected) == Status::Active)
	{
		FStage& Watch = M_Stages[uint32(Stage::StayUndetected)];
		Watch.Progress = Frame.PatrolsAlive;
		const uint32 Quiet = M_Ended == AllPatrols ? CoopDetail::PatrolsGone : CoopDetail::PatrolsUnseen;
		Watch.Detail = Frame.PatrolsAlive ? uint32(CoopDetail::PatrolsRemain) : Quiet;
	}
	if (State(Stage::Patrols) == Status::Active)
	{
		M_Stages[uint32(Stage::Patrols)].Progress = Frame.PatrolsAlive;
		if (M_Ended == AllPatrols)
		{
			Finish(Stage::Patrols);
		}
	}
	if (State(Stage::ResponseForce) == Status::Completed && State(Stage::Counterattack) == Status::Armed)
	{
		Activate(Stage::Counterattack);
		Timer(Stage::Counterattack, M_Rules.Prep);
		Schedule(Stage::Counterattack, EJob::Rail, M_Rules.Prep);
	}
}

void FCoopMissionHost::Discovery(const FBerlinMissionFrame& Frame)
{
	using namespace CoopStory;
	for (uint32 Id = uint32(Stage::RailYard); Id <= FBerlinRules::StageCount; ++Id)
	{
		const Stage Current = Stage(Id);
		const uint32 Owner = Seat(Frame.Near[Id]);
		if (not Owner || State(Current) != Status::Armed || (Current == Stage::RailYard && M_Alarm))
		{
			continue;
		}
		Activate(Current, Owner);
		Bonus(Current);
	}
	if (State(Stage::RailYard) == Status::Active)
	{
		FStage& Entry = M_Stages[uint32(Stage::RailYard)];
		Entry.Target = SalvageCount;
		Entry.Progress = FMath::CountBits(uint64(M_Salvage));
		if (M_Salvage == BothTargets && not bM_Secured)
		{
			bM_Secured = true;
			Cue(CueId::Sabotaged);
			Schedule(Stage::RailYard, EJob::Finish, M_Rules.Completion[uint32(Stage::RailYard)]);
		}
	}
	if (State(Stage::ForgeStation) == Status::Active)
	{
		FStage& Entry = M_Stages[uint32(Stage::ForgeStation)];
		Entry.Target = ForgeTargets;
		Entry.Progress = FMath::CountBits(uint64(M_Forge));
		if (Entry.Progress == Entry.Target)
		{
			Finish(Stage::ForgeStation);
			Schedule(Stage::ForgeStation, EJob::Intel, M_Rules.IntelDelay, true);
		}
	}
	if (State(Stage::RaidReichstag) == Status::Active)
	{
		FStage& Entry = M_Stages[uint32(Stage::RaidReichstag)];
		Entry.Target = M_Rules.Factories;
		if (Entry.Progress < Entry.Target && M_Factories >= Entry.Target)
		{
			Cue(CueId::Raided);
			Schedule(Stage::RaidReichstag, EJob::Finish, M_Rules.Completion[uint32(Stage::RaidReichstag)]);
		}
		Entry.Progress = M_Factories;
	}
}

void FCoopMissionHost::Bonus(const EBerlinStage Current)
{
	using namespace CoopStory;
	if (Current == Stage::ForgeStation)
	{
		if (not bM_Engaged)
		{
			Cue(CueId::CrewCalm);
		}
		Cue(CueId::Sighted);
		return;
	}
	if (Current == Stage::CellarPeople)
	{
		Cue(CueId::Cellar);
		Emit(Current, Action::RevealPatrols);
		Grant(Current, EBerlinGrant::Cellar);
		Cue(CueId::PingCellar);
	}
	else if (Current == Stage::DemeterPod)
	{
		Cue(CueId::Demeter);
		Emit(Current, Action::Lore);
	}
	else if (Current == Stage::Ju52Crash)
	{
		Cue(CueId::Crash);
		Grant(Current, EBerlinGrant::Crash);
		Cue(CueId::PingCrash);
	}
	else if (Current == Stage::FieldHospital)
	{
		Cue(CueId::Hospital);
		Grant(Current, EBerlinGrant::HospitalFirst);
		Cue(CueId::PingHospital);
		Schedule(Current, EJob::Medic, M_Rules.SecondSquad);
		return;
	}
	else
	{
		return;
	}
	Schedule(Current, EJob::Finish, M_Rules.Completion[uint32(Current)]);
}

void FCoopMissionHost::Alarm(const FBerlinMissionFrame& Frame)
{
	using namespace CoopStory;
	if (M_Alarm || not Frame.Alarm || State(Stage::StayUndetected) != Status::Active)
	{
		return;
	}
	M_Alarm = Frame.Alarm;
	M_AlarmMs = M_Now;
	M_Phase = FMath::Max(M_Phase, 1u);
	Finish(Stage::StayUndetected, true);
	Finish(Stage::StopRunners, true);
	Finish(Stage::RailYard, true);
	Activate(Stage::ResponseForce);
	Cue(CueId::Siren);
	Emit(Stage::ResponseForce, Action::RequestFilm, CoopBerlin::Reichstag);
}

void FCoopMissionHost::Runners(const FBerlinMissionFrame& Frame)
{
	using namespace CoopStory;
	const uint32 Count = FMath::Max(Frame.FleeingCount, uint32(Frame.RunnerSet.Num()));
	FStage& Entry = M_Stages[uint32(Stage::StopRunners)];
	const bool bShown = Entry.State == Status::Active && not Entry.bHidden;
	if (M_Alarm || (not Count && not Frame.bFled && not bShown && M_Runners.IsEmpty()))
	{
		return;
	}
	if (Count > CoopBerlin::MaxRunners)
	{
		bM_Error = true;
		return;
	}
	if (State(Stage::StopRunners) == Status::Armed)
	{
		Activate(Stage::StopRunners);
		Cue(CueId::Flee);
	}
	// A runner can die before the roster assigns its first marker address.
	const bool bStopped = Entry.Progress > 0 && Count == 0;
	Entry.Progress = Count;
	Entry.bHidden = not Count;
	if (bStopped && not Frame.Alarm)
	{
		Cue(CueId::Stopped);
	}
	if (Frame.RunnerSet != M_Runners)
	{
		UpdateRunnerMarkers(Frame.RunnerSet);
	}
}

void FCoopMissionHost::UpdateRunnerMarkers(const TArray<FBerlinRunner>& Runners)
{
	using namespace CoopStory;
	const uint32 Count = Runners.Num();
	for (uint32 Index = Count; Index < uint32(M_Runners.Num()); ++Index)
	{
		M_Journal.Remove(ECoopRow::Marker, Index + 1);
	}
	M_Runners = Runners;
	TSet<TTuple<uint64, uint32>> Seen;
	for (uint32 Index = 0; Index < Count; ++Index)
	{
		const FBerlinRunner Runner = M_Runners[Index];
		const auto Identity = MakeTuple(Runner.Address, Runner.Incarnation);
		if (Seen.Contains(Identity))
		{
			bM_Error = true;
			return;
		}
		Seen.Add(Identity);
		bM_Error |= not M_Journal.Put({ECoopRow::Marker, Index + 1, {uint32(Stage::StopRunners), 1, 1, 0, 0,
			uint32(Runner.Address), uint32(Runner.Address >> 32), Runner.Incarnation, 1, 0}});
	}
}

void FCoopMissionHost::Relay(const FBerlinMissionFrame& Frame, const uint32 Delta)
{
	using namespace CoopStory;
	if (State(Stage::HoldRelay) != Status::Active)
	{
		return;
	}
	FStage& Entry = M_Stages[uint32(Stage::HoldRelay)];
	Entry.Target = M_Rules.RelayDuration;
	if (Entry.Progress == Entry.Target)
	{
		return;
	}
	if (bM_Transferring)
	{
		Entry.Progress = FMath::Min(Entry.Target, Entry.Progress + Delta);
	}
	const bool bPresent = Seat(Frame.Infantry) != 0;
	const bool bStarted = bPresent && not Entry.Owner;
	if (bStarted)
	{
		Entry.Owner = Seat(Frame.Infantry);
		Cue(CueId::Transfer);
		Emit(Stage::HoldRelay, Action::NeutralFlag);
	}
	const bool bAdvance = bPresent && not Frame.bEnemyInfantry;
	if (bStarted || bAdvance != bM_Transferring)
	{
		Timer(Stage::HoldRelay, Entry.Target, Entry.Progress, not bAdvance);
	}
	bM_Transferring = bAdvance;
	if (Entry.Owner)
	{
		const uint32 Paused = bPresent ? CoopDetail::RelayContested : CoopDetail::RelayEmpty;
		Entry.Detail = bAdvance ? uint32(CoopDetail::RelayRunning) : Paused;
	}
	if (Entry.Progress == Entry.Target)
	{
		Emit(Stage::HoldRelay, Action::RaiseFlag, 1, Entry.Owner);
		Cue(CueId::Secured);
		Timer(Stage::HoldRelay, M_Rules.FinishDelay);
		Schedule(Stage::HoldRelay, EJob::Finish, M_Rules.FinishDelay);
	}
}

bool FBerlinRailProgress::Cleared() const
{
	return bDeparted && bExited && bClosed && not Pending && not Transit && not Alive && Unloaded && Defeated >= Unloaded;
}

void FCoopMissionHost::SendTrain()
{
	if (M_Sent >= M_Rules.Waves)
	{
		return;
	}
	++M_Sent;
	M_Journal.Remove(ECoopRow::Timer, uint32(EBerlinStage::Counterattack));
	Emit(EBerlinStage::Counterattack, EBerlinAction::StartRail, M_Sent);
}

void FCoopMissionHost::RepeatTrain()
{
	// The stage stays completed: these trains only count up, so the plates and the result never see them.
	if (M_Salvage == CoopStory::BothTargets)
	{
		return;
	}
	++M_Sent;
	Emit(EBerlinStage::Counterattack, EBerlinAction::StartRail, M_Sent);
	Schedule(EBerlinStage::Counterattack, EJob::RailRepeat, M_Rules.RailRepeat, true);
}

void FCoopMissionHost::Trains(const FBerlinMissionFrame& Frame)
{
	using namespace CoopStory;
	if (State(Stage::Counterattack) != Status::Active)
	{
		return;
	}
	for (const FBerlinRailProgress& Train : Frame.RailProgress)
	{
		UpdateTrain(Train);
	}
	FStage& Entry = M_Stages[uint32(Stage::Counterattack)];
	Entry.Progress = M_Cleared;
	Entry.Target = M_Rules.Waves;
	Entry.Detail = RailDetail();
	if (M_Cleared == M_Rules.Waves)
	{
		Finish(Stage::Counterattack);
		if (M_Rules.RailRepeat)
		{
			Schedule(Stage::Counterattack, EJob::RailRepeat, M_Rules.RailRepeat, true);
		}
	}
}

uint32 FCoopMissionHost::RailDetail() const
{
	const FBerlinRailProgress& Last = M_Trains.Last();
	if (not Last.bClosed || Last.Pending || Last.Transit)
	{
		return M_Sent;
	}
	uint32 Survivors = 0;
	for (const FBerlinRailProgress& Train : M_Trains)
	{
		Survivors += Train.Pending + Train.Transit + Train.Alive;
	}
	return CoopDetail::RailSurvivors + Survivors;
}

void FCoopMissionHost::UpdateTrain(const FBerlinRailProgress& Train)
{
	using namespace CoopStory;
	if (not Train.Occurrence || Train.Occurrence > M_Sent)
	{
		return;
	}
	const FBerlinRailProgress Previous = M_Trains[Train.Occurrence - 1];
	if (Previous.Cleared() || (Previous.bDeparted && not Train.bDeparted) || (Previous.bExited && not Train.bExited))
	{
		return;
	}
	if (Train.bExited && not Train.bDeparted)
	{
		bM_Error = true;
		return;
	}
	M_Trains[Train.Occurrence - 1] = Train;
	if (Train.Occurrence == 1 && Train.bDeparted && not Previous.bDeparted)
	{
		Schedule(Stage::Counterattack, EJob::Relief, M_Rules.ReliefDelay, true);
	}
	if (Train.bDeparted && not Previous.bDeparted && Train.Occurrence < M_Rules.Waves)
	{
		M_NextRail = M_Now + M_Rules.RailGap;
		Timer(Stage::Counterattack, M_Rules.RailGap);
	}
	if (Train.bExited && not Previous.bExited && Train.Occurrence < M_Rules.Waves)
	{
		Schedule(Stage::Counterattack, EJob::Rail, M_NextRail > M_Now ? M_NextRail - M_Now : 0);
	}
	M_Cleared += Train.Cleared();
}
