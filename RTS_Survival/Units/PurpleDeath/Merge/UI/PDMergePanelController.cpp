#include "RTS_Survival/Units/PurpleDeath/Merge/UI/PDMergePanel.h"

#include "Algo/AnyOf.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Engine/Texture2D.h"
#include "GameFramework/HUD.h"
#include "HAL/PlatformTime.h"
#include "RTS_Survival/FOWSystem/FowManager/RTSLocalFog.h"
#include "RTS_Survival/Game/Net/Orders/RTSOrderSession.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Net/Players/RTSControllerBinding.h"
#include "RTS_Survival/Game/Net/Start/RTSStartGate.h"
#include "RTS_Survival/Game/Net/Start/RTSMatchStart.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/MasterObjects/SelectableBase/SelectableActorObjectsMaster.h"
#include "RTS_Survival/MasterObjects/SelectableBase/SelectablePawnMaster.h"
#include "RTS_Survival/Player/CPPController.h"
#if RTS_WITH_MAP_TESTS
#include "RTS_Survival/Units/PurpleDeath/Merge/Tests/PDMergePair.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Tests/PDMergePlayerInput.h"
#endif
#include "RTS_Survival/Player/ActionCursorIndicator/ActionCursorIndicatorComponent.h"
#include "RTS_Survival/Player/CommandTypeDecoder/PlayerCommandTypeDecoder.h"
#include "RTS_Survival/Player/PlayerCommandRouter/RTSPlayerCommandRouter.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Net/PDMergeIntegration.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Net/PDMergeReplication.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"

namespace
{
	struct FPanelOrder
	{
		ERTSUnitOrderKind Kind = ERTSUnitOrderKind::None;
		TWeakObjectPtr<AActor> Source;
		TWeakObjectPtr<AActor> Host;
		FVector FeedbackPoint = FVector::ZeroVector;
		uint64 SelectionRevision = 0;
		int32 OfferId = 0;
	};

	struct FPanelRetirement
	{
		TWeakObjectPtr<ASquadController> Source;
		TWeakObjectPtr<AActor> Host;
		TWeakObjectPtr<ASquadUnit> Member;
		TOptional<uint64> SelectionRevision;
	};

	struct FPanelPending
	{
		FPanelOrder Order;
		TArray<FQueueCommand> Before;
	};

	struct FPanelGuestOrder
	{
		FPanelOrder Order;
		FRTSOrderIntent Intent;
		TWeakPtr<FRTSOrderSession> Session;
		uint32 Connection = 0;
		int32 Owner = INDEX_NONE;
		uint32 RosterAnchorGeneration = 0;
		PDMergeUI::FGuestRetirementProgress Retirement;
	};

	struct FPanelSegment
	{
		FVector Start;
		FVector End;
		FLinearColor Color;
		float Thickness = 1.f;
	};

	const FLinearColor Ivory(0.94f, 0.88f, 0.73f);
	const FLinearColor Refused(1.f, 0.53f, 0.44f);

	bool CanSeeAndControl(const ACPPController& Controller, const AActor* Unit)
	{
		return IsValid(Unit) && not Unit->IsActorBeingDestroyed() && FRTSLocalFog::Allows(Unit)
			&& FRTSPlayerStates::CanControl(&Controller, FRTSPlayers::GetOwningPlayerOfActor(Unit));
	}

	bool IsLocalPanel(const ACPPController& Controller)
	{
		return Controller.IsLocalController()
			&& (not FRTSPlayers::HasMatchRoles() || FRTSControllerBinding::Local(&Controller));
	}

	const FRTSMatchStart* GuestMatch(const ACPPController& Controller)
	{
		const auto* Match = FRTSNetRole::GetIsConnectedClient(Controller) ? FRTSMatchStart::Find(Controller.GetWorld()) : nullptr;
		return Match && IsLocalPanel(Controller) && not Match->bHost && Match->bReleased && not Match->Failed()
			&& Match->Slots.Generation && Match->Owner && Match->Orders && Match->Orders->bOpen ? Match : nullptr;
	}

	bool HasGuestActor(const ACPPController& Controller, const AActor* Actor)
	{
		if (not FRTSNetRole::GetIsConnectedClient(Controller))
		{
			return CanSeeAndControl(Controller, Actor);
		}
		return IsValid(Actor) && not Actor->IsActorBeingDestroyed()
			&& PDMergeUI::CanUseGuestProjection(not Actor->IsHidden() && FRTSLocalFog::Allows(Actor),
				GuestMatch(Controller) && FRTSPlayerStates::CanControl(&Controller, FRTSPlayers::GetOwningPlayerOfActor(Actor)),
				PDMerge::Net::IsGuestOriginal(*Actor));
	}

	const FRTSOrderResolver::FBinding* FindExactGuestBinding(const FRTSOrderResolver& Resolver,
		const ARTSNetStateChannel& Channel, const FRTSOrderAddress& Key, const AActor* Actor)
	{
		const auto* Binding = Resolver.Bindings.Find(Key.Address.Key());
		return IsValid(Actor) && Binding && Binding->Key.Matches(Key) && Channel.OrderActor(Key.Address) == Actor
			&& (not Binding->Actor.IsValid() || Binding->Actor.Get() == Actor) ? Binding : nullptr;
	}

	bool HasExactGuestBinding(const FRTSOrderResolver& Resolver, const ARTSNetStateChannel& Channel,
	                          const FRTSOrderAddress& Key, const AActor* Actor, const int32 Owner)
	{
		const auto* Binding = FindExactGuestBinding(Resolver, Channel, Key, Actor);
		return Binding && Binding->Owner == Owner && FRTSPlayers::GetOwningPlayerOfActor(Actor) == Owner;
	}

	int32 ResolveGuestMergeSourceOwner(const ARTSNetStateChannel& Channel, const FRTSOrderAddress& Key,
	                                  const AActor* Source, const int32 BindingOwner, const uint32 SquadId)
	{
		return Key.Address.Kind == ERTSNetAddressKind::Map
			? PDMerge::Net::GuestSourceOwner(Channel, Key.Address, Source, BindingOwner, SquadId)
			: FRTSPlayers::GetOwningPlayerOfActor(Source);
	}

	PDMergeUI::EGuestSourcePresence ReadGuestSourcePresence(const ARTSNetStateChannel& Channel,
		const FRTSOrderResolver& Resolver, const FPanelGuestOrder& Tracked)
	{
		using EPresence = PDMergeUI::EGuestSourcePresence;
		const auto& Key = Tracked.Intent.Sources[0];
		const auto& Original = Tracked.Order.Source;
		const auto* Binding = Resolver.Bindings.Find(Key.Address.Key());
		const uint64* Reverse = Resolver.Reverse.Find(Original);
		AActor* const BoundActor = Channel.OrderActor(Key.Address);
		const uint32 SquadId = Tracked.Intent.PDMergeOffer->SquadId;
		const auto& Squads = Channel.GetClientSquads();
		AActor* const RosterActor = Squads.FindSquadActor(SquadId);
		const AActor* const Source = Original.Get();
		const auto MatchesOriginal = [&Original](AActor* Actor)
		{
			return not IsValid(Actor) || Original.HasSameIndexAndSerialNumber(TWeakObjectPtr<AActor>(Actor));
		};
		const bool bSameActor = (not Reverse || *Reverse == Key.Address.Key()) && MatchesOriginal(BoundActor)
			&& MatchesOriginal(RosterActor) && (not Binding || MatchesOriginal(Binding->Actor.Get()));
		const bool bLive = Source && not Source->IsActorBeingDestroyed();
		const TOptional<int32> BindingOwner = Binding ? TOptional<int32>(Binding->Owner) : TOptional<int32>();
		const TOptional<int32> LiveOwner = bLive ? TOptional<int32>(FRTSPlayers::GetOwningPlayerOfActor(Source)) : TOptional<int32>();
		const int32 VerifiedOwner = bLive ? ResolveGuestMergeSourceOwner(Channel, Key, Source,
			BindingOwner.Get(INDEX_NONE), SquadId) : INDEX_NONE;
		// A reliable map roster removal can precede destruction of the original actor by a client tick.
		// Keep only a terminal wait in that gap. The admitted owner cannot stand in for a live roster mapping.
		const bool bMapRosterGap = bLive && Key.Address.Kind == ERTSNetAddressKind::Map && not Squads.GetRoster().FindSquad(SquadId);
		const bool bSameOwner = bMapRosterGap
			? LiveOwner.GetValue() == Tracked.Owner && PDMergeUI::IsGuestMergeSourceOwnerCurrent(Key, BindingOwner, {}, INDEX_NONE, Tracked.Owner)
			: PDMergeUI::IsGuestMergeSourceOwnerCurrent(Key, BindingOwner, LiveOwner, VerifiedOwner, Tracked.Owner);
		const bool bVisible = not bLive || (not Source->IsHidden() && FRTSLocalFog::Allows(Source));
		const auto Presence = PDMergeUI::GuestMergeSourcePresence(Key, Binding ? &Binding->Key : nullptr,
			Source || IsValid(BoundActor) || IsValid(RosterActor), bSameActor, bSameOwner, bVisible, bMapRosterGap);
		return Presence == EPresence::Bound && not BoundActor ? EPresence::BindingGap : Presence;
	}

