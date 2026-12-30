#include "PDMergePair.h"

#if RTS_WITH_MAP_TESTS
#include "Engine/World.h"
#include "HAL/PlatformTime.h"
#include "RTS_Survival/Game/GameState/CPPGameState.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventTypes.h"
#include "RTS_Survival/Game/Net/Orders/RTSOrderSession.h"
#include "RTS_Survival/Game/Net/Start/RTSMatchStart.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"
#include "RTS_Survival/Game/Net/Vision/RTSVisionBindings.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/Players/Visibility/RTSHostVisibilitySubsystem.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbilityHelpers.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Player/PlayerCommandRouter/RTSPlayerCommandRouter.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Core/PDMergeActors.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Core/PDMergeComponent.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Gifts/PDMergeGiftGeometry.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Net/PDMergeNet.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Net/PDMergeReplication.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/PDMerge.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDCrawlerSquad.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDQuillWalker.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace PDMergePair
{
	bool AddRows(ARTSAsyncSpawner& Spawner, TArray<FString>& Added);
}

namespace PDMergePairTripwireFog
{
	enum ESpawn : int32
	{
		Walker, Scout, Pack, SpawnCount
	};

	constexpr int32 FirstSpawnIndex = 9;
	constexpr int32 TrialBodies = 6;
	// Keep the entire wire outside the shared 90 m view of the three guest ML-20 pits.
	const FVector WalkerPad(11400., -16400., 0.);
	const FVector CrawlerOffset(0., -1600., 0.);
	constexpr double ReturnOverrunCm = 350.;
	constexpr double AimDistanceCm = 700.0;
	constexpr double ScoutLegCm = 450.0;
	constexpr double MatchRadiusCm = 120.0;
	constexpr double CastPointToleranceCm = 2.0;
	constexpr double StationaryToleranceCm = 40.0;
	constexpr ERTSNetFacet HostFacet = ERTSNetFacet::PDMerge;

	FVector AimFromPad()
	{
		return WalkerPad + FVector(AimDistanceCm, 0.0, 0.0);
	}

	FTrainingOption Training(const int32 Role)
	{
		if (Role == Pack)
		{
			return FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_PD_Crawlers));
		}
		const ETankSubtype Subtype = Role == Walker ? ETankSubtype::Tank_PD_QuillWalker : ETankSubtype::Tank_Kettenkrad;
		return FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(Subtype));
	}

	UClass* ExpectedClass(const int32 Role)
	{
		if (Role == Pack)
		{
			return APDCrawlerSquad::StaticClass();
		}
		return Role == Walker ? APDQuillWalker::StaticClass() : ATankMaster::StaticClass();
	}

	bool GuestGround(const AActor& WalkerActor, const FVector& Point)
	{
		const auto* Grid = URTSHostVisibilitySubsystem::GetIfReadByGameplay(&WalkerActor);
		uint8 Mask = 0;
		return Grid && Grid->TryGetMaskAtLocation(Point, Mask) && (Mask & FRTSPlayers::GetFriendlyMask(FRTSMatchSlots::Guest));
	}

	uint32 Ms(const double Seconds)
	{
		return uint32(FMath::RoundToInt64(Seconds * 1000.0));
	}

	bool BindGuestActor(FRTSOrderResolver& Resolver, ARTSNetStateChannel& Channel, const int32 Role,
	                    const FVector& SpawnPoint, TWeakObjectPtr<AActor>& OutActor)
	{
		if (OutActor.IsValid())
		{
			return true;
		}
		const int32 Owner = Role == Walker ? FRTSMatchSlots::Soviet : FRTSMatchSlots::Guest;
		AActor* Found = nullptr;
		for (const auto& Entry : Resolver.Bindings)
		{
			if (Entry.Value.Owner != Owner)
			{
				continue;
			}
			AActor* Candidate = Resolver.ClientActor(Channel, Entry.Value.Key.Address);
			const auto* RTS = IsValid(Candidate) ? Candidate->FindComponentByClass<URTSComponent>() : nullptr;
			if (not IsValid(RTS) || not Candidate->IsA(ExpectedClass(Role))
				|| (Role == Scout && RTS->GetSubtypeAsTankSubtype() != ETankSubtype::Tank_Kettenkrad)
				|| FVector::DistSquared2D(SpawnPoint, Candidate->GetActorLocation()) > FMath::Square(MatchRadiusCm))
			{
				continue;
			}
			if (Found && Found != Candidate)
			{
				return false;
			}
			Found = Candidate;
		}
		OutActor = Found;
		return Found != nullptr;
	}

	FVector ScoutPad(const UWorld& World)
	{
		const auto* Tables = World.GetGameState<ACPPGameState>();
		if (not IsValid(Tables))
		{
			return FVector::ZeroVector;
		}
		const auto Data = Tables->GetTankDataOfPlayer(FRTSMatchSlots::Guest, ETankSubtype::Tank_Kettenkrad);
		const double Radius = Data.VisionRadius * RTSVision::HumanPermille / RTSVision::FullPermille;
		if (Radius <= AimDistanceCm + ScoutLegCm)
		{
			return FVector::ZeroVector;
		}
		return AimFromPad() - FVector(Radius - ScoutLegCm / 2.0, 0.0, 0.0);
	}

	bool ReadInstalled(const ARTSNetStateChannel& Channel, const uint64 Address, const FPDMergeSnapshot& Presented,
	                   const FPDMergeSettings& Settings, PDMerge::Net::FHostState& OutState)
	{
		FRTSNetWorldRecord Record;
		Record.Address = Address;
		Record.Facet = static_cast<uint8>(HostFacet);
		Record.Version = static_cast<uint16>(Presented.Revision);
		return PDMerge::Net::ReadInstalledMergeFacet(Channel, Record) && PDMerge::Net::ReadHost(Record.Body, Settings, OutState);
	}
}

