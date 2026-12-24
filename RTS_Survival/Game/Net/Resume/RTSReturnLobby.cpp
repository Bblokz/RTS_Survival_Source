#include "RTSReturnLobby.h"
#include "RTSResumeSession.h"
#include "../Lobby/RTSCoopLobby.h"
#include "../Lobby/RTSLobbyService.h"
#include "../Start/RTSMatchStart.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "Engine/NetDriver.h"
#include "Engine/NetConnection.h"
#include "Engine/PendingNetGame.h"
#include "Kismet/GameplayStatics.h"

bool URTSLobbyService::IssueReturn()
{
	if (not bM_Host || not M_Setup || not GetWorld())
	{
		return false;
	}
	Return = MakeShared<FRTSReturnLobby>();
	Return->Seat->Setup = *M_Setup;
	Return->Seat->Revision = M_Revision;
	if (const auto* const State = GetWorld()->GetGameState<ARTSCoopLobbyGameState>())
	{
		Return->Name = State->View.GuestName;
	}
	return Return->Seat->Issue();
}

bool URTSLobbyService::StoreReturn(const FGuid Reservation, const FString& Secret)
{
	if (bM_Host || not Reservation.IsValid() || Secret.Len() != FRTSReturnSeat::KeySize * 2 || not M_Setup)
	{
		return false;
	}
	Return = MakeShared<FRTSReturnLobby>();
	if (const auto* const State = GetWorld() ? GetWorld()->GetGameState<ARTSCoopLobbyGameState>() : nullptr)
	{
		Return->Name = State->View.HostName;
	}
	auto& Ticket = *Return->Seat;
	Ticket.Setup = *M_Setup;
	Ticket.Revision = M_Revision;
	Ticket.Reservation = Reservation;
	Ticket.Secret.SetNumZeroed(Ticket.KeySize);
	return HexToBytes(Secret, Ticket.Secret.GetData()) == Ticket.KeySize
		&& GetWorld() && FRTSReturnLobby::Remember(*GetWorld(), Ticket) && Ticket.Save();
}

void URTSLobbyService::ClearReturn()
{
	if (not Return)
	{
		return;
	}
	if (GetWorld())
	{
		Return->Remove(*GetWorld());
	}
	if (not bM_Host)
	{
		FRTSReturnSeat::Erase();
	}
	Return->Seat->Forget();
	Return.Reset();
}

bool URTSLobbyService::RecoverReturn()
{
	if (not M_Backend || (M_State != ERTSLobbyState::Idle && M_State != ERTSLobbyState::Results))
	{
		return false;
	}
	auto Recovery = MakeShared<FRTSReturnLobby>();
	if (not Recovery->Seat->Recover() || not Recovery->Seat->Setup.HasContent())
	{
		Error(TEXT("No compatible reserved match"));
		return false;
	}
	bM_Host = false;
	Return = Recovery;
	M_Setup = Return->Seat->Setup;
	M_Revision = Return->Seat->Revision;
	M_Hash = M_Setup->Hash();
	M_Bytes = M_Setup->Bytes();
	M_State = ERTSLobbyState::InMatch;
	return RetryReturn();
}

bool FRTSReturnLobby::KeepDebrief(const FRTSMatchStart* const Start, FWorldContext* const Context)
{
	if (not FRTSResumeSession::InDebrief(Start) || Start->bHost)
	{
		return false;
	}
	// UE queues this travel independently of the lobby. Preserve explicit menu travel.
	if (Context && Context->TravelURL == TEXT("?closed"))
	{
		Context->TravelURL.Reset();
	}
	return true;
}

bool URTSLobbyService::RetryReturn()
{
	if (bM_Host || not Return || M_State != ERTSLobbyState::InMatch)
	{
		return false;
	}
	auto* const Start = FRTSMatchStart::Find(GetWorld());
	if (FRTSReturnLobby::KeepDebrief(Start, GEngine ? GEngine->GetWorldContextFromWorld(GetWorld()) : nullptr))
	{
		// A false result would make NetworkFailure and TravelFailure call Leave.
		return true;
	}
	WatchMenu();
	Return->Fail();
	if (Start && Start->Resume)
	{
		Start->Resume->bGuestLost = true;
		Start->Resume->Providers->FenceOrders(true);
	}
	if (not M_Pump.IsValid())
	{
		M_Pump = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &URTSLobbyService::Pump));
	}
	return true;
}

void FRTSReturnLobby::Fail()
{
	if (not bRetrying)
	{
		RetryUntil = RTSStart::Now() + FRTSReconnectCoordinator::Window;
#if RTS_WITH_MAP_TESTS
		if (Smoke && Smoke->Case == TEXT("ResumeTimeout"))
		{
			RetryUntil += FRTSReconnectCoordinator::Window;
		}
#endif
	}
	if (bRetrying && bAttempted && not bAnswered && RetryUntil)
	{
		// Every attempt reloads the menu map. Nobody is hosting there, so the next try is the player's own choice.
		UE_LOG(LogTemp, Display, TEXT("RTS_RETURN stop: no host answered"));
		RetryUntil = 0;
	}
	if (not bRetrying || not Retry.Next)
	{
		Retry.Failed(RTSStart::Now());
	}
	bRetrying = true;
	Timeout = 0;
}

void FRTSReturnLobby::Released()
{
	bRetrying = bTryPending = bAttempted = bAnswered = false;
	Timeout = 0;
	Retry = FRTSReturnRetry();
}

bool FRTSReturnLobby::ClosedByHost() const
{
	return not bRetrying || not bAttempted;
}

void FRTSReturnLobby::WatchAnswer(UWorld& World)
{
	if (not bAttempted || bAnswered)
	{
		return;
	}
	const auto* const Context = GEngine ? GEngine->GetWorldContextFromWorld(&World) : nullptr;
	auto* const Pending = Context ? Context->PendingNetGame.Get() : nullptr;
	const auto* const Driver = Pending ? Pending->GetNetDriver() : World.GetNetDriver();
	const auto* const Connection = Driver ? Driver->ServerConnection.Get() : nullptr;
	bAnswered = Connection && Connection->InTotalPackets > 0;
}

FString FRTSReturnLobby::Proof(const FString& Challenge)
{
	const bool bCandidate = bTryPending && Seat->Pending.Num() == Seat->KeySize;
	bTryPending = not bCandidate;
	return Seat->LoginOptions(Challenge, bCandidate);
}

void FRTSReturnLobby::Pump(UWorld& World)
{
	const int64 Now = RTSStart::Now();
	if (Now >= RetryUntil && not Timeout)
	{
		if (auto* const Service = URTSLobbyService::Active(&World))
		{
			const auto KeepAlive = AsShared();
			Remove(World);
			Service->Return.Reset();
			Service->Leave(TEXT("Host unavailable. Choose Rejoin when a return window opens."));
		}
		return;
	}
	Update(World, nullptr, false);
	WatchAnswer(World);
	if (Timeout && Now >= Timeout)
	{
		Fail();
	}
	if (not Retry.Due(Now))
	{
		return;
	}
	if (auto* const Driver = World.GetNetDriver(); Driver && Driver->ServerConnection)
	{
		Driver->ServerConnection->Close();
		UGameplayStatics::OpenLevel(&World, FName(RTSLobby::Menu), true);
		Retry.Next = Now + RTSStart::Second;
		return;
	}
	if (not Travel(World, *Seat))
	{
		Fail();
		return;
	}
	bAttempted = true;
	bAnswered = false;
	Timeout = Now + FRTSReconnectCoordinator::Window;
}
