// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WarsawSitesPart.h"

#include "RTS_Survival/Missions/Warsaw/WarsawEngine.h"

#include "EngineUtils.h"
#include "RTS_Survival/Enemy/Convoy/SurrenderingCargoTruck/SurrenderingCargoTruck.h"
#include "RTS_Survival/Environment/Warsaw/Death/WarsawDeathSubsystem.h"
#include "RTS_Survival/Environment/Warsaw/Death/WarsawDeathTuning.h"
#include "RTS_Survival/Environment/Warsaw/Vault/WarsawSilo.h"
#include "RTS_Survival/Environment/WarsawPockets/WarsawPocketYard.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Missions/Warsaw/Data/WarsawData.h"
#include "RTS_Survival/Missions/Warsaw/Director/WarsawDirector.h"
#include "RTS_Survival/Missions/Warsaw/Parts/WarsawPlayerPart.h"
#include "RTS_Survival/Missions/Warsaw/State/WarsawStateful.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace WarsawSitesPrivate
{
	constexpr float ObserveSeconds = 0.5f;
	constexpr int32 Harvest = 2;
	constexpr int32 DigLooks = 3;
	// No grain grows this close to the headquarters.
	constexpr float HeadquartersGroundCm = 6000.f;
	const FName LandingPoints[] = {TEXT("slip_n"), TEXT("slip_m"), TEXT("slip_s")};
	const FName TagPrefix = TEXT("WAR_");
	const FName DumpTag = TEXT("WAR_Dump");
	const FName JunctionTag = TEXT("WAR_Junction");

	struct FSitePoint
	{
		EWarsawSite Site;
		const TCHAR* Point;
	};

	const FSitePoint SitePoints[] = {
		{EWarsawSite::WeighStation, TEXT("weigh")}, {EWarsawSite::AmmoDump, TEXT("dump")},
		{EWarsawSite::RailJunction, TEXT("junction")}, {EWarsawSite::PalmHouse, TEXT("palmhouse")},
		{EWarsawSite::Boats, TEXT("boats")}
	};
}

FName UWarsawSitesPart::GetPocketTag(const EWarsawPocket Pocket)
{
	switch (Pocket)
	{
	case EWarsawPocket::Brewery: return TEXT("WAR_Pocket_Brewery");
	case EWarsawPocket::Power: return TEXT("WAR_Pocket_Power");
	case EWarsawPocket::OldTown: return TEXT("WAR_Pocket_OldTown");
	default: return NAME_None;
	}
}

void UWarsawSitesPart::OnBegin()
{
	using namespace WarsawSitesPrivate;
	const AWarsawDirector& Director = *GetDirector();
	const FString Prefix = TagPrefix.ToString();
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		for (const FName& Tag : It->Tags)
		{
			if (Tag.ToString().StartsWith(Prefix) && not M_Tagged.Contains(Tag))
			{
				M_Tagged.Add(Tag, *It);
			}
		}
	}
	if (UWarsawDeathSubsystem* const Death = GetWorld()->GetSubsystem<UWarsawDeathSubsystem>())
	{
		Death->RegisterTuning(Director.GetForces().PurpleDeath.LoadSynchronous());
	}
	const FWarsawWorldNumbers& World = Director.GetTuning().World;
	for (const FName Point : LandingPoints)
	{
		FWarsawWatch& Watch = M_Landings.AddDefaulted_GetRef();
		Watch.Point = Point;
		Watch.Radius = World.LandingRadius;
		(void)Director.TryGetGround(Point, Watch.Place);
	}
	for (const FSitePoint& Row : SitePoints)
	{
		FWarsawWatch& Watch = M_Sites.Add(Row.Site);
		Watch.Point = Row.Point;
		Watch.Radius = World.SiteRadius;
		(void)Director.TryGetGround(Row.Point, Watch.Place);
	}
	(void)Director.TryGetGround(TEXT("dz_assault"), M_Citadel);
	(void)Director.TryGetGround(TEXT("vault"), M_Vault);
	(void)Director.TryGetGround(TEXT("dz_breach"), M_Breach);
	(void)Director.TryGetGround(TEXT("dz_breach_2"), M_SecondBreach);
}

AActor* UWarsawSitesPart::FindTagged(const FName Tag) const
{
	const TWeakObjectPtr<AActor>* const Found = M_Tagged.Find(Tag);
	return Found ? Found->Get() : nullptr;
}

