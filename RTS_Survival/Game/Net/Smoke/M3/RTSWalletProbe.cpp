#include "RTSWalletProbe.h"

#if RTS_WITH_MAP_TESTS
#include "RTSStartSmoke.h"
#include "../../Vision/RTSVisionBindings.h"
#include "Engine/World.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"

namespace RTSWalletProbe
{
	constexpr auto Metal = ERTSResourceType::Resource_Metal;
	constexpr uint32 Debit = 2, Refund = 4;
	constexpr int32 Price = 37;
	const FOwnerKey Balance{EOwnerField::Resource, 0, uint32(Metal)};
}

void FRTSWalletProbe::Step(UWorld& World, FRTSStartSmoke& Smoke)
{
	using namespace RTSWalletProbe;
	const auto* const Vision = FRTSVisionBindings::Find(&World);
	if (not bM_SawAlly && Vision && Vision->Sources().ContainsByPredicate([](const FRTSVisionSource& Source)
	{
		return Source.Owner == FRTSMatchSlots::Host && Source.Radius > 0;
	}))
	{
		bM_SawAlly = true;
		Smoke.Row(TEXT("AlliedSource"), TEXT("1"), TEXT("1"));
	}
	const uint32 Revision = M_Publisher.NextRevision();
	constexpr float SettleSeconds = 6.f;
	if (not Smoke.bM_Host || bM_Failed || M_Publisher.Busy() || Revision > Refund || World.GetTimeSeconds() < SettleSeconds)
	{
		return;
	}
	const auto* const Host = FRTSPlayerStates::GetResourceManagerOfPlayer(&World, FRTSMatchSlots::Host);
	auto* const Guest = FRTSPlayerStates::GetResourceManagerOfPlayer(&World, FRTSMatchSlots::Guest);
	if (not IsValid(Host) || not IsValid(Guest) || Host == Guest)
	{
		bM_Failed = true;
		return;
	}
	const int32 Before = Host->GetResourceAmount(Metal);
	TMap<ERTSResourceType, int32> Cost;
	Cost.Add(Metal, Price);
	const bool bPaid = Revision != Debit || Guest->PayForCosts(Cost);
	const bool bRestored = Revision != Refund || Guest->RefundCosts(Cost);
	FOwnerFrame Frame;
	constexpr double Milliseconds = 1000.;
	Frame.Stamp = uint64(World.GetTimeSeconds() * Milliseconds);
	Frame.Values.Add(Balance, FOwnerValue{Guest->GetResourceAmount(Metal), Guest->GetResourceStorage(Metal)});
	bM_Failed = not bPaid || not bRestored || Host->GetResourceAmount(Metal) != Before
		|| not M_Publisher.Publish(Frame, true);
}

void FRTSWalletProbe::Pump(TFunctionRef<bool(ERTSControl, const FRTSStartWire&)> Send)
{
	if (not M_Waiting.IsSet())
	{
		FOwnerPacket Packet;
		if (not M_Publisher.Next(Packet))
		{
			return;
		}
		M_Waiting = MoveTemp(Packet);
	}
	if (Send(M_Waiting->Kind, M_Waiting->Body))
	{
		M_Waiting.Reset();
	}
}

bool FRTSWalletProbe::Receive(FRTSStartSmoke& Smoke, const ERTSControl Kind, FRTSStartWire& Body, const bool bHost)
{
	if (bHost)
	{
		if (not M_Publisher.Reply(Kind, Body))
		{
			return false;
		}
	}
	else
	{
		M_Fault.Gap(Kind, Body);
		if (M_Waiting.IsSet() || not M_Mirror.Receive(Kind, Body, M_Waiting))
		{
			return false;
		}
		if (not M_Waiting.IsSet())
		{
			return true;
		}
	}
	const auto& Frame = bHost ? M_Publisher.Confirmed() : M_Mirror.Frame();
	const auto* const Value = Frame.Values.Find(RTSWalletProbe::Balance);
	if (not Value)
	{
		return false;
	}
	const bool bRepair = bHost ? Kind == RTSOwnerWire::Need : M_Waiting->Kind == RTSOwnerWire::Need;
	Smoke.Row(bRepair ? TEXT("WalletGap") : TEXT("WalletApplied"), LexToString(Frame.Revision),
		LexToString(Frame.Revision), FString::Printf(TEXT("metal=%d capacity=%d digest=%s"),
			Value->Amount, Value->Capacity, *Frame.Digest()));
	return true;
}
#endif
