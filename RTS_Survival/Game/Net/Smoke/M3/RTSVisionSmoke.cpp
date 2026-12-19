#include "RTSVisionSmoke.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilityType/EGlobalAbilityType.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS
#include "EngineUtils.h"
#include "Engine/World.h"
#include "RTS_Survival/FOWSystem/FowComponent/FowComp.h"
#include "RTS_Survival/FOWSystem/FowManager/RTSLocalFog.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/AirMinefield/AirDroppedMine.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/FieldConstructionAbilityComponent/FieldConstructionActor/FieldMine.h"
#include "RTS_Survival/RTSComponents/CargoMechanic/CargoSquad/CargoSquad.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/RTSComponents/SelectionComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"

namespace RTSVisionSmoke
{
	constexpr uint64 StartMs = 10000;
	constexpr uint64 Interval = 3000;
	constexpr uint64 Settle = 2000;
	constexpr int32 Steps = 10;
	constexpr int32 RegionX[] = {-22, 22, 0, 50};
	constexpr int32 HalfWidth = 2;
	constexpr int32 Cell = 200;
	constexpr int32 StartX = 12;
	constexpr int32 MovedX = 44;
	constexpr int32 CaptureX = 50;
	constexpr float Radius = 4000.f;
	constexpr float MatchTolerance = 100.f;
	constexpr double GroundHeight = 0;
	const FVector Drop(-2400, 1600, GroundHeight);
	constexpr uint64 GrantDuration = 2500;
	constexpr int32 RevealStep = 6;
	constexpr int32 DetonateStep = 8;
	constexpr int32 ExpectedMines = 4;
	constexpr uint8 P2 = RTSVision::Guest;

	AActor* Tagged(UWorld& World, const FName Tag)
	{
		for (TActorIterator<AActor> Actor(&World); Actor; ++Actor)
		{
			if (Actor->ActorHasTag(Tag))
			{
				return *Actor;
			}
		}
		return nullptr;
	}

	AFieldMine* Dropped(UWorld& World)
	{
		for (TActorIterator<AFieldMine> Mine(&World); Mine; ++Mine)
		{
			if (FVector::Dist2D(Mine->GetActorLocation(), Drop) < MatchTolerance)
			{
				return *Mine;
			}
		}
		return nullptr;
	}

	bool Configure(AActor* Actor)
	{
		auto* Fog = Actor ? Actor->FindComponentByClass<UFowComp>() : nullptr;
		if (not Fog)
		{
			return false;
		}
		Fog->SetVisionRadius(Radius);
		return true;
	}

	bool Setup(UWorld& World, ASquadController& Squad)
	{
		AActor* Template = Tagged(World, TEXT("VisionEnemyMine"));
		if (not Cast<AFieldMine>(Template) || not Configure(Tagged(World, TEXT("VisionHost")))
			|| not Configure(Tagged(World, TEXT("VisionCapture"))) || not Configure(&Squad))
		{
			return false;
		}
		const auto Members = Squad.GetSquadUnitsForNetRoster();
		for (auto* Member : Members)
		{
			if (not IsValid(Member) || not Configure(Member))
			{
				return false;
			}
		}
		auto* Falling = World.SpawnActor<AAirDroppedMine>();
		if (not Falling || Members.IsEmpty())
		{
			return false;
		}
		FAirDroppedMineSettings Settings;
		Settings.FallSeconds = 1.f;
		constexpr double ReleaseHeight = 2000;
		Falling->NetSetAbility(uint8(EGlobalAbility::GA_SovietAirMinefield));
		Falling->StartFall(Drop + FVector::UpVector * ReleaseHeight, Drop, Template->GetClass(), RTSVision::Enemy, Settings);
		return true;
	}

	void Position(AActor& Actor, const double X)
	{
		Actor.SetActorLocation(FVector(X * Cell, 0, Actor.GetActorLocation().Z), false, nullptr, ETeleportType::TeleportPhysics);
	}

	bool Move(ASquadController& Squad)
	{
		const auto Members = Squad.GetSquadUnitsForNetRoster();
		Position(Squad, MovedX);
		for (auto* Member : Members)
		{
			if (IsValid(Member))
			{
				Position(*Member, MovedX);
			}
		}
		return not Members.IsEmpty();
	}

