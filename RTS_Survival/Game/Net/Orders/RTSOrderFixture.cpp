#include "RTSOrderSession.h"
#include "../State/RTSNetStateChannel.h"
#include "../Start/RTSMatchStart.h"
#include "../Garrison/RTSGarrison.h"
#include "../Events/RTSNetMapIds.h"
#include "RTS_Survival/Environment/DestructableEnvActor/ApartmentDestruction/ApartmentDestructibleActor.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PlayerCommandRouter/RTSPlayerCommandRouter.h"

void ARTSNetStateChannel::ClientSmokeIntent_Implementation(const TArray<uint8>& Payload)
{
#if RTS_WITH_MAP_TESTS
	auto* Start = FRTSMatchStart::Find(GetWorld());
	FRTSOrderIntent Intent;
	if (not Start || Start->bHost || Start->Channel.Get() != this || not Start->Orders
		|| not FParse::Param(FCommandLine::Get(), TEXT("NetSmokeClient")) || not FRTSOrderCodec::Decode(Payload, Intent))
	{
		return;
	}
	const bool bReturned = Start->Resume && Start->Resume->Host.Generation > 1;
	const bool bExit = Intent.Type == ERTSPlayerCommandType::MoveUnits && Intent.Subtype == FRTSGarrison::WindowMove;
	if (not bReturned && not bExit)
	{
		if (not Start->Orders->Enqueue(*Start, Intent, nullptr))
		{
			FRTSOrderFeedback::RejectLocal(*GetWorld(), Intent, ERTSOrderReason::Unavailable);
		}
		return;
	}
	auto* const Guest = Cast<ACPPController>(GetWorld()->GetFirstPlayerController());
	if (not Start->bReleased || not Guest || not Guest->InputEnabled())
	{
		FRTSOrderFeedback::RejectLocal(*GetWorld(), Intent, ERTSOrderReason::Paused);
		return;
	}
	FRTSPlayerCommand Command;
	if (bExit)
	{
		auto* const Home = Cast<AApartmentDestructibleActor>(FRTSNetMapIds::Resolve(*GetWorld(), Intent.Revision));
		Command.Type = ERTSPlayerCommandType::UnitOrder;
		Command.UnitOrderKind = ERTSUnitOrderKind::ExitCargo;
		Command.Units.AddDefaulted_GetRef().Unit.Actor = Home ? Home->GetSelectionProxyActor() : nullptr;
	}
	else if (Intent.Sources.Num() == 1 && Intent.Type == ERTSPlayerCommandType::MoveUnits)
	{
		Command.Type = Intent.Type;
		Command.Flags = Intent.Flags;
		Command.Location = Intent.Point;
		Command.Units.AddDefaulted_GetRef().Unit.Actor = Start->Orders->Resolver.ClientActor(*this, Intent.Sources[0].Address);
	}
	if (Command.Units.IsEmpty() || not Command.Units[0].Unit.Resolve())
	{
		FRTSOrderFeedback::RejectLocal(*GetWorld(), Intent, bExit ? ERTSOrderReason::Placement : ERTSOrderReason::Stale);
		return;
	}
	const uint32 Request = FRTSOrderSession::SubmitIntent(*Guest, Command);
	if (Request && bReturned)
	{
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE LIVE input generation=%u enabled=1"), Start->Resume->Host.Generation);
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
