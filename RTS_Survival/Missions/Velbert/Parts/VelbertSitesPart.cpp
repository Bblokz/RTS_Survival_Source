// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertSitesPart.h"

#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"

#include "EngineUtils.h"
#include "RTS_Survival/CaptureMechanic/CaptureActor/CaptureActor.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Missions/Velbert/Data/VelbertData.h"
#include "RTS_Survival/Missions/Velbert/Director/VelbertDirector.h"
#include "RTS_Survival/Missions/Velbert/State/VelbertStateful.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace VelbertSitesPrivate
{
	constexpr float ObserveSeconds = 0.5f;
	const FString TagPrefix = TEXT("VEL_");
	const TCHAR* const Mill = TEXT("Mill");
	const TCHAR* const Basket = TEXT("Demeter");
	const TArray<FVector> Nobody;

	constexpr int32 MillDestroyed = 2;
	constexpr int32 DummyBurnt = static_cast<int32>(EVelbertDummy::Burnt);
	constexpr int32 BasketLit = 1;
	constexpr int32 PostOurs = 1;

	struct FSitePoint
	{
		EVelbertSite Site;
		const TCHAR* Point;
		FName Tag;
	};

	const FSitePoint SitePoints[] = {
		{EVelbertSite::ControlBunker, TEXT("control"), TEXT("VEL_ControlBunker")},
		{EVelbertSite::ObservationPost, TEXT("post"), TEXT("VEL_ObservationPost")},
		{EVelbertSite::BombGraveyard, TEXT("graveyard"), NAME_None}
	};
}

FName UVelbertSitesPart::MakeTag(const TCHAR* const Kind, const int32 Number)
{
	return FName(*FString::Printf(TEXT("VEL_%s_%d"), Kind, Number));
}

FName UVelbertSitesPart::MakeDummyTag(const int32 Lie, const int32 Dummy)
{
	return FName(*FString::Printf(TEXT("VEL_Dummy_%d_%d"), Lie + 1, Dummy + 1));
}

void UVelbertSitesPart::OnBegin()
{
	using namespace VelbertSitesPrivate;
	const AVelbertDirector& Director = *GetDirector();
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		for (const FName& Tag : It->Tags)
		{
			if (Tag.ToString().StartsWith(TagPrefix) && not M_Tagged.Contains(Tag))
			{
				M_Tagged.Add(Tag, *It);
			}
		}
	}
	const FVelbertWorldNumbers& World = Director.GetTuning().World;
	for (const FSitePoint& Row : SitePoints)
	{
		FVelbertWatch& Watch = M_Sites.Add(Row.Site);
		Watch.Point = Row.Point;
		Watch.Tag = Row.Tag;
		Watch.bIsCaptured = IsValid(Cast<ACaptureActor>(FindTagged(Row.Tag)));
		Watch.Radius = Row.Site == EVelbertSite::BombGraveyard ? World.GraveyardRadius : World.SiteRadius;
		(void)Director.TryGetGround(Row.Point, Watch.Place);
	}
	for (int32 Lie = 0; Lie < FVelbertState::LieCount; ++Lie)
	{
		(void)Director.TryGetGround(FName(*FString::Printf(TEXT("lie_%d"), Lie + 1)), M_RingPlaces[Lie].Middle);
		M_RingPlaces[Lie].Radius = World.RingRadii.IsValidIndex(Lie) ? World.RingRadii[Lie] : World.SiteRadius;
	}
}

AActor* UVelbertSitesPart::FindTagged(const FName Tag) const
{
	const TWeakObjectPtr<AActor>* const Found = M_Tagged.Find(Tag);
	return Found ? Found->Get() : nullptr;
}

int32 UVelbertSitesPart::ReadState(const FName Tag) const
{
	const AActor* const Actor = FindTagged(Tag);
	const bool bHasState = IsValid(Actor) && Actor->Implements<UVelbertStateful>();
	return bHasState ? IVelbertStateful::Execute_GetVelbertState(Actor) : INDEX_NONE;
}

void UVelbertSitesPart::MatchMortal(const FName Tag, const int32 State, const int32 Destroyed, const bool bInstant) const
{
	if (not bInstant && ReadState(Tag) == Destroyed)
	{
		return;
	}
	GetDirector()->SetTaggedState(Tag, State, bInstant);
}