	bool Capture(UWorld& World, const bool bKill)
	{
		AActor* Actor = Tagged(World, TEXT("VisionCapture"));
		auto* Owner = Actor ? Actor->FindComponentByClass<URTSComponent>() : nullptr;
		auto* Health = Actor ? Actor->FindComponentByClass<UHealthComponent>() : nullptr;
		if (not Owner || not Health)
		{
			return false;
		}
		if (not bKill)
		{
			Owner->SetOwningPlayerRuntime(P2);
			return Owner->GetOwningPlayer() == P2;
		}
		constexpr float Lethal = 100.f;
		float Damage = Health->GetMaxHealth() * Lethal;
		Health->TakeDamage(Damage, ERTSDamageType::Kinetic);
		return not IsValid(Actor) || not Actor->IsUnitAlive() || Health->GetCurrentHealth() <= 0;
	}

	bool Trigger(UWorld& World)
	{
		AActor* Unit = Tagged(World, TEXT("VisionTrigger"));
		if (not Unit || not Dropped(World))
		{
			return false;
		}
		Unit->SetActorLocation(FVector(Drop.X, Drop.Y, Unit->GetActorLocation().Z), false, nullptr, ETeleportType::TeleportPhysics);
		return true;
	}

	bool Drive(UWorld& World, const int32 Step, FRTSVisionBindings& Vision, const uint64 Now)
	{
		auto* Squad = Cast<ASquadController>(Tagged(World, TEXT("VisionSquad")));
		auto* Cargo = Squad ? Squad->FindComponentByClass<UCargoSquad>() : nullptr;
		AFieldMine* Mine = Dropped(World);
		if (not Cargo)
		{
			return false;
		}
		switch (Step)
		{
		case 0:
			return Setup(World, *Squad);
		case 1:
			return Move(*Squad);
		case 2:
		case 4:
			return Cargo->EnterCargoImmediateInternal(Tagged(World, TEXT("VisionCarrier")), false);
		case 3:
			Cargo->ExitCargoImmediate(false);
			return not Cargo->GetIsInsideCargo() && Move(*Squad);
		case 5:
			return Capture(World, false);
		case RevealStep:
			return Mine && Vision.Reveal(*Mine, P2, Now + GrantDuration);
		case 7:
			return Capture(World, true);
		case DetonateStep:
			return Trigger(World);
		default:
			return true;
		}
	}

	bool At(const int32 Step, const FVector2D Point)
	{
		constexpr double Range = 3600;
		const auto Within = [Point](const int32 X)
		{
			return (Point - FVector2D(X * Cell, 0)).SizeSquared() <= Range * Range;
		};
		return Within(-StartX) || (Step == 0 && Within(StartX)) || ((Step == 1 || Step == 3) && Within(MovedX))
			|| ((Step == 5 || Step == RevealStep) && Within(CaptureX));
	}

	void SampleRegions(const FRTSVisionBindings& Vision, const int32 Step, FRTSVisionSmoke::FRow Row)
	{
		FString Expected, Observed;
		for (const int32 Region : RegionX)
		{
			constexpr int32 Width = HalfWidth * 2 + 1;
			for (int32 Index = 0; Index < Width * Width; ++Index)
			{
				const FVector2D Centre((Region + Index % Width - HalfWidth + 0.5) * Cell,
					(Index / Width - HalfWidth + 0.5) * Cell);
				Expected += At(Step, Centre) ? TEXT("1") : TEXT("0");
				Observed += Vision.Visible(Centre) ? TEXT("1") : TEXT("0");
			}
		}
		Row(FString::Printf(TEXT("VisionCells%d"), Step), Expected, Observed);
	}

	// Measure from presentation, including the first refresh after a source actually moves.
	bool MatchesDrawn(const FRTSVisionBindings& Vision)
	{
		for (const int32 Region : RegionX)
		{
			const FVector2D Point((Region + 0.5) * Cell, 0.5 * Cell);
			const bool bLit = Vision.Sources().ContainsByPredicate([Point](const FRTSVisionSource& Source)
			{
				return (Source.Owner == RTSVision::Host || Source.Owner == RTSVision::Guest)
					&& (Source.Location - Point).SizeSquared() <= FMath::Square(double(Source.Radius));
			});
			if (Vision.Visible(Point) != bLit)
			{
				return false;
			}
		}
		return true;
	}

	bool HiddenLeak(AActor& Actor)
	{
		if (FRTSLocalFog::Allows(&Actor))
		{
			return false;
		}
		const auto* Fog = Actor.FindComponentByClass<UFowComp>();
		const auto* Selection = Actor.FindComponentByClass<USelectionComponent>();
		return (Fog && Fog->GetShouldDrawMiniMapIcon()) || (Selection && Selection->GetIsSelected());
	}

