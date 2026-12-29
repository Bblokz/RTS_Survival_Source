// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertScreenPart.h"

#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"

#include "Engine/GameViewportClient.h"
#include "Framework/Application/SlateApplication.h"
#include "RTS_Survival/FOWSystem/FowManager/FowManager.h"
#include "RTS_Survival/FactionSystem/Factions/Factions.h"
#include "RTS_Survival/GameUI/MainGameUI.h"
#include "RTS_Survival/GameUI/MiniMap/FullMapView/TacticalMapMissionWidgetSubsystem.h"
#include "RTS_Survival/Missions/Velbert/Data/VelbertData.h"
#include "RTS_Survival/Missions/Velbert/Director/VelbertDirector.h"
#include "RTS_Survival/Missions/Velbert/Enemy/VelbertColumnPart.h"
#include "RTS_Survival/Missions/Velbert/Enemy/VelbertEnemyPart.h"
#include "RTS_Survival/Missions/Velbert/Guns/VelbertGunsPart.h"
#include "RTS_Survival/Missions/Velbert/Guns/VelbertSpotterPart.h"
#include "RTS_Survival/Missions/Velbert/Hud/VelbertMapPlate.h"
#include "RTS_Survival/Missions/Velbert/Hud/VelbertRepairLamps.h"
#include "RTS_Survival/Missions/Velbert/Parts/VelbertDeathLink.h"
#include "RTS_Survival/Missions/Velbert/Parts/VelbertPlayerPart.h"
#include "RTS_Survival/Missions/Velbert/Parts/VelbertSitesPart.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "UObject/ScriptDelegateFwd.h"

namespace VelbertScreenPrivate
{
	// Without this the change of the truck into a building could count as damage.
	constexpr float NearBuildingCm = 10000.f;
	constexpr float SmallestHit = 0.002f;
	const TCHAR* const BridgePoint = TEXT("broken_bridge");
	// Where the column drives over the ravine to the third hill.
	const TCHAR* const ColumnBridge = TEXT("north_bridge_2");
	constexpr float ColumnBridgeCm = 3000.f;

	const TCHAR* const MillKind = TEXT("Mill");
	// Stands in the yard of the workshop.
	const TCHAR* const YardTag = TEXT("VEL_Evacuation");
	// Middle of the lamps at VEL_Mill_1 to 3, from the middle of the wall to the right as seen from the yard. Chosen between
	// gates, water wheel and barrels.
	constexpr double LampsAsideCm[FVelbertState::MillCount] = {650.0, 300.0, -630.0};

	bool GetIsHiding(const ESlateVisibility Visibility)
	{
		return Visibility == ESlateVisibility::Hidden || Visibility == ESlateVisibility::Collapsed;
	}