bool UPDMergePair::ProtectFogActor(const AActor& Actor) const
{
	using namespace PDMergePairTripwireFog;
	const AActor* Caster = M_Fog.Actors[Walker].Get();
	if (Caster && (&Actor == Caster || Actor.GetParentActor() == Caster || Actor.GetAttachParentActor() == Caster))
	{
		return true;
	}
	const AActor* Source = M_Fog.Actors[Pack].Get();
	if (not IsValid(Source))
	{
		return false;
	}
	if (&Actor == Source)
	{
		return true;
	}
	const auto* Soldier = Cast<ASquadUnit>(&Actor);
	if (not Soldier)
	{
		Soldier = Cast<ASquadUnit>(Actor.GetParentActor());
	}
	if (not Soldier)
	{
		Soldier = Cast<ASquadUnit>(Actor.GetAttachParentActor());
	}
	return IsValid(Soldier) && Soldier->GetHasSquadController() && Soldier->GetSquadControllerChecked().Get() == Source;
}

void UPDMergePair::ReleaseFogWeaponLocks()
{
	using namespace PDMergePairTripwireFog;
	for (const int32 Role : {Walker, Scout})
	{
		auto* Tank = Cast<ATankMaster>(M_Fog.Actors[Role].Get());
		if (IsValid(Tank))
		{
			Tank->ReleaseMountedWeaponLock(this, false);
		}
	}
}

