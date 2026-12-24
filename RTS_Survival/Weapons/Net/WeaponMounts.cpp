// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Weapons/Net/WeaponPlayers.h"
#include "RTS_Survival/Weapons/Net/RackReplay.h"
#include "RTS_Survival/Weapons/Net/WeaponReplayMath.h"
#include "Containers/StaticArray.h"
#include "EngineUtils.h"
#include "RTS_Survival/Game/Net/Events/RTSNetMountTargets.h"
#include "RTS_Survival/Weapons/Turret/Embedded/EmbeddedTurretsMaster.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "RTS_Survival/Weapons/Turret/StandaloneTurret/StandaloneTurret.h"
#include "RTS_Survival/Weapons/HullWeaponComponent/HullWeaponComponent.h"
#include "RTS_Survival/Weapons/AircraftWeapon/AircraftWeapon.h"
#include "RTS_Survival/Weapons/InfantryWeapon/InfantryWeaponMaster.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/AttachedWeaponAbilityComponent/AttachedWeaponAbilityComponent.h"

FRTSNetAddress FRTSNetMountTargets::Resolve(const AActor& Target)
{
	if (not M_Active)
	{
		return FRTSNetEventNotes::AddressOf(Target);
	}
	const FObjectKey Key(&Target);
	auto& Entry = M_Active->M_Entries[GetTypeHash(Key) % Slots];
	if (Entry.Target != Key)
	{
		Entry.Target = Key;
		Entry.Address = M_Active->M_Channel.EventAddress(Target);
	}
	return Entry.Address;
}

// Use the existing turret friendship to avoid copying two arrays for every polled slot.
UObject* ACPPTurretsMaster::NetMountAt(const ATankMaster& Tank, const int32 Index, bool* OutPastEnd)
{
	if (OutPastEnd)
	{
		*OutPastEnd = Index >= Tank.Turrets.Num() + Tank.HullWeapons.Num();
	}
	if (Tank.Turrets.IsValidIndex(Index))
	{
		return Tank.Turrets[Index];
	}
	const int32 HullIndex = Index - Tank.Turrets.Num();
	return Tank.HullWeapons.IsValidIndex(HullIndex) ? Tank.HullWeapons[HullIndex] : nullptr;
}

ACPPTurretsMaster* ABuildingExpansion::NetMountAt(int32 Index) const
{
	for (const auto& Entry : M_TTurrets)
	{
		ACPPTurretsMaster* const Turret = Entry.Get();
		if (Turret && Index-- == 0)
		{
			return Turret;
		}
	}
	return nullptr;
}

namespace RTSWeaponReplay
{
	/** @brief A gun that belongs to an ability, such as a mortar on the hull. Only its shots are sent, never an aim. */
	UObject* AbilityMount(const ATankMaster& Tank, const int32 Index)
	{
		TInlineComponentArray<UAttachedWeaponAbilityComponent*> Guns(&Tank);
		// Components are not kept in one order, and both sides must count alike.
		Guns.Sort([](const UAttachedWeaponAbilityComponent& Left, const UAttachedWeaponAbilityComponent& Right)
		{
			const uint8 LeftType = uint8(Left.GetAttachedWeaponAbilityType());
			const uint8 RightType = uint8(Right.GetAttachedWeaponAbilityType());
			return LeftType != RightType ? LeftType < RightType : Left.GetName() < Right.GetName();
		});
		// From the last number down, so a turret the guest has not mounted yet does not shift them.
		const int32 Slot = MountMask - Index;
		return Guns.IsValidIndex(Slot) ? Guns[Slot] : nullptr;
	}