	bool LegalAttacks(UWorld& World, AFieldMine& Mine, const bool bRevealed, FRTSVisionSmoke::FAttack Attack)
	{
		auto* HostUnit = Tagged(World, TEXT("VisionHost"));
		auto* GuestUnit = Tagged(World, TEXT("VisionSquad"));
		return HostUnit && GuestUnit && not Attack(*HostUnit, &Mine, RTSVision::Host)
			&& Attack(*GuestUnit, &Mine, P2) == bRevealed;
	}

	bool Mines(UWorld& World, const int32 Step, const bool bHost, FRTSVisionSmoke::FAttack Attack)
	{
		int32 Count = 0;
		int32 ByOwner[RTSVision::Enemy + 1] = {};
		bool bFoundDrop = false;
		for (TActorIterator<AFieldMine> Mine(&World); Mine; ++Mine)
		{
			++Count;
			const int32 Owner = FRTSPlayers::GetOwningPlayerOfActor(*Mine);
			if (Owner < RTSVision::Host || Owner > RTSVision::Enemy)
			{
				return false;
			}
			++ByOwner[Owner];
			const bool bFriendly = FRTSPlayers::IsHumanPlayer(Owner);
			const bool bDrop = FVector::Dist2D(Mine->GetActorLocation(), Drop) < MatchTolerance;
			bFoundDrop |= bDrop && Owner == RTSVision::Enemy;
			const bool bRevealed = Step == RevealStep && bDrop;
			if (FRTSLocalFog::Allows(*Mine) != (bFriendly || (not bHost && bRevealed)))
			{
				return false;
			}
			if (bHost && not bFriendly && (FRTSVisionBindings::CanTarget(**Mine, RTSVision::Host)
				|| FRTSVisionBindings::CanTarget(**Mine, P2) != bRevealed
				|| not LegalAttacks(World, **Mine, bRevealed, Attack)))
			{
				return false;
			}
		}
		return Count == ExpectedMines - int32(Step >= DetonateStep)
			&& ByOwner[RTSVision::Host] == 1 && ByOwner[P2] == 1 && bFoundDrop == (Step < DetonateStep);
	}
}
#endif

void FRTSVisionSmoke::Step(UWorld& World, const uint64 SimulationMs, FRow Row, FAttack Attack)
{
#if RTS_WITH_MAP_TESTS
	using namespace RTSVisionSmoke;
	auto* Vision = FRTSVisionBindings::Find(&World);
	if (not Vision)
	{
		return;
	}
	const bool bHost = World.GetNetMode() != NM_Client;
	const uint64 Due = StartMs + M_Checkpoint * Interval;
	if (M_Checkpoint == Steps || SimulationMs < Due)
	{
		return;
	}
	if (bHost && not bM_Drove)
	{
		bM_Drove = true;
		bM_Ok &= Drive(World, M_Checkpoint, *Vision, SimulationMs);
	}
	constexpr int32 MaxRefreshes = 2;
	M_MissedRefreshes = MatchesDrawn(*Vision) ? 0 : M_MissedRefreshes + 1;
	M_Late += int32(M_MissedRefreshes > MaxRefreshes);
	if (SimulationMs < Due + Settle)
	{
		return;
	}
	SampleRegions(*Vision, M_Checkpoint, Row);
	for (TActorIterator<AActor> Actor(&World); Actor; ++Actor)
	{
		M_Leaks += int32(HiddenLeak(**Actor));
	}
	const bool bMines = Mines(World, M_Checkpoint, bHost, Attack);
	Row(FString::Printf(TEXT("VisionMines%d"), M_Checkpoint), TEXT("1"), LexToString(int32(bMines)));
	Row(FString::Printf(TEXT("VisionHistory%d"), M_Checkpoint), TEXT("1"),
		LexToString(int32(Vision->Explored(FVector2D(StartX * Cell, 0)))));
	bM_Drove = false;
	if (++M_Checkpoint == Steps)
	{
		Row(TEXT("VisionLeaks"), TEXT("0"), LexToString(M_Leaks));
		Row(TEXT("VisionDrive"), TEXT("1"), LexToString(int32(bM_Ok && Vision->Healthy())));
		Row(TEXT("VisionTrigger"), TEXT("1"), LexToString(Vision->TriggerCount()));
		Row(TEXT("VisionLate"), TEXT("0"), LexToString(M_Late));
	}
#endif
}