void UPDMergePair::SpawnFogActor()
{
	using namespace PDMergePairTripwireFog;
	if (M_PendingSpawn != INDEX_NONE || M_NextSpawn >= SpawnCount)
	{
		return;
	}
	auto* Spawner = FRTS_Statics::GetAsyncSpawner(this);
	if (not IsValid(Spawner))
	{
		return;
	}
	const int32 Role = M_NextSpawn;
	if (Role == Walker)
	{
		TArray<FString> Added;
		if (not PDMergePair::AddRows(*Spawner, Added))
		{
			Finish(TEXT("fog_missing_training_rows"));
			return;
		}
		for (const FString& Row : Added)
		{
			Log(TEXT("temporary_row"), FString::Printf(TEXT("subtype=%s"), *Row));
		}
	}
	const FTrainingOption Option = Training(Role);
	const FVector Position = Role == Scout ? ScoutPad(*GetWorld()) : WalkerPad + (Role == Pack ? CrawlerOffset : FVector::ZeroVector);
	FVector Ground;
	if (Position.IsZero() || not GlobalAbilityHelpers::TryFindGroundLocation(this, Position, Ground))
	{
		Finish(TEXT("fog_spawn_has_no_ground_or_scout_vision"));
		return;
	}
	if (not PreloadSpawnClass(*Spawner, Option, ExpectedClass(Role)))
	{
		return;
	}
	const int32 Owner = Role == Scout ? FRTSMatchSlots::Guest : FRTSMatchSlots::Soviet;
	const TWeakObjectPtr<UPDMergePair> WeakThis(this);
	const int32 SpawnIndex = FirstSpawnIndex + Role;
	WatchSpawn(*Spawner, Option, SpawnIndex);
	if (not Spawner->AsyncSpawnOptionAtLocation(Option, Ground, this, SpawnIndex,
		[WeakThis](const FTrainingOption&, AActor* Unit, const int32 Index)
		{
			if (auto* Pair = WeakThis.Get())
			{
				Pair->OnFogActorSpawned(Unit, Index);
			}
		}, FRotator::ZeroRotator, Owner))
	{
		Finish(TEXT("fog_native_spawn_refused"));
	}
}

void UPDMergePair::OnFogActorSpawned(AActor* Unit, const int32 Index)
{
	using namespace PDMergePairTripwireFog;
	if (not ReceivedSpawn(Unit, Index))
	{
		return;
	}
	const int32 Role = Index - FirstSpawnIndex;
	if (Role != M_NextSpawn || Role < Walker || Role >= SpawnCount
		|| PDMerge::Core::Owner(*Unit) != (Role == Scout ? FRTSMatchSlots::Guest : FRTSMatchSlots::Soviet))
	{
		Finish(TEXT("fog_spawn_role_or_owner_changed"));
		return;
	}
	M_Fog.Actors[Role] = Unit;
	++M_NextSpawn;
	if (auto* Tank = Cast<ATankMaster>(Unit))
	{
		// Isolate vision and wire lifetime from ordinary auto-fire, with the same scoped lock as Spring.
		Tank->AcquireMountedWeaponLock(this);
	}
	if (auto* Source = Cast<ASquadController>(Unit))
	{
		Source->SetSpawnRallyOrder([](ASquadController&) { return true; });
	}
	if (Role != Scout)
	{
		PDMerge::Core::MarkPermanentSpawn(*Unit);
	}
}

bool UPDMergePair::ReadFogPair(FRTSMatchStart& Start, AActor*& WalkerActor, AActor*& ScoutActor)
{
	using namespace PDMergePairTripwireFog;
	auto* Channel = Start.Channel.Get();
	if (not IsValid(Channel) || not Start.Orders)
	{
		return false;
	}
	auto& Resolver = Start.Orders->Resolver;
	if (not bM_Host && not M_Fog.Serial && (not BindGuestActor(Resolver, *Channel, Walker, WalkerPad, M_Fog.Actors[Walker])
		|| not BindGuestActor(Resolver, *Channel, Scout, ScoutPad(*GetWorld()), M_Fog.Actors[Scout])))
	{
		return false;
	}
	WalkerActor = M_Fog.Actors[Walker].Get();
	ScoutActor = M_Fog.Actors[Scout].Get();
	if (not IsValid(WalkerActor) || not IsValid(ScoutActor) || WalkerActor->IsActorBeingDestroyed() || ScoutActor->IsActorBeingDestroyed()
		|| not WalkerActor->IsUnitAlive() || not ScoutActor->IsUnitAlive()
		|| PDMerge::Core::Owner(*WalkerActor) != FRTSMatchSlots::Soviet || PDMerge::Core::Owner(*ScoutActor) != FRTSMatchSlots::Guest)
	{
		return false;
	}
	FRTSOrderAddress WalkerAddress;
	if (not Resolver.Lookup(*Channel, WalkerActor, WalkerAddress))
	{
		M_PairWait = TEXT("fog_walker_order_binding");
		return false;
	}
	if (M_Fog.WalkerKey && M_Fog.WalkerKey != WalkerAddress.Address.Key())
	{
		Finish(TEXT("fog_caster_address_replaced"));
		return false;
	}
	M_Fog.WalkerKey = WalkerAddress.Address.Key();
	return true;
}

