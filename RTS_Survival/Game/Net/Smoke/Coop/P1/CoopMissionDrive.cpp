#include "CoopMissionDrive.h"

namespace CoopDrive
{
	using Stage = EBerlinStage;
	using Scenario = ECoopMissionCase;
	constexpr uint32 OpeningAt = 1000;
	constexpr uint32 RelayAt = 2000;
	constexpr uint32 BonusAt = 4000;
	constexpr uint32 FleeAt = 6000;
	constexpr uint32 StopAt = 8000;
	constexpr uint32 RaidAt = 10000;
	constexpr uint32 AlarmAt = 14000;
	constexpr uint32 FilmAt = 16000;
	constexpr uint32 TrainAt = 25000;
	constexpr uint32 TrainGap = 5000;
	constexpr uint32 TrainCount = 2;
	constexpr uint32 RepairAt = 35000;
	constexpr uint32 TimerAt = 42000;
	constexpr uint32 DigestAt = 41000;
	constexpr uint32 DigestInterval = 5000;
	constexpr uint32 TimerInterval = 1000;
	constexpr uint32 DigestSamples = 20;
	constexpr uint32 TimerSamples = 30;
	constexpr uint32 FirstDeath = 4000;
	constexpr uint32 OrderAt = 5000;
	constexpr uint32 LastDeath = 10000;
	constexpr uint32 ShortTransfer = 6000;
	constexpr uint32 ShortFinish = 2000;
	constexpr uint32 FreezeAt = 9000;
	constexpr uint32 FixtureAddress = 41;

	void Film(FBerlinMissionFrame& Frame, const uint32 Key)
	{
		Frame.FilmChanged = FCoopRow{ECoopRow::Film, Key, {Key, 2, 0, 0, 0, 0, Frame.Now, 0, 0, 1, 0, 0, 0}};
		Frame.Finished = Key;
	}
}

bool FCoopMissionDrive::Begin(const ECoopMissionCase Scenario, const uint64 Generation)
{
	M_Scenario = Scenario;
	M_Generation = Generation;
	FBerlinRules Rules;
	Rules.Prep = CoopDrive::TrainGap;
	Rules.RailGap = CoopDrive::TrainGap;
	Rules.Waves = CoopDrive::TrainCount;
	Rules.Factories = 1;
	Rules.BaseHold = CoopDrive::OpeningAt;
	Rules.Sabotage = CoopDrive::OpeningAt;
	Rules.Completion[uint32(EBerlinStage::RailYard)] = CoopDrive::OpeningAt;
	Rules.Completion[uint32(EBerlinStage::DemeterPod)] = CoopDrive::RaidAt;
	Rules.Completion[uint32(EBerlinStage::CellarPeople)] = CoopDrive::BonusAt;
	Rules.Completion[uint32(EBerlinStage::Ju52Crash)] = CoopDrive::RaidAt;
	Rules.Completion[uint32(EBerlinStage::FieldHospital)] = CoopDrive::FleeAt;
	Rules.Completion[uint32(EBerlinStage::RaidReichstag)] = CoopDrive::OpeningAt;
	if (Scenario == ECoopMissionCase::Tie || Scenario == ECoopMissionCase::Relay)
	{
		Rules.RelayDuration = CoopDrive::ShortTransfer;
		Rules.FinishDelay = CoopDrive::ShortFinish;
	}
	return M_Host.Start(Generation, Rules);
}