	UObject* Mount(const AActor& Owner, const int32 Index)
	{
		if (const auto* Tank = Cast<ATankMaster>(&Owner))
		{
			bool bPastEnd = false;
			UObject* const Gun = ACPPTurretsMaster::NetMountAt(*Tank, Index, &bPastEnd);
			return bPastEnd ? AbilityMount(*Tank, Index) : Gun;
		}
		if (const auto* Expansion = Cast<ABuildingExpansion>(&Owner))
		{
			return Expansion->NetMountAt(Index);
		}
		if (Owner.Implements<UWeaponOwner>())
		{
			return Index == 0 ? const_cast<AActor*>(&Owner) : nullptr;
		}
		TInlineComponentArray<UAircraftWeapon*> Guns(&Owner);
		return Guns.IsValidIndex(Index) ? Guns[Index] : nullptr;
	}

	FRTSNetWeaponSource Source(const UWeaponState& State)
	{
		FRTSNetWeaponSource Result;
		UObject* const Gun = State.GetWeaponOwnerObject();
		if (not IsValid(Gun))
		{
			return Result;
		}
		const AActor* Owner = Cast<AActor>(Gun);
		if (const auto* Component = Cast<UActorComponent>(Gun))
		{
			Owner = Component->GetOwner();
		}
		if (const auto* Turret = Cast<ACPPTurretsMaster>(Gun))
		{
			const auto* Parent = Cast<AActor>(Turret->NetCopy_GetOwner());
			if (IsValid(Parent) && (Parent->IsA<ATankMaster>() || Parent->IsA<ABuildingExpansion>()))
			{
				Owner = Parent;
			}
		}
		if (const auto* Infantry = Cast<AInfantryWeaponMaster>(Gun))
		{
			Owner = Infantry->GetParentActor();
			if (not IsValid(Owner))
			{
				Owner = Infantry->GetAttachParentActor();
			}
		}
		if (not IsValid(Owner))
		{
			return Result;
		}
		for (int32 Index = 0; Index <= MountMask; ++Index)
		{
			if (Owner->IsA<ASquadUnit>() || Mount(*Owner, Index) == Gun)
			{
				Result.Owner = Owner;
				if (const auto* const Soldier = Cast<ASquadUnit>(Owner))
				{
					Result.Revision = Soldier->NetCopy_WeaponRevision();
					Result.bHiddenSoldier = Soldier->IsHidden() && not Soldier->GetActorEnableCollision();
				}
				Result.Weapon = FRTSNetAddress::WeaponByte(Index, State.NetCopy_WeaponIndex());
				break;
			}
		}
		return Result;
	}

	UWeaponState* Weapon(AActor* Owner, const uint8 Packed)
	{
		if (not IsValid(Owner))
		{
			return nullptr;
		}
		if (auto* Soldier = Cast<ASquadUnit>(Owner))
		{
			return Soldier->GetWeaponState();
		}
		auto* const Gun = Cast<IWeaponOwner>(Mount(*Owner, Packed & MountMask));
		if (not Gun)
		{
			return nullptr;
		}
		const auto Weapons = Gun->GetWeapons();
		for (UWeaponState* State : Weapons)
		{
			if (IsValid(State) && State->NetCopy_WeaponIndex() == ((Packed >> 3) & MountMask))
			{
				return State;
			}
		}
		return nullptr;
	}

	template<typename TWeapons>
	int32 Encode(const FWeaponTargetingData& Data, const TWeapons& Weapons, const bool bAligned,
	             const float Yaw, const TArrayView<uint8> Out)
	{
		const AActor* const Target = Data.GetTargetActor();
		const auto Address = IsValid(Target) ? FRTSNetMountTargets::Resolve(*Target) : FRTSNetAddress();
		const bool bPoint = Data.GetMode() == ETargetMode::Ground || IsValid(Target);
		const uint8 Goal = Address.Id ? ActorGoal : bPoint ? PointGoal : 0;
		bool bLoop = false;
		for (const UWeaponState* State : Weapons)
		{
			bLoop |= IsValid(State) && State->NetCopy_IsLoopFiring();
		}
		const FVector Point = Goal == PointGoal && IsValid(Target) ? Target->GetActorLocation() : Data.NetGroundPoint();
		return PackAim(Out, Goal, Address, Point, Yaw, bLoop, bAligned);
	}