	PDMergeUI::EGuestSourcePresence GuestOrderCurrent(const ACPPController& Controller, const FPanelGuestOrder& Tracked,
	                                                const uint64 Revision)
	{
		using EPresence = PDMergeUI::EGuestSourcePresence;
		const auto* Match = GuestMatch(Controller);
		const auto* Channel = Match ? Match->Channel.Get() : nullptr;
		const auto& Order = Tracked.Order;
		if (not Channel || Match->Orders != Tracked.Session.Pin() || Controller.IsInspectingAlly())
		{
			return EPresence::Invalid;
		}
		const bool bReturnBaseline = Match->Resume && (Match->Resume->Blocked() || Match->Resume->bAwaitingRights);
		const bool bRosterBaseline = Order.Kind == ERTSUnitOrderKind::PDMerge && not PDMergeUI::IsGuestMergeAnchorCurrent(
			Tracked.RosterAnchorGeneration, Channel->GetClientSquads().GetMergeAnchorGeneration());
		if (not PDMergeUI::IsGuestOrderContextCurrent(Tracked.Connection, Match->Slots.Generation, bReturnBaseline || bRosterBaseline,
			FRTSPlayerStates::CanControl(&Controller, Tracked.Owner), Order.SelectionRevision, Revision))
		{
			return EPresence::Invalid;
		}
		const auto& Intent = Tracked.Intent;
		const auto& Resolver = Match->Orders->Resolver;
		if (Order.Kind == ERTSUnitOrderKind::PDGift)
		{
			const auto* Source = Order.Source.Get();
			return HasGuestActor(Controller, Source) && HasExactGuestBinding(Resolver, *Channel, Intent.Sources[0], Source, Tracked.Owner)
				? EPresence::Bound : EPresence::Invalid;
		}
		const auto* Host = Order.Host.Get();
		if (not HasGuestActor(Controller, Host) || not HasExactGuestBinding(Resolver, *Channel, Intent.Target, Host, Tracked.Owner))
		{
			return EPresence::Invalid;
		}
		return ReadGuestSourcePresence(*Channel, Resolver, Tracked);
	}

	bool IsEligibleSource(const ACPPController& Controller, ASquadController* Source)
	{
		if (not HasGuestActor(Controller, Source))
		{
			return false;
		}
		const URTSComponent* RTS = Source->GetRTSComponent();
		return IsValid(RTS) && RTS->GetSubtypeAsSquadSubtype() == ESquadSubtype::Squad_PD_Crawlers
			&& PDMergeUI::HasCard(*Source, EAbilityID::IdPDMerge, FQueueCommand::DefaultCustomType);
	}

	bool ReadGiftPoint(const ACPPController& Controller, FVector& OutPoint)
	{
#if RTS_WITH_MAP_TESTS
		if (PDMergePlayerInputTest::IsRequested() && PDMergePlayerInputTest::TryReadGiftGround(Controller, OutPoint))
		{
			return true;
		}
#endif
		FHitResult Hit;
		if (not Controller.GetHitResultUnderCursor(COLLISION_TRACE_LANDSCAPE, false, Hit))
		{
			return false;
		}
		OutPoint = Hit.ImpactPoint;
		return true;
	}

	void CountSourceBodies(const ASquadController& Source, PDMergeUI::FMergePreview& Preview)
	{
		const bool bGuest = FRTSNetRole::GetIsConnectedClient(Source);
		for (const ASquadUnit* Member : Source.GetSquadUnitsForNetRoster())
		{
			if (bGuest && (not IsValid(Member) || Member->IsHidden() || not FRTSLocalFog::Allows(Member)))
			{
				continue;
			}
			const UHealthComponent* Health = IsValid(Member) ? Member->FindComponentByClass<UHealthComponent>() : nullptr;
			if (not IsValid(Health) || Health->GetCurrentHealth() <= 0.f)
			{
				continue;
			}
			++Preview.Living;
			if (Health->GetCurrentHealth() < Health->GetMaxHealth() * Preview.Settings.MinHealthFraction)
			{
				++Preview.Wounded;
			}
		}
	}

	void AddQuotedSource(ASquadController& Source, const FPDMergeQuote& Quote, int32& RemainingBodies,
	                     PDMergeUI::FMergePreview& Preview)
	{
		CountSourceBodies(Source, Preview);
		if (Quote.Result != EPDMergeResult::Allowed)
		{
			Preview.BusyPacks += Quote.Result == EPDMergeResult::Busy ? 1 : 0;
			if (Preview.Sources.IsEmpty())
			{
				const bool bFullyClaimed = Quote.Capacity > 0 && Quote.Paid + Quote.Reserved >= Quote.Capacity;
				Preview.Result = Quote.Result == EPDMergeResult::NoRoom && bFullyClaimed
					? EPDMergeResult::Full : Quote.Result;
			}
			return;
		}
		FPDMergeOffer Share = PDMergeUI::TakePreviewShare(Quote.Offer, RemainingBodies);
		if (Share.Limit > 0)
		{
			Preview.Consumes += Share.Limit;
			Preview.Sources.Add({&Source, MoveTemp(Share)});
		}
	}

	PDMergeUI::FMergePreview BuildPreview(AActor* Host, const TArray<ASquadController*>& Sources)
	{
		PDMergeUI::FMergePreview Preview;
		Preview.Host = Host;
		if (not PDMerge::GetSettings(*Host, Preview.Settings) || not PDMerge::Read(*Host, Preview.State)
			|| Preview.Settings.Weight <= 0)
		{
			Preview.Result = PDMerge::Quote(*Sources[0], *Host).Result;
			return Preview;
		}
		int32 RemainingBodies = 0;
		bool bInitialized = false;
		int32 SourceSlots = Preview.Settings.MaxSources;
		for (ASquadController* Source : Sources)
		{
			const FPDMergeQuote Quote = PDMerge::Quote(*Source, *Host);
			if (not bInitialized && Quote.Result == EPDMergeResult::Allowed)
			{
				bInitialized = true;
				Preview.Reserved = Quote.Reserved;
				RemainingBodies = FMath::DivideAndRoundUp(
					FMath::Max(0, Quote.Capacity - Quote.Paid - Quote.Reserved), Preview.Settings.Weight);
			}
			const int32 Previous = Preview.Sources.Num();
			int32 ZeroBodies = 0;
			AddQuotedSource(*Source, Quote, SourceSlots > 0 ? RemainingBodies : ZeroBodies, Preview);
			SourceSlots -= Preview.Sources.Num() - Previous;
		}
		if (not Preview.Sources.IsEmpty())
		{
			Preview.Result = EPDMergeResult::Allowed;
		}
		return Preview;
	}

	FVector RingCenter(const AActor& Actor, float& OutRadius)
	{
		FVector Center;
		FVector Extent;
		Actor.GetActorBounds(true, Center, Extent);
		constexpr float RingMargin = 24.f;
		constexpr float RingLift = 8.f;
		OutRadius = FMath::Max(Extent.X, Extent.Y) + RingMargin;
		Center.Z -= Extent.Z - RingLift;
		return Center;
	}

