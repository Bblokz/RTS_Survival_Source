#include "RTSOrderCodec.h"
#include "../Garrison/RTSGarrison.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Net/PDMergeNet.h"

namespace RTSOrderShape
{
	using T = ERTSPlayerCommandType;
	using K = ERTSUnitOrderKind;
	using A = EAbilityID;
	using namespace RTSPlayerCommandFlags;
	constexpr A Abilities[] =
	{
		A::IdNoAbility, A::IdStop, A::IdDigIn, A::IdReinforceSquad, A::IdFireRockets, A::IdCancelRocketFire,
		A::IdReturnToBase, A::IdExitCargo, A::IdDetachTow, A::IdActivateShield, A::IdBreakCover,
		A::IdEnterCoverAndHold, A::IdCancelThrowGrenade, A::IdCancelAimAbility, A::IdSwapTurret,
		A::IdApplyBehaviour, A::IdActivateMode, A::IdDisableMode, A::IdReturnCargo, A::IdSwitchWeapon,
		A::IdCrewRepair, A::IdHeal, A::IdResearchTechnology, A::IdConvertToVehicle, A::IdPickUpBridge, A::IdRetreat,
		A::IdAttackGround, A::IdReverseMove, A::IdPatrol, A::IdMarch, A::IdGrapple, A::IdThrowGrenade,
		A::IdAimAbility, A::IdAttachedWeapon, A::IdRotateTowards, A::IdAttack, A::IdRepair, A::IdHeal,
		A::IdHarvestResource, A::IdScavenge, A::IdPickupItem, A::IdCapture, A::IdEnterCargo,
		A::IdManAbandonedTeamWeapon, A::IdTowActor, A::IdReturnCargo, A::IdReturnToBase, A::IdFieldConstruction,
		A::IdCreateBuilding, A::IdPDMerge, A::IdPDGift
	};
	constexpr uint16 Movement = ResetQueue | AttackMove | ForceFinalRotation;
	constexpr uint16 Masks[] =
	{
		Movement, Movement, ResetQueue, 0, 0, 0, Enable, 0, 0, Enable, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, AbilityLine
	};
	static_assert(UE_ARRAY_COUNT(Abilities) == int32(K::PDGift) + 1);
	static_assert(UE_ARRAY_COUNT(Masks) == int32(T::ExecuteGlobalAbility) + 1);
	constexpr int32 Turn = 65536;
	constexpr double Degrees = 360.;
	constexpr int32 AddressBytes = 20;
	constexpr int32 PointBytes = 12;

	bool ValidFields(const FRTSOrderIntent& Order)
	{
		const T Type = Order.Type;
		const bool bTrainer = (Type >= T::TrainerQueueAdd && Type <= T::SetRallyPoint) || Type == T::TrainerQueueFieldDefense;
		const bool bExpansion = Type >= T::StartBxpConstruction && Type <= T::CancelBxpConstruction;
		const bool bLine = Type == T::StartFieldTrench || Type == T::StartBarrierLine;
		const bool bOption = (bTrainer && Type != T::SetRallyPoint) || Type == T::SetTrenchModification
			|| Type == T::SetWeaponShellType || Type == T::StartBxpConstruction || Type == T::SellActor;
		const bool bPatrol = Order.Kind == K::PatrolToLocation || Order.Kind == K::MarchToLocation;
		if ((bPatrol && Order.Subtype > 3) || (Order.Kind == K::RotateTowards && Order.Subtype > 1))
		{
			return false;
		}
		const bool bSubtype = bPatrol || Order.Kind == K::RotateTowards || Type <= T::MoveSquadsPlanned || FRTSOrderCodec::HasSubtype(Order.Kind)
			|| (Type >= T::SetAggroStance && Type <= T::SetResourceConversionEnabled)
			|| Type == T::SetRallyPoint || Type == T::StartResearch || Type == T::ExecuteGlobalAbility
			|| (Type >= T::SetWeaponShellType && Type <= T::StartBxpConstruction);
		if (Type <= T::MoveSquadsPlanned && Order.Subtype == FRTSGarrison::WindowMove)
		{
			return Order.Revision && Order.Flags == ResetQueue && not Order.Option && not Order.Component
				&& Order.Anchors.IsEmpty() && Order.Point.IsZero() && Order.Yaw == 0.;
		}
		const bool bComponent = bTrainer || bLine || Type == T::SetWeaponShellType;
		if ((not bOption && Order.Option) || (not bSubtype && Order.Subtype) || Order.Subtype > MAX_uint8
			|| (not bComponent && Order.Component) || (not bExpansion && Type != T::SetTrenchModification && Order.Revision))
		{
			return false;
		}
		if (bLine)
		{
			return Order.Subtype <= uint16(Type == T::StartBarrierLine) && Order.Anchors.Num() >= 2 && Order.Anchors.Num() <= RTSOrders::MaxAnchors;
		}
		if (Type <= T::MoveSquadsPlanned)
		{
			return Order.Subtype <= 3 && Order.Anchors.Num() <= 1;
		}
		return Order.Anchors.Num() == ((Order.Flags & AbilityLine) ? 1 : 0);
	}