	AActor* Resolve(UWorld* World, const FRTSNetAddress Address)
	{
		for (TActorIterator<ARTSNetStateChannel> Channel(World); Channel; ++Channel)
		{
			FRTSNetEvent Event;
			Event.Generation = uint8(Channel->GetClientSquads().GetRosterGeneration());
			FRTSNetEventPlayArgs Args;
			Args.World = World;
			Args.Channel = *Channel;
			Args.Event = &Event;
			return Args.Resolve(Address);
		}
		return nullptr;
	}

	template<typename TWeapons>
	TOptional<float> ApplyGoal(UWorld* World, const TConstArrayView<uint8> Bytes,
	                           TWeakObjectPtr<AActor>& Actor, FWeaponTargetingData& Data, const TWeapons& Weapons)
	{
		FRTSNetEventBytes Reader(Bytes.GetData(), Bytes.Num());
		const uint8 Flags = uint8(Reader.Take());
		const uint8 Goal = Flags & (ActorGoal | PointGoal);
		FRTSNetAddress Target;
		AActor* const Resolved = Goal == ActorGoal && Reader.ReadAddress(Target) ? Resolve(World, Target) : nullptr;
		const FVector Point = IsValid(Resolved) ? Resolved->GetActorLocation() :
			Goal == PointGoal ? Reader.ReadPoint() : FVector::ZeroVector;
		TOptional<float> Yaw;
		if (Flags & HasYaw)
		{
			Yaw = FRotator::DecompressAxisFromByte(uint8(Reader.Take()));
		}
		if (not Reader.Good())
		{
			return {};
		}
		Actor = Resolved;
		if (IsValid(Resolved) || Goal == PointGoal)
		{
			Data.SetTargetGround(Point);
		}
		else
		{
			Data.ResetTarget();
		}
		const auto Snapshot = Weapons;
		for (UWeaponState* State : Snapshot)
		{
			if (IsValid(State))
			{
				State->NetCopy_TrackLoopActor(Resolved);
				State->NetCopy_SetLoopFiring((Flags & Loop) != 0 && (IsValid(Resolved) || Goal == PointGoal), Point);
			}
		}
		return Yaw;
	}

	int32 ReadMount(const AActor& Owner, const uint8 Index, const TArrayView<uint8> Out)
	{
		const auto* const Tank = Cast<ATankMaster>(&Owner);
		const auto* const Expansion = Cast<ABuildingExpansion>(&Owner);
		if (Index > MountMask || (not Tank && not Expansion &&
			(Index != 0 || (not Owner.IsA<ACPPTurretsMaster>() && not Owner.IsA<AStandaloneTurret>()))))
		{
			return INDEX_NONE;
		}
		bool bPastEnd = false;
		UObject* const Gun = Tank ? ACPPTurretsMaster::NetMountAt(*Tank, Index, &bPastEnd) : Mount(Owner, Index);
		if (bPastEnd || (Expansion && not Gun))
		{
			return INDEX_NONE;
		}
		int32 Size = 0;
		if (const auto* Turret = Cast<ACPPTurretsMaster>(Gun))
		{
			Size = Turret->NetCopy_ReadAim(Out);
		}
		else if (const auto* Hull = Cast<UHullWeaponComponent>(Gun))
		{
			Size = Hull->NetCopy_ReadAim(Out);
		}
		else if (const auto* Standalone = Cast<AStandaloneTurret>(Gun))
		{
			Size = Standalone->NetCopy_ReadAim(Out);
		}
		if (Size)
		{
			Out[0] |= Index;
		}
		return Size;
	}

	// Client: the last aim per mount slot of units that can change guns. A slot always means the host's current order.
	using FAimRows = TStaticArray<TArray<uint8>, MountMask + 1>;
	TMap<TWeakObjectPtr<const AActor>, FAimRows> LastAims;

