// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertStage.h"

#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"

#include "Engine/LocalPlayer.h"
#include "RTS_Survival/Missions/Velbert/Director/VelbertDirector.h"
#include "RTS_Survival/Missions/Velbert/Enemy/VelbertColumnPart.h"
#include "RTS_Survival/Missions/Velbert/Parts/VelbertScenesPart.h"
#include "RTS_Survival/Missions/Velbert/Data/VelbertFilms.h"
#include "RTS_Survival/Missions/Velbert/Hud/VelbertScreenPart.h"
#include "RTS_Survival/Subsystems/HotkeyProviderSubsystem/RTSHotkeyProviderSubsystem.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace VelbertStageWords
{
	const TCHAR* const MapKeyMark = TEXT("{MapKey}");

	URTSHotkeyProviderSubsystem* FindHotkeys(const UWorld& World)
	{
		const ULocalPlayer* const Player = World.GetFirstLocalPlayerFromController();
		return Player ? Player->GetSubsystem<URTSHotkeyProviderSubsystem>() : nullptr;
	}

	/** @return The key as the player has bound it; M, the game's default, while it cannot be read. */
	FText GetMapKey(const UWorld& World)
	{
		const URTSHotkeyProviderSubsystem* const Hotkeys = FindHotkeys(World);
		const FText Key = Hotkeys ? Hotkeys->GetDisplayKeyForNamedAction(RTSHotkeyTypes::TacticalMapActionName) : FText();
		return Key.IsEmpty() ? FText::FromString(TEXT("M")) : Key;
	}

	bool GetHasMapKey(const FText& Text)
	{
		return Text.ToString().Contains(MapKeyMark);
	}

	FText FillIn(const FText& Text, const UWorld& World)
	{
		FFormatNamedArguments Words;
		Words.Add(TEXT("MapKey"), GetMapKey(World));
		return GetHasMapKey(Text) ? FText::Format(Text, Words) : Text;
	}
}

void UVelbertStage::OnMissionStartedNative()
{
	Super::OnMissionStartedNative();
	AVelbertDirector* const Director = AVelbertDirector::Get(GetWorld());
	if (not IsValid(Director))
	{
		RTSFunctionLibrary::ReportError(TEXT("Velbert: stage ") + GetName() + TEXT(" found no VelbertDirector on the map."));
		return;
	}
	M_Director = Director;
	if (Director->GetIsReady())
	{
		// Next tick: the manager is still walking through its list of missions.
		GetWorld()->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateUObject(this, &UVelbertStage::Begin));
		return;
	}
	Director->OnReady.AddUObject(this, &UVelbertStage::Begin);
}

void UVelbertStage::Begin()
{
	if (bM_HasBegun || not M_Director.IsValid())
	{
		return;
	}
	bM_HasBegun = true;
	if (GetIsOver() || GetIsTooLate())
	{
		FinishSilently();
		return;
	}
	M_Director->OnVelbertEvent.AddDynamic(this, &UVelbertStage::HearDirector);
	if (not bIsSideStage)
	{
		M_Director->NoteMainStage(*this);
	}
	ShowMapKey();
	ListenToMapKey();
	OnStageBegins(bIsSideStage || M_Director->GetIsPlayedInto(ClockStage));
}

void UVelbertStage::ShowMapKey()
{
	const FText Description = MissionWidgetState.MissionDescription;
	if (VelbertStageWords::GetHasMapKey(Description))
	{
		SetPlate(MissionWidgetState.MissionTitle, Description);
	}
}

void UVelbertStage::ListenToMapKey()
{
	URTSHotkeyProviderSubsystem* const Hotkeys = VelbertStageWords::FindHotkeys(*GetWorld());
	if (not IsValid(Hotkeys))
	{
		return;
	}
	M_MapKeyHandle = Hotkeys->OnNamedActionHotkeyUpdated().AddWeakLambda(this, [this](const FName Action, const FText&)
	{
		if (Action == RTSHotkeyTypes::TacticalMapActionName && VelbertStageWords::GetHasMapKey(M_PlateDescription))
		{
			ShowPlate();
		}
	});
}