void UPDMergePair::TickFog(FRTSMatchStart& Start, ACPPController& Controller)
{
	using namespace PDMergePairTripwireFog;
	if (not FRTSPlayers::AreAllied(FRTSMatchSlots::Host, FRTSMatchSlots::Guest)
		|| not FRTSPlayers::AreHostile(FRTSMatchSlots::Guest, FRTSMatchSlots::Soviet))
	{
		Finish(TEXT("fog_requires_shared_sight_and_hostile_caster"));
		return;
	}
	if (bM_Host && M_NextSpawn < SpawnCount)
	{
		SpawnFogActor();
		return;
	}
	AActor* WalkerActor = nullptr;
	AActor* ScoutActor = nullptr;
	M_PairWait = TEXT("fog_live_walker_and_scout");
	if (not ReadFogPair(Start, WalkerActor, ScoutActor))
	{
		if (M_Fog.Serial)
		{
			UE_LOG(LogTemp, Display, TEXT("PDMerge fog lost condition=%s phase=%d walker=%s alive=%d scout=%s alive=%d key=%llu"),
				M_PairWait, int32(M_Fog.Step), *GetNameSafe(WalkerActor), IsValid(WalkerActor) && WalkerActor->IsUnitAlive(),
				*GetNameSafe(ScoutActor), IsValid(ScoutActor) && ScoutActor->IsUnitAlive(), M_Fog.WalkerKey);
			Finish(TEXT("fog_lost_fixture_actor_or_binding"));
		}
		return;
	}
	switch (M_Fog.Step)
	{
	case EFogStep::Visible: M_PairWait = TEXT("fog_live_hide"); break;
	case EFogStep::Hidden: M_PairWait = TEXT("fog_same_wire_visible_again"); break;
	case EFogStep::Revealed: M_PairWait = TEXT("fog_visible_expiry"); break;
	case EFogStep::Expired: M_PairWait = TEXT("fog_post_expiry_hide"); break;
	case EFogStep::ExpiredHidden: M_PairWait = TEXT("fog_post_expiry_reveal"); break;
	default: M_PairWait = TEXT("fog_first_visible_cast"); break;
	}
	if (bM_Host)
	{
		TickFogAuthority(*WalkerActor, *ScoutActor);
		return;
	}
	TickFogGuest(Start, Controller, *WalkerActor, *ScoutActor);
}

bool UPDMergePair::StartFogTrial(AActor& WalkerActor, const FPDMergeSnapshot& State, const FPDMergeSettings& Settings)
{
	using namespace PDMergePairTripwireFog;
	auto* Source = Cast<ASquadController>(M_Fog.Actors[Pack].Get());
	if (M_Fog.Offered.IsEmpty())
	{
		if (not IsValid(Source) || not Source->GetIsSquadFullyLoadedAndInitialized())
		{
			return false;
		}
		const auto Quote = PDMerge::Quote(*Source, WalkerActor);
		if (State.Paid || Quote.Result != EPDMergeResult::Allowed || Quote.Offer.Limit != TrialBodies
			|| Quote.Offer.Members.Num() != TrialBodies)
		{
			Finish(TEXT("fog_native_trial_offer_unavailable"));
			return false;
		}
		for (const auto& Member : Quote.Offer.Members)
		{
			M_Fog.Offered.Add(Member.Get());
		}
		if (PDMerge::IssueMerge(*Source, WalkerActor, Quote.Offer, true) != ECommandQueueError::NoError)
		{
			Finish(TEXT("fog_native_merge_refused"));
		}
		return false;
	}
	if (State.Paid > TrialBodies)
	{
		Finish(TEXT("fog_trial_paid_more_than_the_single_offer"));
		return false;
	}
	if (State.Paid != TrialBodies || State.Ripe < TrialBodies || State.FeedingMember.IsValid())
	{
		return false;
	}
	const auto* Intake = PDMerge::Core::Component(WalkerActor);
	const bool bOriginalSurvived = M_Fog.Offered.ContainsByPredicate([](const TWeakObjectPtr<AActor>& Member)
	{
		return Member.IsValid() && Member->IsUnitAlive();
	});
	if (State.bTrialSpent || Settings.Shape != EPDGiftShape::Wire || bOriginalSurvived || IsValid(Source)
		|| not IsValid(Intake) || Intake->ReservedPoints() != 0)
	{
		Finish(TEXT("fog_trial_missing_exact_final_payment"));
		return false;
	}
	return true;
}

