// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WarsawScreenPart.h"

#include "RTS_Survival/Missions/Warsaw/WarsawEngine.h"

#include "Engine/GameViewportClient.h"
#include "Framework/Application/SlateApplication.h"
#include "RTS_Survival/Environment/Warsaw/Death/WarsawDeathSubsystem.h"
#include "RTS_Survival/FOWSystem/FowManager/FowManager.h"
#include "RTS_Survival/GameUI/MainGameUI.h"
#include "RTS_Survival/GameUI/MiniMap/FullMapView/TacticalMapMissionWidgetSubsystem.h"
#include "RTS_Survival/Missions/Warsaw/Data/WarsawData.h"
#include "RTS_Survival/Missions/Warsaw/Director/WarsawDirector.h"
#include "RTS_Survival/Missions/Warsaw/Hud/WarsawHudLook.h"
#include "RTS_Survival/Missions/Warsaw/Hud/WarsawMapPlate.h"
#include "RTS_Survival/Missions/Warsaw/Parts/WarsawConvoysPart.h"
#include "RTS_Survival/Missions/Warsaw/Parts/WarsawPlayerPart.h"
#include "RTS_Survival/Missions/Warsaw/Parts/WarsawSitesPart.h"
#include "RTS_Survival/Missions/Warsaw/Parts/WarsawTrucksPart.h"
#include "RTS_Survival/Missions/Warsaw/Trucks/WarsawConvoyRoute.h"
#include "RTS_Survival/Missions/Warsaw/Trucks/WarsawGrainTruck.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace WarsawScreenPrivate
{
	constexpr int32 HarvestPlayer = 2;
	// A raid is "there" a little before it stands close enough to block the road.
	constexpr float ArrivedPerBlockRadius = 1.5f;
	constexpr float IslandRadiusCm = 3000.f;
	// Without this the change of the truck into a building could count as damage.
	constexpr float NearHeadquartersCm = 10000.f;
	constexpr float SmallestHit = 0.002f;
	const TCHAR* const IslandPoint = TEXT("g_island");

	bool GetIsHiding(const ESlateVisibility Visibility)
	{
		return Visibility == ESlateVisibility::Hidden || Visibility == ESlateVisibility::Collapsed;
	}

	const TCHAR* GetAnswerName(const EWarsawCueAnswer Answer)
	{
		switch (Answer)
		{
		case EWarsawCueAnswer::Queued: return TEXT("queued");
		case EWarsawCueAnswer::NoRow: return TEXT("no_row");
		case EWarsawCueAnswer::AlreadySaid: return TEXT("already_said");
		default: return TEXT("left_out");
		}
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// Calls of the director
// ---------------------------------------------------------------------------------------------------------------------

void UWarsawScreenPart::Match(const FWarsawState& State, const bool bInstant)
{
	Refresh();
}

void UWarsawScreenPart::Hear(const FWarsawEvent& Event)
{
	const FWarsawState& State = GetDirector()->GetState();
	if (Event.Type == EWarsawEventType::RaidDeparts)
	{
		M_RaidClocks.Add(Event.Raid, State.Clock);
	}
	if (Event.Type == EWarsawEventType::PocketFallen)
	{
		M_Queue.DropPocket(Event.Pocket);
	}
	if (Event.Type == EWarsawEventType::Won || Event.Type == EWarsawEventType::Lost)
	{
		M_Queue.Clear();
	}
	M_Talk.Hear(Event, State);
}

void UWarsawScreenPart::Step(const float Seconds)
{
	TryBuildWidgets();
	Refresh();
	if (not bM_IsTalking)
	{
		StartTalk();
	}
	M_Talk.Watch(GetDirector()->GetState(), ReadFacts());
	SayDue();
	PlayNext();
}

void UWarsawScreenPart::ApplyCheckpoint(const FWarsawCheckpoint& Checkpoint)
{
	M_Talk.ExpectTrucks(Checkpoint.WaitingTrucks);
}

void UWarsawScreenPart::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (M_MainHud.IsValid())
	{
		M_MainHud->OnNativeVisibilityChanged.Remove(M_HudHandle);
	}
	UTacticalMapMissionWidgetSubsystem* const Map = UTacticalMapMissionWidgetSubsystem::Get(this);
	if (IsValid(Map) && IsValid(M_Plate))
	{
		Map->RemoveMissionWidget(M_Plate);
	}
	Super::EndPlay(EndPlayReason);
}

// ---------------------------------------------------------------------------------------------------------------------
// Widgets
// ---------------------------------------------------------------------------------------------------------------------

UMainGameUI* UWarsawScreenPart::GetMainHud() const
{
	UMainGameUI* const Hud = M_Viewer.IsValid() ? M_Viewer->GetMainMenuUI() : nullptr;
	return IsValid(Hud) ? Hud : nullptr;
}

void UWarsawScreenPart::TryBuildWidgets()
{
	if (IsValid(M_Plate))
	{
		return;
	}
	if (not M_Viewer.IsValid())
	{
		M_Viewer = FRTS_Statics::GetRTSController(this);
	}
	UMainGameUI* const Hud = GetMainHud();
	const bool bHasScreen = FSlateApplication::IsInitialized() && IsValid(GetWorld()->GetGameViewport());
	if (Hud == nullptr || not bHasScreen)
	{
		return;
	}
	BuildPlate(*M_Viewer);
	M_MainHud = Hud;
	M_HudHandle = Hud->OnNativeVisibilityChanged.AddUObject(this, &UWarsawScreenPart::OnMainHudVisibility);
	OnMainHudVisibility(Hud->GetVisibility());
	M_Voice.Start(*M_Viewer);
	UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW hud built=%d"), IsValid(M_Plate) ? 1 : 0);
}

void UWarsawScreenPart::BuildPlate(ACPPController& Viewer)
{
	UTacticalMapMissionWidgetSubsystem* const Map = UTacticalMapMissionWidgetSubsystem::Get(this);
	M_Plate = CreateWidget<UWarsawMapPlate>(&Viewer, UWarsawMapPlate::StaticClass());
	if (not IsValid(M_Plate) || not IsValid(Map))
	{
		return;
	}
	const TWeakObjectPtr<UWarsawScreenPart> WeakThis(this);
	FWarsawPlateActions Actions;
	Actions.Look = [WeakThis](const EWarsawPocket Pocket)
	{
		if (WeakThis.IsValid())
		{
			WeakThis->LookAt(Pocket);
		}
	};
	Actions.SendTruck = [WeakThis](const int32 TruckNumber, const EWarsawPocket Pocket)
	{
		if (WeakThis.IsValid())
		{
			WeakThis->GetDirector()->GetTrucks()->Redirect(TruckNumber, Pocket);
			WeakThis->Refresh();
		}
	};
	M_Plate->InitActions(MoveTemp(Actions));
	Map->ShowMissionWidget(M_Plate);
}

FVector UWarsawScreenPart::GetPlaceOf(const EWarsawPocket Pocket) const
{
	const AWarsawDirector* const Director = GetDirector();
	const AActor* const Yard = Director->FindTagged(UWarsawSitesPart::GetPocketTag(Pocket));
	if (IsValid(Yard))
	{
		return Yard->GetActorLocation();
	}
	FVector Ground = FVector::ZeroVector;
	(void)Director->TryGetGround(WarsawHudModel::GetPointOfPocket(Pocket), Ground);
	return Ground;
}

void UWarsawScreenPart::OnMainHudVisibility(const ESlateVisibility Visibility)
{
	bM_IsHudHidden = WarsawScreenPrivate::GetIsHiding(Visibility);
	Refresh();
}

void UWarsawScreenPart::Refresh()
{
	const AWarsawDirector* const Director = GetDirector();
	if (Director == nullptr || not IsValid(M_Plate))
	{
		return;
	}
	M_FilmBars.Show(*GetWorld(), bM_IsHudHidden && Director->GetIsFilmPlaying());
	const FWarsawRules& Rules = Director->GetRules();
	const FWarsawHudInput Input{
		Rules.GetState(), Rules.GetNumbers(), Director->GetTrucks()->GetTrucks(), Rules.GetSecondsToConvoy(),
		Rules.GetSecondsToLateDivision()
	};
	const FWarsawHudModel Model = WarsawHudModel::Make(Input);
	M_Plate->Show(Model);
	ShowPlaces(Model);
	ShowMarks();
}

void UWarsawScreenPart::ShowMarks()
{
	AFowManager* const Fog = M_Viewer.IsValid() ? M_Viewer->GetFowManager() : nullptr;
	if (IsValid(Fog))
	{
		const FWarsawRules& Rules = GetDirector()->GetRules();
		M_Marks.Show(*Fog, *GetDirector(), WarsawHudModel::MakeMarks(Rules.GetState(), Rules.GetNumbers(), M_RaidClocks));
	}
}

void UWarsawScreenPart::ShowPlaces(const FWarsawHudModel& Model) const
{
	UTacticalMapMissionWidgetSubsystem* const Map = UTacticalMapMissionWidgetSubsystem::Get(this);
	if (not IsValid(Map))
	{
		return;
	}
	// After the breach there are no rows, so the rings go with the pockets' half of the plate.
	TArray<FTacticalMapPlaceMark> Places;
	for (const FWarsawPocketRow& Row : Model.Rows)
	{
		Places.Add({GetPlaceOf(Row.Pocket), WarsawHudModel::GetShortPocketName(Row.Pocket), WarsawHudLook::GetPocketColour(Row)});
	}
	Map->ShowPlaceMarks(MoveTemp(Places));
}

void UWarsawScreenPart::LookAt(const EWarsawPocket Pocket) const
{
	if (M_Viewer.IsValid())
	{
		M_Viewer->FocusCameraOnLocation(GetPlaceOf(Pocket));
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// Messages
// ---------------------------------------------------------------------------------------------------------------------

void UWarsawScreenPart::StartTalk()
{
	bM_IsTalking = true;
	const FWarsawRules& Rules = GetDirector()->GetRules();
	M_Queue.Start(Rules.GetState().Seed);
	M_Talk.Begin(Rules.GetNumbers(), Rules.GetState(), ReadFacts());
	if (UWarsawDeathSubsystem* const Death = GetWorld()->GetSubsystem<UWarsawDeathSubsystem>(); IsValid(Death))
	{
		Death->OnFirstBloom.AddUniqueDynamic(this, &UWarsawScreenPart::OnFirstBloom);
	}
}

FWarsawTalkFacts UWarsawScreenPart::ReadFacts()
{
	using namespace WarsawScreenPrivate;
	const AWarsawDirector& Director = *GetDirector();
	FWarsawTalkFacts Facts;
	for (const FWarsawTruck& Truck : Director.GetTrucks()->GetTrucks())
	{
		if (not Truck.Truck.IsValid())
		{
			continue;
		}
		const uint32 Id = Truck.Truck->GetUniqueID();
		Facts.Trucks.Add(Id, Truck.Pocket);
		if (Truck.State == EWarsawTruckState::WaitsForRoad)
		{
			Facts.TrucksAtBlockedRoads.Add(Id);
		}
	}
	const TArray<AWarsawConvoyRoute*> Running = Director.GetConvoys()->GetRunning();
	for (AWarsawConvoyRoute* const Route : Running)
	{
		Route->OnConvoyFinished.AddUniqueDynamic(this, &UWarsawScreenPart::OnConvoyFinished);
	}
	Facts.RunningConvoys = Running.Num();
	Facts.EscapedConvoys = M_EscapedConvoys;
	const FVector2D* const Island = Director.GetLayout().Points.Find(IslandPoint);
	Facts.bHasIslandPost = Island != nullptr
		&& Director.GetSites()->CountUnits(HarvestPlayer, FVector(*Island, 0.0), IslandRadiusCm) > 0;
	Facts.bIsHeadquartersHit = ReadIsHeadquartersHit();
	ReadRaidGoals(Facts);
	return Facts;
}

void UWarsawScreenPart::ReadRaidGoals(FWarsawTalkFacts& Facts) const
{
	using namespace WarsawScreenPrivate;
	const AWarsawDirector& Director = *GetDirector();
	const FWarsawWorldNumbers& World = Director.GetTuning().World;
	const FVector2D* const Power =
		Director.GetLayout().Points.Find(WarsawHudModel::GetPointOfPocket(EWarsawPocket::Power));
	for (const FWarsawRaidRow& Row : Director.GetRules().GetNumbers().Raids)
	{
		if (Row.Place.IsZero())
		{
			continue;
		}
		const float Radius = World.BlockRadius * ArrivedPerBlockRadius;
		Facts.EnemiesAt.Add(Row.Target, Director.GetSites()->CountUnits(HarvestPlayer, FVector(Row.Place, 0.0), Radius));
		if (Power != nullptr && FVector2D::Distance(*Power, Row.Place) <= World.PowerGunRange)
		{
			Facts.UnderPowerGuns.Add(Row.Target);
		}
	}
}

bool UWarsawScreenPart::ReadIsHeadquartersHit()
{
	using namespace WarsawScreenPrivate;
	const AWarsawDirector& Director = *GetDirector();
	const AActor* const Headquarters = Director.GetPlayerPart()->GetHeadquartersActor();
	UHealthComponent* const Health =
		IsValid(Headquarters) ? Headquarters->FindComponentByClass<UHealthComponent>() : nullptr;
	if (not IsValid(Health) || Health->GetMaxHealth() <= 0.f)
	{
		return false;
	}
	const float Now = Health->GetHealthPercentage();
	const bool bIsLess = M_Headquarters == Health && Now < M_HeadquartersHealth - SmallestHit;
	M_Headquarters = Health;
	M_HeadquartersHealth = Now;
	return bIsLess && Director.GetSites()->CountUnits(HarvestPlayer, Headquarters->GetActorLocation(), NearHeadquartersCm) > 0;
}

void UWarsawScreenPart::OnConvoyFinished(AEnemyConvoyRoute* const Route, AConvoy* const Convoy,
                                         const EConvoyOutcome Outcome)
{
	M_EscapedConvoys += Outcome == EConvoyOutcome::Escaped ? 1 : 0;
}

void UWarsawScreenPart::OnFirstBloom(const FVector Location)
{
	Say(TEXT("Warsaw_Bloom_First"));
}

void UWarsawScreenPart::Say(const FName Cue)
{
	if (GetDirector() != nullptr)
	{
		Queue({Cue, 0});
	}
}

TOptional<double> UWarsawScreenPart::GetPlayedAt(const FName Cue) const
{
	const double* const PlayedAt = M_PlayedAt.Find(Cue);
	return PlayedAt == nullptr ? TOptional<double>() : TOptional<double>(*PlayedAt);
}

void UWarsawScreenPart::SayDue()
{
	for (const FWarsawSaying& Saying : M_Talk.TakeDue(GetDirector()->GetState().Clock))
	{
		Queue(Saying);
	}
}

void UWarsawScreenPart::Queue(const FWarsawSaying& Saying)
{
	const UWarsawCues* const Cues = GetDirector()->GetCues();
	const EWarsawCueAnswer Answer = IsValid(Cues)
		? M_Queue.Add(Cues->Cues, Saying, GetWorld()->GetTimeSeconds(), M_Voice.GetSpeaker()) : EWarsawCueAnswer::NoRow;
	if (Answer == EWarsawCueAnswer::Queued)
	{
		M_Talk.NoteSaid(Saying.Group, GetDirector()->GetState());
	}
	// A fight over the headquarters asks again in every step.
	bool bIsReported = Answer == EWarsawCueAnswer::AlreadySaid;
	if (Answer == EWarsawCueAnswer::NoRow)
	{
		M_ReportedCues.Add(Saying.Group, &bIsReported);
	}
	if (not bIsReported)
	{
		UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW cue name=%s n=%d result=%s"), *Saying.Group.ToString(), Saying.Number,
		       WarsawScreenPrivate::GetAnswerName(Answer));
	}
}

void UWarsawScreenPart::PlayNext()
{
	const bool bIsFilmPlaying = GetDirector()->GetIsFilmPlaying();
	M_Voice.UseTranscriptsOfMap();
	if (bIsFilmPlaying && not bM_WasFilmPlaying)
	{
		// The film has lines of its own.
		M_Voice.StopOwnVoice();
	}
	bM_WasFilmPlaying = bIsFilmPlaying;
	const double Now = GetWorld()->GetTimeSeconds();
	const TOptional<FWarsawCuePick> Pick = M_Queue.Take(Now, M_Voice.GetSpeaker(), bIsFilmPlaying);
	const UWarsawCues* const Cues = GetDirector()->GetCues();
	const FWarsawCue* const Cue = Pick.IsSet() && IsValid(Cues) ? Cues->Cues.Find(Pick->Group) : nullptr;
	if (Cue == nullptr || not Cue->Variants.IsValidIndex(Pick->Variant))
	{
		return;
	}
	const bool bIsShown = M_Voice.Play(Cue->Variants[Pick->Variant]);
	M_PlayedAt.Add(Pick->Group, Now);
	UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW cue name=%s variant=%d result=%s"), *Pick->Group.ToString(), Pick->Variant,
	       bIsShown ? TEXT("played") : TEXT("no_screen"));
	const FName FollowUp = FWarsawTalk::GetFollowUp(Pick->Group, GetDirector()->GetState());
	if (not FollowUp.IsNone())
	{
		const EWarsawCueAnswer Answer = M_Queue.AddFollowUp(Cues->Cues, FollowUp, Now);
		UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW cue name=%s n=0 result=%s"), *FollowUp.ToString(),
		       WarsawScreenPrivate::GetAnswerName(Answer));
	}
}
