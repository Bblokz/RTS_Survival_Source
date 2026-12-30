#include "RTS_Survival/Units/PurpleDeath/Merge/UI/PDMergePanel.h"
#include "RTS_Survival/FOWSystem/FowManager/RTSLocalFog.h"
#include "RTS_Survival/Game/Net/Orders/RTSOrderCodec.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Net/PDMergeIntegration.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Net/PDMergeNet.h"

#include "Components/Image.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/PlayerCommandRouter/RTSPlayerCommand.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"

FPDMergeOffer PDMergeUI::TakePreviewShare(const FPDMergeOffer& Offer, int32& RemainingBodies)
{
	FPDMergeOffer Share = Offer;
	Share.Limit = FMath::Clamp(Offer.Limit, 0, FMath::Min(Offer.Members.Num(), FMath::Max(0, RemainingBodies)));
	Share.Members.SetNum(Share.Limit, EAllowShrinking::No);
	RemainingBodies -= Share.Limit;
	return Share;
}

bool PDMergeUI::MakeMergeCommand(ASquadController* Source, AActor* Host, const FPDMergeOffer& Offer,
                                 const bool bResetQueue, FRTSPlayerCommand& OutCommand)
{
	if (not IsValid(Source) || not IsValid(Host) || Source == Host || Offer.Limit <= 0
		|| Offer.Limit > Offer.Members.Num())
	{
		return false;
	}
	OutCommand = FRTSPlayerCommand();
	OutCommand.Type = ERTSPlayerCommandType::UnitOrder;
	OutCommand.UnitOrderKind = ERTSUnitOrderKind::PDMerge;
	OutCommand.AbilityId = EAbilityID::IdPDMerge;
	OutCommand.Target.Actor = Host;
	OutCommand.Units.AddDefaulted_GetRef().Unit.Actor = Source;
	int32 Ceiling = Offer.Limit;
	OutCommand.MergeOffer = MakeShared<FPDMergeOffer>(TakePreviewShare(Offer, Ceiling));
	OutCommand.SetFlag(RTSPlayerCommandFlags::ResetQueue, bResetQueue);
	return true;
}

bool PDMergeUI::MakeGiftCommand(AActor* Primary, const FVector& Point, const int32 Subtype,
                                FRTSPlayerCommand& OutCommand)
{
	if (not IsValid(Primary) || Subtype != GiftSubtype || Point.ContainsNaN())
	{
		return false;
	}
	OutCommand = FRTSPlayerCommand();
	OutCommand.Type = ERTSPlayerCommandType::UnitOrder;
	OutCommand.UnitOrderKind = ERTSUnitOrderKind::PDGift;
	OutCommand.AbilityId = EAbilityID::IdPDGift;
	OutCommand.CustomType = GiftSubtype;
	OutCommand.Location = Point;
	OutCommand.Units.AddDefaulted_GetRef().Unit.Actor = Primary;
	return true;
}

bool PDMergeUI::IsSelectionCurrent(const uint64 IssuedRevision, const uint64 CurrentRevision)
{
	return IssuedRevision == CurrentRevision;
}

bool PDMergeUI::CanHandOff(const uint64 IssuedRevision, const uint64 CurrentRevision, const bool bRemoved,
                           const int32 NumSelected, const bool bHostSelectable)
{
	return IsSelectionCurrent(IssuedRevision, CurrentRevision) && bRemoved && NumSelected == 0 && bHostSelectable;
}

bool PDMergeUI::CanUseGuestProjection(const bool bVisible, const bool bCanControl, const bool bBound)
{
	return bVisible && bCanControl && bBound;
}

