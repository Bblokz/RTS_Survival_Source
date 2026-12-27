// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderSoundImports.h"

#include "HAL/FileManager.h"
#include "RTS_Survival/WorldBuilder/Sounds/WorldBuilderSoundEdit.h"
#include "WorldBuilderMissionEditor.h"

#define LOCTEXT_NAMESPACE "WorldBuilderSoundImports"

namespace WorldBuilderSoundImportsPrivate
{
	constexpr int64 LinesPerBatch = FWorldBuilderSoundImport::MaxFiles + 1;

	FWorldBuilderSoundImportLine MakeLine(const FWorldBuilderImportFile& File, const int64 FirstLine,
	                                     const TOptional<EWorldBuilderFilmTrack>& Track)
	{
		FString Name = File.Settings.Name;
		if (Name.IsEmpty() && not File.FilePath.IsEmpty())
		{
			Name = WorldBuilderSoundEdit::MakeName(File.FilePath);
		}
		return {FirstLine + File.Key - 1, MoveTemp(Name), Track.Get(File.Settings.Track), File.Error};
	}

	FText FormatFailure(const FWorldBuilderSoundImportLine& Line)
	{
		return Line.Name.IsEmpty() ? Line.Error
			: FText::Format(LOCTEXT("FileError", "{0}: {1}"), FText::FromString(Line.Name), Line.Error);
	}

	FText GetMapRejection(const FWorldBuilderMission& Mission, const FWorldBuilderOwnSound& Sound, const int64 RemainingBytes)
	{
		if (Mission.OwnSounds.Num() >= WorldBuilderOwnSoundLimits::MaxSounds)
		{
			return LOCTEXT("MapCountLimit", "This map has no room for more sounds.");
		}
		if (Sound.Data && Sound.Data->GetBytes() > RemainingBytes)
		{
			return LOCTEXT("MapSizeLimit", "This map has reached the size limit for sounds.");
		}
		return LOCTEXT("SoundNotStored", "This sound could not go into the map.");
	}

	void ImportIntoFilm(FWorldBuilderMissionEditor& Editor, const int32 Target, const TArray<FWorldBuilderOwnSound>& Sounds,
	                   const TOptional<float>& PiecesAt, FText& OutPieceError)
	{
		FWorldBuilderFilmEditor& Film = Editor.GetFilms();
		Editor.FinishEdit();
		FText Error;
		if (not PiecesAt.IsSet() || Target == Film.GetFilm())
		{
			Film.AddOwnSounds(Sounds, PiecesAt, Error, &OutPieceError);
			return;
		}
		const int32 Open = Film.GetFilm();
		const FWorldBuilderFilmItem Selected = Film.GetSelected();
		const float Playhead = Film.GetPlayhead();
		const FWorldBuilderTimelineView View = Film.GetView();
		Film.OpenFilm(Target);
		Film.AddOwnSounds(Sounds, PiecesAt, Error, &OutPieceError);
		Film.OpenFilm(Open);
		Film.SetPlayhead(Playhead);
		Film.GetView() = View;
		Film.Select(Selected);
	}
}

bool FWorldBuilderSoundImports::SetDocument(const FWorldBuilderDocument& Document)
{
	if (M_Document == &Document && M_DocumentId == Document.Header.Id)
	{
		return false;
	}
	M_Batches.Reset();
	M_Failures.Reset();
	// The id of a sound is made of its data, so where it came from holds for every map of this game.
	M_Document = &Document;
	M_DocumentId = Document.Header.Id;
	return true;
}

FText FWorldBuilderSoundImports::Add(const TArray<FString>& Paths, const TOptional<EWorldBuilderFilmTrack>& Track,
                                   const TOptional<float>& PiecesAt, const int32 Film)
{
	using namespace WorldBuilderSoundImportsPrivate;
	if (not M_Document || Paths.IsEmpty())
	{
		return FText();
	}
	M_Failures.Reset();
	if (M_NextLine > MAX_int64 - LinesPerBatch)
	{
		return LOCTEXT("QueueFull", "The sound import queue is full.");
	}
	const bool bIsSoundTrack = Track.IsSet() && *Track >= EWorldBuilderFilmTrack::Voice && *Track <= EWorldBuilderFilmTrack::Sound;
	const TOptional<EWorldBuilderFilmTrack> SoundTrack = bIsSoundTrack ? Track : TOptional<EWorldBuilderFilmTrack>();
	TUniquePtr<FBatch> Batch = MakeUnique<FBatch>();
	constexpr bool bPacksAtOnce = true;
	if (Batch->Import.Add(Paths, bPacksAtOnce, SoundTrack).IsEmpty())
	{
		return LOCTEXT("NoFiles", "No sound files found.");
	}
	Batch->PiecesAt = PiecesAt;
	Batch->Track = SoundTrack;
	Batch->Film = Film;
	Batch->FirstLine = M_NextLine;
	M_NextLine += LinesPerBatch;
	M_Batches.Add(MoveTemp(Batch));
	return FText();
}