	bool Valid(const FRTSOrderIntent& Order)
	{
		if (Order.Kind == K::PDMerge || Order.Kind == K::PDGift)
		{
			return PDMerge::Net::ValidateIntent(Order);
		}
		const T Type = Order.Type;
		if (Type > T::ExecuteGlobalAbility || Order.Kind > K::CreateBuildingAtLocation || Order.PDMergeOffer
			|| (Type == T::UnitOrder) != (Order.Kind != K::None)
			|| (Order.Flags & ~FRTSOrderCodec::AllowedFlags(Type)) || not ValidFields(Order))
		{
			return false;
		}
		if ((Type == T::SetAggroStance && (not Order.Subtype || Order.Subtype > 2))
			|| (Type == T::SetTargetPreference && Order.Subtype > 5)
			|| (Type == T::SetRallyPoint && Order.Subtype > 6)
			|| (Type == T::SetWeaponShellType && (not Order.Subtype || Order.Subtype > 9)))
		{
			return false;
		}
		const bool bSeat = Type == T::StartResearch || Type == T::ExecuteGlobalAbility;
		const int32 Count = Order.Sources.Num();
		if (Type <= T::SetResourceConversionEnabled ? Count < 1 || Count > RTSOrders::MaxSources : Count != (bSeat ? 0 : 1))
		{
			return false;
		}
		if (((Type >= T::StartBxpConstruction && Type <= T::CancelBxpConstruction) || Type == T::SetTrenchModification)
			&& Order.Revision != Order.Sources[0].Capability)
		{
			return false;
		}
		const bool bTarget = FRTSOrderCodec::ActorTarget(Order.Kind) || (Type == T::SetRallyPoint && Order.Subtype);
		if (bTarget ? not Order.Target.Valid() : Order.Target.Address.Id != 0)
		{
			return false;
		}
		TSet<uint64> Seen;
		for (const auto& Source : Order.Sources)
		{
			if (not Source.Valid() || Seen.Contains(Source.Address.Key()) || Source.Address.Kind == ERTSNetAddressKind::Soldier)
			{
				return false;
			}
			Seen.Add(Source.Address.Key());
		}
		return true;
	}

	bool Point(FRTSStartWire& Wire, const FVector& Position)
	{
		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			const double Value = Position[Axis];
			if (not FMath::IsFinite(Value) || Value < MIN_int32 || Value > MAX_int32)
			{
				return false;
			}
			Wire.Put(uint32(FMath::RoundToInt64(Value)));
		}
		return true;
	}

	FVector ReadPoint(FRTSStartWire& Wire)
	{
		const int32 East = int32(Wire.Number());
		const int32 North = int32(Wire.Number());
		return FVector(East, North, int32(Wire.Number()));
	}
}

bool FRTSOrderAddress::Valid() const
{
	return Address.Id && Address.IsWellFormed() && Incarnation && Ownership && Capability;
}

bool FRTSOrderAddress::Matches(const FRTSOrderAddress& Other) const
{
	return Address.Key() == Other.Address.Key() && Incarnation == Other.Incarnation
		&& Ownership == Other.Ownership && Capability == Other.Capability;
}

void FRTSOrderAddress::Write(FRTSStartWire& Wire) const
{
	Wire.Put(Address.Key(), 8);
	Wire.Put(Incarnation);
	Wire.Put(Ownership);
	Wire.Put(Capability);
}

FRTSOrderAddress FRTSOrderAddress::Read(FRTSStartWire& Wire)
{
	const uint64 Key = Wire.Read(8);
	FRTSOrderAddress Result;
	Result.Address.Kind = ERTSNetAddressKind(Key & 3);
	Result.Address.Id = Key >> 2;
	Result.Incarnation = Wire.Number();
	Result.Ownership = Wire.Number();
	Result.Capability = Wire.Number();
	return Result;
}

EAbilityID FRTSOrderCodec::Ability(const ERTSUnitOrderKind Kind)
{
	return Kind <= ERTSUnitOrderKind::PDGift ? RTSOrderShape::Abilities[uint8(Kind)] : EAbilityID::IdNoAbility;
}

uint16 FRTSOrderCodec::AllowedFlags(const ERTSPlayerCommandType Type)
{
	return Type <= ERTSPlayerCommandType::ExecuteGlobalAbility ? RTSOrderShape::Masks[uint8(Type)] : 0;
}