bool PDMergeUI::IsGuestReceiptFor(const uint32 Request, const FRTSOrderIntent& Sent, const FRTSOrderIntent& Intent,
                                 const FRTSOrderReceipt& Receipt)
{
	const bool bTerminal = Receipt.Tick || Receipt.Accepted || Receipt.Reason != ERTSOrderReason::None || not Receipt.Errors.IsEmpty();
	if (not Request || Receipt.Id != Request || not bTerminal || not PDMerge::Net::ValidateIntent(Sent)
		|| not PDMerge::Net::ValidateIntent(Intent) || Sent.Kind != Intent.Kind || Sent.Flags != Intent.Flags
		|| Sent.Subtype != Intent.Subtype || Sent.Point != Intent.Point || not Sent.Sources[0].Matches(Intent.Sources[0]))
	{
		return false;
	}
	if (Sent.Kind == ERTSUnitOrderKind::PDGift)
	{
		return true;
	}
	if (not Sent.Target.Matches(Intent.Target) || Sent.PDMergeOffer->SquadId != Intent.PDMergeOffer->SquadId
		|| Sent.PDMergeOffer->Limit != Intent.PDMergeOffer->Limit)
	{
		return false;
	}
	const auto& Expected = Sent.PDMergeOffer->Members;
	const auto& Actual = Intent.PDMergeOffer->Members;
	if (Expected.Num() != Actual.Num())
	{
		return false;
	}
	for (int32 Index = 0; Index < Expected.Num(); ++Index)
	{
		if (Expected[Index].Slot != Actual[Index].Slot || Expected[Index].Generation != Actual[Index].Generation)
		{
			return false;
		}
	}
	return true;
}

bool PDMergeUI::IsGuestRetirementFor(const FRTSOrderIntent& Sent, const FRTSOrderAddress& Source,
                                    const FRTSOrderAddress& Host)
{
	return Sent.Kind == ERTSUnitOrderKind::PDMerge && PDMerge::Net::ValidateIntent(Sent)
		&& Sent.Sources[0].Matches(Source) && Sent.Target.Matches(Host);
}

bool PDMergeUI::CanApplyGuestHandoff(const bool bAccepted, const bool bFinalPayment, const uint64 IssuedRevision,
                                    const uint64 CurrentRevision, const bool bRemoved, const int32 NumSelected,
                                    const bool bHostSelectable)
{
	return bAccepted && bFinalPayment && CanHandOff(IssuedRevision, CurrentRevision, bRemoved, NumSelected, bHostSelectable);
}

bool PDMergeUI::IsGuestOrderContextCurrent(const uint32 IssuedConnection, const uint32 CurrentConnection,
                                         const bool bBaseline, const bool bCanControl,
                                         const uint64 IssuedRevision, const uint64 CurrentRevision)
{
	return IssuedConnection && IssuedConnection == CurrentConnection && not bBaseline && bCanControl
		&& IsSelectionCurrent(IssuedRevision, CurrentRevision);
}

bool PDMergeUI::IsGuestMergeAnchorCurrent(const uint32 Issued, const uint32 Current)
{
	return Issued != 0 && Issued == Current;
}

bool PDMergeUI::IsGuestMergeSourceOwnerCurrent(const FRTSOrderAddress& Source, const TOptional<int32> BindingOwner,
                                              const TOptional<int32> LiveActorOwner, const int32 VerifiedOwner,
                                              const int32 AdmittedOwner)
{
	const bool bBindingMatches = not BindingOwner.IsSet() || BindingOwner.GetValue() == AdmittedOwner
		|| (Source.Address.Kind == ERTSNetAddressKind::Map && BindingOwner.GetValue() == INDEX_NONE);
	return FRTSPlayers::IsValidPlayer(AdmittedOwner) && bBindingMatches && (not LiveActorOwner.IsSet()
		|| (LiveActorOwner.GetValue() == AdmittedOwner && VerifiedOwner == AdmittedOwner));
}

PDMergeUI::EGuestSourcePresence PDMergeUI::GuestMergeSourcePresence(const FRTSOrderAddress& Issued,
	const FRTSOrderAddress* Binding, const bool bPuppetPresent, const bool bSameActor, const bool bSameOwner,
	const bool bVisible, const bool bMapRosterGap)
{
	if (not Issued.Valid() || not bSameActor || not bSameOwner || (bPuppetPresent && not bVisible))
	{
		return EGuestSourcePresence::Invalid;
	}
	// Ownership and capability are resolver revisions. A roster change can advance both on the same actor.
	if (Binding && (not PDMerge::Net::SameRetirementSource(Issued, *Binding) || Binding->Ownership < Issued.Ownership
		|| Binding->Capability < Issued.Capability))
	{
		return EGuestSourcePresence::Invalid;
	}
	if (not bPuppetPresent)
	{
		return EGuestSourcePresence::Removed;
	}
	return Binding && not bMapRosterGap ? EGuestSourcePresence::Bound : EGuestSourcePresence::BindingGap;
}