void UVelbertSitesPart::Match(const FVelbertState& State, const bool bInstant)
{
	using namespace VelbertSitesPrivate;
	const AVelbertDirector& Director = *GetDirector();
	for (int32 Index = 0; Index < FVelbertState::MillCount; ++Index)
	{
		MatchMortal(MakeTag(Mill, Index + 1), State.GetMillState(Index), MillDestroyed, bInstant);
	}
	for (int32 Lie = 0; Lie < FVelbertState::LieCount; ++Lie)
	{
		// The train has the same three states as its lie: still, running, derailed.
		Director.SetTaggedState(MakeTag(TEXT("Lie"), Lie + 1), State.Lies[Lie].GetActorState(), bInstant);
		Director.SetTaggedState(MakeTag(TEXT("Train"), Lie + 1), State.Lies[Lie].GetActorState(), bInstant);
		for (int32 Dummy = 0; Dummy < FVelbertLieState::DummyCount; ++Dummy)
		{
			MatchMortal(MakeDummyTag(Lie, Dummy), static_cast<int32>(State.Lies[Lie].GetDummyState(Dummy)), DummyBurnt, bInstant);
		}
		Director.SetTaggedState(MakeTag(TEXT("GunPlace"), Lie + 1), State.GetGunPlaceState(Lie), bInstant);
	}
	Director.SetTaggedState(TEXT("VEL_Evacuation"), State.GetEvacuationState(), bInstant);
	// Infantry captures the posts, and the actor knows it before the clock does: never give one back in play.
	for (const FSitePoint& Row : SitePoints)
	{
		if (not Row.Tag.IsNone())
		{
			MatchMortal(Row.Tag, State.GetIsSiteDone(Row.Site) ? PostOurs : 0, PostOurs, bInstant);
		}
	}
	Director.SetTaggedState(TEXT("VEL_BrokenBridge"), State.bIsBridgeMended ? 1 : 0, bInstant);
}

void UVelbertSitesPart::ReadUnits()
{
	M_Units.Reset();
	const UGameUnitManager* const Manager = FRTS_Statics::GetGameUnitManager(this);
	if (not IsValid(Manager))
	{
		return;
	}
	for (const int32 Player : {HumanPlayer, ShieldPlayer})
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
			if (IsValid(Tank))
			{
				Places.Add(Tank->GetActorLocation());
			}
		}
	}
}

const TArray<FVector>& UVelbertSitesPart::GetUnitPlaces(const int32 Player) const
{
	const TArray<FVector>* const Places = M_Units.Find(Player);
	return Places ? *Places : VelbertSitesPrivate::Nobody;
}

int32 UVelbertSitesPart::CountUnits(const int32 Player, const FVector& Place, const float Radius) const
{
	int32 Count = 0;
	for (const FVector& Unit : GetUnitPlaces(Player))
	{
		Count += FVector::DistSquared2D(Unit, Place) <= FMath::Square(static_cast<double>(Radius)) ? 1 : 0;
	}
	return Count;
}

bool UVelbertSitesPart::GetIsHeld(const FVector& Place, const float Radius) const
{
	return CountUnits(HumanPlayer, Place, Radius) > 0 && CountUnits(ShieldPlayer, Place, Radius) == 0;
}

void UVelbertSitesPart::Step(const float Seconds)
{
	M_UntilNext -= Seconds;
	if (M_UntilNext > 0.f)
	{
		return;
	}
	M_UntilNext = VelbertSitesPrivate::ObserveSeconds;
	ReadUnits();
	Observe();
}

void UVelbertSitesPart::Observe()
{
	if (GetDirector()->GetState().GetIsOver())
	{
		return;
	}
	ObserveSites();
	ObserveActors();
	ObserveRings();
	ObserveWrecks();
	OfferTargets();
}

void UVelbertSitesPart::ObserveSites()
{
	for (TPair<EVelbertSite, FVelbertWatch>& Row : M_Sites)
	{
		if (GetDirector()->GetState().GetIsSiteDone(Row.Key))
		{
			continue;
		}
		FVelbertWatch& Watch = Row.Value;
		if (Row.Key == EVelbertSite::BombGraveyard)
		{
			if (CountUnits(HumanPlayer, Watch.Place, Watch.Radius) > 0)
			{
				GetDirector()->EditRules().NoteSiteDone(Row.Key);
			}
			continue;
		}
		if (Watch.bIsCaptured)
		{
			if (ReadState(Watch.Tag) == VelbertSitesPrivate::PostOurs)
			{
				GetDirector()->EditRules().NoteSiteDone(Row.Key);
			}
			continue;
		}
		Watch.HeldSeconds = GetIsHeld(Watch.Place, Watch.Radius) ? Watch.HeldSeconds + VelbertSitesPrivate::ObserveSeconds : 0.f;
		if (Watch.HeldSeconds >= GetDirector()->GetTuning().World.HoldSeconds)
		{
			GetDirector()->EditRules().NoteSiteDone(Row.Key);
		}
	}
}

