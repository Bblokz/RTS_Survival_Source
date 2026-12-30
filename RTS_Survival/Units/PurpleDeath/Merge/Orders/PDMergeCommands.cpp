#include "RTS_Survival/Units/PurpleDeath/Merge/PDMerge.h"

#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/PlayerCommandRouter/RTSPlayerCommand.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Net/PDMergeIntegration.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Orders/PDMergeOrder.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Orders/PDMergeOrderNet.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDCrawlerSquad.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDQuillWalker.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDRam.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"

namespace
{
	ECommandQueueError ToQueueError(const EPDMergeResult Verdict)
	{
		switch (Verdict)
		{
		case EPDMergeResult::Allowed:
			return ECommandQueueError::NoError;
		case EPDMergeResult::OutOfRange:
			return ECommandQueueError::AbilityNotInCastRange;
		case EPDMergeResult::Cooling:
			return ECommandQueueError::AbilityOnCooldown;
		default:
			return ECommandQueueError::AbilityNotAllowed;
		}
	}

	bool CanIssue(const AActor& Actor)
	{
		return IsValid(&Actor) && not Actor.IsActorBeingDestroyed() && Actor.HasAuthority()
			&& not FRTSNetRole::GetIsConnectedClient(Actor);
	}

	bool IsCrawlerPack(const ASquadController& Squad)
	{
		const URTSComponent* RTSData = Squad.GetRTSComponent();
		return Squad.IsA<APDCrawlerSquad>() && IsValid(RTSData) && RTSData->GetUnitType() == EAllUnitType::UNType_Squad
			&& RTSData->GetSubtypeAsSquadSubtype() == ESquadSubtype::Squad_PD_Crawlers;
	}

	bool HasGenericSlot(const UCommandData& Data)
	{
		for (int32 CardIndex = 0; CardIndex < Data.GetAbilities().Num(); ++CardIndex)
		{
			if (Data.GetIsCardSlotAvailableForGenericAbility(CardIndex))
			{
				return true;
			}
		}
		return false;
	}

	bool SyncGrant(UCommandData& Data, const EAbilityID Ability, const int32 Subtype, const bool bWanted)
	{
		const bool bGranted = Data.GetHasAbilityGrant(Ability, Subtype);
		if (bGranted == bWanted)
		{
			return false;
		}
		if (not bWanted)
		{
			return Data.RemoveAbility(Ability, Subtype);
		}
		FUnitAbilityEntry Entry;
		Entry.AbilityId = Ability;
		Entry.CustomType = Subtype;
		return Data.AddAbility(Entry, INDEX_NONE);
	}

	bool SyncCardGrants(UCommandData& Data, const bool bShouldHaveMerge, const bool bShouldHaveGift)
	{
		const bool bMergeChanged = SyncGrant(Data, EAbilityID::IdPDMerge, FQueueCommand::DefaultCustomType, bShouldHaveMerge);
		const bool bGiftChanged = SyncGrant(Data, EAbilityID::IdPDGift, PDMerge::Crawler, bShouldHaveGift);
		return bMergeChanged || bGiftChanged;
	}

	bool HasGiftProgress(const FPDMergeSnapshot& State)
	{
		return State.Paid > 0 || State.FeedEndSeconds > 0.0;
	}

	bool HasShownGuestOriginal(const ASquadController& Source)
	{
		if (Source.IsHidden() || not PDMerge::Net::IsGuestOriginal(Source))
		{
			return false;
		}
		// A permitted source binding may carry an empty eligibility mask.
		return Source.GetSquadUnitsForNetRoster().ContainsByPredicate([](const ASquadUnit* Member)
		{
			return IsValid(Member) && Member->GetIsHostDrivenPuppet() && not Member->IsHidden()
				&& PDMerge::Net::IsGuestOriginal(*Member);
		});
	}
}

namespace PDMergeOrders
{
	bool SyncGuestCardGrants(UCommandData& Data, const bool bHasShownOriginal,
		const bool bHasPermittedHostState, const FPDMergeSnapshot& HostState)
	{
		return SyncCardGrants(Data, bHasShownOriginal, bHasPermittedHostState && HasGiftProgress(HostState));
	}
}

bool PDMergeOrders::HasGiftSlot(const UCommandData& Data)
{
	return Data.GetHasAbilityGrant(EAbilityID::IdPDGift, PDMerge::Crawler) || HasGenericSlot(Data);
}

bool PDMergeOrders::IsGiftHost(const AActor* Actor)
{
	return Actor && (Actor->IsA<APDRam>() || Actor->IsA<APDQuillWalker>());
}