bool FCoopMissionDrive::Step(const uint32 Tick, const uint32 Now, FCoopDriveActions& Actions, CoopMissionWire::FParts& Out)
{
	using namespace CoopDrive;
	Actions = FCoopDriveActions();
	FBerlinMissionFrame Frame;
	Frame.Generation = M_Generation;
	Frame.Tick = Tick;
	Frame.Now = Now;
	Frame.HostHQ = Frame.GuestHQ = ECoopHome::Deployed;
	Frame.bOpeningReady = Now >= OpeningAt;
	if (Frame.bOpeningReady && not bM_Opening)
	{
		Film(Frame, CoopBerlin::Opening);
		bM_Opening = true;
	}
	if (Now >= RelayAt && M_Scenario != Scenario::Optional)
	{
		Frame.Near[uint32(Stage::ReachLeitturm)] = 2;
		Frame.Infantry = 3;
	}
	if (M_Scenario == Scenario::Stages)
	{
		Stages(Frame);
	}
	else if (M_Scenario == Scenario::Restore)
	{
		Restore(Frame, Actions);
	}
	else
	{
		Ending(Frame, Actions);
	}
	TArray<FBerlinEffect> Effects;
	if (not M_Host.Step(Frame, Effects, Out))
	{
		return false;
	}
	for (const FBerlinEffect& Effect : Effects)
	{
		M_Grants += Effect.Action == EBerlinAction::Grant;
	}
	return true;
}

void FCoopMissionDrive::Stages(FBerlinMissionFrame& Frame)
{
	using namespace CoopDrive;
	const uint32 Now = Frame.Now;
	if (Now >= BonusAt)
	{
		for (uint32 Id = uint32(Stage::RailYard); Id <= FBerlinRules::StageCount; ++Id)
		{
			Frame.Near[Id] = uint8(1 + Id % CoopBerlin::Seats);
		}
		Frame.Salvaged = 3;
		Frame.FactoriesLost = 1;
		Frame.ForgeLost = Now >= FleeAt ? 7 : 0;
	}
	if (Now >= FleeAt && Now < StopAt)
	{
		Frame.RunnerSet.Add(FBerlinRunner{FixtureAddress, 1});
	}
	if (Now >= RaidAt)
	{
		Frame.SourcesEnded = 7;
	}
	if (Now >= AlarmAt)
	{
		Frame.Alarm = 1;
		Frame.Phase = Now >= FilmAt ? 2 : 1;
	}
	if (Now >= FilmAt && not bM_Reichstag)
	{
		Film(Frame, CoopBerlin::Reichstag);
		bM_Reichstag = true;
	}
	for (uint32 Index = 0; Index < TrainCount; ++Index)
	{
		if (Now >= TrainAt + Index * TrainGap)
		{
			Frame.RailProgress.Add(FBerlinRailProgress{Index + 1, 0, 0, 1, 0, 1, true, true, true});
		}
	}
}

void FCoopMissionDrive::Ending(FBerlinMissionFrame& Frame, FCoopDriveActions& Actions)
{
	using namespace CoopDrive;
	if (M_Scenario == Scenario::Optional)
	{
		Frame.Near[uint32(Stage::CellarPeople)] = 3;
		return;
	}
	if (M_Scenario == Scenario::Tie)
	{
		for (const auto& Entry : M_Host.Journal().Rows())
		{
			if (Entry.Value.Kind == ECoopRow::Timer && Entry.Value.Id == uint32(Stage::HoldRelay)
				&& Entry.Value.Fields[FCoopRow::Duration] == ShortFinish && Frame.Now >= Entry.Value.Fields[FCoopRow::Deadline])
			{
				Frame.HostHQ = Frame.GuestHQ = ECoopHome::Destroyed;
			}
		}
		return;
	}
	if (M_Scenario == Scenario::Relay || Frame.Now < FirstDeath)
	{
		return;
	}
	const bool bFirst = M_Scenario == Scenario::HostFirst;
	(bFirst ? Frame.HostHQ : Frame.GuestHQ) = ECoopHome::Destroyed;
	if (Frame.Now >= OrderAt && not bM_Ordered)
	{
		Actions.OrderSeat = bFirst ? 1 : 2;
		bM_Ordered = true;
	}
	if (Frame.Now >= LastDeath)
	{
		Frame.HostHQ = Frame.GuestHQ = ECoopHome::Destroyed;
	}
}

