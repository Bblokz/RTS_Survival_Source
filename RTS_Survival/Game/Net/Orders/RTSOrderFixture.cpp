#include "RTSOrderSession.h"
#include "../State/RTSNetStateChannel.h"
#include "../Start/RTSMatchStart.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PlayerCommandRouter/RTSPlayerCommandRouter.h"

void ARTSNetStateChannel::ClientSmokeIntent_Implementation(const TArray<uint8>& Payload)
{
#if RTS_WITH_MAP_TESTS
	auto* Start = FRTSMatchStart::Find(GetWorld());
	FRTSOrderIntent Intent;
	if (Start && not Start->bHost && Start->Channel.Get() == this && Start->Orders
		&& FParse::Param(FCommandLine::Get(), TEXT("NetSmokeClient")) && FRTSOrderCodec::Decode(Payload, Intent))
	{
		Start->Orders->Enqueue(*Start, Intent, nullptr);
	}
#endif
}

#if RTS_WITH_MAP_TESTS
bool FRTSOrderSession::SendFixture(FRTSMatchStart& Start, const FRTSOrderIntent& Intent)
{
	auto* Stream = Start.Channel.Get();
	TArray<uint8> Bytes;
	if (not Stream || not Start.bHost || not Start.bReleased || not bOpen
		|| not FParse::Param(FCommandLine::Get(), TEXT("NetSmokeHost"))
		|| Scripted.Num() >= RTSOrders::MaxPending || not FRTSOrderCodec::Encode(Intent, Bytes))
	{
		return false;
	}
	if (not Start.Owner)
	{
		Scripted.Add(Bytes);
	}
	Stream->ClientSmokeIntent(Bytes);
	return true;
}

bool FRTSOrderSession::ConsumeFixture(const FRTSOrderIntent& Intent)
{
	TArray<uint8> Bytes;
	if (Scripted.IsEmpty() || not FRTSOrderCodec::Encode(Intent, Bytes))
	{
		return false;
	}
	return Scripted.RemoveSingle(Bytes) == 1;
}

bool FRTSOrderSession::DriveMovement(ACPPController& Controller, FRTSPlayerCommand& Command, const int32 Player)
{
	auto* Start = FRTSMatchStart::Find(Controller.GetWorld());
	if (Start && Start->Orders && Player == FRTSMatchSlots::Guest)
	{
		FRTSOrderIntent Intent;
		return Start->Channel.Get() && Start->Orders->Resolver.Build(Start->Channel.Get(), Command, Intent)
			&& Start->Orders->SendFixture(*Start, Intent);
	}
	FRTSPlayerCommandResult Result;
	FRTSPlayerCommandRouter::Submit(Controller, Command, Result);
	return Result.NumAccepted > 0 || Result.PendingId != 0;
}
#endif