bool PDMergeOrders::ReadGiftPoint(const FRTSPlayerCommand& Command, FVector& OutPoint)
{
	if (Command.Type != ERTSPlayerCommandType::UnitOrder || Command.UnitOrderKind != ERTSUnitOrderKind::PDGift
		|| Command.AbilityId != EAbilityID::IdPDGift || Command.CustomType != PDMerge::Crawler
		|| Command.Units.Num() != 1 || Command.HasFlag(RTSPlayerCommandFlags::ResetQueue)
		|| not Command.Target.Actor.IsExplicitlyNull() || Command.MergeOffer.IsValid() || Command.Location.ContainsNaN())
	{
		return false;
	}
	OutPoint = Command.Location;
	return true;
}

ECommandQueueError PDMergeOrders::IssueMergeOrder(ICommands& Unit, const FRTSPlayerCommand& Command, AActor* Target)
{
	ASquadController* Source = Cast<ASquadController>(Unit.GetOwnerActor());
	if (not IsValid(Source) || not IsValid(Target) || not Command.MergeOffer.IsValid()
		|| Command.Units.Num() != 1 || Command.AbilityId != EAbilityID::IdPDMerge)
	{
		return ECommandQueueError::CommandDataInvalid;
	}
	return PDMerge::IssueMerge(*Source, *Target, *Command.MergeOffer,
		Command.HasFlag(RTSPlayerCommandFlags::ResetQueue));
}

ECommandQueueError PDMergeOrders::IssueGiftOrder(ICommands& Unit, const FRTSPlayerCommand& Command)
{
	FVector Point;
	AActor* Host = Unit.GetOwnerActor();
	if (not IsValid(Host) || not ReadGiftPoint(Command, Point))
	{
		return ECommandQueueError::CommandDataInvalid;
	}
	return PDMerge::IssueGift(*Host, Point);
}

ECommandQueueError ICommands::StopPDMergeHost(AActor& Host)
{
	const TWeakObjectPtr<AActor> WeakHost(&Host);
	SetUnitToIdleForNewOrder();
	if (const AActor* LiveHost = WeakHost.Get(); not IsValid(LiveHost) || LiveHost->IsActorBeingDestroyed())
	{
		return ECommandQueueError::NoError;
	}
	ExecuteStopCommand();
	if (AActor* LiveHost = WeakHost.Get(); IsValid(LiveHost) && not LiveHost->IsActorBeingDestroyed())
	{
		PDMerge::StopIntake(*LiveHost);
	}
	return ECommandQueueError::NoError;
}

void ICommands::SetPDMergeSourceIdle(UCommandData& Queue)
{
	const TWeakObjectPtr<AActor> WeakOwner(GetOwnerActor());
	const uint64 Serial = Queue.GetCurrentCommandExecutionSerial();
	TerminateActiveCommand(&Queue);
	const AActor* Owner = WeakOwner.Get();
	if (not IsValid(Owner) || Owner->IsActorBeingDestroyed()
		|| Queue.GetCurrentCommandExecutionSerial() != Serial)
	{
		return;
	}
	Queue.ClearCommands(ECommandQueueClearReason::Cancelled);
	SetUnitToIdleSpecificLogic();
}

void ICommands::FinishPDMergeExecution(UCommandData& Queue)
{
	const TWeakObjectPtr<AActor> WeakOwner(GetOwnerActor());
	const uint64 Serial = Queue.GetCurrentCommandExecutionSerial();
	TerminatePDMergeCommand();
	const AActor* Owner = WeakOwner.Get();
	if (IsValid(Owner) && not Owner->IsActorBeingDestroyed()
		&& not Queue.GetIsActiveCommandWaitingForHoldRelease()
		&& GetDoesCurrentCommandExecutionMatch(EAbilityID::IdPDMerge, Serial))
	{
		Queue.ExecuteCommand(false);
	}
}

void ICommands::TerminatePDMergeCommand()
{
	ASquadController* Squad = Cast<ASquadController>(GetOwnerActor());
	if (not IsValid(Squad) || Squad->IsActorBeingDestroyed())
	{
		return;
	}
	if (const UCommandData* Data = GetIsValidCommandData())
	{
		PDMergeOrders::Terminate(*Squad, Data->GetCurrentCommandExecutionSerial());
	}
}

