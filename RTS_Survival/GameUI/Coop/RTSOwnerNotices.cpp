#include "RTSOwnerNotices.h"

#include "Components/ActorComponent.h"
#include "RTS_Survival/Buildings/BarbedWireLine/RTSBarbedWireLine.h"
#include "RTS_Survival/Buildings/FieldTrench/RTSFieldTrench.h"
#include "RTS_Survival/Game/Net/Players/RTSOwnerSession.h"
#include "RTS_Survival/Game/Net/Players/RTSOwnerWire.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/GameUI/Pooled_AnimatedVerticalText/InsufficientResourceText/InsufficientResourceText.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PlayerError/PlayerError.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"
#include "RTS_Survival/SupplyPoints/SupplyPointSubsystem.h"

namespace RTSOwnerNotices
{
	constexpr uint64 LifetimeMs = 5000;
	// 21 bits per axis: about ten kilometres to each side of the map's centre.
	constexpr int32 AxisBits = 21;
	constexpr int64 AxisHalf = int64(1) << (AxisBits - 1);
	constexpr uint64 AxisMask = (uint64(1) << AxisBits) - 1;

	uint64 PackAxis(const double Value)
	{
		return uint64(FMath::Clamp(FMath::RoundToInt64(Value), -AxisHalf, AxisHalf - 1) + AxisHalf);
	}

	double UnpackAxis(const uint64 Packed)
	{
		return double(int64(Packed & AxisMask) - AxisHalf);
	}

	bool Queue(const UWorld* World, const uint8 Category, const uint16 Key, const int32 First, const int32 Second,
	           const uint64 Address)
	{
		auto* const Session = FRTSOwnerSession::Find(World);
		if (not Session)
		{
			return false;
		}
		FOwnerNotice Notice;
		Notice.Category = Category;
		Notice.LocalizedKey = Key;
		Notice.First = First;
		Notice.Second = Second;
		Notice.Address = Address;
		Notice.Expiry = uint64(World->GetTimeSeconds() * RTSOwnerWire::Unity) + LifetimeMs;
		return Session->QueueNotice(Notice);
	}

	bool GetIsForGuest(const UObject& Context, const int32 Owner)
	{
		return FRTSPlayers::HasMatchRoles() && Owner == FRTSMatchSlots::Guest
			&& not FRTSNetRole::GetIsConnectedClient(Context.GetWorld())
			&& not FRTSPlayerStates::IsLocalPlayer(&Context, Owner);
	}

	int32 OwnerOfSite(const UObject* const Site)
	{
		if (const auto* const Wire = Cast<ARTSBarbedWireLine>(Site))
		{
			return Wire->GetOwningPlayer();
		}
		if (const auto* const Trench = Cast<ARTSFieldTrench>(Site))
		{
			return Trench->GetOwningPlayer();
		}
		const auto* const Component = Cast<UActorComponent>(Site);
		return FRTSPlayers::GetOwningPlayerOfActor(Component ? Component->GetOwner() : Cast<AActor>(Site));
	}

	void ShowError(const UWorld& World, const FOwnerNotice& Notice)
	{
		const int32 Player = FRTSPlayerStates::GetLocalPlayer(&World);
		auto* const Controller = FRTSPlayerStates::GetControllerOfPlayer(&World, Player);
		if (not IsValid(Controller) || Notice.LocalizedKey > uint16(EPlayerError::Error_TooManyFieldDefensesPlanned))
		{
			return;
		}
		const auto Error = EPlayerError(Notice.LocalizedKey);
		if (auto* const Wallet = FRTSPlayerStates::GetResourceManagerOfPlayer(&World, Player))
		{
			Wallet->NetCopy_NoteFailedPayment(Error, Notice.First);
		}
		Controller->DisplayErrorMessage(Error);
	}
}

uint64 FRTSOwnerNotices::PackPoint(const FVector& Point)
{
	using namespace RTSOwnerNotices;
	return PackAxis(Point.X) | (PackAxis(Point.Y) << AxisBits) | (PackAxis(Point.Z) << (2 * AxisBits));
}

FVector FRTSOwnerNotices::UnpackPoint(const uint64 Packed)
{
	using namespace RTSOwnerNotices;
	return FVector(UnpackAxis(Packed), UnpackAxis(Packed >> AxisBits), UnpackAxis(Packed >> (2 * AxisBits)));
}

bool FRTSOwnerNotices::RouteError(const UPlayerResourceManager& Payer, const EPlayerError Error)
{
	using namespace RTSOwnerNotices;
	if (Error == EPlayerError::Error_None || not GetIsForGuest(Payer, Payer.EconomicOwner()))
	{
		return false;
	}
	const auto Resource = UPlayerResourceManager::GetShortResourceOfPlayerError(Error);
	Queue(Payer.GetWorld(), RTSOwnerWire::ErrorCategory, uint16(Error), Payer.GetMissingAmountOfFailedPayment(Resource), 0, 0);
	// Never on the host's screen, also when the message could not be queued.
	return true;
}

bool FRTSOwnerNotices::RouteShortage(const UObject* const Site, const EPlayerError Error, const FVector& Location,
                                     const int32 MissingAmount)
{
	using namespace RTSOwnerNotices;
	if (Error == EPlayerError::Error_None || not IsValid(Site) || not GetIsForGuest(*Site, OwnerOfSite(Site)))
	{
		return false;
	}
	Queue(Site->GetWorld(), RTSOwnerWire::ShortageCategory, uint16(Error), MissingAmount, 0, PackPoint(Location));
	return true;
}

void FRTSOwnerNotices::NoteDelivery(const UWorld* const World, const ERTSResourceType Resource, const int32 Amount,
                                    const FVector& Location)
{
	using namespace RTSOwnerNotices;
	Queue(World, RTSOwnerWire::DeliveryCategory, uint16(Resource), Amount, 0, PackPoint(Location));
}

bool FRTSOwnerNotices::Play(UWorld& World, const FOwnerNotice& Notice)
{
	switch (Notice.Category)
	{
	case RTSOwnerWire::ErrorCategory:
		RTSOwnerNotices::ShowError(World, Notice);
		return true;
	case RTSOwnerWire::ShortageCategory:
	{
		// The host already spaced these texts out in time.
		FInsufficientResourceText Text;
		Text.TryShow(&World, EPlayerError(Notice.LocalizedKey), UnpackPoint(Notice.Address), Notice.First);
		return true;
	}
	case RTSOwnerWire::DeliveryCategory:
		if (auto* const Supply = World.GetSubsystem<USupplyPointSubsystem>())
		{
			Supply->NetCopy_ShowDelivery(ERTSResourceType(Notice.LocalizedKey), Notice.First, UnpackPoint(Notice.Address));
		}
		return true;
	default:
		return false;
	}
}
