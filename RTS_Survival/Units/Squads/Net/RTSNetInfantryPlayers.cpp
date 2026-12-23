// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Player/Abilities.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetFightPose.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/PrimitiveComponent.h"
#include "RTS_Survival/Units/Squads/SquadUnitHpComp/SquadUnitHealthComponent.h"
#include "RTS_Survival/Units/Squads/SquadControllerHpComp/USquadHealthComponent.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Squads/SquadUnit/AnimSquadUnit/SquadUnitAnimInstance.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Game/GameState/CPPGameState.h"
#include "RTS_Survival/Game/GameState/UnitDataHelpers/UnitDataHelpers.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "EngineUtils.h"
#include "TimerManager.h"
#include "RTS_Survival/Behaviours/Derived/Suppression/BehSquadKnockedDown.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventNotes.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventPlayers.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/GrenadeComponent/GrenadeComponent.h"
#include "RTS_Survival/RTSComponents/CargoMechanic/Cargo/Cargo.h"
#include "RTS_Survival/GameUI/Healthbar/GarrisonHealthBar/W_GarrisonHealthBar.h"
#include "RTS_Survival/RTSComponents/ExperienceComponent/ExperienceComponent.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeapon.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeaponController.h"

namespace RTSNetInfantryPlayers
{
	constexpr uint8 TeamMask = 15;

	int32 ReadSoldier(const AActor& Actor, const uint8 Mode, const TArrayView<uint8> Out)
	{
		const auto* const Soldier = Cast<ASquadUnit>(&Actor);
		return Soldier && Out.Num() >= FRTSNetSoldierState::Capacity
			? Soldier->NetCopy_ReadCombatState(Out.GetData(), Mode == FRTSNetSoldierStateFns::PresentationTarget) : 0;
	}

	void ApplySoldier(AActor& Actor, const TConstArrayView<uint8> Data, const float Late)
	{
		if (auto* const Soldier = Cast<ASquadUnit>(&Actor))
		{
			Soldier->NetCopy_ApplyCombatState(Data.GetData(), Data.Num(), Late);
		}
	}

	void ApplyParachute(AActor& Actor, uint16, const TConstArrayView<uint8> Bytes)
	{
		if (auto* const Soldier = Cast<ASquadUnit>(&Actor))
		{
			Soldier->NetCopy_SetParachute(Bytes);
		}
	}

	void ApplyWeapon(AActor& Actor, const uint16 Revision, const TConstArrayView<uint8> Bytes)
	{
		if (auto* const Soldier = Cast<ASquadUnit>(&Actor))
		{
			Soldier->NetCopy_ApplyWeapon(Revision, Bytes);
		}
	}

	void Knockdown(const FRTSNetEventPlayArgs& Args)
	{
		auto* const Soldier = Cast<ASquadUnit>(Args.Target);
		if (not IsValid(Soldier) || Args.NumBytes != 1 || Args.bEndStateOnly)
		{
			return;
		}
		const bool bApply = Args.Event && not Args.HasNewerSoldierState() && Soldier->NetCopy_BeginPoseLook(Args.Event->StampMs);
		UBehSquadKnockedDown::NetCopy_Fall(*Soldier, Args.Body[0], bApply);
	}

	int32 ReadMode(const AActor& Actor, uint8, const TArrayView<uint8> Out)
	{
		const auto* const Squad = Cast<ASquadController>(&Actor);
		const auto* const Gun = Cast<ATeamWeapon>(&Actor);
		if (Out.IsEmpty() || (not Squad && not Gun))
		{
			return 0;
		}
		Out[0] = Gun ? uint8(Gun->GetIsAbandoned()) : Squad->NetCopy_ReadSquadMode();
		return 1;
	}

	void ApplyMode(AActor& Actor, const TConstArrayView<uint8> Bytes, float)
	{
		auto* const Squad = Cast<ASquadController>(&Actor);
		if (Squad && Bytes.Num() == 1)
		{
			Squad->NetCopy_ApplySquadMode(Bytes[0]);
		}
		auto* const Gun = Cast<ATeamWeapon>(&Actor);
		if (Gun && Bytes.Num() == 1)
		{
			Gun->NetCopy_SetAbandoned(Bytes[0] != 0);
		}
	}