FPDMergeOffer PDMergeOrders::RestrictOffer(const FPDMergeOffer& Offer, const FPDMergeOffer& Current)
{
	FPDMergeOffer Restricted;
	Restricted.Grant = Offer.Grant;
	const int32 ConsentedCount = FMath::Clamp(Offer.Limit, 0, Offer.Members.Num());
	for (int32 Index = 0; Index < ConsentedCount; ++Index)
	{
		const TWeakObjectPtr<ASquadUnit>& Member = Offer.Members[Index];
		if (Member.IsValid() && Current.Members.Contains(Member))
		{
			Restricted.Members.AddUnique(Member);
		}
	}
	Restricted.Limit = FMath::Clamp(Current.Limit, 0, Restricted.Members.Num());
	Restricted.Members.SetNum(Restricted.Limit, EAllowShrinking::No);
	return Restricted;
}

ECommandQueueError PDMerge::IssueMerge(
	ASquadController& Source, AActor& Host, const FPDMergeOffer& Offer, const bool bResetQueue)
{
	return Source.MergeInto(Host, Offer, bResetQueue);
}

ECommandQueueError ICommands::MergeInto(AActor& Host, const FPDMergeOffer& Offer, const bool bResetQueue)
{
	ASquadController* Source = Cast<ASquadController>(GetOwnerActor());
	if (not IsValid(Source) || not CanIssue(*Source) || not CanIssue(Host) || not IsCrawlerPack(*Source)
		|| Source->GetWorld() != Host.GetWorld() || Offer.Limit <= 0
		|| (Offer.Grant && not Offer.Grant->Allows(*Source, Host))
		|| not CanExecuteWhilePerched(EAbilityID::IdPDMerge))
	{
		return ECommandQueueError::AbilityNotAllowed;
	}
	const ECommandQueueError CardError = GetIsAbilityOnCommandCardAndNotOnCooldown(EAbilityID::IdPDMerge);
	if (CardError != ECommandQueueError::NoError)
	{
		return CardError;
	}
	const FPDMergeQuote Quote = PDMerge::Quote(*Source, Host);
	if (Quote.Result != EPDMergeResult::Allowed)
	{
		return ToQueueError(Quote.Result);
	}
	const FPDMergeOffer Accepted = PDMergeOrders::RestrictOffer(Offer, Quote.Offer);
	if (Accepted.Limit <= 0 || not PDMerge::CanFitGift(Host))
	{
		return ECommandQueueError::AbilityNotAllowed;
	}
	UCommandData* Data = GetIsValidCommandData();
	if (not IsValid(Data) || not Data->bM_IsCommandQueueEnabled)
	{
		return ECommandQueueError::QueueInactive;
	}
	const TWeakObjectPtr<ASquadController> WeakSource(Source);
	const TWeakObjectPtr<AActor> WeakHost(&Host);
	if (bResetQueue)
	{
		SetUnitToIdleForNewOrder();
	}
	Source = WeakSource.Get();
	AActor* LiveHost = WeakHost.Get();
	if (not IsValid(Source) || not IsValid(LiveHost) || not CanIssue(*Source) || not CanIssue(*LiveHost)
		|| (Accepted.Grant && not Accepted.Grant->Allows(*Source, *LiveHost)))
	{
		return ECommandQueueError::CommandDataInvalid;
	}
	Data = Source->GetIsValidCommandData();
	if (not IsValid(Data))
	{
		return ECommandQueueError::CommandDataInvalid;
	}
	const int32 OfferId = PDMergeOrders::StoreOffer(*Data, Accepted);
	const ECommandQueueError Error = Data->AddAbilityToTCommands(
		EAbilityID::IdPDMerge, FVector::ZeroVector, LiveHost, FRotator::ZeroRotator, OfferId);
	if (Error != ECommandQueueError::NoError)
	{
		PDMergeOrders::DropOffer(*Data, OfferId);
	}
	return Error;
}

ECommandQueueError PDMerge::IssueGift(AActor& Host, const FVector& Point)
{
	ICommands* Unit = CanIssue(Host) ? Cast<ICommands>(&Host) : nullptr;
	return Unit ? Unit->UsePDGift(Point) : ECommandQueueError::CommandDataInvalid;
}

