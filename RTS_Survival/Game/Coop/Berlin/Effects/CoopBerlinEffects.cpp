#include "CoopBerlinEffects.h"

#include "../../Contracts/CoopMatchContext.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "UObject/UnrealType.h"
#include "RTS_Survival/GameUI/MainGameUI.h"
#include "RTS_Survival/GameUI/Archive/ArchiveItemTypes/ArchiveItemTypes.h"
#include "RTS_Survival/MasterObjects/HealthBase/HPActorObjectsMaster.h"
#include "RTS_Survival/Missions/Berlin/Relay/BerlinRelayDefenceSubsystem.h"
#include "RTS_Survival/Units/RTSDeathType/RTSDeathType.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

bool FCoopEffectState::Queue(const uint32 Grant, const uint32 Owner)
{
	if (not Owner || Owner > CoopBerlin::Seats || Grant < uint32(EBerlinGrant::Cellar)
		|| Grant > uint32(EBerlinGrant::Train))
	{
		return false;
	}
	FDelivery& Delivery = M_Deliveries[Grant];
	if (Delivery.Owner)
	{
		return false;
	}
	Delivery.Owner = uint8(Owner);
	Delivery.bPrimaryPending = true;
	Delivery.bCargoPending = Grant == uint32(EBerlinGrant::Train) || Grant == uint32(EBerlinGrant::Forge);
	return true;
}

uint32 FCoopEffectState::SubmitPending(FSubmit Submit, const uint32 OnlyGrant)
{
	uint32 NewFailures = 0;
	for (uint32 Index = uint32(EBerlinGrant::Cellar); Index <= uint32(EBerlinGrant::Train); ++Index)
	{
		FDelivery& Delivery = M_Deliveries[Index];
		if (not Delivery.Owner || (OnlyGrant && OnlyGrant != Index))
		{
			continue;
		}
		const auto Grant = EBerlinGrant(Index);
		Delivery.bPrimaryPending = Delivery.bPrimaryPending && not Submit(Grant, Delivery.Owner, false);
		Delivery.bCargoPending = Delivery.bCargoPending && not Submit(Grant, Delivery.Owner, true);
		if (not Delivery.bReported && (Delivery.bPrimaryPending || Delivery.bCargoPending))
		{
			Delivery.bReported = true;
			NewFailures |= 1u << Index;
		}
	}
	return NewFailures;
}

int32 FCoopEffectState::RemovedGuns(const int32 Available, const uint32 Requested)
{
	return Available > 0 && uint32(Available) > Requested ? Available - int32(Requested) : 0;
}

namespace CoopBerlinMapEffects
{
	TArray<FVector> PatrolPoints(const ACoopBerlinBindings& Root, const FName Patrol, const FCoopRecipe* Recipe)
	{
		auto Points = Root.Route(Recipe && not Recipe->Route.IsEmpty() ? FName(*Recipe->Route) : Patrol);
		const auto* Source = Root.Source(Patrol).Get();
		if (not Points.IsEmpty() || not Source)
		{
			return Points;
		}
		// Native wave spawners may carry only local waypoints, with no route asset.
		const auto* Waypoints = FindFProperty<FArrayProperty>(Source->GetClass(), TEXT("Waypoints"));
		const auto* Element = Waypoints ? CastField<FStructProperty>(Waypoints->Inner) : nullptr;
		if (not Element || Element->Struct != TBaseStructure<FVector>::Get())
		{
			return Points;
		}
		const auto* Local = Waypoints->ContainerPtrToValuePtr<TArray<FVector>>(Source);
		for (const FVector& Point : *Local)
		{
			Points.Add(Source->GetActorTransform().TransformPosition(Point));
		}
		return Points;
	}