void UVelbertSitesPart::ObserveActors() const
{
	using namespace VelbertSitesPrivate;
	FVelbertRules& Rules = GetDirector()->EditRules();
	for (int32 Index = 0; Index < FVelbertState::MillCount; ++Index)
	{
		if (ReadState(MakeTag(Mill, Index + 1)) == MillDestroyed)
		{
			Rules.NoteMillLost(Index);
		}
	}
	for (int32 Lie = 0; Lie < FVelbertState::LieCount; ++Lie)
	{
		for (int32 Dummy = 0; Dummy < FVelbertLieState::DummyCount; ++Dummy)
		{
			if (ReadState(MakeDummyTag(Lie, Dummy)) == DummyBurnt)
			{
				Rules.NoteDummyBurnt(Lie, Dummy);
			}
		}
	}
	for (int32 Index = 0; Index < FVelbertState::BasketCount; ++Index)
	{
		Rules.SetBasketLit(Index, ReadState(MakeTag(Basket, Index + 1)) == BasketLit);
	}
}

void UVelbertSitesPart::ObserveRings() const
{
	for (int32 Lie = 0; Lie < FVelbertState::LieCount; ++Lie)
	{
		const FVelbertRingPlace& Place = M_RingPlaces[Lie];
		FVelbertRing Ring;
		Ring.bHasPlayer = CountUnits(HumanPlayer, Place.Middle, Place.Radius) > 0;
		Ring.bHasShield = CountUnits(ShieldPlayer, Place.Middle, Place.Radius) > 0;
		GetDirector()->EditRules().SetRing(Lie, Ring);
	}
}

void UVelbertSitesPart::ObserveWrecks()
{
	for (const TPair<TWeakObjectPtr<ATankMaster>, int32>& Row : M_VehiclesInRings)
	{
		// Gone without dying first means the mission took it away.
		if (Row.Key.IsValid() && not RTSFunctionLibrary::RTSIsValid(Row.Key.Get()))
		{
			GetDirector()->EditRules().NoteWreck(Row.Value);
		}
	}
	M_VehiclesInRings.Reset();
	const UGameUnitManager* const Manager = FRTS_Statics::GetGameUnitManager(this);
	const int32 Lie = GetDirector()->GetState().GetActiveLie();
	if (Lie == INDEX_NONE || not IsValid(Manager))
	{
		return;
	}
	const FVelbertRingPlace& Place = M_RingPlaces[Lie];
	for (const int32 Player : {HumanPlayer, ShieldPlayer})
	{
		for (ATankMaster* const Tank : Manager->GetTanksOfPlayerView(static_cast<uint8>(Player)))
		{
			if (RTSFunctionLibrary::RTSIsValid(Tank) && FVector::Dist2D(Tank->GetActorLocation(), Place.Middle) <= Place.Radius)
			{
				M_VehiclesInRings.Add(Tank, Lie);
			}
		}
	}
}

void UVelbertSitesPart::OfferTargets()
{
	using namespace VelbertSitesPrivate;
	for (int32 Index = 0; Index < FVelbertState::MillCount; ++Index)
	{
		const FName Tag = MakeTag(Mill, Index + 1);
		const int32 State = ReadState(Tag);
		OfferTarget(Tag, State != INDEX_NONE && State != MillDestroyed);
	}
	for (int32 Lie = 0; Lie < FVelbertState::LieCount; ++Lie)
	{
		for (int32 Dummy = 0; Dummy < FVelbertLieState::DummyCount; ++Dummy)
		{
			const FName Tag = MakeDummyTag(Lie, Dummy);
			const int32 State = ReadState(Tag);
			OfferTarget(Tag, State == static_cast<int32>(EVelbertDummy::Standing) || State == static_cast<int32>(EVelbertDummy::StandingAndLit));
		}
	}
}

void UVelbertSitesPart::OfferTarget(const FName Tag, const bool bIsTarget)
{
	UGameUnitManager* const Manager = FRTS_Statics::GetGameUnitManager(this);
	AActor* const Actor = FindTagged(Tag);
	if (M_Offered.Contains(Tag) == bIsTarget || not IsValid(Manager) || not IsValid(Actor))
	{
		return;
	}
	if (not bIsTarget)
	{
		M_Offered.Remove(Tag);
		Manager->RemoveActorForPlayer(Actor, static_cast<uint8>(HumanPlayer));
		return;
	}
	M_Offered.Add(Tag);
	Manager->AddActorForPlayer(Actor, static_cast<uint8>(HumanPlayer));
	// It has no fog component; without this mark Shield does not see it.
	Actor->Tags.AddUnique(DeveloperSettings::GamePlay::FoW::TagUnitInEnemyVision);
}