	void AddArc(TArray<FPanelSegment>& Lines, const FVector& Center, const float Radius,
	            const float Start, const float End, const FLinearColor& Color, const int32 Segments,
	            const bool bDotted = false)
	{
		if (End <= Start || Radius <= 0.f)
		{
			return;
		}
		auto Point = [&Center, Radius](const float Angle)
		{
			return Center + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.f) * Radius;
		};
		for (int32 Index = 0; Index < Segments; ++Index)
		{
			const float First = FMath::Lerp(Start, End, static_cast<float>(Index) / Segments);
			const float Last = FMath::Lerp(Start, End, (Index + (bDotted ? 0.45f : 1.f)) / Segments);
			Lines.Add({Point(First), Point(Last), Color});
		}
	}

	void AddQuarterRing(TArray<FPanelSegment>& Lines, const FVector& Center, const float Radius,
	                    const float Fraction, const FLinearColor& Color, const bool bDotted,
	                    const float FromFraction = 0.f)
	{
		constexpr float Quarter = UE_PI / 2.f;
		constexpr float Cut = 0.06f;
		for (int32 Index = 0; Index < 4; ++Index)
		{
			const float Start = FMath::Max(Index * Quarter + Cut, FromFraction * 2.f * UE_PI);
			const float End = FMath::Min((Index + 1) * Quarter - Cut, Fraction * 2.f * UE_PI);
			AddArc(Lines, Center, Radius, Start, End, Color, 12, bDotted);
		}
	}

	void AddDottedLink(TArray<FPanelSegment>& Lines, const FVector& Start, const FVector& End,
	                   const FLinearColor& Color)
	{
		const int32 Dots = FMath::Clamp(FMath::CeilToInt(FVector::Dist2D(Start, End) / 55.f), 1, 48);
		for (int32 Index = 0; Index < Dots; ++Index)
		{
			Lines.Add({FMath::Lerp(Start, End, static_cast<float>(Index) / Dots),
				FMath::Lerp(Start, End, (Index + 0.45f) / Dots), Color, 1.5f});
		}
	}

	const ASquadUnit* LinkMember(const ASquadController& Source, const bool bGuest)
	{
		for (const ASquadUnit* Member : Source.GetSquadUnitsForNetRoster())
		{
			if (IsValid(Member) && not Member->IsActorBeingDestroyed()
				&& (not bGuest || (not Member->IsHidden() && FRTSLocalFog::Allows(Member))))
			{
				return Member;
			}
		}
		return nullptr;
	}

	FVector OrderOrigin(const ASquadController& Source)
	{
		const ASquadUnit* Member = LinkMember(Source, FRTSNetRole::GetIsConnectedClient(Source));
		return Member ? Member->GetActorLocation() : Source.GetActorLocation();
	}

	void DrawMergePreview(const PDMergeUI::FMergePreview& Preview, const double Now, TArray<FPanelSegment>& Lines)
	{
		const AActor* Host = Preview.Host.Get();
		if (not IsValid(Host))
		{
			return;
		}
		float Radius = 0.f;
		const FVector Center = RingCenter(*Host, Radius);
		const bool bAllowed = Preview.Result == EPDMergeResult::Allowed && Preview.Settings.Capacity > 0;
		if (not bAllowed)
		{
			AddQuarterRing(Lines, Center, Radius, 1.f, Refused, true);
			return;
		}
		const float Capacity = Preview.Settings.Capacity;
		AddQuarterRing(Lines, Center, Radius, 1.f, FLinearColor(0.35f, 0.32f, 0.27f), false);
		AddQuarterRing(Lines, Center, Radius, Preview.State.Paid / Capacity, Ivory, true);
		AddQuarterRing(Lines, Center, Radius, Preview.State.Ripe / Capacity, Ivory, false);
		const float ReservedEdge = (Preview.State.Paid + Preview.Reserved) / Capacity;
		AddQuarterRing(Lines, Center, Radius + 14.f, FMath::Min(1.f,
			ReservedEdge + Preview.Consumes * Preview.Settings.Weight / Capacity), Ivory, true, ReservedEdge);
		const double FeedDuration = Preview.State.FeedEndSeconds - Preview.State.FeedStartSeconds;
		if (FeedDuration > 0. && Now < Preview.State.FeedEndSeconds)
		{
			const float Contact = FMath::Clamp((Now - Preview.State.FeedStartSeconds) / FeedDuration, 0., 1.);
			AddArc(Lines, Center, Radius - 12.f, 0.f, Contact * 2.f * UE_PI, Ivory, 32);
		}
		for (const PDMergeUI::FSourcePreview& Source : Preview.Sources)
		{
			if (const ASquadController* Squad = Source.Source.Get())
			{
				AddDottedLink(Lines, OrderOrigin(*Squad), Center, Ivory.CopyWithNewOpacity(0.55f));
			}
		}
	}

	void DrawGiftPreview(const FPDMergeSettings& Settings, const FPDGiftCast& Cast,
	                     const EPDMergeResult Result, TArray<FPanelSegment>& Lines)
	{
		if (Cast.Shape == EPDGiftShape::None)
		{
			return;
		}
		const FLinearColor Color = Result == EPDMergeResult::Allowed ? Ivory : Refused;
		const FVector Direction = (Cast.Aim - Cast.Origin).GetSafeNormal2D();
		FVector AimCenter = Cast.Origin;
		AimCenter.Z = Cast.Aim.Z;
		AddArc(Lines, AimCenter, Settings.MinRangeCm, 0.f, 2.f * UE_PI, Color, 64, true);
		AddArc(Lines, AimCenter, Settings.RangeCm, 0.f, 2.f * UE_PI, Color, 64, true);
		if (Cast.Shape == EPDGiftShape::Fan)
		{
			const float HalfAngle = FMath::DegreesToRadians(Settings.FanHalfAngleDegrees);
			const float Yaw = FMath::Atan2(Direction.Y, Direction.X);
			AddArc(Lines, Cast.Origin, Settings.RangeCm, Yaw - HalfAngle, Yaw + HalfAngle, Color, 24);
			for (const float Angle : {Yaw - HalfAngle, Yaw + HalfAngle})
			{
				Lines.Add({Cast.Origin,
					Cast.Origin + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.f) * Settings.RangeCm, Color});
			}
			return;
		}
		const FVector Across = FVector::CrossProduct(FVector::UpVector, Direction) * (Settings.WireLengthCm * 0.5f);
		const FVector Width = Direction * (Settings.WireWidthCm * 0.5f);
		Lines.Add({Cast.Aim - Across + Width, Cast.Aim + Across + Width, Color});
		Lines.Add({Cast.Aim - Across - Width, Cast.Aim + Across - Width, Color});
		Lines.Add({Cast.Aim - Across - Width, Cast.Aim - Across + Width, Color});
		Lines.Add({Cast.Aim + Across - Width, Cast.Aim + Across + Width, Color});
	}
}

namespace
{
	const UCommandData* CopyLocalOrders(ASquadController* Source, TArray<FQueueCommand>& OutOrders)
	{
		OutOrders.Reset();
		if (not IsValid(Source) || not Source->HasAuthority() || FRTSNetRole::GetIsConnectedClient(*Source))
		{
			return nullptr;
		}
		ICommands& Commands = *Source;
		const UCommandData* Data = Commands.GetIsValidCommandData();
		if (IsValid(Data))
		{
			Data->CopyPDMergeOrders(OutOrders);
			return Data;
		}
		return nullptr;
	}

	const FPanelOrder* FindTrackedOffer(const TArray<FPanelOrder>& Orders, const FQueueCommand& Entry)
	{
		return Orders.FindByPredicate([&Entry](const FPanelOrder& Order)
		{
			return Order.OfferId == Entry.CustomType && Order.Host == Entry.TargetActor;
		});
	}
}

/** @brief Owns local consent, queue feedback and deferred selection for one controller. */
struct FPDMergePanelState
{
	static FPDMergePanelState& GetOrCreate(ACPPController& Controller);
	static bool HasMultipleSelections(const ACPPController& Controller);
	static void RequestRefresh(AActor& Unit);
	static void RecordRetirement(ASquadController& Source, AActor& Host, ASquadUnit& Member);
	static void RecordGuestRetirement(UWorld& World, uint32 Connection, uint32 Request,
	                                  const FRTSOrderAddress& Source, const FRTSOrderAddress& Host);