	void RoofGuns(UWorld& World, const uint32 Requested)
	{
		TArray<AActor*> Guns;
		UGameplayStatics::GetAllActorsWithTag(&World, TEXT("BerlinRelayRoofGun"), Guns);
		Guns.RemoveAll([](AActor* Gun)
		{
			return not IsValid(Gun) || not Gun->IsUnitAlive();
		});
		Guns.Sort([](const AActor& First, const AActor& Second)
		{
			return First.GetFName().LexicalLess(Second.GetFName());
		});
		const int32 Remove = FCoopEffectState::RemovedGuns(Guns.Num(), Requested);
		for (int32 Index = Guns.Num() - Remove; Index < Guns.Num(); ++Index)
		{
			auto* Gun = Cast<AHPActorObjectsMaster>(Guns[Index]);
			if (not IsValid(Gun))
			{
				continue;
			}
			// Unit death records reach the live viewer and the reconnect cut.
			Gun->TriggerDestroyActor(ERTSDeathType::Kinetic);
		}
	}

	FArchiveCustomContent Entry(const EBerlinStage Stage)
	{
		FArchiveCustomContent Content;
		Content.SortType = ERTSArchiveType::Lore;
		Content.bHasImage = false;
		if (Stage == EBerlinStage::DemeterPod)
		{
			Content.Key = TEXT("Berlin_ProjectDemeter");
			Content.Title = NSLOCTEXT("CoopBerlin", "Demeter", "Project Demeter");
			Content.Description = NSLOCTEXT("CoopBerlin", "DemeterLog",
				"Inside the crashed Allied pod, the rusted canisters still bear a warning. "
				"'Project Demeter: Wheat Defoliant - For Agricultural Targets Only.' "
				"The radio logs suggest the Purple Death began as a weapon meant to destroy the harvest.");
			return Content;
		}
		Content.Key = TEXT("Berlin_ForgeCraterSurvey");
		Content.Title = NSLOCTEXT("BerlinForgeStation", "IntelTitle", "Forge survey: the Berlin crater");
		Content.Description = NSLOCTEXT("BerlinForgeStation", "IntelDescription",
			"Recovered from the Forge survey station at the Brandenburg Gate. Core samples "
			"from the 1945 crater, logged every seventy-five seconds, each one marked "
			"'sedated'. The Forge freezes the crystals before it touches them. The readings "
			"do not match any Radixite field we know; the survey calls Berlin a control "
			"sample. Of what, it does not say.");
		return Content;
	}
}

void FCoopEffectState::AppendMarkers(const TArray<FVector>& Points, const EBerlinCue Icon, TArray<FCoopRow>& Markers)
{
	for (const FVector& Point : Points)
	{
		if (uint32(Markers.Num()) >= CoopBerlin::MaxRunners)
		{
			return;
		}
		if (Point.ContainsNaN())
		{
			continue;
		}
		const uint32 Id = CoopBerlin::MaxRunners - uint32(Markers.Num());
		const uint32 Horizontal = uint32(FMath::RoundToInt(Point.X));
		const uint32 Vertical = uint32(FMath::RoundToInt(Point.Y));
		// Stage zero keeps the intelligence visible after Patrols and CellarPeople finish.
		Markers.Add(FCoopRow{ECoopRow::Marker, Id, {0, uint32(Icon), uint32(EBerlinStage::Patrols),
			Horizontal, Vertical, 0, 0, 0, 0, 0}});
	}
}

void FCoopBerlinEffects::CacheRoutes(const FCoopMatchContext& Context, const ACoopBerlinBindings& Root)
{
	// Keep public authored locations separate from visibility-filtered runner addresses.
	if (const auto* Map = Root.Definition.Get())
	{
		// The Flee catalogue entry carries the solo Warning minimap icon.
		FCoopEffectState::AppendMarkers(Map->DetectionZones, EBerlinCue::Flee, M_RouteMarkers);
	}
	for (const FName Patrol : Context.Patrol)
	{
		const auto* Recipe = Context.Recipes.Find(Patrol);
		const auto Points = CoopBerlinMapEffects::PatrolPoints(Root, Patrol, Recipe);
		FCoopEffectState::AppendMarkers(Points, EBerlinCue::Cellar, M_RouteMarkers);
	}
}