	int32 ReadLevel(const AActor& Actor, uint8, const TArrayView<uint8> Out)
	{
		const auto* const Squad = Cast<ASquadController>(&Actor);
		const auto* const Experience = Squad ? Squad->FindComponentByClass<URTSExperienceComp>() : nullptr;
		if (not IsValid(Experience) || Out.IsEmpty())
		{
			return 0;
		}
		Out[0] = uint8(Experience->GetCurrentLevel() + 1);
		return 1;
	}

	void ApplyLevel(AActor& Actor, const TConstArrayView<uint8> Bytes, float)
	{
		auto* const Squad = Cast<ASquadController>(&Actor);
		if (Squad && Bytes.Num() == 1)
		{
			Squad->NetCopy_ApplyLevel(Bytes[0]);
		}
	}

	const AActor* FindCarrier(const ASquadController& Squad)
	{
		for (const ASquadUnit* const Soldier : Squad.GetSquadUnitsForNetRoster())
		{
			const AActor* const Parent = IsValid(Soldier) ? Soldier->GetAttachParentActor() : nullptr;
			if (IsValid(Parent) && Parent->FindComponentByClass<UCargo>())
			{
				return Parent;
			}
		}
		// Crew and gun are separate replicated actors. Name the gun while the crew is on foot.
		const auto* const Team = Cast<ATeamWeaponController>(&Squad);
		return Team ? Team->GetControlledTeamWeaponNoReport() : nullptr;
	}

	int32 ReadCarrier(const AActor& Actor, uint8, const TArrayView<uint8> Out)
	{
		const auto* const Squad = Cast<ASquadController>(&Actor);
		if (not Squad)
		{
			return 0;
		}
		const AActor* const Carrier = FindCarrier(*Squad);
		const FRTSNetAddress Address = IsValid(Carrier) ? FRTSNetEventNotes::AddressOf(*Carrier) : FRTSNetAddress();
		FRTSNetEvent Buffer;
		FRTSNetEventBytes Writer(Buffer);
		if (not Writer.Address(Address) || Writer.Used() > Out.Num())
		{
			return 0;
		}
		FMemory::Memcpy(Out.GetData(), Buffer.Body, Writer.Used());
		return Writer.Used();
	}

	void ApplyCarrier(AActor& Actor, const TConstArrayView<uint8> Bytes, float)
	{
		auto* const Squad = Cast<ASquadController>(&Actor);
		FRTSNetEventBytes Reader(Bytes.GetData(), Bytes.Num());
		FRTSNetAddress Address;
		if (Squad && Reader.ReadAddress(Address))
		{
			Squad->NetCopy_SetCarrier(Address.Key());
		}
	}

	struct FRegistration
	{
		FRegistration()
		{
			FRTSNetSoldierStateFns::Set(ReadSoldier, ApplySoldier);
			FRTSNetFacetHandlers::Register(ERTSNetFacet::SoldierWeapon, ApplyWeapon);
			FRTSNetFacetHandlers::Register(ERTSNetFacet::Parachute, ApplyParachute);
			FRTSNetLookFields::Register(ERTSNetLookField::Mode, ReadMode, ApplyMode);
			FRTSNetLookFields::Register(ERTSNetLookField::Level, ReadLevel, ApplyLevel);
			FRTSNetLookFields::Register(ERTSNetLookField::Carrier, ReadCarrier, ApplyCarrier);
			FRTSNetEventPlayers::Register(ERTSNetEventType::Knockdown, ERTSNetAddressKind::Soldier, Knockdown);
			FRTSNetEventPlayers::Register(ERTSNetEventType::GrenadeThrow, ERTSNetAddressKind::Soldier,
				UGrenadeComponent::NetCopy_Throw);
			FRTSNetEventPlayers::Register(ERTSNetEventType::GrenadeExplode, ERTSNetAddressKind::Pawn,
				UGrenadeComponent::NetCopy_Explode);
		}
	};
	static const FRegistration Registration;
}