void UPDMergePair::MarkFog(const EFogStep Next, const AActor& ScoutActor, const uint32 Revision)
{
	M_Fog.Step = Next;
	M_StepWall = FPlatformTime::Seconds();
	const FVector Where = ScoutActor.GetActorLocation();
	Log(TEXT("fog"), FString::Printf(
		TEXT("phase=%u host_key=%llu serial=%u start_ms=%u due_ms=%u revision=%u scout_x=%.1f scout_y=%.1f origin_x=%.1f origin_y=%.1f aim_x=%.1f aim_y=%.1f"),
		static_cast<uint8>(Next), M_Fog.WalkerKey, M_Fog.Serial, M_Fog.StartMs, M_Fog.DueMs, Revision,
		Where.X, Where.Y, M_Fog.Origin.X, M_Fog.Origin.Y, M_Fog.Aim.X, M_Fog.Aim.Y));
}


void UPDMergePair::TryStartFogWire(AActor& WalkerActor, const AActor& ScoutActor, FPDMergeSnapshot& State,
                                  const FPDMergeSettings& Settings, const bool bCasterShown)
{
	using namespace PDMergePairTripwireFog;
	M_PairWait = TEXT("fog_paid_trial");
	if (not StartFogTrial(WalkerActor, State, Settings))
	{
		return;
	}
	if (M_Fog.Aim.IsZero() && not GlobalAbilityHelpers::TryFindGroundLocation(&WalkerActor, AimFromPad(), M_Fog.Aim))
	{
		Finish(TEXT("fog_aim_has_no_ground"));
		return;
	}
	const bool bOriginShown = GuestGround(WalkerActor, WalkerActor.GetActorLocation());
	const bool bTargetShown = GuestGround(WalkerActor, M_Fog.Aim);
	if (not bCasterShown || not bOriginShown || not bTargetShown)
	{
		M_PairWait = not bCasterShown ? TEXT("fog_initial_caster") : not bOriginShown ? TEXT("fog_initial_origin") : TEXT("fog_initial_aim");
		TraceFog(ScoutActor, bTargetShown, State.Cast.Serial, State.Revision, Ms(GetWorld()->GetTimeSeconds()));
		return;
	}
	FPDGiftCast Preview;
	if (PDMerge::Aim(WalkerActor, M_Fog.Aim, Preview) != EPDMergeResult::Allowed
		|| PDMerge::IssueGift(WalkerActor, M_Fog.Aim) != ECommandQueueError::NoError
		|| not PDMerge::Read(WalkerActor, State) || not State.Cast.Serial || not State.bTrialSpent)
	{
		Finish(TEXT("fog_native_tripwire_refused"));
		return;
	}
	M_Fog.Origin = State.Cast.Origin;
	M_Fog.Aim = State.Cast.Aim;
	M_Fog.Serial = State.Cast.Serial;
	M_Fog.StartMs = Ms(State.Cast.StartSeconds);
	M_Fog.DueMs = Ms(PDMergeGifts::Expiry(State.Cast, Settings));
	M_Fog.Near = ScoutActor.GetActorLocation();
	MarkFog(EFogStep::Visible, ScoutActor, State.Revision);
}