ECommandQueueError ICommands::UsePDGift(const FVector& Point)
{
	AActor* Host = GetOwnerActor();
	if (not IsValid(Host) || not CanIssue(*Host) || Point.ContainsNaN()
		|| not CanExecuteWhilePerched(EAbilityID::IdPDGift))
	{
		return ECommandQueueError::AbilityNotAllowed;
	}
	UCommandData* Data = GetIsValidCommandData();
	if (not IsValid(Data))
	{
		return ECommandQueueError::CommandDataInvalid;
	}
	const FUnitAbilityEntry* Entry = Data->GetAbilityEntryOfCustomType(EAbilityID::IdPDGift, PDMerge::Crawler);
	if (Entry == nullptr)
	{
		return ECommandQueueError::AbilityNotAllowed;
	}
	if (Entry->CooldownRemaining > 0)
	{
		return ECommandQueueError::AbilityOnCooldown;
	}
	return ToQueueError(PDMerge::CastGift(*Host, Point));
}

bool PDMerge::CanFitGift(const AActor& Host)
{
	ICommands* Unit = Cast<ICommands>(const_cast<AActor*>(&Host));
	const UCommandData* Data = Unit ? Unit->GetIsValidCommandData() : nullptr;
	return IsValid(Data) && PDMergeOrders::HasGiftSlot(*Data);
}

void PDMerge::SyncCard(AActor& Unit)
{
	ICommands* Commands = IsValid(&Unit) && not Unit.IsActorBeingDestroyed() ? Cast<ICommands>(&Unit) : nullptr;
	UCommandData* Data = Commands ? Commands->GetIsValidCommandData() : nullptr;
	if (not IsValid(Data))
	{
		return;
	}
	const ASquadController* Source = Cast<ASquadController>(&Unit);
	const bool bCrawlerPack = IsValid(Source) && IsCrawlerPack(*Source);
	const bool bGuest = FRTSNetRole::GetIsConnectedClient(Unit);
	const bool bGuestGiftHost = bGuest && PDMergeOrders::IsGiftHost(&Unit);
	FPDMergeSnapshot State;
	bool bChanged = false;
	if (bGuest && (bCrawlerPack || bGuestGiftHost))
	{
		const bool bHasShownOriginal = bCrawlerPack && HasShownGuestOriginal(*Source);
		// Room is a permission check here. A completed host may still own Gift.
		int32 ReservedPoints = 0;
		const bool bHasPermittedHostState = bGuestGiftHost && not Unit.IsHidden()
			&& Net::ReadGuestRoom(Unit, ReservedPoints) && Read(Unit, State);
		bChanged = PDMergeOrders::SyncGuestCardGrants(*Data, bHasShownOriginal, bHasPermittedHostState, State);
	}
	else
	{
		const bool bShouldHaveMerge = bCrawlerPack && Source->GetSquadUnitsCount() > 0;
		const bool bShouldHaveGift = Read(Unit, State) && HasGiftProgress(State);
		bChanged = SyncCardGrants(*Data, bShouldHaveMerge, bShouldHaveGift);
	}
	if (not bChanged)
	{
		return;
	}
	const TWeakObjectPtr<AActor> WeakUnit(&Unit);
	Data->UpdateActionUI();
	if (AActor* LiveUnit = WeakUnit.Get(); IsValid(LiveUnit) && not LiveUnit->IsActorBeingDestroyed())
	{
		RefreshPanel(*LiveUnit);
	}
}

bool PDMerge::CanRetire(const ASquadController& Source, const ASquadUnit& Member)
{
	return CanIssue(Source) && IsCrawlerPack(Source) && Source.CanRetirePDMergeMember(Member);
}

void PDMerge::Retire(ASquadController& Source, ASquadUnit& Member)
{
	Source.RetirePDMergeMember(Member);
}

bool UCommandData::GetHasAbilityGrant(const EAbilityID Ability, const int32 CustomType) const
{
	return M_Abilities.ContainsByPredicate([Ability, CustomType](const FUnitAbilityEntry& Entry)
	{
		return Entry.AbilityId == Ability && Entry.CustomType == CustomType;
	}) || FindSuppressedBackingIndex(Ability, CustomType) != INDEX_NONE;
}

void UCommandData::CopyPDMergeOrders(TArray<FQueueCommand>& OutOrders) const
{
	OutOrders.Reset();
	for (int32 Index = FMath::Max(0, CurrentIndex); Index < NumCommands; ++Index)
	{
		const FQueueCommand& Entry = M_TCommands[Index];
		if (Entry.CommandType != EAbilityID::IdPDMerge)
		{
			continue;
		}
		const AActor* Target = Entry.TargetActor.Get();
		if (IsValid(Target) && not Target->IsActorBeingDestroyed() && PDMergeOrders::HasOffer(*this, Entry.CustomType))
		{
			OutOrders.Add(Entry);
		}
	}
}