	static bool Arm(ACPPController& Controller, EAbilityID Ability, int32 Subtype);
	void Click(ACPPController& Controller, const FHitResult* Hit);
	void ClearTargeting();
	void MarkSelectionInput() { ++M_SelectionRevision; }
	void Tick(ACPPController& Controller, const FHitResult* Hit);
	bool HasWork(const ACPPController& Controller) const;
	void Detach();

private:
	void RefreshSelection(const ACPPController& Controller);
	void ApplyRetirements(ACPPController& Controller);
	static void SelectHost(ACPPController& Controller, AActor& Host);
	void SubmitOffers(ACPPController& Controller, const PDMergeUI::FMergePreview& Preview, const FVector& Point);
	void SubmitGift(ACPPController& Controller, AActor& Primary);
	void Submit(ACPPController& Controller, FRTSPlayerCommand& Command, const FVector& FeedbackPoint);
	void OnReceipt(UWorld& World, const FRTSOrderIntent& Intent, const FRTSOrderReceipt& Receipt);
	void TrackGuestOrder(ACPPController& Controller, const FPanelOrder& Order, uint32 Request);
	void OnGuestReceipt(ACPPController& Controller, const FRTSOrderIntent& Intent, const FRTSOrderReceipt& Receipt);
	void ApplyGuestRetirements(ACPPController& Controller);
	bool AwaitsGuestRemoval(const ACPPController& Controller, const TWeakObjectPtr<AActor>& Source) const;
	void RecordAcceptedOrder(FPanelOrder Order, TConstArrayView<FQueueCommand> Before);
	void Draw(AHUD* HUD, UCanvas* Canvas);
	void DrawSelectedOrders(const ACPPController& Controller, double Now);
	bool DrawGuestOrders(const ACPPController& Controller, double Now);
	void UpdateCursor(ACPPController& Controller, const FHitResult* Hit, double Now);
	void UpdateGiftCursor(ACPPController& Controller, AActor& Primary);
	void SetCursorMark(ACPPController& Controller, bool bBarred);
	void RecordSelectedRetirement(ASquadController& Source, AActor& Host, ASquadUnit& Member);

	TWeakObjectPtr<ACPPController> M_Controller;
	TWeakObjectPtr<AActor> M_ArmedPrimary;
	uint64 M_ArmedRevision = 0;
	uint64 M_SelectionRevision = 0;
	int32 M_GiftSubtype = INDEX_NONE;
	EPDGiftShape M_CursorShape = EPDGiftShape::None;
	bool bM_BarredCursor = false;
	bool bM_RefreshRequested = false;
	bool bM_GuestLine = false;
	PDMergeUI::FMergePreview M_Preview;
	TArray<TWeakObjectPtr<AActor>> M_Selection;
	TMap<uint32, FPanelPending> M_Pending;
	TMap<uint32, FPanelGuestOrder> M_GuestOrders;
	TMap<TWeakObjectPtr<AActor>, TArray<FPanelOrder>> M_SelectedOrders;
	TArray<FPanelRetirement> M_Retirements;
	TArray<FPanelSegment> M_Lines;
	FString M_CursorText;
	FLinearColor M_CursorColor = Ivory;
	FDelegateHandle M_DrawHandle;
	FDelegateHandle M_ReceiptHandle;
};

FPDMergePanelState& FPDMergePanelState::GetOrCreate(ACPPController& Controller)
{
	TSharedPtr<FPDMergePanelState>& Panel = Controller.M_PDMergePanel;
	if (not Panel)
	{
		Panel = MakeShared<FPDMergePanelState>();
		Panel->M_Controller = &Controller;
		Panel->M_DrawHandle = AHUD::OnHUDPostRender.AddSP(Panel.ToSharedRef(), &FPDMergePanelState::Draw);
		Panel->M_ReceiptHandle = FRTSOrderFeedback::Notice.AddSP(Panel.ToSharedRef(), &FPDMergePanelState::OnReceipt);
	}
	return *Panel;
}

void FPDMergePanelState::Detach()
{
	FRTSOrderFeedback::Notice.Remove(M_ReceiptHandle);
	AHUD::OnHUDPostRender.Remove(M_DrawHandle);
	M_Controller.Reset();
}

bool FPDMergePanelState::HasMultipleSelections(const ACPPController& Controller)
{
	return Controller.TSelectedSquadControllers.Num() + Controller.TSelectedPawnMasters.Num()
		+ Controller.TSelectedActorsMasters.Num() > 1;
}

bool FPDMergePanelState::Arm(ACPPController& Controller, const EAbilityID Ability, const int32 Subtype)
{
	AActor* Primary = Controller.GetPrimarySelectedUnit();
	if (not IsLocalPanel(Controller) || not HasGuestActor(Controller, Primary)
		|| not PDMergeUI::HasCard(*Primary, Ability, Subtype))
	{
		RTSFunctionLibrary::DisplayNotification(PDMergeUI::Refusal(EPDMergeResult::Unavailable));
		return false;
	}
	if (Ability == EAbilityID::IdPDMerge && (not Controller.GetIsSquadsOnlySelection()
		|| Controller.TSelectedSquadControllers.ContainsByPredicate([&Controller](ASquadController* Source)
		{
			return not IsEligibleSource(Controller, Source);
		})))
	{
		RTSFunctionLibrary::DisplayNotification(TEXT("Requires eligible Crawler packs"));
		return false;
	}
	FPDMergeSettings Settings;
	if (Ability == EAbilityID::IdPDGift)
	{
		const EPDMergeResult Spend = Subtype == PDMergeUI::GiftSubtype && PDMerge::GetSettings(*Primary, Settings)
			? PDMerge::CanSpend(*Primary) : EPDMergeResult::Unavailable;
		if (Spend != EPDMergeResult::Allowed)
		{
			RTSFunctionLibrary::DisplayNotification(PDMergeUI::Refusal(Spend));
			return false;
		}
	}
	FPDMergePanelState& State = GetOrCreate(Controller);
	State.RefreshSelection(Controller);
	State.M_ArmedPrimary = Primary;
	State.M_ArmedRevision = State.M_SelectionRevision;
	State.M_GiftSubtype = Subtype;
	State.M_CursorShape = Settings.Shape;
	State.bM_BarredCursor = false;
	State.M_Preview = {};
	return true;
}

void FPDMergePanelState::ClearTargeting()
{
	M_ArmedPrimary.Reset();
	M_Preview = {};
	M_CursorText.Reset();
	M_Lines.Reset();
}

void FPDMergePanelState::RefreshSelection(const ACPPController& Controller)
{
	TArray<TWeakObjectPtr<AActor>> Current;
	const auto AddValid = [&Current](const auto& Array)
	{
		for (AActor* Actor : Array)
		{
			if (RTSFunctionLibrary::RTSIsValid(Actor))
			{
				Current.Add(Actor);
			}
		}
	};
	AddValid(Controller.TSelectedSquadControllers);
	AddValid(Controller.TSelectedPawnMasters);
	AddValid(Controller.TSelectedActorsMasters);
	const bool bAdded = Current.ContainsByPredicate([this](const TWeakObjectPtr<AActor>& Unit)
	{
		return not M_Selection.Contains(Unit);
	});
	const bool bOtherRemoval = M_Selection.ContainsByPredicate([&](const TWeakObjectPtr<AActor>& Unit)
	{
		return not Current.Contains(Unit) && not AwaitsGuestRemoval(Controller, Unit)
			&& not M_Retirements.ContainsByPredicate([&Unit](const FPanelRetirement& R)
		{
			return Unit.HasSameIndexAndSerialNumber(R.Source);
		});
	});
	if (bAdded || bOtherRemoval)
	{
		MarkSelectionInput();
	}
	M_Selection = MoveTemp(Current);
}

void FPDMergePanelState::Click(ACPPController& Controller, const FHitResult* Hit)
{
	RefreshSelection(Controller);
	AActor* Primary = Controller.GetPrimarySelectedUnit();
	if (M_ArmedPrimary.Get() != Primary || not PDMergeUI::IsSelectionCurrent(M_ArmedRevision, M_SelectionRevision)
		|| not HasGuestActor(Controller, Primary))
	{
		RTSFunctionLibrary::DisplayNotification(TEXT("Selection changed"));
		return;
	}
	if (Controller.M_ActiveAbility == EAbilityID::IdPDGift)
	{
		SubmitGift(Controller, *Primary);
		return;
	}
	AActor* Host = Hit ? Hit->GetActor() : nullptr;
	Controller.ChangeClickedActorIfIsChildActor(Host);
	Controller.ChangeClickedActorIfHasSelectionProxy(Host);
	const PDMergeUI::FMergePreview Preview = M_Preview;
	if (not CanSeeAndControl(Controller, Host) || Preview.Host.Get() != Host || Controller.GetIsActorInSelection(Host)
		|| Preview.Result != EPDMergeResult::Allowed)
	{
		const bool bQuotedRefusal = Preview.Host.Get() == Host && Preview.Result != EPDMergeResult::Allowed;
		RTSFunctionLibrary::DisplayNotification(PDMergeUI::Refusal(bQuotedRefusal ? Preview.Result : EPDMergeResult::Unavailable));
		return;
	}
	SubmitOffers(Controller, Preview, Hit->ImpactPoint);
}