bool FRTSOrderCodec::HasPoint(const FRTSOrderIntent& Order)
{
	using namespace RTSOrderShape;
	return Order.Type <= T::MoveSquadsPlanned || (Order.Kind >= K::RetreatToLocation && Order.Kind <= K::RotateTowards)
		|| Order.Kind == K::FieldConstruction || Order.Kind == K::CreateBuildingAtLocation
		|| Order.Kind == K::PDGift || Order.Type == T::SetRallyPoint || Order.Type == T::TrainerQueueFieldDefense
		|| Order.Type == T::SetTrenchModification || Order.Type == T::StartBxpConstruction || Order.Type == T::ExecuteGlobalAbility;
}

bool FRTSOrderCodec::ActorTarget(const ERTSUnitOrderKind Kind)
{
	using K = ERTSUnitOrderKind;
	return (Kind >= K::AttackActor && Kind <= K::ChangeHomeAirfield) || Kind == K::PDMerge;
}

bool FRTSOrderCodec::HasSubtype(const ERTSUnitOrderKind Kind)
{
	using K = ERTSUnitOrderKind;
	return (Kind >= K::CancelThrowingGrenade && Kind <= K::DisableModeAbility)
		|| (Kind >= K::ThrowGrenade && Kind <= K::FireAttachedWeaponAbility)
		|| Kind == K::CrewRepair || Kind == K::ResearchTechnology || Kind == K::TowActor || Kind == K::FieldConstruction
		|| Kind == K::PDGift;
}

bool FRTSOrderCodec::Encode(const FRTSOrderIntent& Order, TArray<uint8>& Bytes)
{
	using namespace RTSOrderShape;
	if (not Valid(Order) || not FMath::IsFinite(Order.Yaw) || FMath::Abs(Order.Yaw) > Degrees || Order.Point.ContainsNaN())
	{
		return false;
	}
	FRTSStartWire Wire;
	Wire.Put(uint8(Order.Type), 1);
	Wire.Put(uint8(Order.Kind), 1);
	Wire.Put(Order.Flags, 2);
	Wire.Put(uint8(Ability(Order.Kind)), 1);
	Wire.Put(Order.Subtype, 1);
	Wire.Put(Order.Component, 2);
	Wire.Put(Order.Option, 2);
	Wire.Put(Order.Revision);
	Wire.Put(Order.Sources.Num(), 2);
	Wire.Put(Order.Anchors.Num(), 2);
	for (const auto& Source : Order.Sources)
	{
		Source.Write(Wire);
	}
	if (Order.Target.Address.Id)
	{
		Order.Target.Write(Wire);
	}
	if (HasPoint(Order))
	{
		if (not Point(Wire, Order.Point))
		{
			return false;
		}
		Wire.Put(uint16(FMath::RoundToInt(Order.Yaw * Turn / Degrees)), 2);
	}
	for (const FVector& Anchor : Order.Anchors)
	{
		if (not Point(Wire, Anchor))
		{
			return false;
		}
	}
	if (Order.Kind == K::PDMerge)
	{
		TArray<uint8> OfferBytes;
		if (not PDMerge::Net::WriteOffer(*Order.PDMergeOffer, OfferBytes))
		{
			return false;
		}
		Wire.Data.Append(OfferBytes);
	}
	Bytes = MoveTemp(Wire.Data);
	return true;
}

bool FRTSOrderCodec::Decode(const TArray<uint8>& Bytes, FRTSOrderIntent& Intent)
{
	using namespace RTSOrderShape;
	if (Bytes.Num() > RTSOrders::MaxBytes)
	{
		return false;
	}
	FRTSStartWire Wire;
	Wire.Data = Bytes;
	FRTSOrderIntent Order;
	Order.Type = T(Wire.Read(1));
	Order.Kind = K(Wire.Read(1));
	Order.Flags = uint16(Wire.Read(2));
	const auto Declared = A(Wire.Read(1));
	Order.Subtype = uint16(Wire.Read(1));
	Order.Component = uint16(Wire.Read(2));
	Order.Option = uint16(Wire.Read(2));
	Order.Revision = Wire.Number();
	const int32 Sources = int32(Wire.Read(2));
	const int32 Anchors = int32(Wire.Read(2));
	if (not Wire.bValid || Order.Kind > K::PDGift || Sources > RTSOrders::MaxSources || Anchors > RTSOrders::MaxAnchors
		|| Declared != Ability(Order.Kind) || Sources * AddressBytes + Anchors * PointBytes > Bytes.Num() - Wire.Cursor)
	{
		return false;
	}
	for (int32 Index = 0; Index < Sources; ++Index)
	{
		Order.Sources.Add(FRTSOrderAddress::Read(Wire));
	}
	if (ActorTarget(Order.Kind) || (Order.Type == T::SetRallyPoint && Order.Subtype))
	{
		Order.Target = FRTSOrderAddress::Read(Wire);
	}
	if (HasPoint(Order))
	{
		Order.Point = ReadPoint(Wire);
		Order.Yaw = Wire.Read(2) * Degrees / Turn;
	}
	for (int32 Index = 0; Index < Anchors; ++Index)
	{
		Order.Anchors.Add(ReadPoint(Wire));
	}
	if (Order.Kind == K::PDMerge)
	{
		const int32 Remaining = Bytes.Num() - Wire.Cursor;
		if (not Wire.bValid || Remaining < PDMerge::Net::OfferHeaderBytes + PDMerge::Net::MemberBytes
			|| Remaining > PDMerge::Net::MaxOfferBytes)
		{
			return false;
		}
		auto Offer = MakeShared<FRTSPDMergeOrderOffer>();
		const TArray<uint8> OfferBytes(Bytes.GetData() + Wire.Cursor, Remaining);
		if (not PDMerge::Net::ReadOffer(OfferBytes, *Offer))
		{
			return false;
		}
		Order.PDMergeOffer = MoveTemp(Offer);
		Wire.Cursor += Remaining;
	}
	if (not Wire.Complete() || not Valid(Order))
	{
		return false;
	}
	Intent = MoveTemp(Order);
	return true;
}