	void RememberAim(const AActor& Owner, const TConstArrayView<uint8> Bytes)
	{
		if (not Owner.IsA<ATankMaster>() && not Owner.IsA<ABuildingExpansion>())
		{
			return;
		}
		const TWeakObjectPtr<const AActor> Key(&Owner);
		if (not LastAims.Contains(Key))
		{
			for (auto It = LastAims.CreateIterator(); It; ++It)
			{
				if (not It.Key().IsValid())
				{
					It.RemoveCurrent();
				}
			}
		}
		auto& Row = LastAims.FindOrAdd(Key)[Bytes[0] & MountMask];
		Row.Reset();
		Row.Append(Bytes.GetData(), Bytes.Num());
	}

	void ApplyMount(AActor& Owner, const TConstArrayView<uint8> Bytes, const float Late)
	{
		if (Bytes.IsEmpty() || not FRTSNetRole::GetIsConnectedClient(Owner))
		{
			return;
		}
		RememberAim(Owner, Bytes);
		UObject* const Gun = Mount(Owner, Bytes[0] & MountMask);
		if (auto* Turret = Cast<ACPPTurretsMaster>(Gun))
		{
			Turret->NetCopy_ApplyAim(Bytes, Late);
		}
		else if (auto* Hull = Cast<UHullWeaponComponent>(Gun))
		{
			Hull->NetCopy_ApplyAim(Bytes, Late);
		}
		else if (auto* Standalone = Cast<AStandaloneTurret>(Gun))
		{
			Standalone->NetCopy_ApplyAim(Bytes, Late);
		}
	}

	void ReapplyMounts(AActor& Owner)
	{
		// Rockets are counted in mount order as well.
		RTSRackReplay::Ready(&Owner);
		const auto* const Known = LastAims.Find(TWeakObjectPtr<const AActor>(&Owner));
		if (not Known)
		{
			return;
		}
		// Applying stores the row again.
		const FAimRows Rows = *Known;
		for (const auto& Row : Rows)
		{
			ApplyMount(Owner, Row, 0.f);
		}
	}

	void RegisterMounts()
	{
		FRTSNetMountAimFns::Set(ReadMount, ApplyMount);
	}
}

int32 ACPPTurretsMaster::NetCopy_ReadAim(const TArrayView<uint8> Out) const
{
	const auto* Root = GetRootComponent();
	const auto* Embedded = Cast<AEmbeddedTurretsMaster>(this);
	const float Yaw = Embedded && Embedded->NetCopy_HasPivot() ? Embedded->NetCopy_Yaw() :
		Root ? Root->GetRelativeRotation().Yaw : 0.f;
	return RTSWeaponReplay::Encode(TargetingData, M_TWeapons, bM_IsRotatedToEngage, Yaw, Out);
}

void ACPPTurretsMaster::NetCopy_ApplyAim(const TConstArrayView<uint8> Bytes, const float Late)
{
	const auto Yaw = RTSWeaponReplay::ApplyGoal(GetWorld(), Bytes, M_NetAimActor, TargetingData, M_TWeapons);
	auto* Root = GetRootComponent();
	auto* Embedded = Cast<AEmbeddedTurretsMaster>(this);
	if (Yaw && Embedded && Embedded->NetCopy_HasPivot())
	{
		const float Current = Embedded->NetCopy_Yaw();
		if (RTSWeaponReplay::CorrectYaw(Current, *Yaw))
		{
			Embedded->NetCopy_SetYaw(Current + 0.5f * FMath::FindDeltaAngleDegrees(Current, *Yaw));
		}
	}
	else if (Yaw && not Embedded && IsValid(Root))
	{
		auto Rotation = Root->GetRelativeRotation();
		if (RTSWeaponReplay::CorrectYaw(Rotation.Yaw, *Yaw))
		{
			Rotation.Yaw = GetNextLocalYaw(Rotation.Yaw, *Yaw, 0.5 * FMath::Abs(FMath::FindDeltaAngleDegrees(Rotation.Yaw, double(*Yaw))));
			Root->SetRelativeRotation(Rotation);
		}
	}
	if (TargetingData.GetMode() == ETargetMode::None)
	{
		SetIdleFrontTarget();
		return;
	}
	NetCopy_TrackGoal();
}