void UWarsawSitesPart::Match(const FWarsawState& State, const bool bInstant)
{
	const AWarsawDirector& Director = *GetDirector();
	for (int32 Silo = 0; Silo < FWarsawState::SiloCount; ++Silo)
	{
		const FName Tag(*FString::Printf(TEXT("WAR_Silo_%d"), Silo + 1));
		if (AWarsawSilo* const Actor = Cast<AWarsawSilo>(FindTagged(Tag)); State.VaultTotal > 0.f && IsValid(Actor))
		{
			// Before it burns: its fire climbs as long as its share of the clock.
			Actor->SetBurnSeconds(State.VaultTotal / FWarsawState::SiloCount);
		}
		Director.SetTaggedState(Tag, State.GetSiloState(Silo), bInstant);
	}
	const bool bIsGateBroken = State.bIsBreached && not State.bIsBreachedBySecondWay;
	Director.SetTaggedState(TEXT("WAR_MainGate"), bIsGateBroken || State.bIsGateGarrisonDead ? 1 : 0, bInstant);
	Director.SetTaggedState(TEXT("WAR_SecondWay"), State.bIsSecondWayOpen ? 1 : 0, bInstant);
	Director.SetTaggedState(TEXT("WAR_Weigh"), State.GetWeighState(), bInstant);
	Director.SetTaggedState(WarsawSitesPrivate::DumpTag, State.GetIsSiteDone(EWarsawSite::AmmoDump) ? 1 : 0, bInstant);
	Director.SetTaggedState(WarsawSitesPrivate::JunctionTag, State.GetIsSiteDone(EWarsawSite::RailJunction) ? 1 : 0, bInstant);
	Director.SetTaggedState(TEXT("WAR_PalmHouse"), State.GetIsSiteDone(EWarsawSite::PalmHouse) ? 1 : 0, bInstant);
	MatchPockets(State, bInstant);
	MatchPurpleDeath(State, bInstant);
}

void UWarsawSitesPart::MatchPurpleDeath(const FWarsawState& State, const bool bInstant)
{
	UWarsawDeathSubsystem* const Death = GetWorld()->GetSubsystem<UWarsawDeathSubsystem>();
	if (not IsValid(Death))
	{
		return;
	}
	const int32 Last = static_cast<int32>(EWarsawDeathPhase::Citadel);
	const auto Phase = static_cast<EWarsawDeathPhase>(FMath::Min(static_cast<int32>(State.Stage), Last));
	if (bInstant || Death->GetDeathPhase() != Phase)
	{
		Death->SetDeathPhase(Phase, bInstant);
	}
	const AActor* const Headquarters = GetDirector()->GetPlayerPart()->GetHeadquartersActor();
	if (State.bIsHqDeployed && not bM_HasHeadquartersGround && IsValid(Headquarters))
	{
		bM_HasHeadquartersGround = true;
		Death->AddDeadGround(Headquarters->GetActorLocation(), WarsawSitesPrivate::HeadquartersGroundCm);
	}
}

void UWarsawSitesPart::MatchPockets(const FWarsawState& State, const bool bInstant) const
{
	for (int32 Index = 0; Index < FWarsawState::PocketCount; ++Index)
	{
		const EWarsawPocket Pocket = static_cast<EWarsawPocket>(Index);
		const FName Tag = GetPocketTag(Pocket);
		GetDirector()->SetTaggedState(Tag, static_cast<int32>(State.Pockets[Index].Life), bInstant);
		AWarsawPocketYard* const Yard = Cast<AWarsawPocketYard>(FindTagged(Tag));
		if (not IsValid(Yard))
		{
			continue;
		}
		Yard->SetFoodShare(State.Pockets[Index].Food);
		if (Pocket == EWarsawPocket::OldTown)
		{
			const float Needed = FMath::Max(1.f, GetDirector()->GetRules().GetNumbers().DigSeconds);
			const int32 Look = FMath::FloorToInt32(WarsawSitesPrivate::DigLooks * State.DugSeconds / Needed);
			// The last look is "through", so it waits for the way to be open.
			const int32 Highest = State.bIsSecondWayOpen ? WarsawSitesPrivate::DigLooks : WarsawSitesPrivate::DigLooks - 1;
			Yard->SetDigStage(FMath::Clamp(Look, 0, Highest), bInstant);
		}
	}
}

void UWarsawSitesPart::ReadUnits()
{
	M_Units.Reset();
	const UGameUnitManager* const Manager = FRTS_Statics::GetGameUnitManager(this);
	if (not IsValid(Manager))
	{
		return;
	}
	for (const int32 Player : {HumanPlayer, WarsawSitesPrivate::Harvest})
	{
		TArray<FVector>& Places = M_Units.Add(Player);
		for (const ASquadUnit* const Soldier : Manager->GetSquadUnitsOfPlayerView(static_cast<uint8>(Player)))
		{
			if (IsValid(Soldier))
			{
				Places.Add(Soldier->GetActorLocation());
			}
		}
		for (const ATankMaster* const Tank : Manager->GetTanksOfPlayerView(static_cast<uint8>(Player)))
		{
			// A captured grain truck holds nothing.
			if (IsValid(Tank) && not Tank->IsA<ASurrenderingCargoTruck>())
			{
				Places.Add(Tank->GetActorLocation());
			}
		}
	}
}