void UVelbertStage::StopListeningToMapKey()
{
	const UWorld* const World = GetWorld();
	URTSHotkeyProviderSubsystem* const Hotkeys = IsValid(World) ? VelbertStageWords::FindHotkeys(*World) : nullptr;
	if (IsValid(Hotkeys))
	{
		Hotkeys->OnNamedActionHotkeyUpdated().Remove(M_MapKeyHandle);
	}
	M_MapKeyHandle.Reset();
}

bool UVelbertStage::GetIsOver() const
{
	const FVelbertState& State = M_Director->GetState();
	if (not bIsSideStage)
	{
		return State.Stage > ClockStage;
	}
	return GetIsSideTargetDone();
}

bool UVelbertStage::GetIsSideTargetDone() const
{
	const FVelbertState& State = M_Director->GetState();
	switch (SideTarget)
	{
	case EVelbertSideTarget::BrokenBridge: return State.bIsBridgeMended;
	case EVelbertSideTarget::AmmoTruck: return bM_HasShotTruck;
	case EVelbertSideTarget::FireBasket: return State.LitBaskets.Contains(true);
	default: return State.GetIsSiteDone(Site);
	}
}

bool UVelbertStage::GetIsTooLate() const
{
	return bIsSideStage && SideTarget != EVelbertSideTarget::Site && M_Director->GetState().Stage > EVelbertStageId::Lie3;
}

void UVelbertStage::FinishSilently()
{
	// A hidden plate also keeps the "objective completed" sound away.
	const TGuardValue<bool> Guard(bHideObjectivePlate, true);
	OnMissionComplete();
}

void UVelbertStage::HearDirector(const FVelbertEvent& Event)
{
	if (GetIsMissionComplete())
	{
		return;
	}
	if (HearEnd(Event))
	{
		return;
	}
	bM_HasShotTruck |= Event.Type == EVelbertEventType::TruckLost;
	TellGraph(Event);
	if (GetIsOver())
	{
		M_Director->OnVelbertEvent.RemoveDynamic(this, &UVelbertStage::HearDirector);
		ClearMarks();
		OnStageIsOver();
		return;
	}
	if (GetIsTooLate())
	{
		M_Director->OnVelbertEvent.RemoveDynamic(this, &UVelbertStage::HearDirector);
		ClearMarks();
		FinishSilently();
	}
}

void UVelbertStage::TellGraph(const FVelbertEvent& Event)
{
	OnClockEvent(Event.Type, Event.Place, Event.Number, Event.Value);
	const int32 Lie = FVelbertState::GetLieOfStage(ClockStage);
	if (Event.Type == EVelbertEventType::LieSwitched && not bIsSideStage && FVelbertState::GetLieOfPlace(Event.Place) == Lie)
	{
		OnLieSwitched(Event.Number != 0);
	}
	if (Event.Type == EVelbertEventType::ColumnEnters)
	{
		OnColumnEnters();
	}
}

bool UVelbertStage::HearEnd(const FVelbertEvent& Event)
{
	const FVelbertState& State = M_Director->GetState();
	if (Event.Type == EVelbertEventType::Won)
	{
		OnMissionWon(not State.bIsLieBroken);
		return true;
	}
	if (Event.Type == EVelbertEventType::Lost)
	{
		OnMissionLost(State.bIsHqLost);
		return true;
	}
	// Only the end moves the state to Ended, and its own event follows; the stage must not finish before it.
	return State.GetIsOver();
}

bool UVelbertStage::PlayFilm(const FName Film)
{
	const FVelbertFilm* const Found = M_Director.IsValid() ? M_Director->FindFilm(Film) : nullptr;
	if (not Found)
	{
		UE_LOG(LogVelbert, Warning, TEXT("RTS_VELBERT film %s is missing"), *Film.ToString());
		TellFilmOver(Film);
		return false;
	}
	if (M_Director->GetIsFilmPlaying() || Found->Shots.IsEmpty())
	{
		Say(Found->RadioCue);
		TellFilmOver(Film);
		return false;
	}
	M_Film = Film;
	M_Director->NoteFilm(*this, Film);
	UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT film %s"), *Film.ToString());
	TArray<FMissionCameraTourShot> Shots = Found->Shots;
	M_Director->GetScenes()->FitShots(Film, Shots);
	return PlayCameraTour(Shots, Found->Settings);
}

