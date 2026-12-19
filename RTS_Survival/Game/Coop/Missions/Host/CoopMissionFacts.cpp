#include "CoopMissionFacts.h"

bool FCoopMissionFacts::Bind(const uint64 Key, const EBerlinTarget Kind)
{
	if (not Key || M_Keys.Contains(Key) || Kind > EBerlinTarget::Factory)
	{
		return false;
	}
	const uint8 Bit = uint8(1u << uint8(Kind));
	if (Kind == EBerlinTarget::Factory)
	{
		++M_Factories;
	}
	else if (M_Bindings & Bit)
	{
		return false;
	}
	M_Bindings |= Bit;
	M_Keys.Add(Key, Kind);
	return true;
}

bool FCoopMissionFacts::Ready() const
{
	constexpr uint8 Required = (1u << (uint8(EBerlinTarget::Factory) + 1)) - 1;
	return M_Bindings == Required;
}

uint32 FCoopMissionFacts::FactoryCount() const
{
	return M_Factories;
}

bool FCoopMissionFacts::Destroyed(const uint64 Key)
{
	const EBerlinTarget* Kind = M_Keys.Find(Key);
	if (not Kind || *Kind < EBerlinTarget::Drill || M_Lost.Contains(Key))
	{
		return false;
	}
	M_Lost.Add(Key);
	if (*Kind == EBerlinTarget::Factory)
	{
		++M_FactoriesLost;
		return true;
	}
	M_Forge |= uint8(1u << (uint8(*Kind) - uint8(EBerlinTarget::Drill)));
	return true;
}

bool FCoopMissionFacts::Salvaged(const uint64 Key, const uint8 EconomicOwner)
{
	const EBerlinTarget* Kind = M_Keys.Find(Key);
	if (not EconomicOwner || EconomicOwner > CoopBerlin::Seats || not Kind || *Kind > EBerlinTarget::SwitchTower)
	{
		return false;
	}
	const uint8 Bit = uint8(1u << uint8(*Kind));
	if (M_Salvaged & Bit)
	{
		return false;
	}
	M_Salvaged |= Bit;
	return true;
}

bool FCoopMissionFacts::HQChanged(const uint32 Owner, const uint32 Life, const ECoopHome Home)
{
	if (not Owner || Owner > CoopBerlin::Seats || not Life || Home == ECoopHome::Pending || Home > ECoopHome::Destroyed)
	{
		return false;
	}
	FHome& Slot = M_Homes[Owner - 1];
	if (Slot.State == ECoopHome::Destroyed || Life < Slot.Life || (Life == Slot.Life && Slot.State == Home)
		|| (Home == ECoopHome::Destroyed && Life != Slot.Life))
	{
		return false;
	}
	Slot.Life = Life;
	Slot.State = Home;
	return true;
}

void FCoopMissionFacts::Capture(FBerlinMissionFrame& Frame) const
{
	Frame.HostHQ = M_Homes[0].State;
	Frame.GuestHQ = M_Homes[1].State;
	Frame.FactoriesLost = M_FactoriesLost;
	Frame.ForgeLost = M_Forge;
	Frame.Salvaged = M_Salvaged;
}