void FPDMergePanelState::SubmitGift(ACPPController& Controller, AActor& Primary)
{
	FVector Point;
	FPDGiftCast Cast;
	const EPDMergeResult Aim = ReadGiftPoint(Controller, Point) ? PDMerge::Aim(Primary, Point, Cast)
		: EPDMergeResult::InvalidGround;
	const EPDMergeResult Spend = PDMerge::CanSpend(Primary);
	const EPDMergeResult Refusal = Spend == EPDMergeResult::Allowed ? Aim : Spend;
	FRTSPlayerCommand Command;
	if (Refusal != EPDMergeResult::Allowed || not PDMergeUI::HasCard(Primary, EAbilityID::IdPDGift, M_GiftSubtype)
		|| not PDMergeUI::MakeGiftCommand(&Primary, Point, M_GiftSubtype, Command))
	{
		RTSFunctionLibrary::DisplayNotification(PDMergeUI::Refusal(Refusal == EPDMergeResult::Allowed
			? EPDMergeResult::Unavailable : Refusal));
		return;
	}
	Submit(Controller, Command, Point);
}

void FPDMergePanelState::SubmitOffers(ACPPController& Controller, const PDMergeUI::FMergePreview& Preview,
                                      const FVector& Point)
{
	bool bShiftHeld = Controller.bIsHoldingShift;
#if RTS_WITH_MAP_TESTS
	(void)UPDMergePair::TryReadShift(Controller, bShiftHeld);
#endif
	const bool bResetQueue = not bShiftHeld;
	const uint64 IssuedRevision = M_SelectionRevision;
	for (const PDMergeUI::FSourcePreview& Entry : Preview.Sources)
	{
		ASquadController* Source = Entry.Source.Get();
		AActor* Host = Preview.Host.Get();
		if (M_Controller.Get() != &Controller || not PDMergeUI::IsSelectionCurrent(IssuedRevision, M_SelectionRevision)
			|| not IsEligibleSource(Controller, Source) || not Controller.GetIsActorInSelection(Source)
			|| not CanSeeAndControl(Controller, Host))
		{
			continue;
		}
		const FPDMergeQuote Now = PDMerge::Quote(*Source, *Host);
		if (Now.Result != EPDMergeResult::Allowed)
		{
			RTSFunctionLibrary::DisplayNotification(PDMergeUI::Refusal(Now.Result));
			continue;
		}
		FRTSPlayerCommand Command;
		if (PDMergeUI::MakeMergeCommand(Source, Host, Entry.Offer, bResetQueue, Command))
		{
			Submit(Controller, Command, Point);
		}
	}
}

void FPDMergePanelState::Submit(ACPPController& Controller, FRTSPlayerCommand& Command,
                                const FVector& FeedbackPoint)
{
	if (Command.Units.Num() != 1)
	{
		return;
	}
	const FPanelOrder Order{Command.UnitOrderKind, Command.Units[0].Unit.Actor, Command.Target.Actor,
		FeedbackPoint, M_SelectionRevision};
	const bool bGuest = FRTSNetRole::GetIsConnectedClient(Controller);
	TArray<FQueueCommand> Before;
	if (not bGuest && Order.Kind == ERTSUnitOrderKind::PDMerge)
	{
		CopyLocalOrders(Cast<ASquadController>(Order.Source.Get()), Before);
	}
	FRTSPlayerCommandResult Result;
	FRTSPlayerCommandRouter::Submit(Controller, Command, Result);
#if RTS_WITH_MAP_TESTS
	if (PDMergePlayerInputTest::IsRequested())
	{
		PDMergePlayerInputTest::ObserveSubmit(Controller, Command, Result);
	}
#endif
	if (M_Controller.Get() != &Controller)
	{
		return;
	}
	if (bGuest)
	{
		TrackGuestOrder(Controller, Order, Result.PendingId);
		return;
	}
	if (Result.NumAccepted)
	{
		RecordAcceptedOrder(Order, Before);
		if (Order.Kind == ERTSUnitOrderKind::PDMerge && IsValid(Controller.M_CommandTypeDecoder)
			&& PDMergeUI::IsSelectionCurrent(Order.SelectionRevision, M_SelectionRevision)
			&& CanSeeAndControl(Controller, Order.Host.Get()))
		{
			Controller.M_CommandTypeDecoder->PlayPDMergeOrderAccepted(FeedbackPoint);
		}
		return;
	}
	if (Result.PendingId)
	{
		M_Pending.Add(Result.PendingId, {Order, MoveTemp(Before)});
		return;
	}
	const ECommandQueueError Error = Result.PerUnit.IsEmpty()
		? ECommandQueueError::AbilityNotAllowed : Result.PerUnit[0];
	RTSFunctionLibrary::DisplayNotification(PDMergeUI::QueueRefusal(Error));
}

void FPDMergePanelState::RecordAcceptedOrder(FPanelOrder Order, const TConstArrayView<FQueueCommand> Before)
{
	if (Order.Kind != ERTSUnitOrderKind::PDMerge)
	{
		return;
	}
	TArray<FQueueCommand> After;
	CopyLocalOrders(Cast<ASquadController>(Order.Source.Get()), After);
	if (const auto* Tracked = M_SelectedOrders.Find(Order.Source))
	{
		After.RemoveAll([Tracked](const FQueueCommand& Entry) { return FindTrackedOffer(*Tracked, Entry) != nullptr; });
	}
	Order.OfferId = PDMergeUI::FindAcceptedOffer(Before, After, Order.Host);
	if (Order.OfferId != 0)
	{
		M_SelectedOrders.FindOrAdd(Order.Source).Add(Order);
	}
}

void FPDMergePanelState::OnReceipt(UWorld& World, const FRTSOrderIntent& Intent, const FRTSOrderReceipt& Receipt)
{
	ACPPController* Controller = M_Controller.Get();
	if (not IsValid(Controller) || &World != Controller->GetWorld() || not Receipt.Id
		|| (not Receipt.Tick && not Receipt.Accepted && Receipt.Reason == ERTSOrderReason::None && Receipt.Errors.IsEmpty()))
	{
		return;
	}
	if (FRTSNetRole::GetIsConnectedClient(*Controller))
	{
		OnGuestReceipt(*Controller, Intent, Receipt);
		return;
	}
	const FPanelPending* Pending = M_Pending.Find(Receipt.Id);
	if (not Pending || Pending->Order.Kind != Intent.Kind)
	{
		return;
	}
	const FPanelPending Accepted = *Pending;
	const FPanelOrder& Order = Accepted.Order;
	M_Pending.Remove(Receipt.Id);
	RefreshSelection(*Controller);
	if (not PDMergeUI::IsSelectionCurrent(Order.SelectionRevision, M_SelectionRevision))
	{
		return;
	}
	if (not Receipt.Accepted)
	{
		RTSFunctionLibrary::DisplayNotification(Receipt.Errors.IsEmpty() ? TEXT("Order refused")
			: PDMergeUI::QueueRefusal(static_cast<ECommandQueueError>(Receipt.Errors[0])));
		return;
	}
	RecordAcceptedOrder(Order, Accepted.Before);
	if (Order.Kind == ERTSUnitOrderKind::PDMerge && CanSeeAndControl(*Controller, Order.Host.Get())
		&& IsValid(Controller->M_CommandTypeDecoder))
	{
		Controller->M_CommandTypeDecoder->PlayPDMergeOrderAccepted(Order.FeedbackPoint);
	}
}