FWorldBuilderSoundImportsUpdate FWorldBuilderSoundImports::Update(const FWorldBuilderDocument& Document, FWorldBuilderMissionEditor& Editor,
                                                                  const bool bCanCommit)
{
	FWorldBuilderSoundImportsUpdate Result;
	Result.bLinesChanged = SetDocument(Document);
	if (M_Batches.IsEmpty() || Editor.GetFilms().GetMission() != &Document.Mission)
	{
		return Result;
	}
	FBatch& Batch = *M_Batches[0];
	Result.bLinesChanged = Batch.Import.Update() || Result.bLinesChanged;
	CollectFailures(Batch, Result);
	if (not bCanCommit || Batch.Import.GetIsBusy())
	{
		return Result;
	}
	Commit(Batch, Editor, Result);
	M_Batches.RemoveAt(0);
	Result.bLinesChanged = true;
	return Result;
}

void FWorldBuilderSoundImports::CollectFailures(FBatch& Batch, FWorldBuilderSoundImportsUpdate& Result)
{
	for (const FWorldBuilderImportFile& File : Batch.Import.GetFiles())
	{
		if (File.State != EWorldBuilderImportState::Failed || Batch.ReportedFailures.Contains(File.Key))
		{
			continue;
		}
		Batch.ReportedFailures.Add(File.Key);
		AddFailure(WorldBuilderSoundImportsPrivate::MakeLine(File, Batch.FirstLine, Batch.Track), File.Error, Result);
	}
}

void FWorldBuilderSoundImports::Commit(FBatch& Batch, FWorldBuilderMissionEditor& Editor, FWorldBuilderSoundImportsUpdate& Result)
{
	TArray<FWorldBuilderOwnSound> Sounds;
	for (const FWorldBuilderImportFile& File : Batch.Import.GetFiles())
	{
		if (File.State == EWorldBuilderImportState::Done)
		{
			Sounds.Add(File.Sound);
		}
	}
	if (Sounds.IsEmpty())
	{
		return;
	}
	FText PieceError;
	WorldBuilderSoundImportsPrivate::ImportIntoFilm(Editor, Batch.Film, Sounds, Batch.PiecesAt, PieceError);
	const FWorldBuilderMission* const Mission = Editor.GetFilms().GetMission();
	if (not Mission)
	{
		return;
	}
	KeepCommittedFiles(Batch, *Mission, Result);
	// Last, because files that were left out also stay in the list with their reason.
	if (not PieceError.IsEmpty())
	{
		Result.Messages.Add(PieceError);
	}
}

void FWorldBuilderSoundImports::KeepCommittedFiles(const FBatch& Batch, const FWorldBuilderMission& Mission,
                                                  FWorldBuilderSoundImportsUpdate& Result)
{
	const int64 Room = WorldBuilderOwnSoundLimits::MaxMapBytes - WorldBuilderOwnSounds::CountBytes(Mission.OwnSounds);
	for (const FWorldBuilderImportFile& File : Batch.Import.GetFiles())
	{
		if (File.State != EWorldBuilderImportState::Done)
		{
			continue;
		}
		const FString& Id = File.Sound.Id;
		if (not WorldBuilderOwnSounds::Find(Mission.OwnSounds, Id))
		{
			const FText Reason = WorldBuilderSoundImportsPrivate::GetMapRejection(Mission, File.Sound, Room);
			AddFailure(WorldBuilderSoundImportsPrivate::MakeLine(File, Batch.FirstLine, Batch.Track), Reason, Result);
			continue;
		}
		Result.SelectedId = Id;
		// The same recording can come from a new place; the old file can be gone by then, or have another take.
		KeepOrigin(Id, {File.FilePath, File.Settings, File.Fingerprint});
	}
}

void FWorldBuilderSoundImports::AddFailure(FWorldBuilderSoundImportLine Line, const FText& Error, FWorldBuilderSoundImportsUpdate& Result)
{
	Line.Error = Error;
	Result.Messages.Add(WorldBuilderSoundImportsPrivate::FormatFailure(Line));
	M_Failures.Add(MoveTemp(Line));
	Result.bLinesChanged = true;
}

TArray<FWorldBuilderSoundImportLine> FWorldBuilderSoundImports::GetLines() const
{
	TArray<FWorldBuilderSoundImportLine> Lines = M_Failures;
	for (const TUniquePtr<FBatch>& Batch : M_Batches)
	{
		for (const FWorldBuilderImportFile& File : Batch->Import.GetFiles())
		{
			if (not Batch->ReportedFailures.Contains(File.Key))
			{
				Lines.Add(WorldBuilderSoundImportsPrivate::MakeLine(File, Batch->FirstLine, Batch->Track));
			}
		}
	}
	return Lines;
}

bool FWorldBuilderSoundImports::DismissFailure(const int64 Key)
{
	return M_Failures.RemoveAll([Key](const FWorldBuilderSoundImportLine& Line) { return Line.Key == Key; }) > 0;
}

FText FWorldBuilderSoundImports::GetLatestFailureMessage() const
{
	return M_Failures.IsEmpty() ? FText() : WorldBuilderSoundImportsPrivate::FormatFailure(M_Failures.Last());
}

TOptional<FWorldBuilderSoundOrigin> FWorldBuilderSoundImports::FindOrigin(const FString& Id) const
{
	const FWorldBuilderSoundOrigin* const Origin = M_Origins.Find(Id);
	return Origin ? TOptional<FWorldBuilderSoundOrigin>(*Origin) : TOptional<FWorldBuilderSoundOrigin>();
}

void FWorldBuilderSoundImports::KeepOrigin(const FString& Id, const FWorldBuilderSoundOrigin& Origin)
{
	M_Origins.Add(Id, Origin);
}

#undef LOCTEXT_NAMESPACE