bool PDMergeUI::FGuestRetirementProgress::IsCurrent(const EGuestSourcePresence Presence, const double Now) const
{
	constexpr double NoticeWindow = RTSOrders::Timeout * 4.0;
	return Presence != EGuestSourcePresence::Invalid && (M_AwaitingSince < 0.0 || Now - M_AwaitingSince < NoticeWindow);
}

bool PDMergeUI::FGuestRetirementProgress::AcceptReceipt(const FRTSOrderReceipt& Receipt)
{
	if (bM_Accepted || Receipt.Accepted != 1 || Receipt.Reason != ERTSOrderReason::None)
	{
		return false;
	}
	bM_Accepted = true;
	return true;
}

bool PDMergeUI::FGuestRetirementProgress::ObserveSource(const EGuestSourcePresence Presence, const double Now)
{
	if (not IsCurrent(Presence, Now))
	{
		return false;
	}
	if (Presence != EGuestSourcePresence::Bound && M_AwaitingSince < 0.0)
	{
		M_AwaitingSince = Now;
	}
	return true;
}

void PDMergeUI::FGuestRetirementProgress::NoteFinalPayment(const double Now)
{
	bM_FinalPayment = true;
	if (M_AwaitingSince < 0.0)
	{
		M_AwaitingSince = Now;
	}
}

bool PDMergeUI::FGuestRetirementProgress::CanTransfer(const EGuestSourcePresence Presence, const double Now,
                                                    const uint64 IssuedRevision, const uint64 CurrentRevision,
                                                    const int32 NumSelected, const bool bHostSelectable) const
{
	return IsCurrent(Presence, Now) && CanApplyGuestHandoff(bM_Accepted, bM_FinalPayment, IssuedRevision, CurrentRevision,
		Presence == EGuestSourcePresence::Removed, NumSelected, bHostSelectable);
}

namespace PDMergePanelPrivate
{
	bool ReadPrimaryGift(const AActor* Primary, FPDMergeSettings& Settings, FPDMergeSnapshot& State)
	{
		if (not IsValid(Primary))
		{
			return false;
		}
		if (FRTSNetRole::GetIsConnectedClient(*Primary))
		{
			const bool bVisible = not Primary->IsHidden() && FRTSLocalFog::Allows(Primary);
			const bool bControlled = FRTSPlayerStates::CanLocalControl(Primary, FRTSPlayers::GetOwningPlayerOfActor(Primary));
			int32 Reserved = 0;
			if (not bVisible || not bControlled || not PDMerge::Net::ReadGuestRoom(*Primary, Reserved))
			{
				return false;
			}
		}
		return PDMerge::GetSettings(*Primary, Settings) && PDMerge::Read(*Primary, State);
	}
}

bool PDMergeUI::HasLiveOffer(const TConstArrayView<FQueueCommand> Orders, const int32 OfferId,
                             const TWeakObjectPtr<AActor>& Target)
{
	return OfferId != 0 && Target.IsValid() && Orders.ContainsByPredicate([OfferId, &Target](const FQueueCommand& Entry)
	{
		return Entry.CommandType == EAbilityID::IdPDMerge && Entry.CustomType == OfferId && Entry.TargetActor == Target;
	});
}

int32 PDMergeUI::FindAcceptedOffer(const TConstArrayView<FQueueCommand> Before,
                                  const TConstArrayView<FQueueCommand> After, const TWeakObjectPtr<AActor>& Target)
{
	if (not Target.IsValid())
	{
		return 0;
	}
	for (const FQueueCommand& Entry : After)
	{
		if (Entry.CommandType == EAbilityID::IdPDMerge && Entry.TargetActor == Target && Entry.CustomType != 0
			&& not HasLiveOffer(Before, Entry.CustomType, Target))
		{
			return Entry.CustomType;
		}
	}
	return 0;
}

TOptional<uint64> PDMergeUI::CaptureRetirementSelection(const TConstArrayView<FQueueCommand> Orders,
                                                       const int32 OfferId, const TWeakObjectPtr<AActor>& Target,
                                                       const uint64 IssuedRevision)
{
	if (Orders.IsEmpty() || not HasLiveOffer(Orders.Left(1), OfferId, Target))
	{
		return {};
	}
	return IssuedRevision;
}