void ACPPTurretsMaster::NetCopy_TrackGoal()
{
	if (TargetingData.GetMode() != ETargetMode::Ground || not NetCopy_HasAimPivot())
	{
		return;
	}
	if (const auto* Actor = M_NetAimActor.Get())
	{
		TargetingData.SetTargetGround(Actor->GetActorLocation());
	}
	const FVector Point = TargetingData.NetGroundPoint();
	SteerTowardLocationWithoutTarget(Point);
	SteeringState.M_TargetDirection = (Point - GetTurretTransform().GetLocation()).GetSafeNormal();
	UpdateTargetPitchCPP(FMath::Clamp(float(SteeringState.M_TargetDirection.Rotation().Pitch), M_MinTurretPitch, M_MaxTurretPitch));
}

void ACPPTurretsMaster::NetCopy_Snap(const FRotator& Direction)
{
	if (not FRTSNetRole::GetIsConnectedClient(*this) || not NetCopy_HasAimPivot())
	{
		return;
	}
	const FVector Origin = GetTurretTransform().GetLocation();
	constexpr float AimDistance = 1000.f;
	SteerTowardLocationWithoutTarget(Origin + Direction.Vector() * AimDistance);
	const float Speed = GetTurretRotationSpeed();
	if (Speed > 0.f)
	{
		RotateTurret(360.f / Speed);
	}
	UpdateTargetPitchCPP(FMath::Clamp(float(Direction.Pitch), M_MinTurretPitch, M_MaxTurretPitch));
}

int32 UHullWeaponComponent::NetCopy_ReadAim(const TArrayView<uint8> Out) const
{
	return RTSWeaponReplay::Encode(M_TargetingData, M_TWeapons, false, 0.f, Out);
}

void UHullWeaponComponent::NetCopy_ApplyAim(const TConstArrayView<uint8> Bytes, const float Late)
{
	RTSWeaponReplay::ApplyGoal(GetWorld(), Bytes, M_NetAimActor, M_TargetingData, M_TWeapons);
	OnUpdateMeshOrientation();
}

int32 AStandaloneTurret::NetCopy_ReadAim(const TArrayView<uint8> Out) const
{
	return RTSWeaponReplay::Encode(M_TargetingData, M_Weapons, M_AimState.bIsAlignedToTarget, M_AimState.CurrentYawDegrees, Out);
}

void AStandaloneTurret::NetCopy_ApplyAim(const TConstArrayView<uint8> Bytes, const float Late)
{
	const auto Yaw = RTSWeaponReplay::ApplyGoal(GetWorld(), Bytes, M_NetAimActor, M_TargetingData, M_Weapons);
	if (Yaw && RTSWeaponReplay::CorrectYaw(M_AimState.CurrentYawDegrees, *Yaw))
	{
		M_AimState.CurrentYawDegrees += 0.5f * FMath::FindDeltaAngleDegrees(M_AimState.CurrentYawDegrees, *Yaw);
	}
	UpdateAimSolution();
}

bool ACPPTurretsMaster::NetCopy_HasAimPivot() const
{
	const auto* Embedded = Cast<AEmbeddedTurretsMaster>(this);
	return Embedded ? Embedded->NetCopy_HasPivot() : GetIsValidSceneSkeletalMesh();
}

