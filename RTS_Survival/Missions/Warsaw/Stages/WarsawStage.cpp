// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WarsawStage.h"

#include "RTS_Survival/Missions/Warsaw/WarsawEngine.h"

#include "Engine/LocalPlayer.h"
#include "EngineUtils.h"
#include "RTS_Survival/Environment/Warsaw/Death/WarsawDeathSubsystem.h"
#include "RTS_Survival/Missions/Warsaw/Director/WarsawDirector.h"
#include "RTS_Survival/Missions/Warsaw/Data/WarsawFilms.h"
#include "RTS_Survival/Missions/Warsaw/Hud/WarsawScreenPart.h"
#include "RTS_Survival/Missions/Warsaw/Parts/WarsawSitesPart.h"
#include "RTS_Survival/Subsystems/HotkeyProviderSubsystem/RTSHotkeyProviderSubsystem.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace WarsawStageFilms
{
	/** @return The line that is said by radio when a victory film stops before its last shot, None when it runs whole. */
	FName GetLineOfCutVictory(const FName Film, const FWarsawState& State)
	{
		// The last shot of every victory film is the square of the Old Town, with its people round the fire.
		const FString Name = Film.ToString();
		const bool bShowsOldTown = Name.StartsWith(TEXT("Victory"));
		if (not bShowsOldTown || State.GetPocket(EWarsawPocket::OldTown).GetIsAlive())
		{
			return NAME_None;
		}
		return FName(TEXT("Warsaw_Win_") + Name.RightChop(FString(TEXT("Victory")).Len()) + TEXT("_Zawada"));
	}

	void TakeDownHarvestBanners(const UWorld& World)
	{
		for (TActorIterator<AActor> It(&World); It; ++It)
		{
			if (It->GetClass()->GetName().Contains(TEXT("HarvestBanner")))
			{
				It->SetActorHiddenInGame(true);
			}
		}
	}
}

namespace WarsawStageWords
{
	const TCHAR* const MapKeyMark = TEXT("{MapKey}");

