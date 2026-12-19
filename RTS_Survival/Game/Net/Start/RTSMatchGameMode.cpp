#include "RTSMatchGameMode.h"
#include "RTS_Survival/Game/Net/Lobby/RTSLobbyService.h"
#include "RTSMatchStart.h"
#include "RTSStartGate.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Engine/NetConnection.h"
#include "GameFramework/WorldSettings.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "GameFramework/HUD.h"
#include "Kismet/GameplayStatics.h"
#include "RTS_Survival/Game/GameState/CPPGameState.h"
#include "RTS_Survival/Game/Net/State/RTSNetMatchBootstrap.h"

void ARTSMatchGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	const auto* const Defaults = GetWorldSettings()->DefaultGameMode.GetDefaultObject();
	if (Defaults)
	{
		GameStateClass = Defaults->GameStateClass;
		DefaultPawnClass = Defaults->DefaultPawnClass;
		HUDClass = Defaults->HUDClass;
		PlayerControllerClass = Defaults->PlayerControllerClass;
		PlayerStateClass = Defaults->PlayerStateClass;
	}
	if (GetNetMode() == NM_Standalone)
	{
		bM_Released = true;
		Super::InitGame(MapName, Options, ErrorMessage);
		return;
	}
	FParse::Value(FCommandLine::Get(), TEXT("NetSmokeRunId="), M_Run);
	if (GetWorld()->URL.HasOption(TEXT("RTSCoop")))
	{
		auto* const Lobby = URTSLobbyService::Active(GetWorld());
		if (not Lobby || not Lobby->Verify(*GetWorld()))
		{
			ErrorMessage = TEXT("Reservation");
			// UE still initializes the world after an InitGame error. Keep it held until return travel.
			auto* const Bootstrap = GetGameInstance()->GetSubsystem<URTSNetMatchBootstrap>();
			Bootstrap->InstallStart(*GetWorld());
			Bootstrap->Start->Fail({TEXT("Setup"), TEXT("reserved"), TEXT("invalid")}, false);
			Super::InitGame(MapName, Options, ErrorMessage);
			return;
		}
	}
	GetGameInstance()->GetSubsystem<URTSNetMatchBootstrap>()->InstallStart(*GetWorld());
	Super::InitGame(MapName, Options, ErrorMessage);
}

FString ARTSMatchGameMode::AdmissionError(const FString& Options) const
{
	if (bM_Released || bM_Reserved)
	{
		return bM_Released ? TEXT("MatchRunning") : TEXT("SeatReserved");
	}
	if (UGameplayStatics::ParseOption(Options, TEXT("RTSProtocol")) != LexToString(int32(FRTSNetWireSetup::CurrentProtocolVersion)))
	{
		return TEXT("Protocol");
	}
	if (GetWorld()->URL.HasOption(TEXT("RTSCoop")))
	{
		auto* const Lobby = URTSLobbyService::Active(GetWorld());
		return Lobby && Lobby->Admit(Options, nullptr, false) ? FString() : FString(TEXT("Reservation"));
	}
	if (M_Run.IsEmpty() || UGameplayStatics::ParseOption(Options, TEXT("RTSRun")) != M_Run)
	{
		return TEXT("Reservation");
	}
	return {};
}

void ARTSMatchGameMode::PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId,
                                FString& ErrorMessage)
{
	auto* const Context = FRTSMatchStart::Find(GetWorld());
	if (bM_Released && Context && Context->Resume && not Context->Resume->Host.Playing())
	{
		const bool bCompatible = UGameplayStatics::ParseOption(Options, TEXT("RTSProtocol"))
			== LexToString(int32(FRTSNetWireSetup::CurrentProtocolVersion));
		ErrorMessage = bCompatible && Context->Resume->PreLogin(*GetWorld(), Options)
			? FString() : FString(TEXT("Reservation"));
	}
	else
	{
		ErrorMessage = AdmissionError(Options);
	}
	if (ErrorMessage.IsEmpty())
	{
		Super::PreLogin(Options, Address, UniqueId, ErrorMessage);
	}
}

APlayerController* ARTSMatchGameMode::Login(UPlayer* NewPlayer, const ENetRole InRemoteRole, const FString& Portal,
	const FString& Options, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage)
{
	if (not Cast<UNetConnection>(NewPlayer))
	{
		return Super::Login(NewPlayer, InRemoteRole, Portal, Options, UniqueId, ErrorMessage);
	}
	if (bM_Released)
	{
		auto* const Context = FRTSMatchStart::Find(GetWorld());
		auto* const Candidate = Cast<UNetConnection>(NewPlayer);
		if (not Context || not Context->Resume || not Candidate || not Context->Resume->Login(*Context, *Candidate, Options))
		{
			ErrorMessage = TEXT("Reservation");
			return nullptr;
		}
		auto* const Returning = Super::Login(NewPlayer, InRemoteRole, Portal, Options, UniqueId, ErrorMessage);
		if (not IsValid(Returning))
		{
			Context->Resume->Lost(*Context, Context->Slots.Generation);
		}
		return Returning;
	}
	ErrorMessage = AdmissionError(Options);
	if (not ErrorMessage.IsEmpty())
	{
		return nullptr;
	}
	if (GetWorld()->URL.HasOption(TEXT("RTSCoop")))
	{
		auto* const Lobby = URTSLobbyService::Active(GetWorld());
		if (not Lobby || not Lobby->Admit(Options, Cast<UNetConnection>(NewPlayer), true))
		{
			ErrorMessage = TEXT("Reservation");
			return nullptr;
		}
	}
	auto* const Guest = Super::Login(NewPlayer, InRemoteRole, Portal, Options, UniqueId, ErrorMessage);
	bM_Reserved = IsValid(Guest);
	if (not bM_Reserved)
	{
		if (auto* const Lobby = URTSLobbyService::Active(GetWorld()))
		{
			Lobby->Failed();
		}
	}
	return Guest;
}

void ARTSMatchGameMode::StartPlay()
{
	if (bM_Released)
	{
		Super::StartPlay();
	}
}

void ARTSMatchGameMode::RestartPlayer(AController* NewPlayer)
{
	if (bM_Released)
	{
		if (FRTSStartGate::Matches && NewPlayer && not NewPlayer->IsLocalController())
		{
			const auto* Start = FRTSMatchStart::Find(GetWorld());
			if (Start && Start->Owner)
			{
				return;
			}
		}
		Super::RestartPlayer(NewPlayer);
	}
}

void ARTSMatchGameMode::HandleStartingNewPlayer_Implementation(APlayerController* NewPlayer)
{
	if (bM_Released)
	{
		Super::HandleStartingNewPlayer_Implementation(NewPlayer);
	}
}

void ARTSMatchGameMode::Release()
{
	if (bM_Released)
	{
		return;
	}
	bM_Released = true;
	TArray<TWeakObjectPtr<APlayerController>> Players;
	for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		Players.Add(*It);
	}
	for (const auto& Weak : Players)
	{
		auto* const Player = Weak.Get();
		if (Player && (Player->IsLocalController() || not bStartPlayersAsSpectators))
		{
			RestartPlayer(Player);
		}
	}
	Super::StartPlay();
}

// The map's Blueprint derives from ACPPGameState and supplies the balance and weapon tables.
void ACPPGameState::OnRep_ReplicatedHasBegunPlay()
{
	if (FRTSStartGate::Matches && FRTSStartGate::Marked(GetWorld()))
	{
		return;
	}
	Super::OnRep_ReplicatedHasBegunPlay();
}