FString PDMergeUI::Refusal(const EPDMergeResult Result)
{
	switch (Result)
	{
	case EPDMergeResult::Allowed: return FString();
	case EPDMergeResult::Unavailable: return TEXT("Unavailable");
	case EPDMergeResult::WrongOwner: return TEXT("Requires your unit");
	case EPDMergeResult::WrongPair: return TEXT("Incompatible with Sting");
	case EPDMergeResult::Busy: return TEXT("Feeding conflict");
	case EPDMergeResult::Full: return TEXT("Sting filled or reserved");
	case EPDMergeResult::Wounded: return TEXT("No healthy donors");
	case EPDMergeResult::NoRoom: return TEXT("No free ability slot");
	case EPDMergeResult::OutOfRange: return TEXT("Outside aim limits");
	case EPDMergeResult::InvalidGround: return TEXT("Aim at the ground");
	case EPDMergeResult::NoSight: return TEXT("Ground out of sight");
	case EPDMergeResult::AimBlocked: return TEXT("Aim line blocked");
	case EPDMergeResult::Growing: return TEXT("Growing");
	case EPDMergeResult::Spent: return TEXT("Trial spent");
	case EPDMergeResult::Cooling: return TEXT("Recovering");
	}
	return TEXT("Unavailable");
}

FString PDMergeUI::QueueRefusal(const ECommandQueueError Result)
{
	switch (Result)
	{
	case ECommandQueueError::QueueFull: return TEXT("Orders full");
	case ECommandQueueError::QueueInactive: return TEXT("Orders blocked");
	case ECommandQueueError::QueueHasPatrol: return TEXT("Blocked by patrol");
	case ECommandQueueError::AbilityOnCooldown: return Refusal(EPDMergeResult::Cooling);
	case ECommandQueueError::AbilityNotInCastRange: return Refusal(EPDMergeResult::OutOfRange);
	default: return Refusal(EPDMergeResult::Unavailable);
	}
}

const TCHAR* PDMergeUI::GiftName(const EPDGiftShape Shape)
{
	switch (Shape)
	{
	case EPDGiftShape::Fan: return TEXT("Breach fan");
	case EPDGiftShape::Wire: return TEXT("Tripwire");
	default: return TEXT("Sting");
	}
}

FString PDMergeUI::PreviewText(const FMergePreview& Preview)
{
	if (Preview.Result != EPDMergeResult::Allowed)
	{
		return Refusal(Preview.Result);
	}
	const int32 Paid = Preview.State.Paid;
	const int32 Capacity = Preview.Settings.Capacity;
	const int32 After = FMath::Min(Capacity, Paid + Preview.Consumes * Preview.Settings.Weight);
	FString Text = FString::Printf(TEXT("%s  |  %d/%d → %d/%d  |  permanent\nConsumes %d of %d  ·  %d stay"),
		GiftName(Preview.Settings.Shape), Paid, Capacity, After, Capacity, Preview.Consumes, Preview.Living,
		Preview.Living - Preview.Consumes);
	if (Preview.Reserved > 0)
	{
		Text += FString::Printf(TEXT("  ·  %d reserved"), Preview.Reserved);
	}
	if (Preview.Wounded > 0)
	{
		Text += FString::Printf(TEXT("  ·  %d wounded"), Preview.Wounded);
	}
	if (Preview.BusyPacks > 0)
	{
		Text += FString::Printf(TEXT("  ·  %d busy"), Preview.BusyPacks);
	}
	return Text;
}

float PDMergeUI::CooldownFraction(const FPDMergeSettings& Settings, const FPDMergeSnapshot& State,
                                  const double Now)
{
	if (Settings.CooldownSeconds <= 0.f)
	{
		return 0.f;
	}
	return FMath::Clamp(static_cast<float>((State.ReadySeconds - Now) / Settings.CooldownSeconds), 0.f, 1.f);
}