	/** @return The key as the player has bound it; M, the game's default, while it cannot be read. */
	FText GetMapKey(const UWorld& World)
	{
		const ULocalPlayer* const Player = World.GetFirstLocalPlayerFromController();
		const URTSHotkeyProviderSubsystem* const Hotkeys =
			Player ? Player->GetSubsystem<URTSHotkeyProviderSubsystem>() : nullptr;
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

void UWarsawStage::OnMissionStartedNative()
{
	Super::OnMissionStartedNative();
	AWarsawDirector* const Director = AWarsawDirector::Get(GetWorld());
	if (not IsValid(Director))
	{
		RTSFunctionLibrary::ReportError(TEXT("Warsaw: stage ") + GetName() + TEXT(" found no WarsawDirector on the map."));
		return;
	}
	M_Director = Director;
	if (Director->GetIsReady())
	{
		// Next tick: the manager is still walking through its list of missions.
		GetWorld()->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateUObject(this, &UWarsawStage::Begin));
		return;
	}
	Director->OnReady.AddUObject(this, &UWarsawStage::Begin);
}

void UWarsawStage::Begin()
{
	if (bM_HasBegun || not M_Director.IsValid())
	{
		return;
	}
	bM_HasBegun = true;
	if (GetIsOver())
	{
		FinishSilently();
		return;
	}
	M_Director->OnWarsawEvent.AddDynamic(this, &UWarsawStage::HearDirector);
	ShowMapKey();
	OnStageBegins(bIsSideStage || M_Director->GetIsPlayedInto(ClockStage));
}

void UWarsawStage::ShowMapKey()
{
	const FText Description = MissionWidgetState.MissionDescription;
	if (WarsawStageWords::GetHasMapKey(Description))
	{
		SetPlate(MissionWidgetState.MissionTitle, Description);
	}
}

bool UWarsawStage::GetIsOver() const
{
	const FWarsawState& State = M_Director->GetState();
	if (not bIsSideStage)
	{
		return State.Stage > ClockStage;
	}
	return bIsGrainTruckStage ? State.bIsGrainTruckCaptured : State.GetIsSiteDone(Site);
}

void UWarsawStage::FinishSilently()
{
	// A hidden plate also keeps the "objective completed" sound away.
	const TGuardValue<bool> Guard(bHideObjectivePlate, true);
	OnMissionComplete();
}

void UWarsawStage::HearDirector(const FWarsawEvent& Event)
{
	if (GetIsMissionComplete())
	{
		return;
	}
	if (HearEnd(Event))
	{
		return;
	}
	HearPlay(Event);
	if (GetIsOver())
	{
		M_Director->OnWarsawEvent.RemoveDynamic(this, &UWarsawStage::HearDirector);
		ClearMarks();
		OnStageIsOver();
	}
}

void UWarsawStage::HearPlay(const FWarsawEvent& Event)
{
	switch (Event.Type)
	{
	case EWarsawEventType::PocketJoined: OnPocketJoined(Event.Pocket);
		break;
	case EWarsawEventType::PocketFallen: OnPocketFallen(Event.Pocket);
		break;
	case EWarsawEventType::PocketStarving: OnPocketStarving(Event.Pocket);
		break;
	case EWarsawEventType::ConvoyDeparts: OnConvoyDeparts(Event.Road, Event.Number);
		break;
	case EWarsawEventType::RaidDeparts: OnRaidDeparts(Event.Raid);
		break;
	case EWarsawEventType::SecondWayOpened: OnSecondWayOpened();
		break;
	case EWarsawEventType::LateDivisionCalled: OnLateDivisionCalled(Event.Value);
		break;
	case EWarsawEventType::LateDivisionEnters: OnLateDivisionEnters();
		break;
	case EWarsawEventType::SiloBurnt: OnSiloBurnt(Event.Number);
		break;
	default:
		break;
	}
}

bool UWarsawStage::HearEnd(const FWarsawEvent& Event)
{
	if (Event.Type == EWarsawEventType::Won)
	{
		OnMissionWon(M_Director->GetState().GetSeedShare());
		return true;
	}
	if (Event.Type == EWarsawEventType::Lost)
	{
		OnMissionLost(M_Director->GetState().GetIsVaultBurnt());
		return true;
	}
	// Only the end moves the state to Ended, and its own event follows; the stage must not finish before it.
	return M_Director->GetState().GetIsOver();
}

bool UWarsawStage::PlayFilm(const FName Film)
{
	const FWarsawFilm* const Found = M_Director.IsValid() ? M_Director->FindFilm(Film) : nullptr;
	if (not Found)
	{
		return false;
	}
	if (M_Director->GetIsFilmPlaying() || Found->Shots.IsEmpty())
	{
		Say(Found->RadioCue);
		return false;
	}
	M_Film = Film;
	M_Director->NoteFilm(*this);
	UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW film %s"), *Film.ToString());
	const FName LineOfCut = WarsawStageFilms::GetLineOfCutVictory(Film, M_Director->GetState());
	if (LineOfCut.IsNone())
	{
		return PlayCameraTour(Found->Shots, Found->Settings);
	}
	constexpr int32 FirstShotOnly = 1;
	TArray<FMissionCameraTourShot> Shots = Found->Shots;
	Shots.SetNum(FirstShotOnly);
	Say(LineOfCut);
	return PlayCameraTour(Shots, Found->Settings);
}

void UWarsawStage::OnCameraTourFinishedNative(const int32 ID, const bool bWasShown)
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

void UWarsawStage::PlayLandingFilm()
{
	if (not M_Director.IsValid())
	{
		return;
	}
	const FName Landing = M_Director->GetSites()->GetLandingPoint();
	const bool bIsMiddle = Landing == TEXT("slip_m");
	(void)PlayFilm(Landing == TEXT("slip_n") ? TEXT("LandingNorth") : bIsMiddle ? TEXT("LandingMiddle") : TEXT("LandingSouth"));
}

void UWarsawStage::PlayPocketFilm(const EWarsawPocket Pocket)
{
	if (not M_Director.IsValid() || Pocket == EWarsawPocket::None)
	{
		return;
	}
	const FWarsawState& State = M_Director->GetState();
	const EWarsawPocketLife Life = State.GetPocket(Pocket).Life;
	int32 Same = 0;
	for (const FWarsawPocketState& Row : State.Pockets)
	{
		Same += Row.Life == Life ? 1 : 0;
	}
	const FString Prefix = Life == EWarsawPocketLife::Joined ? TEXT("Joined") : TEXT("Fallen");
	const FName Film(*(Prefix + StaticEnum<EWarsawPocket>()->GetNameStringByValue(static_cast<int64>(Pocket))));
	if (Same <= 1)
	{
		(void)PlayFilm(Film);
		return;
	}
	if (const FWarsawFilm* const Found = M_Director->FindFilm(Film))
	{
		Say(Found->RadioCue);
	}
}

void UWarsawStage::PlayBreachFilm()
{
	if (M_Director.IsValid())
	{
		M_Director->CutFilm();
		(void)PlayFilm(M_Director->GetState().bIsBreachedBySecondWay ? TEXT("BreachSecondWay") : TEXT("BreachGate"));
	}
}

void UWarsawStage::PlayEndFilm()
{
	if (not M_Director.IsValid())
	{
		return;
	}
	M_Director->CutFilm();
	if (UWarsawDeathSubsystem* const Death = GetWorld()->GetSubsystem<UWarsawDeathSubsystem>())
	{
		// The cameras look over the truck roads.
		constexpr bool bIsInstant = false;
		Death->EndAllBlooms(bIsInstant);
	}
	const FWarsawState& State = M_Director->GetState();
	if (not State.bIsWon)
	{
		(void)PlayFilm(State.GetIsVaultBurnt() ? TEXT("DefeatVault") : TEXT("DefeatHQ"));
		return;
	}
	WarsawStageFilms::TakeDownHarvestBanners(*GetWorld());
	constexpr float MostShare = 0.65f;
	constexpr float HalfShare = 0.3f;
	const float Share = State.GetSeedShare();
	(void)PlayFilm(Share >= MostShare ? TEXT("VictoryMost") : Share >= HalfShare ? TEXT("VictoryHalf") : TEXT("VictoryLittle"));
}

void UWarsawStage::OnCleanUpMission()
{
	if (M_Director.IsValid())
	{
		M_Director->OnReady.RemoveAll(this);
		M_Director->OnWarsawEvent.RemoveDynamic(this, &UWarsawStage::HearDirector);
	}
	Super::OnCleanUpMission();
}

void UWarsawStage::Say(const FName Cue) const
{
	if (M_Director.IsValid())
	{
		M_Director->GetScreen()->Say(Cue);
	}
}

void UWarsawStage::SetPlate(const FText Title, const FText Description)
{
	SetMissionObjectiveText(Title, WarsawStageWords::FillIn(Description, *GetWorld()));
}

void UWarsawStage::MarkPoint(const FName PointId, const EMinimapIconType Icon)
{
	FVector Ground;
	if (not M_Director.IsValid() || not M_Director->TryGetGround(PointId, Ground))
	{
		return;
	}
	const FName IconId = AddCustomMiniMapIcon(PointId, Icon, Ground, FRotator::ZeroRotator, FMinimapIconTextPayload());
	M_Marks.Add(IconId);
}

void UWarsawStage::ClearMarks()
{
	for (const FName Mark : M_Marks)
	{
		(void)RemoveCustomMiniMapIcon(Mark);
	}
	M_Marks.Reset();
}

FVector UWarsawStage::GetPoint(const FName PointId) const
{
	FVector Ground = FVector::ZeroVector;
	if (M_Director.IsValid())
	{
		(void)M_Director->TryGetGround(PointId, Ground);
	}
	return Ground;
}