void UVelbertStage::TellFilmOver(const FName Film)
{
	GetWorld()->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this, Film]()
	{
		if (not GetIsMissionComplete())
		{
			OnFilmOver(Film);
		}
	}));
}

void UVelbertStage::OnCameraTourFinishedNative(const int32 ID, const bool bWasShown)
{
	Super::OnCameraTourFinishedNative(ID, bWasShown);
	if (M_Film.IsNone())
	{
		return;
	}
	const FName Film = M_Film;
	M_Film = NAME_None;
	OnFilmOver(Film);
}

FName UVelbertStage::ChooseBreakFilm(const FVelbertState& State, const bool bHasStoodAtCanvas)
{
	if (State.Guns.bIsDestroyed)
	{
		return TEXT("LieBreaksGuns");
	}
	switch (State.Column.LastClue)
	{
	case EVelbertClue::Attacked: return TEXT("LieBreaksShot");
	case EVelbertClue::UnitSeen: return bHasStoodAtCanvas ? TEXT("LieBreaksClue") : TEXT("LieBreaksSeen");
	default: return TEXT("LieBreaksLight");
	}
}

void UVelbertStage::PlayBreakFilm()
{
	if (M_Director.IsValid())
	{
		M_Director->CutFilm();
		(void)PlayFilm(ChooseBreakFilm(M_Director->GetState(), M_Director->GetColumn()->GetHasStoodAtLie()));
	}
}

void UVelbertStage::PlayEndFilm()
{
	if (not M_Director.IsValid())
	{
		return;
	}
	M_Director->CutFilm();
	const FVelbertState& State = M_Director->GetState();
	if (State.bIsWon)
	{
		(void)PlayFilm(State.bIsLieBroken ? TEXT("VictoryHard") : TEXT("VictoryHeld"));
		return;
	}
	(void)PlayFilm(State.bIsHqLost ? TEXT("DefeatHQ") : TEXT("DefeatMills"));
}

void UVelbertStage::OnCleanUpMission()
{
	if (M_Director.IsValid())
	{
		M_Director->OnReady.RemoveAll(this);
		M_Director->OnVelbertEvent.RemoveDynamic(this, &UVelbertStage::HearDirector);
	}
	StopListeningToMapKey();
	Super::OnCleanUpMission();
}

void UVelbertStage::Say(const FName Cue) const
{
	if (M_Director.IsValid())
	{
		M_Director->GetScreen()->Say(Cue);
	}
}

void UVelbertStage::SetPlate(const FText Title, const FText Description)
{
	M_PlateTitle = Title;
	M_PlateDescription = Description;
	ShowPlate();
}

void UVelbertStage::ShowPlate()
{
	SetMissionObjectiveText(M_PlateTitle, VelbertStageWords::FillIn(M_PlateDescription, *GetWorld()));
}

void UVelbertStage::MarkPoint(const FName PointId, const EMinimapIconType Icon)
{
	FVector Ground;
	if (not M_Director.IsValid() || not M_Director->TryGetGround(PointId, Ground))
	{
		return;
	}
	const FName IconId = AddCustomMiniMapIcon(PointId, Icon, Ground, FRotator::ZeroRotator, FMinimapIconTextPayload());
	M_Marks.Add(IconId);
}

void UVelbertStage::ClearMarks()
{
	for (const FName Mark : M_Marks)
	{
		(void)RemoveCustomMiniMapIcon(Mark);
	}
	M_Marks.Reset();
}

FVector UVelbertStage::GetPoint(const FName PointId) const
{
	FVector Ground = FVector::ZeroVector;
	if (M_Director.IsValid())
	{
		(void)M_Director->TryGetGround(PointId, Ground);
	}
	return Ground;
}