void UPDMergePair::TickFogAuthority(AActor& WalkerActor, const AActor& ScoutActor)
{
	using namespace PDMergePairTripwireFog;
	FPDMergeSnapshot State;
	FPDMergeSettings Settings;
	if (not PDMerge::Read(WalkerActor, State) || not PDMerge::GetSettings(WalkerActor, Settings))
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	const bool bCasterShown = FRTSVisionBindings::CanTarget(WalkerActor, FRTSMatchSlots::Guest);
	if (M_Fog.Step == EFogStep::Setup)
	{
		TryStartFogWire(WalkerActor, ScoutActor, State, Settings, bCasterShown);
		return;
	}
	if (not bCasterShown || not GuestGround(WalkerActor, M_Fog.Origin)
		|| FVector::DistSquared2D(WalkerActor.GetActorLocation(), M_Fog.Origin) > FMath::Square(StationaryToleranceCm)
		|| State.Paid != TrialBodies || not State.bTrialSpent
		|| (State.Cast.Serial && (State.Cast.Serial != M_Fog.Serial || M_Fog.Step >= EFogStep::Expired)))
	{
		Finish(TEXT("fog_authority_caster_was_occluded_moved_or_changed_cast"));
		return;
	}
	const bool bAimShown = GuestGround(WalkerActor, M_Fog.Aim);
	const bool bLiveWire = State.Cast.Serial && Ms(Now) < M_Fog.DueMs;
	TraceFog(ScoutActor, bAimShown, State.Cast.Serial, State.Revision, Ms(Now));
	if (M_Fog.Step == EFogStep::Visible && not bAimShown && bLiveWire)
	{
		if (FVector::DistSquared2D(ScoutActor.GetActorLocation(), M_Fog.Near) <= FMath::Square(StationaryToleranceCm))
		{
			Finish(TEXT("fog_aim_went_dark_without_scout_travel"));
			return;
		}
		MarkFog(EFogStep::Hidden, ScoutActor, State.Revision);
	}
	else if (M_Fog.Step == EFogStep::Hidden && bAimShown && bLiveWire)
	{
		MarkFog(EFogStep::Revealed, ScoutActor, State.Revision);
	}
	if (State.Cast.Serial || M_Fog.Step >= EFogStep::Expired)
	{
		if (M_Fog.Step == EFogStep::Expired && not bAimShown)
		{
			MarkFog(EFogStep::ExpiredHidden, ScoutActor, State.Revision);
		}
		else if (M_Fog.Step == EFogStep::ExpiredHidden && bAimShown)
		{
			MarkFog(EFogStep::Done, ScoutActor, State.Revision);
			Finish();
		}
		return;
	}
	if (M_Fog.Step != EFogStep::Revealed || Ms(Now) < M_Fog.DueMs)
	{
		UE_LOG(LogTemp, Display, TEXT("PDMerge fog expiry phase=%d now=%u due=%u visible=%d scout=%s"),
			int32(M_Fog.Step), Ms(Now), M_Fog.DueMs, bAimShown, *ScoutActor.GetActorLocation().ToString());
		Finish(TEXT("fog_wire_ended_before_live_reveal_or_natural_expiry"));
		return;
	}
	MarkFog(EFogStep::Expired, ScoutActor, State.Revision);
}

void UPDMergePair::TickFogGuest(const FRTSMatchStart& Start, ACPPController& Controller, AActor& WalkerActor, AActor& ScoutActor)
{
	using namespace PDMergePairTripwireFog;
	const auto* Vision = FRTSVisionBindings::Find(GetWorld());
	FPDMergeSettings Settings;
	FPDMergeSnapshot Presented;
	if (not Vision || not Vision->IsTrackedAndShown(WalkerActor) || not PDMerge::Read(WalkerActor, Presented)
		|| not PDMerge::GetSettings(WalkerActor, Settings))
	{
		if (M_Fog.Serial)
		{
			Finish(TEXT("fog_guest_caster_lost_during_aim_transition"));
		}
		return;
	}
	PDMerge::Net::FHostState Installed;
	if (not ReadInstalled(*Start.Channel.Get(), M_Fog.WalkerKey, Presented, Settings, Installed))
	{
		M_PairWait = TEXT("fog_installed_walker_revision");
		return;
	}
	if (Installed.ConnectionGeneration != Start.Slots.Generation || Installed.bRoom || Installed.Reserved || Installed.SpringSerial
		|| Installed.SpringMs || (M_Fog.Serial && (Installed.Paid != TrialBodies || not Installed.bTrialSpent))
		|| (M_Fog.Serial && not Vision->Visible(FVector2D(M_Fog.Origin))))
	{
		Finish(TEXT("fog_guest_wrong_view_owner_ground_or_unexpected_spring"));
		return;
	}
	ObserveFogProjection(Controller, *Vision, ScoutActor, Presented, Installed, Settings);
}