	const TCHAR* GetAnswerName(const EVelbertCueAnswer Answer)
	{
		switch (Answer)
		{
		case EVelbertCueAnswer::Queued: return TEXT("queued");
		case EVelbertCueAnswer::NoRow: return TEXT("no_row");
		case EVelbertCueAnswer::AlreadySaid: return TEXT("already_said");
		default: return TEXT("left_out");
		}
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// Calls of the director
// ---------------------------------------------------------------------------------------------------------------------

void UVelbertScreenPart::OnBegin()
{
	bM_HasBridgePoint = GetDirector()->GetLayout().Points.Contains(VelbertScreenPrivate::BridgePoint);
	VelbertDeathLink::ListenToFreed(*GetWorld(), MakeDeathListener());
	PlaceLamps();
}

FScriptDelegate UVelbertScreenPart::MakeDeathListener()
{
	FScriptDelegate Listener;
	Listener.BindUFunction(this, GET_FUNCTION_NAME_CHECKED(UVelbertScreenPart, OnDeathFreed));
	return Listener;
}

void UVelbertScreenPart::Match(const FVelbertState& State, const bool bInstant)
{
	Refresh();
	ShowLamps();
}

void UVelbertScreenPart::Hear(const FVelbertEvent& Event)
{
	if (Event.Type == EVelbertEventType::SalvoFired)
	{
		M_Salvo.NoteFired(Event.Place, Event.Number);
		// Match ran before this event and showed no target.
		Refresh();
	}
	// The films of the broken lie and of the end tell what counts now.
	if (Event.Type == EVelbertEventType::Won || Event.Type == EVelbertEventType::Lost || Event.Type == EVelbertEventType::LieBroken)
	{
		M_Queue.Clear();
	}
	if (Event.Type == EVelbertEventType::TankRepaired)
	{
		M_Talk.SetPanthers(ReadPanthers());
	}
	M_Talk.Hear(Event, GetDirector()->GetState());
}

void UVelbertScreenPart::Step(const float Seconds)
{
	const UVelbertGunsPart& Guns = *GetDirector()->GetGuns();
	M_Salvo.Look(Guns.GetIsSalvoInAir(), Guns.GetSecondsToImpact(), Seconds);
	TryBuildWidgets();
	Refresh();
	ShowLamps();
	if (not bM_IsTalking)
	{
		StartTalk();
	}
	M_Talk.Watch(GetDirector()->GetState(), ReadTalkFacts());
	M_Queue.DropUnless([this](const FName Group) { return M_Talk.GetIsStillTrue(Group); });
	for (const FName Group : M_Talk.TakeDue(GetDirector()->GetState().Clock))
	{
		Queue(Group);
	}
	PlayNext();
}

void UVelbertScreenPart::EndPlay(const EEndPlayReason::Type EndPlayReason)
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
	TakeAllAway();
	Super::EndPlay(EndPlayReason);
}

void UVelbertScreenPart::TakeAllAway()
{
	const UWorld* const World = GetWorld();
	const AVelbertDirector* const Director = GetDirector();
	if (not IsValid(World) || not IsValid(Director) || not Director->GetIsReady())
	{
		return;
	}
	VelbertDeathLink::StopListening(*World, MakeDeathListener());
	constexpr bool bIsFilmPlaying = false;
	M_FilmBars.Show(*World, bIsFilmPlaying);
	if (AFowManager* const Fog = M_Viewer.IsValid() ? M_Viewer->GetFowManager() : nullptr; IsValid(Fog))
	{
		M_Marks.Show(*Fog, Director->GetLayout(), {});
	}
	if (UTacticalMapMissionWidgetSubsystem* const Map = UTacticalMapMissionWidgetSubsystem::Get(this); IsValid(Map))
	{
		Map->ShowPlaceMarks({});
	}
	for (AVelbertRepairLamps* const Lamps : M_RepairLamps)
	{
		if (IsValid(Lamps))
		{
			Lamps->Destroy();
		}
	}
	M_RepairLamps.Reset();
}

void UVelbertScreenPart::OnDeathFreed(const FVector Location)
{
	const int32 InDanger = GetDirector()->GetSites()->CountUnits(UVelbertSitesPart::HumanPlayer, Location,
	                                                              GetDirector()->GetTuning().World.GrowthDangerCm);
	UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT death_freed at=%s own_units_near=%d"), *Location.ToCompactString(), InDanger);
	// The film has the same words, so only one of them speaks.
	const int32 Lie = GetDirector()->GetState().GetActiveLie();
	if (InDanger > 0 || not GetDirector()->PlayFilm(FName(*FString::Printf(TEXT("DeathLoose%d"), Lie + 1))))
	{
		Say(TEXT("Velbert_Death_First"));
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// Widgets
// ---------------------------------------------------------------------------------------------------------------------

UMainGameUI* UVelbertScreenPart::GetMainHud() const
{
	UMainGameUI* const Hud = M_Viewer.IsValid() ? M_Viewer->GetMainMenuUI() : nullptr;
	return IsValid(Hud) ? Hud : nullptr;
}

void UVelbertScreenPart::TryBuildWidgets()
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
	if (not IsValid(M_Plate))
	{
		return;
	}
	M_MainHud = Hud;
	M_HudHandle = Hud->OnNativeVisibilityChanged.AddUObject(this, &UVelbertScreenPart::OnMainHudVisibility);
	OnMainHudVisibility(Hud->GetVisibility());
	M_Voice.Start(*M_Viewer);
	UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT hud built=1"));
}

void UVelbertScreenPart::BuildPlate(ACPPController& Viewer)
{
	UTacticalMapMissionWidgetSubsystem* const Map = UTacticalMapMissionWidgetSubsystem::Get(this);
	M_Plate = CreateWidget<UVelbertMapPlate>(&Viewer, UVelbertMapPlate::StaticClass());
	if (not IsValid(M_Plate) || not IsValid(Map))
	{
		return;
	}
	M_Plate->InitPress([WeakThis = TWeakObjectPtr<UVelbertScreenPart>(this)](const EVelbertPlateButton Button)
	{
		if (WeakThis.IsValid())
		{
			WeakThis->Press(Button);
		}
	});
	Map->ShowMissionWidget(M_Plate);
}

void UVelbertScreenPart::OnMainHudVisibility(const ESlateVisibility Visibility)
{
	bM_IsHudHidden = VelbertScreenPrivate::GetIsHiding(Visibility);
	Refresh();
}

void UVelbertScreenPart::Refresh()
{
	const AVelbertDirector* const Director = GetDirector();
	if (Director == nullptr || not IsValid(M_Plate))
	{
		return;
	}
	M_FilmBars.Show(*GetWorld(), bM_IsHudHidden && Director->GetIsFilmPlaying());
	M_Plate->Show(VelbertHudModel::Make(Director->GetRules(), ReadHudFacts()));
	ShowMarks();
}

void UVelbertScreenPart::ShowMarks()
{
	const AVelbertDirector& Director = *GetDirector();
	const TArray<FVelbertMark> Marks = VelbertHudModel::MakeMarks(Director.GetRules(), ReadMapFacts());
	if (AFowManager* const Fog = M_Viewer.IsValid() ? M_Viewer->GetFowManager() : nullptr; IsValid(Fog))
	{
		M_Marks.Show(*Fog, Director.GetLayout(), Marks);
	}
	if (UTacticalMapMissionWidgetSubsystem* const Map = UTacticalMapMissionWidgetSubsystem::Get(this); IsValid(Map))
	{
		Map->ShowPlaceMarks(M_Marks.MakeRings(Director.GetLayout(), Marks));
	}
}

void UVelbertScreenPart::Press(const EVelbertPlateButton Button)
{
	const FVelbertState& State = GetDirector()->GetState();
	UVelbertCommandsPart& Commands = *GetDirector()->GetCommands();
	const int32 Lie = State.GetActiveLie();
	const bool bHasLie = State.Lies.IsValidIndex(Lie);
	bool bIsDone = false;
	switch (Button)
	{
	case EVelbertPlateButton::Blackout:
		Commands.OrderBlackout(not State.bWantsBlackout);
		bIsDone = true;
		break;
	case EVelbertPlateButton::SwitchLie: bIsDone = bHasLie && Commands.SwitchLie(Lie, not State.Lies[Lie].bIsLit);
		break;
	case EVelbertPlateButton::RaiseDummy:
		bIsDone = bHasLie && Commands.RaiseDummy(Lie, VelbertHudModel::FindEmptyPlot(State.Lies[Lie]));
		break;
	case EVelbertPlateButton::Basket: bIsDone = bHasLie && Commands.SwitchBasket(Lie, not Commands.GetIsBasketLit(Lie));
		break;
	case EVelbertPlateButton::MendBridge: bIsDone = Commands.MendBridge();
		break;
	default:
		break;
	}
	UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT button=%d done=%d"), static_cast<int32>(Button), bIsDone ? 1 : 0);
	Refresh();
}

// ---------------------------------------------------------------------------------------------------------------------
// In the world
// ---------------------------------------------------------------------------------------------------------------------

void UVelbertScreenPart::PlaceLamps()
{
	using namespace VelbertScreenPrivate;
	const AVelbertDirector& Director = *GetDirector();
	const AActor* const Yard = Director.FindTagged(YardTag);
	if (not IsValid(Yard))
	{
		UE_LOG(LogVelbert, Warning, TEXT("RTS_VELBERT repair_lamps: no %s, so nobody knows the yard side"), YardTag);
		return;
	}
	// The plain glowing material of the strip along the road; its colour is ours.
	UMaterialInterface* const Material = Director.GetTuning().World.StripMaterial.LoadSynchronous();
	int32 Rows = 0;
	for (int32 Mill = 0; Mill < FVelbertState::MillCount; ++Mill)
	{
		const AActor* const House = Director.FindTagged(UVelbertSitesPart::MakeTag(MillKind, Mill + 1));
		AVelbertRepairLamps* const Lamps = IsValid(House)
			? AVelbertRepairLamps::PlaceAt(*House, Yard->GetActorLocation(), LampsAsideCm[Mill], Material) : nullptr;
		M_RepairLamps.Add(Lamps);
		Rows += IsValid(Lamps) ? 1 : 0;
	}
	UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT repair_lamps rows=%d material=%d"), Rows, IsValid(Material) ? 1 : 0);
}

void UVelbertScreenPart::ShowLamps()
{
	for (int32 Mill = 0; Mill < M_RepairLamps.Num(); ++Mill)
	{
		if (IsValid(M_RepairLamps[Mill]))
		{
			M_RepairLamps[Mill]->Show(VelbertRepairLamps::CountLit(GetDirector()->GetRules(), Mill));
		}
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// What stands on the map
// ---------------------------------------------------------------------------------------------------------------------

FVelbertHudFacts UVelbertScreenPart::ReadHudFacts() const
{
	const AVelbertDirector& Director = *GetDirector();
	const FVelbertState& State = Director.GetState();
	const UVelbertCommandsPart& Commands = *Director.GetCommands();
	FVelbertHudFacts Facts;
	Facts.Salvo = M_Salvo.GetFacts();
	const int32 Lie = State.GetActiveLie();
	// The rest belongs to the lie of the stage and to the switches in the bunker.
	if (not State.Lies.IsValidIndex(Lie) || not State.GetIsSiteDone(EVelbertSite::ControlBunker))
	{
		return Facts;
	}
	const FVelbertRingPlace& Ring = Director.GetSites()->GetRing(Lie);
	Facts.Ring.bHasPlayer = Director.GetSites()->CountUnits(UVelbertSitesPart::HumanPlayer, Ring.Middle, Ring.Radius) > 0;
	Facts.Ring.bHasShield = Director.GetSites()->CountUnits(UVelbertSitesPart::ShieldPlayer, Ring.Middle, Ring.Radius) > 0;
	Facts.DummyPrice = VelbertHudModel::MakePrice(Commands.GetDummyCost());
	Facts.RaiseRefusal = Commands.AskRaiseDummy(Lie, VelbertHudModel::FindEmptyPlot(State.Lies[Lie]));
	Facts.bHasBasket = Commands.GetHasBasket(Lie);
	Facts.bIsBasketLit = Commands.GetIsBasketLit(Lie);
	if (not State.bIsBridgeMended)
	{
		Facts.BridgePrice = VelbertHudModel::MakePrice(Commands.GetBridgeCost());
		Facts.BridgeRefusal = bM_HasBridgePoint ? Commands.AskMendBridge() : EVelbertRefusal::NotNow;
	}
	return Facts;
}

FVelbertMapFacts UVelbertScreenPart::ReadMapFacts() const
{
	const AVelbertDirector& Director = *GetDirector();
	const UVelbertGunsPart& Guns = *Director.GetGuns();
	FVelbertMapFacts Facts;
	Facts.Salvo = M_Salvo.GetFacts();
	if (Guns.CountGuns() > 0 && (Guns.GetIsSalvoInAir() || GetAreGunsSeen()))
	{
		Facts.Guns = FVector2D(Guns.GetGunsPlace());
	}
	for (const FVector& Truck : Guns.GetTruckPlaces())
	{
		if (GetIsSeen(Truck))
		{
			Facts.Trucks.Add(FVector2D(Truck));
		}
	}
	for (const FVector& Vehicle : Director.GetColumn()->GetVehiclePlaces())
	{
		Facts.Column.Add(FVector2D(Vehicle));
	}
	Facts.SeenUnit = Director.GetColumn()->GetSeenPlace();
	FVector Plane = FVector::ZeroVector;
	if (Director.GetSpotter()->TryGetPlane(Plane, Facts.PlaneYaw))
	{
		Facts.Plane = FVector2D(Plane);
	}
	return Facts;
}

bool UVelbertScreenPart::GetIsSeen(const FVector& Place) const
{
	const TArray<FVector>& Units = GetDirector()->GetSites()->GetUnitPlaces(UVelbertSitesPart::HumanPlayer);
	return VelbertHudModel::GetIsSeen(Place, Units, GetDirector()->GetTuning().World.ShieldSightCm);
}

bool UVelbertScreenPart::GetAreGunsSeen() const
{
	const UVelbertGunsPart& Guns = *GetDirector()->GetGuns();
	return Guns.CountGuns() > 0 && GetIsSeen(Guns.GetGunsPlace());
}

// ---------------------------------------------------------------------------------------------------------------------
// Messages
// ---------------------------------------------------------------------------------------------------------------------

void UVelbertScreenPart::StartTalk()
{
	bM_IsTalking = true;
	const FVelbertRules& Rules = GetDirector()->GetRules();
	M_Queue.Start(FMath::Rand());
	M_Talk.Begin(Rules.GetNumbers(), Rules.GetState(), ReadTalkFacts());
}

FVelbertTalkFacts UVelbertScreenPart::ReadTalkFacts()
{
	const AVelbertDirector& Director = *GetDirector();
	const FVelbertRules& Rules = Director.GetRules();
	FVelbertTalkFacts Facts;
	Facts.bIsHeadquartersHit = ReadIsHit(Director.GetPlayerPart()->GetHeadquartersActor(), M_Headquarters);
	Facts.bIsMillHit = ReadIsAnyMillHit() && not Director.GetGuns()->GetIsSalvoInAir();
	Facts.bAreGunsNear = GetAreGunsSeen();
	for (int32 Lie = 0; Lie < FVelbertState::LieCount; ++Lie)
	{
		const FVelbertRingPlace& Ring = Director.GetSites()->GetRing(Lie);
		if (Director.GetSites()->CountUnits(UVelbertSitesPart::HumanPlayer, Ring.Middle, Ring.Radius) > 0)
		{
			Facts.LiesWithUnits.Add(FVelbertState::GetPlaceOfLie(Lie));
		}
	}
	ReadColumnAndBaskets(Facts);
	Facts.SecondsToFlight = Rules.GetSecondsToFlight();
	Facts.bIsTankInWork = not Rules.GetIsRepairOver();
	if (Rules.GetState().Flight.bIsAnnounced)
	{
		Facts.bIsLieOutshone = VelbertHudModel::GetIsLieOutshone(Rules);
	}
	Facts.ShellsOn = M_Salvo.GetFacts().InAirOn;
	return Facts;
}

void UVelbertScreenPart::ReadColumnAndBaskets(FVelbertTalkFacts& Facts) const
{
	using namespace VelbertScreenPrivate;
	const AVelbertDirector& Director = *GetDirector();
	Facts.Attackers = Director.GetEnemyPart()->CountAttackers();
	for (int32 Basket = 1; Basket <= FVelbertState::BasketCount; ++Basket)
	{
		const int32 State = Director.GetSites()->ReadState(UVelbertSitesPart::MakeTag(TEXT("Demeter"), Basket));
		if (State != INDEX_NONE)
		{
			Facts.BasketStates.Add(State);
		}
	}
	const UVelbertColumnPart& Column = *Director.GetColumn();
	Facts.bIsColumnLooking = Column.GetIsLooking();
	Facts.bHasColumnLooked = Column.GetHasLooked();
	const FVector2D* const Bridge = Director.GetLayout().Points.Find(ColumnBridge);
	const TArray<FVector> Vehicles = Column.GetVehiclePlaces();
	Facts.bIsColumnOnBridge = Bridge && not Vehicles.IsEmpty()
		&& FVector2D::Distance(*Bridge, FVector2D(Vehicles[0])) < ColumnBridgeCm;
}

bool UVelbertScreenPart::ReadIsHit(const AActor* const Building, FVelbertHealthWatch& Watch) const
{
	using namespace VelbertScreenPrivate;
	UHealthComponent* const Health = IsValid(Building) ? Building->FindComponentByClass<UHealthComponent>() : nullptr;
	if (not IsValid(Health) || Health->GetMaxHealth() <= 0.f)
	{
		return false;
	}
	const float Now = Health->GetHealthPercentage();
	const bool bIsLess = Watch.Health == Health && Now < Watch.Last - SmallestHit;
	Watch.Health = Health;
	Watch.Last = Now;
	return bIsLess
		&& GetDirector()->GetSites()->CountUnits(UVelbertSitesPart::ShieldPlayer, Building->GetActorLocation(), NearBuildingCm) > 0;
}

bool UVelbertScreenPart::ReadIsAnyMillHit()
{
	bool bIsAnyHit = false;
	for (int32 Mill = 0; Mill < FVelbertState::MillCount; ++Mill)
	{
		// Every one is read, so that no loss of health is told late.
		bIsAnyHit |= ReadIsHit(GetDirector()->FindTagged(UVelbertSitesPart::MakeTag(VelbertScreenPrivate::MillKind, Mill + 1)), M_Mills[Mill]);
	}
	return bIsAnyHit;
}

TSet<int32> UVelbertScreenPart::ReadPanthers() const
{
	const FVelbertUnits* const Tanks = GetDirector()->GetForces().FindRepairedTanks(FRTS_Statics::GetPlayerFaction(this));
	return Tanks ? FVelbertTalk::FindPanthers(*Tanks) : TSet<int32>();
}

void UVelbertScreenPart::Say(const FName Cue)
{
	if (GetDirector() != nullptr)
	{
		Queue(Cue);
	}
}

bool UVelbertScreenPart::GetIsAnybodySpeaking() const
{
	return M_Voice.GetSpeaker() != EVelbertSpeaker::Nobody;
}

TOptional<double> UVelbertScreenPart::GetPlayedAt(const FName Cue) const
{
	const double* const PlayedAt = M_PlayedAt.Find(Cue);
	return PlayedAt == nullptr ? TOptional<double>() : TOptional<double>(*PlayedAt);
}

void UVelbertScreenPart::Queue(const FName Group)
{
	const UVelbertCues* const Cues = GetDirector()->GetCues();
	const EVelbertCueAnswer Answer = IsValid(Cues)
		? M_Queue.Add(Cues->Cues, Group, GetWorld()->GetTimeSeconds(), M_Voice.GetSpeaker(), M_Talk.GetNumber(Group)) : EVelbertCueAnswer::NoRow;
	// A fight over the headquarters asks again in every step.
	bool bIsReported = Answer == EVelbertCueAnswer::AlreadySaid;
	if (Answer == EVelbertCueAnswer::NoRow)
	{
		M_ReportedCues.Add(Group, &bIsReported);
	}
	if (not bIsReported)
	{
		UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT cue name=%s result=%s"), *Group.ToString(), VelbertScreenPrivate::GetAnswerName(Answer));
	}
}

void UVelbertScreenPart::PlayNext()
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
	const TOptional<FVelbertCuePick> Pick = M_Queue.Take(Now, M_Voice.GetSpeaker(), bIsFilmPlaying);
	const UVelbertCues* const Cues = GetDirector()->GetCues();
	const FVelbertCue* const Cue = Pick.IsSet() && IsValid(Cues) ? Cues->Cues.Find(Pick->Group) : nullptr;
	if (Cue == nullptr || not Cue->Variants.IsValidIndex(Pick->Variant))
	{
		return;
	}
	const bool bIsShown = M_Voice.Play(Cue->Variants[Pick->Variant]);
	M_PlayedAt.Add(Pick->Group, Now);
	UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT cue name=%s variant=%d result=%s"), *Pick->Group.ToString(), Pick->Variant,
	       bIsShown ? TEXT("played") : TEXT("no_screen"));
	if (const FName FollowUp = FVelbertTalk::GetFollowUp(Pick->Group); not FollowUp.IsNone())
	{
		const EVelbertCueAnswer Answer = M_Queue.AddFollowUp(Cues->Cues, FollowUp, Now);
		UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT cue name=%s result=%s"), *FollowUp.ToString(), VelbertScreenPrivate::GetAnswerName(Answer));
	}
}