void FPDMergePanelState::TrackGuestOrder(ACPPController& Controller, const FPanelOrder& Order, const uint32 Request)
{
	const auto* Match = GuestMatch(Controller);
	const auto* Pending = Match && Request ? Match->Orders->Pending.Find(Request) : nullptr;
	const auto* Channel = Match ? Match->Channel.Get() : nullptr;
	if (not Channel || not Pending || Pending->Issuer.Get() != &Controller || Pending->Intent.Kind != Order.Kind
		|| Pending->Intent.Sources.Num() != 1)
	{
		return;
	}
	const AActor* Source = Order.Source.Get();
	const auto& Key = Pending->Intent.Sources[0];
	const auto& Resolver = Match->Orders->Resolver;
	const auto* Binding = FindExactGuestBinding(Resolver, *Channel, Key, Source);
	if (not Binding || not HasGuestActor(Controller, Source))
	{
		return;
	}
	const bool bMerge = Order.Kind == ERTSUnitOrderKind::PDMerge;
	const auto& Offer = Pending->Intent.PDMergeOffer;
	if (bMerge && not Offer)
	{
		return;
	}
	const int32 Owner = bMerge ? ResolveGuestMergeSourceOwner(*Channel, Key, Source, Binding->Owner, Offer->SquadId)
		: FRTSPlayers::GetOwningPlayerOfActor(Source);
	if (not FRTSPlayers::IsValidPlayer(Owner))
	{
		return;
	}
	FPanelGuestOrder Tracked{Order, Pending->Intent, Match->Orders, Match->Slots.Generation, Owner,
		Channel->GetClientSquads().GetMergeAnchorGeneration()};
	if (GuestOrderCurrent(Controller, Tracked, M_SelectionRevision) != PDMergeUI::EGuestSourcePresence::Bound)
	{
		return;
	}
	if (M_GuestOrders.Num() >= RTSOrders::MaxPending * 2)
	{
		// Keep the receipt cache bounded even if selected units receive many cancelled Shift orders.
		uint32 Oldest = Request;
		for (const auto& Pair : M_GuestOrders)
		{
			Oldest = FMath::Min(Oldest, Pair.Key);
		}
		M_GuestOrders.Remove(Oldest);
	}
	M_GuestOrders.Add(Request, MoveTemp(Tracked));
}

void FPDMergePanelState::OnGuestReceipt(ACPPController& Controller, const FRTSOrderIntent& Intent,
	                                      const FRTSOrderReceipt& Receipt)
{
	FPanelGuestOrder* Tracked = M_GuestOrders.Find(Receipt.Id);
	if (not Tracked || Tracked->Retirement.HasAccepted() || not PDMergeUI::IsGuestReceiptFor(Receipt.Id, Tracked->Intent, Intent, Receipt))
	{
		return;
	}
	RefreshSelection(Controller);
	const auto Presence = GuestOrderCurrent(Controller, *Tracked, M_SelectionRevision);
	if (Tracked->Order.Kind != ERTSUnitOrderKind::PDMerge
		|| not Tracked->Retirement.ObserveSource(Presence, FPlatformTime::Seconds()) || not Tracked->Retirement.AcceptReceipt(Receipt))
	{
		// The normal order session already displayed the rejection or acknowledged the Gift.
		M_GuestOrders.Remove(Receipt.Id);
		return;
	}
	const FPanelOrder Order = Tracked->Order;
	if (Intent.Flags & RTSPlayerCommandFlags::ResetQueue)
	{
		for (auto It = M_GuestOrders.CreateIterator(); It; ++It)
		{
			if (It.Key() < Receipt.Id && It.Value().Order.Source.HasSameIndexAndSerialNumber(Order.Source))
			{
				It.RemoveCurrent();
			}
		}
	}
	if (Presence == PDMergeUI::EGuestSourcePresence::Bound && IsValid(Controller.M_CommandTypeDecoder))
	{
		Controller.M_CommandTypeDecoder->PlayPDMergeOrderAccepted(Order.FeedbackPoint);
	}
}

bool FPDMergePanelState::AwaitsGuestRemoval(const ACPPController& Controller, const TWeakObjectPtr<AActor>& Source) const
{
	if (Source.IsValid() || M_GuestOrders.IsEmpty())
	{
		return false;
	}
	for (const auto& Pair : M_GuestOrders)
	{
		const auto& Order = Pair.Value;
		if (Order.Order.Source.HasSameIndexAndSerialNumber(Source)
			&& Order.Retirement.IsCurrent(GuestOrderCurrent(Controller, Order, M_SelectionRevision), FPlatformTime::Seconds()))
		{
			return true;
		}
	}
	return false;
}

void FPDMergePanelState::ApplyGuestRetirements(ACPPController& Controller)
{
	const double Now = FPlatformTime::Seconds();
	AActor* Select = nullptr;
	for (auto It = M_GuestOrders.CreateIterator(); It; ++It)
	{
		auto& Tracked = It.Value();
		const auto Presence = GuestOrderCurrent(Controller, Tracked, M_SelectionRevision);
		if (not Tracked.Retirement.ObserveSource(Presence, Now))
		{
			It.RemoveCurrent();
			continue;
		}
		const TSharedPtr<FRTSOrderSession> Session = Tracked.Session.Pin();
		if (not Tracked.Retirement.HasAccepted() && (not Session || not Session->Pending.Contains(It.Key())))
		{
			It.RemoveCurrent();
			continue;
		}
		if (not FRTSStartGate::CoopBlocked(Controller.GetWorld()) && Tracked.Retirement.CanTransfer(Presence, Now,
			Tracked.Order.SelectionRevision, M_SelectionRevision, M_Selection.Num(), true))
		{
			Select = Tracked.Order.Host.Get();
			It.RemoveCurrent();
			break;
		}
	}
	if (IsValid(Select))
	{
		SelectHost(Controller, *Select);
	}
}

void FPDMergePanelState::RecordGuestRetirement(UWorld& World, const uint32 Connection, const uint32 Request,
	                                             const FRTSOrderAddress& Source, const FRTSOrderAddress& Host)
{
	for (FConstPlayerControllerIterator It = World.GetPlayerControllerIterator(); It; ++It)
	{
		ACPPController* Controller = Cast<ACPPController>(It->Get());
		const TSharedPtr<FPDMergePanelState> Panel = IsValid(Controller) && IsLocalPanel(*Controller)
			? Controller->M_PDMergePanel : TSharedPtr<FPDMergePanelState>();
		FPanelGuestOrder* Tracked = Panel ? Panel->M_GuestOrders.Find(Request) : nullptr;
		if (not Tracked || Tracked->Connection != Connection || not PDMergeUI::IsGuestRetirementFor(Tracked->Intent, Source, Host))
		{
			continue;
		}
		const double Now = FPlatformTime::Seconds();
		const auto Presence = GuestOrderCurrent(*Controller, *Tracked, Panel->M_SelectionRevision);
		if (Tracked->Retirement.ObserveSource(Presence, Now))
		{
			Tracked->Retirement.NoteFinalPayment(Now);
			continue;
		}
		Panel->M_GuestOrders.Remove(Request);
	}
}

bool FPDMergePanelState::DrawGuestOrders(const ACPPController& Controller, const double Now)
{
	if (not GuestMatch(Controller))
	{
		return false;
	}
	bool bDrew = false;
	for (const ASquadController* Source : Controller.TSelectedSquadControllers)
	{
		// Only the freshly bound source projection can draw a line. Receipt and grace state are independent.
		FPDMergeSourceSnapshot State;
		if (not CanSeeAndControl(Controller, Source) || Source->IsHidden() || not PDMerge::ReadSource(*Source, State)
			|| State.Phase == EPDMergePhase::None || not HasGuestActor(Controller, State.Host.Get()))
		{
			continue;
		}
		const ASquadUnit* Origin = LinkMember(*Source, true);
		if (not Origin)
		{
			continue;
		}
		float Radius = 0.f;
		const FVector Center = RingCenter(*State.Host.Get(), Radius);
		const FVector Start = Origin->GetActorLocation();
		const ASquadUnit* Member = State.FeedingMember.Get();
		const FVector Side = IsValid(Member) && not Member->IsHidden() && FRTSLocalFog::Allows(Member)
			? Member->GetActorLocation() : Start;
		const FVector End = Center + (Side - Center).GetSafeNormal2D() * Radius;
		const float Opacity = State.Phase == EPDMergePhase::Waiting ? 0.35f : 0.72f + 0.22f * FMath::Sin(Now * 5.f);
		AddDottedLink(M_Lines, Start, End, Ivory.CopyWithNewOpacity(Opacity));
		bDrew = true;
	}
	return bDrew;
}