void UPDMergePair::ObserveFogProjection(ACPPController& Controller, const FRTSVisionBindings& Vision, AActor& ScoutActor,
                                        const FPDMergeSnapshot& Presented, const PDMerge::Net::FHostState& State,
                                        const FPDMergeSettings& Settings)
{
	using namespace PDMergePairTripwireFog;
	if (M_Fog.Step == EFogStep::Setup)
	{
		if (not State.CastSerial || not Vision.Visible(FVector2D(State.Aim)) || Presented.Cast.Serial != State.CastSerial
			|| not PDMergeGifts::IsArmedAt(Presented.Cast, Settings, GetWorld()->GetTimeSeconds()))
		{
			return;
		}
		if (State.Shape != EPDGiftShape::Wire || State.Paid != TrialBodies || not State.bTrialSpent
			|| not Vision.Visible(FVector2D(State.Origin))
			|| FVector::DistSquared2D(State.Aim, AimFromPad()) > FMath::Square(CastPointToleranceCm)
			|| FMath::Abs(int64(State.CastEndMs) - int64(State.CastStartMs) - Ms(Settings.DelaySeconds + Settings.WireLifeSeconds)) > 1)
		{
			Finish(TEXT("fog_guest_missing_initial_wire_geometry_or_window"));
			return;
		}
		M_Fog.Origin = State.Origin;
		M_Fog.Aim = State.Aim;
		M_Fog.Serial = State.CastSerial;
		M_Fog.StartMs = State.CastStartMs;
		M_Fog.DueMs = State.CastEndMs;
		M_Fog.Near = ScoutActor.GetActorLocation();
		const FVector Travel = (State.Aim - State.Origin).GetSafeNormal2D();
		M_Fog.Far = M_Fog.Near - Travel * ScoutLegCm;
		M_Fog.LastRevision = State.Header.Revision;
		MarkFog(EFogStep::Visible, ScoutActor, State.Header.Revision);
		ReverseFogScout(Controller, ScoutActor);
		return;
	}
	AdvanceFogGuest(Controller, Vision, ScoutActor, Presented, State);
}

void UPDMergePair::TraceFog(const AActor& Scout, const bool bAimShown, const uint32 Serial, const uint32 Revision, const uint32 NowMs)
{
	const double Wall = FPlatformTime::Seconds();
	if (Wall < M_Fog.NextReport && M_Fog.LastSight == int32(bAimShown))
	{
		return;
	}
	M_Fog.NextReport = Wall + 0.5;
	M_Fog.LastSight = int32(bAimShown);
	UE_LOG(LogTemp, Display, TEXT("PDMerge fog phase=%d local_ms=%u due_host_ms=%u aim_visible=%d scout=%s distAimCm=%.1f cast=%u revision=%u receipt_pending=%d"),
		int32(M_Fog.Step), NowMs, M_Fog.DueMs, bAimShown, *Scout.GetActorLocation().ToString(),
		FVector::Dist2D(Scout.GetActorLocation(), M_Fog.Aim), Serial, Revision, bM_WaitingReceipt);
}

void UPDMergePair::ReverseFogScout(ACPPController& Controller, AActor& ScoutActor)
{
	FRTSPlayerCommand Command;
	Command.Type = ERTSPlayerCommandType::UnitOrder;
	Command.UnitOrderKind = ERTSUnitOrderKind::ReverseUnitToLocation;
	Command.AbilityId = EAbilityID::IdReverseMove;
	Command.SetFlag(RTSPlayerCommandFlags::ResetQueue, true);
	auto& Unit = Command.Units.AddDefaulted_GetRef();
	Unit.Unit.Actor = &ScoutActor;
	if (not GlobalAbilityHelpers::TryFindGroundLocation(&ScoutActor, M_Fog.Far, Unit.Location))
	{
		Finish(TEXT("fog_scout_reverse_has_no_ground"));
		return;
	}
	Command.Location = Unit.Location;
	if (not Expect(ScoutActor, static_cast<int32>(Command.Type)))
	{
		return;
	}
	FRTSPlayerCommandResult Result;
	FRTSPlayerCommandRouter::Submit(Controller, Command, Result);
	if (not Result.PendingId)
	{
		Finish(TEXT("fog_scout_reverse_router_refused"));
	}
}