FString PDMergeUI::ProgressText(const FPDMergeSettings& Settings, const FPDMergeSnapshot& State,
                                const EPDMergeResult Spend, const double Now)
{
	if (Settings.Capacity <= 0)
	{
		return Refusal(EPDMergeResult::Unavailable);
	}
	const double RipeFraction = FMath::Clamp(static_cast<double>(State.Ripe) / Settings.Capacity, 0., 1.);
	const int32 RipePercent = FMath::FloorToInt(RipeFraction * 100.);
	const float Ripe = FMath::FloorToFloat(State.Ripe * 10.f) / 10.f;
	FString Text = FString::Printf(TEXT("%.1f ripe  ·  %d fed / %d  ·  needs %d  ·  %d%%"),
		Ripe, State.Paid, Settings.Capacity, FMath::Max(0, Settings.Capacity - State.Paid), RipePercent);
	if (Spend != EPDMergeResult::Allowed)
	{
		Text += TEXT("\n") + Refusal(Spend);
	}
	else
	{
		Text += State.Ripe < Settings.Capacity ? TEXT("\nTrial ready") : TEXT("\nReady");
	}
	if (State.ReadySeconds > Now)
	{
		Text += FString::Printf(TEXT("  ·  %.1fs"), State.ReadySeconds - Now);
	}
	if (State.FeedEndSeconds > Now && State.FeedStartSeconds <= Now)
	{
		Text += FString::Printf(TEXT("\nFeeding  ·  %.1fs"), State.FeedEndSeconds - Now);
	}
	return Text;
}

bool PDMergeUI::IsPanelAbility(const EAbilityID Ability)
{
	return Ability == EAbilityID::IdPDMerge || Ability == EAbilityID::IdPDGift;
}

bool PDMergeUI::HasCard(AActor& Actor, const EAbilityID Ability, const int32 Subtype)
{
	ICommands* Commands = Cast<ICommands>(&Actor);
	if (not Commands)
	{
		return false;
	}
	const TArray<FUnitAbilityEntry> Entries = Commands->GetUnitAbilityEntries();
	return Entries.ContainsByPredicate([Ability, Subtype](const FUnitAbilityEntry& Entry)
	{
		return Entry.AbilityId == Ability && Entry.CustomType == Subtype;
	});
}

UTexture2D* PDMergeUI::CardIcon(const EAbilityID Ability, const EPDGiftShape Shape, const EIconMark Mark)
{
	struct FIconTexture
	{
		TSoftObjectPtr<UTexture2D> Resource;
		bool bMissing = false;
	};
	constexpr const TCHAR* GiftIcons[][3] =
	{
		{TEXT("T_PDMerge_BreachFan"), TEXT("T_PDMerge_BreachFan_Trial"), TEXT("T_PDMerge_BreachFan_Spent")},
		{TEXT("T_PDMerge_Tripwire"), TEXT("T_PDMerge_Tripwire_Trial"), TEXT("T_PDMerge_Tripwire_Spent")}
	};
	static FIconTexture CachedGifts[2][3];
	static FIconTexture Merge;
	static FIconTexture Barred;
	const bool bBarred = Mark == EIconMark::Barred;
	const bool bMerge = Ability == EAbilityID::IdPDMerge;
	const int32 ShapeIndex = Shape == EPDGiftShape::Wire ? 1 : 0;
	const int32 MarkIndex = bBarred ? 0 : static_cast<int32>(Mark);
	FIconTexture& Icon = bBarred ? Barred : bMerge ? Merge : CachedGifts[ShapeIndex][MarkIndex];
	if (Icon.Resource.IsNull())
	{
		const TCHAR* Name = bBarred ? TEXT("T_PDMerge_Barred") : bMerge ? TEXT("T_PDMerge_Merge")
			: GiftIcons[ShapeIndex][MarkIndex];
		Icon.Resource = TSoftObjectPtr<UTexture2D>(FSoftObjectPath(FString::Printf(
			TEXT("/Game/RTS_Survival/Units/PurpleDeath/Merge/UI/%s.%s"), Name, Name)));
	}
	if (not Icon.Resource.IsValid() && not Icon.bMissing)
	{
		Icon.bMissing = not IsValid(Icon.Resource.LoadSynchronous());
	}
	return Icon.Resource.Get();
}

