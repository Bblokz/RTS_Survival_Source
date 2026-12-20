#include "CoopHudModel.h"
#include "../../Players/Films/CoopFilmDirector.h"

namespace CoopHudModel
{
	using R = FCoopRow;
	constexpr uint32 MsPerSecond = 1000;

	void ReadPlate(FCoopHudModel& Next, const FCoopHudModel& Previous, const R& Row, const uint32 Stamp)
	{
		const auto& Fields = Row.Fields;
		const auto State = ECoopStageState(Fields[R::State]);
		if (State == ECoopStageState::Completed)
		{
			const auto* Prior = Previous.Plates.Find(Row.Key());
			const uint32 Start = Prior ? Prior->FadeStart.Get(Stamp) : Stamp;
			if (Prior && Stamp >= Start && Stamp - Start < FCoopHudModel::FadeMs)
			{
				Next.Plates.Add(Row.Key(), *Prior).FadeStart = Start;
			}
			return;
		}
		if (not Fields[R::Visible] || State != ECoopStageState::Active)
		{
			return;
		}
		auto& Plate = Next.Plates.Add(Row.Key());
		Plate.Stage = Row.Kind == ECoopRow::Stage ? Row.Id : Fields[R::Parent];
		if (not Plate.Stage)
		{
			Plate.Stage = Fields[R::Title];
		}
		Plate.Order = Fields[R::Order];
		Plate.Progress = Fields[R::Progress];
		Plate.Target = Fields[R::Target];
	}

	void ReadTimer(FCoopHudModel& Next, const R& Row, const uint32 Stamp)
	{
		const auto& Fields = Row.Fields;
		const uint32 Stage = Fields[R::Stage];
		const R Parent{ECoopRow::Stage, Stage, {}};
		auto* Plate = Next.Plates.Find(Parent.Key());
		if (Stage && (not Plate || Plate->FadeStart.IsSet()))
		{
			return;
		}
		const uint32 Elapsed = Row.DisplayElapsed(Stamp);
		const uint32 Duration = Fields[R::Duration];
		const uint32 Seconds = (Duration - Elapsed + MsPerSecond - 1) / MsPerSecond;
		Next.Timers.Add(Row.Id, FCoopHudTimer{Stage, Seconds, Fields[R::Held] != 0});
		if (Plate && Stage == uint32(EBerlinStage::HoldRelay))
		{
			// The host replaces the transfer timer with a short finish delay once secured.
			Plate->Progress = Duration == Plate->Target ? Elapsed : Plate->Target;
		}
	}

	void ReadMatch(FCoopHudModel& Next, const R& Row, const uint8 LocalOwner)
	{
		const auto& Fields = Row.Fields;
		if (Fields[R::Result])
		{
			Next.Result = ECoopResult(Fields[R::Reason]);
		}
		const R Home{ECoopRow::Stage, uint32(EBerlinStage::KeepHQ), {}};
		auto* Plate = Next.Plates.Find(Home.Key());
		if (not Plate)
		{
			return;
		}
		constexpr uint8 Host = 1;
		constexpr uint8 Guest = 2;
		Plate->Homes.Reset();
		Plate->Homes.Add(FCoopHudHome{Host, ECoopHome(Fields[R::HostHQ]), LocalOwner == Host});
		Plate->Homes.Add(FCoopHudHome{Guest, ECoopHome(Fields[R::GuestHQ]), LocalOwner == Guest});
	}

	bool Playing(const R& Row, const uint32 Stamp)
	{
		return Row.Fields[R::At] <= Stamp && Stamp < Row.Fields[R::Expires];
	}

	void ReadDetail(FCoopHudModel& Next, const R& Row, const uint32 Stamp, const uint8 LocalOwner)
	{
		const auto& Fields = Row.Fields;
		if (Row.Kind == ECoopRow::Match)
		{
			ReadMatch(Next, Row, LocalOwner);
		}
		else if (Row.Kind == ECoopRow::Film)
		{
			FCoopFilmState Film;
			Film.Instance = Row.Id;
			Film.Phase = ECoopFilmPhase(Fields[R::FilmPhase]);
			Film.Start = Fields[R::Begin];
			Film.End = Fields[R::End];
			Film.Skip = Fields[R::Skip];
			Next.bFilmActive = Film.Active(Stamp);
		}
		else if (Row.Kind == ECoopRow::Timer)
		{
			ReadTimer(Next, Row, Stamp);
		}
		else if (Row.Kind == ECoopRow::Marker && (not Fields[R::Expiry] || Stamp < Fields[R::Expiry]))
		{
			Next.Markers.Add(Row.Id, Row);
		}
		else if (Row.Kind == ECoopRow::Loop && Playing(Row, Stamp))
		{
			Next.Loops.Add(Row.Id, Row);
		}
	}
}

void FCoopHudModel::Apply(const FCoopMissionPicture& Picture, const uint8 LocalOwner)
{
	FCoopHudModel Next;
	Next.M_LastCue = M_LastCue;
	Next.Result = Result;
	for (const FCoopRow& Row : Picture.Persistent)
	{
		if ((Row.Kind == ECoopRow::Stage || Row.Kind == ECoopRow::Objective) && Row.Valid())
		{
			CoopHudModel::ReadPlate(Next, *this, Row, Picture.Stamp);
		}
	}
	for (const FCoopRow& Row : Picture.Persistent)
	{
		if (Row.Valid())
		{
			CoopHudModel::ReadDetail(Next, Row, Picture.Stamp, LocalOwner);
		}
	}
	Next.bShowResult = Result == ECoopResult::Running && Next.Result != ECoopResult::Running;
	if (Next.Result != ECoopResult::Running)
	{
		Next.Plates.Reset();
		Next.Timers.Reset();
		Next.Loops.Reset();
		Next.Markers.Reset();
		*this = MoveTemp(Next);
		return;
	}
	Next.PendingVoices = MoveTemp(PendingVoices);
	constexpr uint32 Voice = 1;
	for (const FCoopRow& Row : Picture.Live)
	{
		if (Row.Kind == ECoopRow::Cue && Row.Id > Next.M_LastCue && Row.Valid()
			&& CoopHudModel::Playing(Row, Picture.Stamp))
		{
			auto& Queue = Row.Fields[FCoopRow::Type] == Voice ? Next.PendingVoices : Next.Cues;
			Queue.Add(Row);
			Next.M_LastCue = Row.Id;
		}
	}
	*this = MoveTemp(Next);
}

TOptional<FCoopRow> FCoopHudModel::TakeVoice(const uint32 Stamp)
{
	if (bFilmActive || PendingVoices.IsEmpty() || Stamp < PendingVoices[0].Fields[FCoopRow::At])
	{
		return {};
	}
	FCoopRow Cue = MoveTemp(PendingVoices[0]);
	PendingVoices.RemoveAt(0);
	auto& Fields = Cue.Fields;
	Fields[FCoopRow::Expires] += Stamp - Fields[FCoopRow::At];
	Fields[FCoopRow::At] = Stamp;
	return Cue;
}