bool FRTSResumeAim::Snap(const AActor& Owner, const FRTSNetEvent& Event)
{
	using namespace RTSWeaponReplay;
	auto* const Gun = Mount(Owner, Event.SubKey());
	if (not IsValid(Gun) || not Event.Size)
	{
		return false;
	}
	const bool bAligned = (Event.Body[0] & Aligned) != 0;
	const bool bYaw = (Event.Body[0] & HasYaw) != 0;
	const float Yaw = FRotator::DecompressAxisFromByte(Event.Body[Event.Size - 1]);
	if (auto* const Standalone = Cast<AStandaloneTurret>(Gun))
	{
		Standalone->M_AimState.bIsAlignedToTarget = bAligned;
		if (bYaw)
		{
			Standalone->M_AimState.CurrentYawDegrees = Yaw;
		}
		return true;
	}
	auto* const Turret = Cast<ACPPTurretsMaster>(Gun);
	if (not Turret)
	{
		return Gun->IsA<UHullWeaponComponent>();
	}
	Turret->bM_IsRotatedToEngage = bAligned;
	if (not bYaw)
	{
		return true;
	}
	if (auto* const Pivot = Cast<AEmbeddedTurretsMaster>(Gun); Pivot && Pivot->NetCopy_HasPivot())
	{
		Pivot->NetCopy_SetYaw(Yaw);
		return true;
	}
	auto* const Root = Turret->GetRootComponent();
	if (not IsValid(Root))
	{
		return false;
	}
	auto Rotation = Root->GetRelativeRotation();
	Rotation.Yaw = Yaw;
	Root->SetRelativeRotation(Rotation);
	return true;
}

namespace RTSWeaponReplay
{
	bool SameAim(const FRTSNetEvent& Expected, const FRTSNetEvent& Actual, const int32 Size)
	{
		return Size > 0 && Size <= Actual.Capacity && Size == Expected.Size
			&& FMemory::Memcmp(Expected.Body, Actual.Body, Size) == 0;
	}
}

bool FRTSResumeAim::Observe(const AActor& Owner, FRTSNetEvent& Event)
{
	using namespace RTSWeaponReplay;
	const uint8 Index = Event.SubKey();
	FRTSNetEvent Actual;
	const int32 Size = ReadMount(Owner, Index, MakeArrayView(Actual.Body));
	if (Size <= 0 || Size > Actual.Capacity)
	{
		return false;
	}
	if ((Event.Body[0] & ActorGoal) == 0)
	{
		return SameAim(Event, Actual, Size);
	}
	// The aim component tracks actors as ground points plus a weak actor reference.
	// Resolve the supplied address independently before using it as the canonical identity.
	auto* const Gun = Mount(Owner, Index);
	const auto* const Turret = Cast<ACPPTurretsMaster>(Gun);
	const auto* const Standalone = Cast<AStandaloneTurret>(Gun);
	const auto* const Hull = Cast<UHullWeaponComponent>(Gun);
	const auto* const Bound = Turret ? Turret->M_NetAimActor.Get() : Standalone ? Standalone->M_NetAimActor.Get()
		: Hull ? Hull->M_NetAimActor.Get() : nullptr;
	FRTSNetEventBytes Reader(Event.Body, Event.Size);
	Reader.Skip(1);
	FRTSNetAddress Address;
	if (not Bound || not Reader.ReadAddress(Address) || Resolve(Owner.GetWorld(), Address) != Bound
		|| not (Actual.Body[0] & PointGoal))
	{
		return false;
	}
	const float Yaw = FRotator::DecompressAxisFromByte(Actual.Body[Size - 1]);
	const int32 Length = PackAim(MakeArrayView(Actual.Body), ActorGoal, Address, FVector::ZeroVector, Yaw,
		(Actual.Body[0] & Loop) != 0, (Actual.Body[0] & Aligned) != 0);
	Actual.Body[0] |= Index;
	return SameAim(Event, Actual, Length);
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSAimReadbackTest, "RTS.Net.Resume.AimReadback",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSAimReadbackTest::RunTest(const FString&)
{
	FRTSNetEvent Expected;
	Expected.Size = 3;
	Expected.Body[2] = 45;
	FRTSNetEvent Observed = Expected;
	TestTrue(TEXT("Identical aim"), RTSWeaponReplay::SameAim(Expected, Observed, Expected.Size));
	++Observed.Body[2];
	TestFalse(TEXT("Same length, changed yaw"), RTSWeaponReplay::SameAim(Expected, Observed, Expected.Size));
	TestFalse(TEXT("Truncated"), RTSWeaponReplay::SameAim(Expected, Expected, Expected.Size - 1));
	return true;
}
#endif