void FPDMergePanelState::DrawSelectedOrders(const ACPPController& Controller, const double Now)
{
	TArray<FQueueCommand> LiveOrders;
	for (auto It = M_SelectedOrders.CreateIterator(); It; ++It)
	{
		ASquadController* Source = Cast<ASquadController>(It.Key().Get());
		const UCommandData* Data = CopyLocalOrders(Source, LiveOrders);
		It.Value().RemoveAll([&LiveOrders](const FPanelOrder& Order)
		{
			return not PDMergeUI::HasLiveOffer(LiveOrders, Order.OfferId, Order.Host);
		});
		if (It.Value().IsEmpty())
		{
			It.RemoveCurrent();
			continue;
		}
		if (not Data || LiveOrders.IsEmpty() || not M_Selection.Contains(It.Key())
			|| not FindTrackedOffer(It.Value(), LiveOrders[0]))
		{
			continue;
		}
		const AActor* Host = LiveOrders[0].TargetActor.Get();
		if (not CanSeeAndControl(Controller, Source) || not CanSeeAndControl(Controller, Host))
		{
			continue;
		}
		const bool bActive = Data->GetCurrentActiveCommand() == EAbilityID::IdPDMerge
			&& not Data->GetIsActiveCommandWaitingForHoldRelease();
		float Radius = 0.f;
		const FVector Center = RingCenter(*Host, Radius);
		const FVector Start = OrderOrigin(*Source);
		FPDMergeSnapshot Snapshot;
		const ASquadUnit* Feeding = bActive && PDMerge::Read(*Host, Snapshot) ? Snapshot.FeedingMember.Get() : nullptr;
		const FVector Side = IsValid(Feeding) && Source->GetSquadUnitsForNetRoster().Contains(Feeding)
			? Feeding->GetActorLocation() : Start;
		const FVector End = Center + (Side - Center).GetSafeNormal2D() * Radius;
		const float Opacity = bActive ? 0.72f + 0.22f * FMath::Sin(Now * 5.f) : 0.35f;
		AddDottedLink(M_Lines, Start, End, Ivory.CopyWithNewOpacity(Opacity));
	}
}

bool FPDMergePanelState::HasWork(const ACPPController& Controller) const
{
	return (Controller.bM_IsActionButtonActive && PDMergeUI::IsPanelAbility(Controller.M_ActiveAbility))
		|| not M_SelectedOrders.IsEmpty() || not M_Pending.IsEmpty() || not M_Retirements.IsEmpty()
		|| not M_GuestOrders.IsEmpty() || bM_GuestLine
		|| bM_RefreshRequested || not M_Lines.IsEmpty() || not M_CursorText.IsEmpty();
}

void FPDMergePanelState::Tick(ACPPController& Controller, const FHitResult* Hit)
{
	const bool bTargeting = Controller.bM_IsActionButtonActive && PDMergeUI::IsPanelAbility(Controller.M_ActiveAbility);
	bM_RefreshRequested = false;
	RefreshSelection(Controller);
	ApplyRetirements(Controller);
	if (not M_GuestOrders.IsEmpty())
	{
		ApplyGuestRetirements(Controller);
	}
	for (auto It = M_Pending.CreateIterator(); It; ++It)
	{
		const FPanelOrder& Order = It.Value().Order;
		if (Order.SelectionRevision != M_SelectionRevision || not Order.Source.IsValid()
			|| (Order.Kind == ERTSUnitOrderKind::PDMerge && not Order.Host.IsValid()))
		{
			It.RemoveCurrent();
		}
	}
	M_Lines.Reset();
	M_CursorText.Reset();
	bM_GuestLine = false;
	const UWorld* World = Controller.GetWorld();
	if (not World || not IsLocalPanel(Controller) || Controller.IsInspectingAlly()
		|| Controller.bM_IsInTechTree || Controller.bM_IsInFullMapView || Controller.bM_IsCinematicTakeOverActive)
	{
		M_Preview = {};
		return;
	}
	const double Now = World->GetTimeSeconds();
	const bool bGuest = FRTSNetRole::GetIsConnectedClient(Controller);
	if (bGuest)
	{
		bM_GuestLine = DrawGuestOrders(Controller, Now);
	}
	else
	{
		DrawSelectedOrders(Controller, Now);
	}
	if (bTargeting)
	{
		UpdateCursor(Controller, Hit, Now);
	}
	else if (not M_Pending.IsEmpty()
		|| Algo::AnyOf(M_GuestOrders, [](const auto& Pair) { return not Pair.Value.Retirement.HasAccepted(); }))
	{
		M_CursorColor = Ivory;
		M_CursorText = TEXT("◷  Pending");
	}
}

void FPDMergePanelState::Draw(AHUD* HUD, UCanvas* Canvas)
{
	const ACPPController* Controller = M_Controller.Get();
	if (not IsValid(Controller) || Controller->bM_IsMainMenuController || Controller->IsInspectingAlly()
		|| not IsValid(HUD) || HUD != Controller->GetHUD() || not HUD->bShowHUD || not IsValid(Canvas))
	{
		return;
	}
	if (FRTSStartGate::Matches && (FRTSStartGate::CoopBlocked(Controller->GetWorld()) || not IsLocalPanel(*Controller)))
	{
		return;
	}
	for (const FPanelSegment& Segment : M_Lines)
	{
		FVector2D Start;
		FVector2D End;
		if (Controller->ProjectWorldLocationToScreen(Segment.Start, Start)
			&& Controller->ProjectWorldLocationToScreen(Segment.End, End))
		{
			Canvas->K2_DrawLine(Start, End, Segment.Thickness, Segment.Color);
		}
	}
	FVector2D Mouse;
	if (M_CursorText.IsEmpty() || not IsValid(GEngine) || not Controller->GetMousePosition(Mouse.X, Mouse.Y))
	{
		return;
	}
	const FVector2D Position(
		FMath::Clamp(Mouse.X + 26., 8., FMath::Max(8., Canvas->SizeX - 330.)),
		FMath::Clamp(Mouse.Y + 24., 8., FMath::Max(8., Canvas->SizeY - 65.)));
	Canvas->K2_DrawText(GEngine->GetSmallFont(), M_CursorText, Position, FVector2D::UnitVector,
		M_CursorColor, 0.f, FLinearColor::Black, FVector2D::UnitVector);
}

void FPDMergePanelState::SetCursorMark(ACPPController& Controller, const bool bBarred)
{
	if (bM_BarredCursor == bBarred || not Controller.GetIsValidActionCursorIndicator())
	{
		return;
	}
	bM_BarredCursor = bBarred;
	const PDMergeUI::EIconMark Mark = bBarred ? PDMergeUI::EIconMark::Barred : PDMergeUI::EIconMark::Ordinary;
	UTexture2D* Icon = PDMergeUI::CardIcon(Controller.M_ActiveAbility, M_CursorShape, Mark);
	Controller.M_ActionCursorIndicator->SetArmedAction(Icon, Controller.M_ActiveAbility, M_GiftSubtype);
}

void FPDMergePanelState::UpdateCursor(ACPPController& Controller, const FHitResult* Hit, const double Now)
{
	M_Preview = {};
	AActor* Primary = Controller.GetPrimarySelectedUnit();
	if (M_ArmedRevision != M_SelectionRevision || Primary != M_ArmedPrimary.Get() || not HasGuestActor(Controller, Primary))
	{
		Controller.DeactivateActionButton();
		return;
	}
	if (Controller.M_ActiveAbility == EAbilityID::IdPDGift)
	{
		UpdateGiftCursor(Controller, *Primary);
		return;
	}
	AActor* Host = Hit ? Hit->GetActor() : nullptr;
	Controller.ChangeClickedActorIfIsChildActor(Host);
	Controller.ChangeClickedActorIfHasSelectionProxy(Host);
	if (not IsValid(Host) || not FRTSLocalFog::Allows(Host))
	{
		SetCursorMark(Controller, true);
		return;
	}
	M_Preview.Host = Host;
	M_Preview.Result = EPDMergeResult::WrongOwner;
	if (CanSeeAndControl(Controller, Host))
	{
		TArray<ASquadController*> Sources = Controller.TSelectedSquadControllers;
		M_Preview.Result = EPDMergeResult::WrongPair;
		const bool bValidSources = Controller.GetIsSquadsOnlySelection() && not Controller.GetIsActorInSelection(Host)
			&& not Sources.ContainsByPredicate([&Controller](ASquadController* Source) { return not IsEligibleSource(Controller, Source); });
		if (bValidSources)
		{
			Sources.Sort([](const ASquadController& First, const ASquadController& Second)
			{
				return First.GetUniqueID() < Second.GetUniqueID();
			});
			M_Preview = BuildPreview(Host, Sources);
		}
	}
	DrawMergePreview(M_Preview, Now, M_Lines);
#if RTS_WITH_MAP_TESTS
	if (PDMergePlayerInputTest::IsRequested())
	{
		PDMergePlayerInputTest::ObserveMergePreview(Controller, M_Preview);
	}
#endif
	const bool bAllowed = M_Preview.Result == EPDMergeResult::Allowed;
	SetCursorMark(Controller, not bAllowed);
	M_CursorColor = bAllowed ? Ivory : Refused;
	M_CursorText = bAllowed ? PDMergeUI::PreviewText(M_Preview) : TEXT("×  ") + PDMergeUI::PreviewText(M_Preview);
}