void FCoopBerlinEffects::Dispatch(ACoopMissionManager& Manager, const FBerlinEffect& Effect)
{
	auto* World = Manager.GetWorld();
	if (not World || World->GetNetMode() != NM_ListenServer || not Manager.HasAuthority())
	{
		return;
	}
	switch (Effect.Action)
	{
	case EBerlinAction::RoofGuns:
		CoopBerlinMapEffects::RoofGuns(*World, Effect.Occurrence);
		break;
	case EBerlinAction::NeutralFlag:
		Manager.SetRelayOwner(0);
		if (const auto* const Relay = Manager.FindStage(int32(EBerlinStage::HoldRelay)))
		{
			UBerlinRelayDefenceSubsystem::StartRelayDefence(World, FVector(Relay->Centre, 0.));
		}
		break;
	case EBerlinAction::RaiseFlag:
		Manager.SetRelayOwner(uint8(Effect.Owner));
		UBerlinRelayDefenceSubsystem::StopRelayDefence(World);
		break;
	case EBerlinAction::RevealPatrols:
		bM_Reveal = true;
		break;
	case EBerlinAction::Lore:
		Manager.M_PendingLore |= CoopBerlin::Bit(Effect.Stage);
		break;
	case EBerlinAction::Grant:
		GrantReward(*World, Effect);
		break;
	default:
		break;
	}
}

void FCoopBerlinEffects::GrantReward(UWorld& World, const FBerlinEffect& Effect)
{
	if (M_State.Queue(Effect.Occurrence, Effect.Owner))
	{
		SubmitRewards(World, Effect.Occurrence);
	}
}

void FCoopBerlinEffects::SubmitRewards(UWorld& World, const uint32 OnlyGrant)
{
	const uint32 Failures = M_State.SubmitPending([this, &World](const EBerlinGrant Grant, const uint8 Owner,
		const bool bCargo)
	{
		return Grant >= EBerlinGrant::Forge ? CoopBerlinRewards::Deliver(World, Grant, Owner, bCargo)
			: SpawnSquad(World, Grant, Owner);
	}, OnlyGrant);
	if (Failures)
	{
		RTSFunctionLibrary::ReportError(FString::Printf(TEXT("Retrying unsubmitted Berlin rewards (mask %u)."), Failures));
	}
}

void FCoopBerlinEffects::PresentLore(ACoopMissionManager& Manager, const FCoopMissionPicture& Picture)
{
	using Stage = EBerlinStage;
	for (const auto& Row : Picture.Live)
	{
		if (Row.Kind == ECoopRow::Cue && Row.Fields[FCoopRow::Asset] == uint32(EBerlinCue::Intel))
		{
			Manager.M_PendingLore |= CoopBerlin::Bit(Stage::ForgeStation);
		}
	}
	// A replacement viewer has persistent stage and grant rows but no expired voice lines.
	for (const auto& Row : Picture.Persistent)
	{
		if (Row.Kind == ECoopRow::Stage && Row.Id == uint32(Stage::DemeterPod)
			&& (Row.Fields[FCoopRow::State] == uint32(ECoopStageState::Active)
				|| Row.Fields[FCoopRow::State] == uint32(ECoopStageState::Completed)))
		{
			Manager.M_PendingLore |= CoopBerlin::Bit(Stage::DemeterPod);
		}
		if (Row.Kind == ECoopRow::Grant && Row.Id == uint32(EBerlinGrant::Forge))
		{
			Manager.M_PendingLore |= CoopBerlin::Bit(Stage::ForgeStation);
		}
	}
	if (not (Manager.M_PendingLore & ~Manager.M_ShownLore))
	{
		return;
	}
	auto* Interface = FRTS_Statics::GetMainGameUI(&Manager);
	if (not IsValid(Interface))
	{
		return;
	}
	constexpr int32 Priority = 0;
	constexpr float NotificationSeconds = 20.f;
	for (const auto Item : {Stage::DemeterPod, Stage::ForgeStation})
	{
		const uint32 Bit = CoopBerlin::Bit(Item);
		if (Manager.M_PendingLore & ~Manager.M_ShownLore & Bit)
		{
			Manager.M_ShownLore |= Bit;
			Interface->AddNewCustomArchiveItem(CoopBerlinMapEffects::Entry(Item), Priority, NotificationSeconds);
		}
	}
}