int32 UWarsawSitesPart::CountUnits(const int32 Player, const FVector& Place, const float Radius) const
{
	const TArray<FVector>* const Places = M_Units.Find(Player);
	if (not Places)
	{
		return 0;
	}
	int32 Count = 0;
	for (const FVector& Unit : *Places)
	{
		Count += FVector::DistSquared2D(Unit, Place) <= FMath::Square(static_cast<double>(Radius)) ? 1 : 0;
	}
	return Count;
}

bool UWarsawSitesPart::GetIsHeld(const FVector& Place, const float Radius) const
{
	return CountUnits(HumanPlayer, Place, Radius) > 0 && CountUnits(WarsawSitesPrivate::Harvest, Place, Radius) == 0;
}

bool UWarsawSitesPart::Hold(FWarsawWatch& Watch, const bool bIsHeldNow) const
{
	if (Watch.bIsDone)
	{
		return false;
	}
	Watch.HeldSeconds = bIsHeldNow ? Watch.HeldSeconds + WarsawSitesPrivate::ObserveSeconds : 0.f;
	Watch.bIsDone = Watch.HeldSeconds >= GetDirector()->GetTuning().World.HoldSeconds;
	return Watch.bIsDone;
}

void UWarsawSitesPart::Step(const float Seconds)
{
	M_UntilNext -= Seconds;
	if (M_UntilNext > 0.f)
	{
		return;
	}
	M_UntilNext = WarsawSitesPrivate::ObserveSeconds;
	// Food and digging change without an event.
	constexpr bool bIsInstant = false;
	MatchPockets(GetDirector()->GetState(), bIsInstant);
	MatchPurpleDeath(GetDirector()->GetState(), bIsInstant);
	ReadUnits();
	Observe();
}

void UWarsawSitesPart::Observe()
{
	if (GetDirector()->GetState().GetIsOver())
	{
		return;
	}
	ObserveLandings();
	ObserveSites();
	ObserveCitadel();
}

void UWarsawSitesPart::ObserveLandings()
{
	if (GetDirector()->GetState().GetIsLandingHeld())
	{
		return;
	}
	for (FWarsawWatch& Watch : M_Landings)
	{
		if (Hold(Watch, GetIsHeld(Watch.Place, Watch.Radius)))
		{
			M_LandingPoint = Watch.Point;
			const bool bIsNorth = Watch.Point == WarsawSitesPrivate::LandingPoints[0];
			GetDirector()->EditRules().NoteLandingHeld(
				bIsNorth ? EWarsawRaidTarget::IslandNorth : EWarsawRaidTarget::IslandSouth);
			return;
		}
	}
}

void UWarsawSitesPart::ObserveSites()
{
	for (TPair<EWarsawSite, FWarsawWatch>& Row : M_Sites)
	{
		if (GetDirector()->GetState().GetIsSiteDone(Row.Key))
		{
			continue;
		}
		if (GetIsDestroyed(Row.Key) || Hold(Row.Value, GetIsHeld(Row.Value.Place, Row.Value.Radius)))
		{
			GetDirector()->EditRules().NoteSiteDone(Row.Key);
		}
	}
}

bool UWarsawSitesPart::GetIsDestroyed(const EWarsawSite Site) const
{
	// Only these two have health; Match blows them up only after their site is done, so this never answers itself.
	const bool bIsDump = Site == EWarsawSite::AmmoDump;
	if (not bIsDump && Site != EWarsawSite::RailJunction)
	{
		return false;
	}
	constexpr int32 Destroyed = 1;
	const AActor* const Target = FindTagged(bIsDump ? WarsawSitesPrivate::DumpTag : WarsawSitesPrivate::JunctionTag);
	return IsValid(Target) && Target->Implements<UWarsawStateful>()
		&& IWarsawStateful::Execute_GetWarsawState(Target) == Destroyed;
}

void UWarsawSitesPart::ObserveCitadel()
{
	const FWarsawWorldNumbers& World = GetDirector()->GetTuning().World;
	const FWarsawState& State = GetDirector()->GetState();
	FWarsawRules& Rules = GetDirector()->EditRules();
	if (not State.bIsNearCitadel && CountUnits(HumanPlayer, M_Citadel, World.NearCitadelRadius) > 0)
	{
		Rules.NoteNearCitadel();
	}
	if (State.bIsBreached)
	{
		if (CountUnits(HumanPlayer, M_Vault, World.VaultRadius) > 0)
		{
			Rules.NoteVaultReached();
		}
		return;
	}
	const bool bIsInGate = State.bIsGateGarrisonDead && CountUnits(HumanPlayer, M_Breach, World.BreachRadius) > 0;
	const bool bIsInSecondWay = State.bIsSecondWayOpen && CountUnits(HumanPlayer, M_SecondBreach, World.BreachRadius) > 0;
	if (bIsInGate || bIsInSecondWay)
	{
		Rules.NoteBreach(not bIsInGate);
	}
}