ERTSOrderStatus FRTSOrderReceipt::Status() const
{
	if (not Accepted)
	{
		return ERTSOrderStatus::Rejected;
	}
	return Accepted < Errors.Num() ? ERTSOrderStatus::Partial : ERTSOrderStatus::Accepted;
}

void FRTSOrderReceipt::Write(FRTSStartWire& Wire) const
{
	Wire.Put(Id);
	Wire.Put(Tick);
	Wire.Put(Revision);
	Wire.Put(Job);
	Wire.Put(RetryMs, 2);
	Wire.Put(Accepted, 2);
	Wire.Put(uint8(Status()), 1);
	Wire.Put(uint8(Reason), 1);
	Wire.Put(Errors.Num(), 2);
	Wire.Data.Append(Errors);
}

bool FRTSOrderReceipt::Read(FRTSStartWire& Wire)
{
	Id = Wire.Number();
	Tick = Wire.Number();
	Revision = Wire.Number();
	Job = Wire.Number();
	RetryMs = uint16(Wire.Read(2));
	Accepted = uint16(Wire.Read(2));
	const auto Declared = ERTSOrderStatus(Wire.Read(1));
	Reason = ERTSOrderReason(Wire.Read(1));
	const int32 Count = int32(Wire.Read(2));
	if (not Wire.bValid || not Id || Id > RTSOrders::LastId || Count > RTSOrders::MaxSources
		|| Count != Wire.Data.Num() - Wire.Cursor || Reason > ERTSOrderReason::Placement
		|| (RetryMs != 0) != (Reason == ERTSOrderReason::RateLimited))
	{
		return false;
	}
	Errors.Reset();
	int32 Successes = 0;
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const uint8 Error = uint8(Wire.Read(1));
		if (Error > uint8(ECommandQueueError::MissingBuildingRequirement))
		{
			return false;
		}
		Successes += Error == 0;
		Errors.Add(Error);
	}
	return Wire.Complete() && (Count ? Successes == Accepted : Accepted <= 1) && Declared == Status()
		&& (Reason == ERTSOrderReason::None) == (Declared == ERTSOrderStatus::Accepted);
}

TArray<uint8> FRTSOrderCodec::Digest(const TArray<uint8>& Bytes)
{
	TArray<uint8> Result;
	Result.SetNumZeroed(RTSOrders::DigestBytes);
	HexToBytes(FRTSStartWire::Hash(Bytes), Result.GetData());
	return Result;
}

TArray<FRTSStartWire> FRTSOrderCodec::Parts(const uint32 Id, const TArray<uint8>& Bytes)
{
	using namespace RTSOrders;
	TArray<FRTSStartWire> Result;
	if (not Id || Id > LastId || Bytes.IsEmpty() || Bytes.Num() > MaxBytes)
	{
		return Result;
	}
	const auto Hash = Digest(Bytes);
	const int32 Count = FMath::DivideAndRoundUp(Bytes.Num(), Slice);
	for (int32 Index = 0; Index < Count; ++Index)
	{
		auto& Wire = Result.AddDefaulted_GetRef();
		Wire.Put(Id);
		Wire.Put(Index, 2);
		Wire.Put(Count, 2);
		Wire.Put(Bytes.Num());
		Wire.Data.Append(Hash);
		Wire.Data.Append(Bytes.GetData() + Index * Slice, FMath::Min(Slice, Bytes.Num() - Index * Slice));
	}
	return Result;
}