void FPDMergePanelState::UpdateGiftCursor(ACPPController& Controller, AActor& Primary)
{
	FVector Point;
	FPDMergeSettings Settings;
	FPDGiftCast Cast;
	const bool bGround = ReadGiftPoint(Controller, Point);
	const bool bSettings = PDMerge::GetSettings(Primary, Settings);
	EPDMergeResult Result = bGround && bSettings ? PDMerge::Aim(Primary, Point, Cast) : EPDMergeResult::InvalidGround;
	const EPDMergeResult Spend = PDMerge::CanSpend(Primary);
	if (Spend != EPDMergeResult::Allowed)
	{
		Result = Spend;
	}
	DrawGiftPreview(Settings, Cast, Result, M_Lines);
#if RTS_WITH_MAP_TESTS
	if (PDMergePlayerInputTest::IsRequested())
	{
		PDMergePlayerInputTest::ObserveGiftPreview(Controller, bGround ? &Point : nullptr, Result);
	}
#endif
	const bool bAllowed = Result == EPDMergeResult::Allowed;
	SetCursorMark(Controller, not bAllowed);
	M_CursorColor = bAllowed ? Ivory : Refused;
	M_CursorText = bAllowed ? FString::Printf(TEXT("%s  ·  %.1fs"), PDMergeUI::GiftName(Cast.Shape), Settings.DelaySeconds)
		: TEXT("×  ") + PDMergeUI::Refusal(Result);
}

void FPDMergePanelState::ApplyRetirements(ACPPController& Controller)
{
	TArray<FPanelRetirement> Retirements = MoveTemp(M_Retirements);
	M_Retirements.Reset();
	for (const FPanelRetirement& Retirement : Retirements)
	{
		const ASquadController* Source = Retirement.Source.Get();
		const ASquadUnit* Member = Retirement.Member.Get();
		const bool bRemoved = not IsValid(Source) || not IsValid(Member) || not Source->GetSquadUnitsForNetRoster().Contains(Member);
		if (not bRemoved)
		{
			continue;
		}
		AActor* Host = Retirement.Host.Get();
		const bool bFinal = not IsValid(Source) || Source->GetSquadUnitsForNetRoster().IsEmpty();
		if (bFinal && Retirement.SelectionRevision.IsSet() && PDMergeUI::CanHandOff(Retirement.SelectionRevision.GetValue(),
			M_SelectionRevision, bRemoved, M_Selection.Num(), CanSeeAndControl(Controller, Host)))
		{
			SelectHost(Controller, *Host);
			return;
		}
		if (IsValid(Source) && Controller.GetIsActorInSelection(Source))
		{
			Controller.UpdateUIForSelectionAction(ESelectionChangeAction::UnitRemoved_HierarchyInvariant, nullptr);
		}
		else if (not IsValid(Source))
		{
			Controller.EnsureSelectionsAreRTSValid();
		}
	}
}

void FPDMergePanelState::SelectHost(ACPPController& Controller, AActor& Host)
{
	ASelectablePawnMaster* Pawn = Cast<ASelectablePawnMaster>(&Host);
	if (not IsValid(Pawn))
	{
		return;
	}
	Controller.ResetSelectionArrays();
	const ESelectionChangeAction Action = Controller.Internal_AddPawnToSelection_UpdateDecals(Pawn);
	if (Action != ESelectionChangeAction::SelectionInvariant)
	{
		Controller.UpdateUIForSelectionAction(ESelectionChangeAction::UnitRemoved_RebuildUIHierarchy, nullptr);
	}
}

void FPDMergePanelState::RequestRefresh(AActor& Unit)
{
	const UWorld* World = Unit.GetWorld();
	if (not World)
	{
		return;
	}
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		ACPPController* Controller = Cast<ACPPController>(It->Get());
		if (IsValid(Controller) && IsLocalPanel(*Controller)
			&& Controller->GetIsActorInSelection(&Unit))
		{
			const auto* Source = Cast<ASquadController>(&Unit);
			FPDMergeSourceSnapshot State;
			if (not Controller->M_PDMergePanel && GuestMatch(*Controller) && Source
				&& CanSeeAndControl(*Controller, Source) && PDMerge::ReadSource(*Source, State)
				&& State.Phase != EPDMergePhase::None && HasGuestActor(*Controller, State.Host.Get()))
			{
				(void)GetOrCreate(*Controller);
			}
			// Cards read snapshots themselves. Orders refresh the existing card only when its entries change.
			if (Controller->M_PDMergePanel)
			{
				Controller->M_PDMergePanel->bM_RefreshRequested = true;
			}
		}
	}
}

void FPDMergePanelState::RecordRetirement(ASquadController& Source, AActor& Host, ASquadUnit& Member)
{
	const UWorld* World = Source.GetWorld();
	if (not World)
	{
		return;
	}
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		ACPPController* Controller = Cast<ACPPController>(It->Get());
		if (IsValid(Controller) && Controller->M_PDMergePanel && IsLocalPanel(*Controller)
			&& Controller->GetIsActorInSelection(&Source))
		{
			Controller->M_PDMergePanel->RecordSelectedRetirement(Source, Host, Member);
		}
	}
}

void FPDMergePanelState::RecordSelectedRetirement(ASquadController& Source, AActor& Host, ASquadUnit& Member)
{
	const TArray<FPanelOrder>* Orders = M_SelectedOrders.Find(TWeakObjectPtr<AActor>(&Source));
	TArray<FQueueCommand> LiveOrders;
	const UCommandData* Data = Orders ? CopyLocalOrders(&Source, LiveOrders) : nullptr;
	const bool bMatchesFront = Data && Data->GetCurrentActiveCommand() == EAbilityID::IdPDMerge
		&& not LiveOrders.IsEmpty() && LiveOrders[0].TargetActor.Get() == &Host;
	const FPanelOrder* Front = bMatchesFront ? FindTrackedOffer(*Orders, LiveOrders[0]) : nullptr;
	// Copy the selection revision before the last retirement can terminate and clear the queue.
	const TOptional<uint64> Selection = Front ? PDMergeUI::CaptureRetirementSelection(
		LiveOrders, Front->OfferId, Front->Host, Front->SelectionRevision) : TOptional<uint64>();
	M_Retirements.Add({&Source, &Host, &Member, Selection});
}

void ACPPController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (M_PDMergePanel)
	{
		M_PDMergePanel->Detach();
		M_PDMergePanel.Reset();
	}
	Super::EndPlay(EndPlayReason);
}

bool ACPPController::ArmPDMergeAction(const EAbilityID Ability, const int32 Subtype)
{
	return FPDMergePanelState::Arm(*this, Ability, Subtype);
}

void ACPPController::HandlePDMergeClick(const FHitResult* Hit)
{
	const TSharedPtr<FPDMergePanelState> Panel = M_PDMergePanel;
	if (Panel)
	{
		Panel->Click(*this, Hit);
	}
}

void ACPPController::ClearPDMergeTargeting()
{
	if (M_PDMergePanel)
	{
		M_PDMergePanel->ClearTargeting();
	}
}

void ACPPController::MarkPDMergeSelectionInput()
{
	if (M_PDMergePanel)
	{
		M_PDMergePanel->MarkSelectionInput();
	}
}

void ACPPController::TickPDMergePanel(const FHitResult* Hit)
{
	const TSharedPtr<FPDMergePanelState> Panel = M_PDMergePanel;
	if (not Panel)
	{
		return;
	}
	if (Panel->HasWork(*this))
	{
		Panel->Tick(*this, Hit);
	}
	if (M_PDMergePanel == Panel && not Panel->HasWork(*this))
	{
		Panel->Detach();
		M_PDMergePanel.Reset();
	}
}

bool PDMergeUI::HasMultipleSelections(const ACPPController& Controller)
{
	return FPDMergePanelState::HasMultipleSelections(Controller);
}

void PDMerge::RefreshPanel(AActor& Unit)
{
	FPDMergePanelState::RequestRefresh(Unit);
}

void PDMerge::BeforeRetire(ASquadController& Source, AActor& Host, ASquadUnit& Member)
{
	FPDMergePanelState::RecordRetirement(Source, Host, Member);
}

void PDMergeUI::NoteGuestRetirement(UWorld& World, const uint32 Connection, const uint32 Request,
	                                   const FRTSOrderAddress& Source, const FRTSOrderAddress& Host)
{
	FPDMergePanelState::RecordGuestRetirement(World, Connection, Request, Source, Host);
}