void FCoopMissionDrive::Restore(FBerlinMissionFrame& Frame, FCoopDriveActions& Actions)
{
	using namespace CoopDrive;
	if (Frame.Now >= BonusAt)
	{
		Frame.Near[uint32(Stage::ForgeStation)] = 2;
		Frame.ForgeLost = 7;
	}
	if (Frame.Now >= FleeAt && Frame.Now < StopAt)
	{
		Frame.RunnerSet.Add(FBerlinRunner{FixtureAddress, 1});
	}
	if (Frame.Now >= FreezeAt && not bM_Froze)
	{
		Actions.bFreeze = true;
		bM_Froze = true;
	}
}

const FCoopMissionHost& FCoopMissionDrive::Host() const
{
	return M_Host;
}

uint32 FCoopMissionDrive::Grants() const
{
	return M_Grants;
}

void FCoopMissionProbe::Begin(const FString& Run, const FString& Case, const bool bHost)
{
	M_Prefix = FString::Printf(TEXT("run=%s case=%s side=%s"), *Run, *Case, bHost ? TEXT("host") : TEXT("client"));
	bM_Stages = Case == TEXT("CoopStages");
}

void FCoopMissionProbe::Clock(const uint32 Tick, const uint32 Now, const uint32 Generation, const uint32 Round)
{
	M_Round = Round;
	M_Tick = Tick;
	M_Now = Now;
	M_Generation = Generation;
}

void FCoopMissionProbe::Log(const FString& Check, const uint32 Id, const uint32 Value)
{
	++M_Sequence;
	UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE P1 %s round=%u generation=%u tick=%u ms=%u sequence=%u check=%s id=%u value=%u"),
		*M_Prefix, M_Round, M_Generation, M_Tick, M_Now, M_Sequence, *Check, Id, Value);
}

bool FCoopMissionProbe::InjectGap(const uint32 Now)
{
	if (not bM_Stages || bM_Injected || Now < CoopDrive::RepairAt)
	{
		return false;
	}
	bM_Injected = true;
	return true;
}

void FCoopMissionProbe::Observe(const FCoopMissionPicture& Picture)
{
	using namespace CoopDrive;
	FCoopRows Rows;
	for (const FCoopRow& Row : Picture.Persistent)
	{
		Rows.Add(Row.Key(), Row);
		if (Row.Kind == ECoopRow::Match && Row.Fields[FCoopRow::Reason] && not bM_Result)
		{
			bM_Result = true;
			Log(TEXT("Result"), Row.Fields[FCoopRow::Tick], Row.Fields[FCoopRow::Reason]);
			Log(TEXT("Homes"), Row.Fields[FCoopRow::HostHQ], Row.Fields[FCoopRow::GuestHQ]);
		}
		if (Row.Kind == ECoopRow::Grant && not M_Grants.Contains(Row.Id))
		{
			M_Grants.Add(Row.Id);
			Log(TEXT("Grant"), Row.Id, Row.Fields[FCoopRow::Recipient]);
		}
		if (Row.Kind == ECoopRow::Stage && M_History[Row.Id] != Row.Fields[FCoopRow::State])
		{
			M_History[Row.Id] = Row.Fields[FCoopRow::State];
			Log(TEXT("Stage"), Row.Id, M_History[Row.Id]);
		}
		if (bM_Stages && Row.Kind == ECoopRow::Timer && Row.Id == uint32(Stage::HoldRelay)
			&& M_Timers < TimerSamples && M_Now >= TimerAt + M_Timers * TimerInterval)
		{
			Log(TEXT("Timer"), ++M_Timers, Row.DisplayElapsed(M_Now));
		}
	}
	for (const FCoopRow& Row : Picture.Live)
	{
		Log(TEXT("Cue"), Row.Id, Row.Fields[FCoopRow::Asset]);
	}
	if (bM_Stages && M_Digests < DigestSamples && M_Now >= DigestAt + M_Digests * DigestInterval)
	{
		Log(TEXT("UI"), ++M_Digests, FCoopMissionCodec::Digest(Rows));
	}
}