void UPDMergePair::AdvanceFogGuest(ACPPController& Controller, const FRTSVisionBindings& Vision, AActor& ScoutActor,
                                   const FPDMergeSnapshot& Presented, const PDMerge::Net::FHostState& State)
{
	using namespace PDMergePairTripwireFog;
	const bool bAimShown = Vision.Visible(FVector2D(M_Fog.Aim));
	// Forward Move can finish within the vehicle arrival radius. Aim past the original lit cell.
	const FVector ReturnGoal = M_Fog.Near + (M_Fog.Aim - M_Fog.Origin).GetSafeNormal2D() * ReturnOverrunCm;
	TraceFog(ScoutActor, bAimShown, State.CastSerial, State.Header.Revision, Ms(GetWorld()->GetTimeSeconds()));
	const bool bNoWire = State.Shape == EPDGiftShape::None && not State.CastSerial && not State.ReadyMs
		&& not State.CastStartMs && not State.CastEndMs && State.Aim.IsZero() && State.Origin.IsZero() && not Presented.Cast.Serial;
	const bool bSameWire = State.Shape == EPDGiftShape::Wire && State.CastSerial == M_Fog.Serial
		&& State.CastStartMs == M_Fog.StartMs && State.CastEndMs == M_Fog.DueMs && State.Origin == M_Fog.Origin && State.Aim == M_Fog.Aim;
	if ((State.CastSerial && not bSameWire) || (M_Fog.Step >= EFogStep::Expired && not bNoWire))
	{
		Finish(TEXT("fog_guest_cast_changed_or_replayed_after_expiry"));
		return;
	}
	if (bM_WaitingReceipt)
	{
		return;
	}
	const bool bNewRevision = int32(State.Header.Revision - M_Fog.LastRevision) > 0;
	const double Now = GetWorld()->GetTimeSeconds();
	const double PresentedEnd = Presented.Cast.StartSeconds + double(M_Fog.DueMs - M_Fog.StartMs) / 1000.0;
	if (M_Fog.Step == EFogStep::Visible && not bAimShown && bNoWire && bNewRevision)
	{
		if (FVector::DistSquared2D(ScoutActor.GetActorLocation(), M_Fog.Near) <= FMath::Square(StationaryToleranceCm))
		{
			Finish(TEXT("fog_guest_aim_went_dark_without_scout_travel"));
			return;
		}
		M_Fog.LastRevision = State.Header.Revision;
		MarkFog(EFogStep::Hidden, ScoutActor, State.Header.Revision);
		Move(Controller, ScoutActor, ReturnGoal, true);
		return;
	}
	if (M_Fog.Step == EFogStep::Hidden && bAimShown && bSameWire && bNewRevision && Presented.Cast.Serial == M_Fog.Serial
		&& Presented.Cast.StartSeconds < Now && Now < PresentedEnd && State.Header.StampMs < M_Fog.DueMs)
	{
		M_Fog.LastRevision = State.Header.Revision;
		MarkFog(EFogStep::Revealed, ScoutActor, State.Header.Revision);
		return;
	}
	if (M_Fog.Step == EFogStep::Revealed && bAimShown && bNoWire && bNewRevision && State.Header.StampMs >= M_Fog.DueMs)
	{
		MarkFog(EFogStep::Expired, ScoutActor, State.Header.Revision);
		ReverseFogScout(Controller, ScoutActor);
		return;
	}
	if (M_Fog.Step == EFogStep::Expired && not bAimShown)
	{
		MarkFog(EFogStep::ExpiredHidden, ScoutActor, State.Header.Revision);
		Move(Controller, ScoutActor, ReturnGoal, true);
		return;
	}
	if (M_Fog.Step == EFogStep::ExpiredHidden && bAimShown)
	{
		MarkFog(EFogStep::Done, ScoutActor, State.Header.Revision);
		Finish();
	}
}
#endif