uint8 ASquadController::NetCopy_ReadSquadMode() const
{
	// Only what a guest's copy can hold itself: a returning guest reads this back, and any difference refuses the return.
	const auto* const Team = Cast<ATeamWeaponController>(this);
	return Team ? uint8(Team->GetTeamWeaponState()) : 0;
}

void ASquadController::NetCopy_ApplySquadMode(const uint8 Mode)
{
	const uint8 State = Mode & RTSNetInfantryPlayers::TeamMask;
	auto* const Team = Cast<ATeamWeaponController>(this);
	if (Team && FRTSNetRole::GetIsConnectedClient(*this) && State <= uint8(ETeamWeaponState::Towed))
	{
		Team->NetCopy_SetTeamState(ETeamWeaponState(State));
	}
}

void ATeamWeapon::NetCopy_SetAbandoned(const bool bAbandoned)
{
	if (not FRTSNetRole::GetIsConnectedClient(*this) || bAbandoned == bM_IsAbandoned || not IsUnitAlive())
	{
		return;
	}
	if (bAbandoned)
	{
		OnTeamWeaponAbandoned();
		return;
	}
	OnTeamWeaponRemanned();
}

void ATeamWeaponController::NetCopy_SetTeamState(const ETeamWeaponState State)
{
	if (not FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	const bool bChanged = M_TeamWeaponState != State;
	M_TeamWeaponState = State;
	auto* const Gun = Cast<ATeamWeapon>(NetCopy_GetCarrier());
	if (not IsValid(Gun))
	{
		M_TeamWeapon = nullptr;
		return;
	}
	if (not bChanged && M_TeamWeapon == Gun)
	{
		return;
	}
	M_TeamWeapon = Gun;
	const bool bDeploy = State == ETeamWeaponState::Deploying;
	const bool bPack = State == ETeamWeaponState::Packing;
	Gun->FoldDeployLegs(bDeploy || State == ETeamWeaponState::Ready_Deployed, bDeploy || bPack);
	if (bDeploy)
	{
		Gun->PlayDeployingMontage(false);
	}
	else if (bPack)
	{
		Gun->PlayPackingMontage(false);
	}
}

void ASquadController::NetCopy_ApplyLevel(const uint8 EncodedLevel)
{
	const int32 Level = int32(EncodedLevel) - 1;
	if (not FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	M_NetLevel = Level;
	auto* const Experience = FindComponentByClass<URTSExperienceComp>();
	const bool bRose = IsValid(Experience) && Experience->NetCopy_ApplyLevel(Level);
	if (Level == INDEX_NONE)
	{
		return;
	}
	if (not IsValid(Experience))
	{
		ApplyVeterancyCamoToSquadUnits(Level);
		return;
	}
	if (bRose)
	{
		OnUnitLevelUp(Level, Experience->GetVeterancyIconSet());
		return;
	}
	OnLevelUp_UpdateHealthbarRankIcon(Level, Experience->GetVeterancyIconSet());
	ApplyVeterancyCamoToSquadUnits(Level);
}

void ASquadController::NetCopy_ApplyTargetIcon(const ASquadUnit& Puppet) const
{
	if (not GetIsValidSquadHealthComponent() || not GetIsValidRTSComponent() || not IsValid(Puppet.HealthComponent))
	{
		return;
	}
	const ACPPGameState* const GameState = FRTS_Statics::GetGameState(this);
	if (not IsValid(GameState))
	{
		return;
	}
	// The owner only picks the stat table; the bar takes the colour from the owner it has when it draws.
	const FSquadData Data = GameState->GetSquadDataOfPlayer(RTSComponent->GetOwningPlayer(),
		RTSComponent->GetSubtypeAsSquadSubtype());
	const ETargetTypeIcon Icon = Data.ResistancesAndDamageMlt.TargetTypeIcon;
	SquadHealthComponent->ChangeTargetIconType(Icon);
	// A soldier with armour of its own shows that armour, as OnSquadInitsData_OverwriteArmorAndResistance does.
	const auto& Own = Puppet.OverwriteUnitArmorAndResistance;
	const bool bOwnArmour = Own.ResistancePresetType != EResistancePresetType::None;
	Puppet.HealthComponent->ChangeTargetIconType(bOwnArmour
		? FUnitResistanceDataHelpers::GetResistancePresetOfType(Own.ResistancePresetType, Data.MaxHealth).TargetTypeIcon
		: Icon);
}

bool ASquadController::NetCopy_TryGetLocation(FVector& OutLocation) const
{
	FVector Sum = FVector::ZeroVector;
	int32 NumInSight = 0;
	for (const ASquadUnit* const Soldier : M_TSquadUnits)
	{
		// A hidden soldier (fog, cargo) is not moved: his place is an old one.
		if (IsValid(Soldier) && not Soldier->IsHidden())
		{
			Sum += Soldier->GetActorLocation();
			++NumInSight;
		}
	}
	if (NumInSight == 0)
	{
		return false;
	}
	OutLocation = Sum / NumInSight;
	return true;
}

void ASquadController::NetCopy_FollowSoldiers(const float DeltaSeconds)
{
	FVector Location = FVector::ZeroVector;
	if (not FRTSNetRole::GetIsConnectedClient(*this) || not NetCopy_TryGetLocation(Location))
	{
		return;
	}
	SetActorLocation(Location);
	UpdateHealthBarAnchor(DeltaSeconds);
}

void ASquadController::NetCopy_LeaveRoster(ASquadUnit* Puppet)
{
	if (not FRTSNetRole::GetIsConnectedClient(*this) || not M_TSquadUnits.Remove(Puppet)
		|| not IsValid(Puppet) || not FRTSNetHostEvents::Enabled(GetWorld()) || not GetIsValidSquadHealthComponent())
	{
		return;
	}
	if (auto* const Health = Puppet->FindComponentByClass<USquadUnitHealthComponent>())
	{
		SquadHealthComponent->UnregisterUnit(Health);
	}
	NetCopy_ShowInCargo(M_NetCargo.Get());
}

void ASquadController::NetCopy_ShowInCargo(UCargo* const Cargo)
{
	auto* const Previous = M_NetCargo.Get();
	M_NetCargo = Cargo;
	if (IsValid(Previous) && Previous != Cargo)
	{
		Previous->NetCopy_ShowSquad(*this, false);
	}
	if (IsValid(Cargo))
	{
		Cargo->NetCopy_ShowSquad(*this, true);
	}
}

AActor* ASquadController::NetCopy_GetCarrier() const
{
	if (not M_NetCarrierKey)
	{
		return nullptr;
	}
	FRTSNetEvent Event;
	FRTSNetEventPlayArgs Args;
	Args.World = GetWorld();
	Args.Event = &Event;
	const FRTSNetAddress Address{M_NetCarrierKey >> 2, ERTSNetAddressKind(M_NetCarrierKey & 3)};
	for (TActorIterator<ARTSNetStateChannel> Channel(GetWorld()); Channel; ++Channel)
	{
		Args.Channel = *Channel;
		if (AActor* const Actor = Args.Resolve(Address))
		{
			return Actor;
		}
	}
	return nullptr;
}

void ASquadController::NetCopy_SetCarrier(const uint64 Key)
{
	if (not FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	M_NetCarrierKey = Key;
	NetCopy_RefreshSeats();
}

void ASquadController::NetCopy_RefreshSeats()
{
	auto& Timers = GetWorld()->GetTimerManager();
	Timers.ClearTimer(M_NetSeatRetry);
	if (not FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	AActor* const Carrier = NetCopy_GetCarrier();
	if (M_NetCarrierKey && not IsValid(Carrier))
	{
		constexpr float Retry = 0.1f;
		Timers.SetTimer(M_NetSeatRetry, this, &ASquadController::NetCopy_RefreshSeats, Retry, false);
		return;
	}
	if (auto* const Team = Cast<ATeamWeaponController>(this))
	{
		Team->NetCopy_SetTeamState(Team->GetTeamWeaponState());
	}
	NetCopy_ShowInCargo(IsValid(Carrier) ? Carrier->FindComponentByClass<UCargo>() : nullptr);
	for (auto* const Puppet : M_TSquadUnits)
	{
		if (not IsValid(Puppet))
		{
			continue;
		}
		Puppet->bM_NetCarrierChanged = true;
		Puppet->NetCopy_WakePose();
	}
}

void ASquadUnit::NetCopy_UpdateSeat()
{
	const ASquadController* const Squad = GetSquadControllerChecked();
	AActor* const Carrier = IsValid(Squad) ? Squad->NetCopy_GetCarrier() : nullptr;
	const auto* const Cargo = IsValid(Carrier) ? Carrier->FindComponentByClass<UCargo>() : nullptr;
	if (not IsValid(Cargo))
	{
		DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
		SetIsHiddenInCargo(false);
		return;
	}
	if (auto* const Movement = GetCharacterMovement())
	{
		Movement->Velocity = FVector::ZeroVector;
	}
	Cargo->NetCopy_Seat(*this, M_NetCombat.Extra);
	RTS_FIGHT_WRITE(this, Seat);
}

void UCargo::NetCopy_Seat(ASquadUnit& Soldier, const uint8 Index) const
{
	if (not FRTSNetRole::GetIsConnectedClient(*this) || not M_SocketOccupancy.M_AllCargoSockets.IsValidIndex(Index))
	{
		return;
	}
	auto* const Mesh = GetCargoMesh();
	if (not IsValid(Mesh))
	{
		return;
	}
	const FName Socket = M_SocketOccupancy.M_AllCargoSockets[Index];
	FTransform Transform = GetSocketWorldTransform(Socket);
	Transform.AddToTranslation(GetSeatOffset());
	Transform.SetScale3D(Soldier.GetActorScale3D());
	Soldier.SetActorTransform(Transform);
	Soldier.AttachToComponent(Mesh, FAttachmentTransformRules::KeepWorldTransform, Socket);
	Soldier.SetIsHiddenInCargo(GetHidesUnitsInside());
}

void UCargo::NetCopy_ShowSquad(ASquadController& Squad, const bool bInside)
{
	if (not FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	const int32 Slot = bInside ? AssignSlotForSquad(&Squad) : GetSlotIndexForSquad(&Squad);
	if (bInside)
	{
		M_VacancyState.RegisterSquad(&Squad);
	}
	else
	{
		M_VacancyState.UnregisterSquad(&Squad);
	}
	NetCopy_ShowSlot(Squad, Slot, bInside ? Squad.GetSquadUnitsChecked().Num() : 0, bInside);
	if (not bInside)
	{
		ReleaseSlotForSquad(&Squad);
	}
}

void UCargo::NetCopy_ShowSlot(ASquadController& Squad, const int32 Slot, const int32 Seats, const bool bInside)
{
	const auto* const Unit = Squad.GetRTSComponent();
	// The bar loads later than the unit; it asks for the squads inside once it is there.
	if (Slot == INDEX_NONE || not M_GarrisonHpBarWidget.IsValid() || not IsValid(Unit))
	{
		return;
	}
	const int32 Shown = M_NetSeatsShown.FindRef(&Squad);
	// The widget adds seats for an occupied slot and takes them off for an empty one.
	M_GarrisonHpBarWidget->UpdateGarrisonSlot(Slot, bInside, Unit->GetUnitTrainingOption(), bInside ? Seats - Shown : Shown);
	if (bInside)
	{
		M_NetSeatsShown.Add(&Squad, Seats);
		return;
	}
	M_NetSeatsShown.Remove(&Squad);
}

void UCargo::NetCopy_ShowSquadsInside()
{
	if (not FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	M_NetSeatsShown.Reset();
	const auto Inside = M_VacancyState.M_InsideSquads.Array();
	for (const auto& Squad : Inside)
	{
		if (IsValid(Squad))
		{
			NetCopy_ShowSquad(*Squad, true);
		}
	}
}
