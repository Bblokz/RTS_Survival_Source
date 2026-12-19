#include "CoopPlayerWire.h"
#include "RTS_Survival/Game/Net/Events/RTSNetAddress.h"

FRTSStartWire CoopPlayerWire::Vote(const uint32 Instance)
{
	FRTSStartWire Body;
	Body.Put(Instance);
	Body.Put(1, 1);
	return Body;
}

bool CoopPlayerWire::Receive(FCoopFilmDirector& Director, const FRTSControlHeader& Header, FRTSStartWire Body)
{
	FCoopFilmVote Ballot;
	Ballot.Instance = Body.Number();
	Ballot.bCompleted = Body.Read(1) == 1;
	Ballot.Generation = Header.Generation;
	Ballot.Round = Header.Round;
	if (not Ballot.Instance || not Ballot.bCompleted || not Body.Complete())
	{
		return false;
	}
	constexpr uint8 Guest = 2;
	Director.Vote(Guest, Ballot);
	return true;
}

FRTSStartWire CoopPlayerWire::Bay(const FCoopBayLook& Row)
{
	FRTSStartWire Body;
	Body.Put(Row.Generation);
	Body.Put(Row.Holder, 1);
	Body.Put(Row.Lease, 1);
	Body.Put(uint8(Row.Phase), 1);
	Body.Put(Row.Deadline, 8);
	Body.Put(Row.ProgressOwner, 1);
	Body.Put(Row.Capturer, 1);
	Body.Put(Row.Fraction, 2);
	Body.Put(uint32(Row.Rate));
	Body.Put(Row.Stamp, 8);
	for (const auto& Truck : Row.Trucks)
	{
		Body.Put(Truck.Trip);
		Body.Put(Truck.Actor, 8);
		Body.Put(uint8(Truck.Phase), 1);
		Body.Put(Truck.bLoaded, 1);
	}
	return Body;
}

bool CoopPlayerWire::ReadBay(FRTSStartWire Body, FCoopBayLook& Out)
{
	FCoopBayLook Row;
	Row.Generation = Body.Number();
	Row.Holder = uint8(Body.Read(1));
	Row.Lease = uint8(Body.Read(1));
	Row.Phase = ESupplyPointState(Body.Read(1));
	Row.Deadline = int64(Body.Read(8));
	Row.ProgressOwner = uint8(Body.Read(1));
	Row.Capturer = uint8(Body.Read(1));
	Row.Fraction = uint16(Body.Read(2));
	Row.Rate = int32(Body.Number());
	Row.Stamp = int64(Body.Read(8));
	if (Row.ProgressOwner > 3 || Row.Capturer > 3 || Row.Stamp < 0 || Row.Holder > 3 || Row.Lease > 2 || Row.Phase > ESupplyPointState::LoadingTruck || Row.Deadline < 0
		|| (Row.Lease && not FCoopSupplyQueue::Bit(Row.Holder)))
	{
		return false;
	}
	for (auto& Truck : Row.Trucks)
	{
		Truck.Trip = Body.Number();
		Truck.Actor = Body.Read(8);
		Truck.Phase = ESupplyTruckState(Body.Read(1));
		const uint8 Loaded = uint8(Body.Read(1));
		Truck.bLoaded = Loaded == 1;
		const FRTSNetAddress Key{Truck.Actor >> 2, ERTSNetAddressKind(Truck.Actor & 3)};
		if (Loaded > 1 || Truck.Phase > ESupplyTruckState::Delivered || bool(Truck.Trip) != bool(Truck.Actor)
			|| (Truck.Trip && (not Key.Id || not Key.IsWellFormed()))
			|| (not Truck.Trip && (Loaded || Truck.Phase != ESupplyTruckState::Idle)))
		{
			return false;
		}
	}
	if (not Body.Complete() || (Row.Lease && not Row.Trucks[Row.Lease - 1].Trip)
		|| (Row.Trucks[0].Trip && (Row.Trucks[0].Trip == Row.Trucks[1].Trip || Row.Trucks[0].Actor == Row.Trucks[1].Actor))
		|| (Row.Phase == ESupplyPointState::LoadingTruck && (not Row.Lease
			|| Row.Trucks[Row.Lease - 1].Phase != ESupplyTruckState::BeingLoaded)))
	{
		return false;
	}
	Out = Row;
	return true;
}