UTexture2D* PDMergeUI::CardIconForPrimary(const EAbilityID Ability, const AActor* Primary)
{
	if (Ability == EAbilityID::IdPDMerge)
	{
		return CardIcon(Ability, EPDGiftShape::None);
	}
	FPDMergeSettings Settings;
	FPDMergeSnapshot State;
	if (Ability != EAbilityID::IdPDGift || not PDMergePanelPrivate::ReadPrimaryGift(Primary, Settings, State))
	{
		return nullptr;
	}
	return CardIcon(Ability, Settings.Shape, GiftIconMark(Settings, State));
}

PDMergeUI::EIconMark PDMergeUI::GiftIconMark(const FPDMergeSettings& Settings, const FPDMergeSnapshot& State)
{
	if (State.Ripe >= Settings.Capacity || State.Ripe < Settings.Capacity * Settings.TrialFraction)
	{
		return EIconMark::Ordinary;
	}
	return State.bTrialSpent ? EIconMark::Spent : EIconMark::Trial;
}

float PDMergeUI::UpdateGiftImage(UImage* Image, const AActor* Primary, const int32 Subtype, const double Now)
{
	FPDMergeSnapshot State;
	FPDMergeSettings Settings;
	const bool bAvailable = Subtype == GiftSubtype && PDMergePanelPrivate::ReadPrimaryGift(Primary, Settings, State);
	if (IsValid(Image))
	{
		UTexture2D* Texture = bAvailable ? CardIcon(EAbilityID::IdPDGift, Settings.Shape, GiftIconMark(Settings, State)) : nullptr;
		if (Texture != Image->GetBrush().GetResourceObject())
		{
			FSlateBrush Brush = Image->GetBrush();
			Brush.SetResourceObject(Texture);
			Brush.DrawAs = Texture ? ESlateBrushDrawType::Image : ESlateBrushDrawType::NoDrawType;
			Image->SetBrush(Brush);
		}
		const bool bGrowing = not bAvailable || State.Ripe < Settings.Capacity * Settings.TrialFraction;
		const FLinearColor Tint = FLinearColor::White.CopyWithNewOpacity(bGrowing ? 0.45f : 1.f);
		if (Image->GetColorAndOpacity() != Tint)
		{
			Image->SetColorAndOpacity(Tint);
		}
	}
	return bAvailable ? CooldownFraction(Settings, State, Now) : 0.f;
}

bool PDMergeUI::IsGiftDescriptionSampleDue(const double Now, const float DeltaTime)
{
	constexpr double SamplesPerSecond = 10.;
	return FMath::FloorToDouble(Now * SamplesPerSecond) != FMath::FloorToDouble((Now - DeltaTime) * SamplesPerSecond);
}

bool PDMergeUI::CardDescription(AActor* Primary, const EAbilityID Ability, const bool bMultiSelection,
                                FText& OutTitle, FText& OutDescription)
{
	if (Ability == EAbilityID::IdPDMerge)
	{
		OutTitle = FText::FromString(TEXT("Merge"));
		OutDescription = FText::FromString(TEXT("Crawler · permanent donation"));
		return true;
	}
	FPDMergeSettings Settings;
	FPDMergeSnapshot State;
	if (Ability != EAbilityID::IdPDGift || not PDMergePanelPrivate::ReadPrimaryGift(Primary, Settings, State))
	{
		return false;
	}
	const bool bWire = Settings.Shape == EPDGiftShape::Wire;
	const FString Title = FString::Printf(TEXT("%s · %s"), bWire ? TEXT("Quill Walker") : TEXT("Ram"),
		GiftName(Settings.Shape));
	const TCHAR* Effect = bWire ? TEXT("Crossing springs poison. Avoid the strand.")
		: TEXT("Forward poison fan. Break line of sight.");
	const UWorld* World = Primary->GetWorld();
	const double Now = World ? World->GetTimeSeconds() : 0.;
	const FString Progress = ProgressText(Settings, State, PDMerge::CanSpend(*Primary), Now);
	OutTitle = FText::FromString(Title);
	OutDescription = FText::FromString(FString::Printf(
		TEXT("Crawler · %s\nAim %.0f–%.0f m  ·  Recovery %.0fs%s\n%s"),
		Effect, Settings.MinRangeCm / 100.f, Settings.RangeCm / 100.f, Settings.CooldownSeconds,
		bMultiSelection ? TEXT("  ·  Primary only") : TEXT(""), *Progress));
	return true;
}
