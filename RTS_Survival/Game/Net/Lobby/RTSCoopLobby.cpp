#include "RTSCoopLobby.h"
#include "Online/RTSLanAddress.h"
#include "Online/RTSLanAgreement.h"
#include "../Resume/RTSReturnLobby.h"
#include "RTS_Survival/Game/RTSGameInstance/RTSGameInstance.h"
#include "RTSLobbyService.h"
#include "RTSLobbySmoke.h"
#include "Engine/NetConnection.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"
#include "Misc/PackageName.h"
#include "Kismet/GameplayStatics.h"
#include "RTS_Survival/Game/UserSettings/PlayerName/RTSPlayerName.h"

namespace RTSLobby
{
	static URTSLobbyService* Service(const AActor& Actor)
	{
		return Actor.GetGameInstance()->GetSubsystem<URTSLobbyService>();
	}

	static TArray<TWeakObjectPtr<ARTSCoopLobbyPlayerController>> Players(UWorld& World)
	{
		TArray<TWeakObjectPtr<ARTSCoopLobbyPlayerController>> Result;
		for (auto It = World.GetPlayerControllerIterator(); It; ++It)
		{
			auto* const Player = Cast<ARTSCoopLobbyPlayerController>(It->Get());
			if (IsValid(Player) && Player->Seat())
			{
				Result.Add(Player);
			}
		}
		return Result;
	}

	// Stands in for a missing name without advertising an account or computer name.
	static FString Callsign(const uint8 Seat, uint32 Code)
	{
		constexpr int32 CallsignLength = 4;
		constexpr uint32 Alphabet = 26;
		FString Alias = Seat == Host ? TEXT("Host ") : TEXT("Guest ");
		for (int32 Index = 0; Index < CallsignLength; ++Index)
		{
			Alias.AppendChar(TCHAR('A' + Code % Alphabet));
			Code /= Alphabet;
		}
		return CleanName(Alias);
	}
}

FRTSLobbyDigest FRTSLobbyDigest::From(const FString& Hash)
{
	FRTSLobbyDigest Result;
	constexpr int32 Half = 32;
	FGuid::ParseExact(Hash.Left(Half), EGuidFormats::Digits, Result.First);
	FGuid::ParseExact(Hash.Right(Half), EGuidFormats::Digits, Result.Second);
	return Result;
}

FString FRTSLobbyDigest::Text() const
{
	return First.ToString() + Second.ToString();
}

void ARTSCoopLobbyGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ARTSCoopLobbyGameState, View);
}

void ARTSCoopLobbyPlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ARTSCoopLobbyPlayerState, Seat);
}

void ARTSCoopLobbyPlayerController::BeginPlay()
{
	Super::BeginPlay();
	if (IsLocalController())
	{
		RTSLobby::Service(*this)->Enter(*this);
	}
}

uint8 ARTSCoopLobbyPlayerController::Seat() const
{
	const auto* const State = GetPlayerState<ARTSCoopLobbyPlayerState>();
	return IsValid(State) ? State->Seat : 0;
}

void ARTSCoopLobbyPlayerController::PreClientTravel(const FString& PendingURL, const ETravelType TravelType,
	const bool bSeamless)
{
	if (not HasAuthority() && RTSLobby::Service(*this)->IsMatchTravel(PendingURL))
	{
		RTSLobby::Service(*this)->GuestTravel();
	}
	Super::PreClientTravel(PendingURL, TravelType, bSeamless);
}

void ARTSCoopLobbyPlayerController::ServerRequest_Implementation(const FRTSLobbyRequest& Input)
{
	if (auto* const Mode = GetWorld()->GetAuthGameMode<ARTSCoopLobbyGameMode>())
	{
		Mode->Request(*this, Input);
	}
}

void ARTSCoopLobbyPlayerController::ClientRefused_Implementation(const FGuid Lobby, const uint32 Revision,
	const FString& Reason)
{
	auto* const Service = RTSLobby::Service(*this);
	if (Service->ProfileRefused(Reason))
	{
		return;
	}
	Service->Error(Reason);
	if (auto* const Smoke = Service->Smoke())
	{
		Smoke->Refused(Reason, Revision);
	}
}

void ARTSCoopLobbyPlayerController::ClientFreeze_Implementation(const FGuid Lobby, const uint32 Revision,
	const FRTSCoopMatchSetup& Setup, const FRTSLobbyDigest& Hash)
{
	auto* const Service = RTSLobby::Service(*this);
	const auto* const State = GetWorld()->GetGameState<ARTSCoopLobbyGameState>();
	const bool bAccepted = State && State->View.Lobby == Lobby && Service->Cache(Setup, Revision, Hash.Text());
	auto Response = FRTSLobbyDigest::From(Setup.Hash());
	if (Service->Smoke() && Service->Smoke()->BadHash() && not HasAuthority())
	{
		Response.First.A ^= 1;
	}
	FString PublicKey;
	M_Agreement = MakeShared<FRTSLanAgreement>();
	const bool bReady = bAccepted && M_Agreement->Generate(PublicKey);
	ServerAckSetup(Setup.MatchNonce, Revision, Response, bReady,
		bReady ? FRTSLobbyDigest::From(PublicKey) : FRTSLobbyDigest());
}

void ARTSCoopLobbyPlayerController::ServerAckSetup_Implementation(const FGuid Match, const uint32 Revision,
	const FRTSLobbyDigest& Hash, const bool bAccepted, const FRTSLobbyDigest& PublicKey)
{
	auto* const Mode = GetWorld()->GetAuthGameMode<ARTSCoopLobbyGameMode>();
	auto& Lock = RTSLobby::Service(*this)->Lock();
	if (not Mode || not Lock.Matches(Match, Revision) || (Lock.Acks & Seat()))
	{
		return;
	}
	if (not bAccepted || not Lock.Ack(Seat(), Hash.Text()))
	{
		Mode->Abort(bAccepted ? TEXT("SetupHash") : TEXT("Content"));
		return;
	}
	M_GuestPublic = PublicKey.Text();
	if (Lock.Acks == 3)
	{
		Mode->Grants();
	}
}

void ARTSCoopLobbyPlayerController::ClientTravelGrant_Implementation(const FGuid Match, const uint8 AssignedSeat,
	const FRTSLobbyDigest& Hash, const FGuid Grant, const FGuid Reservation, const FRTSLobbyDigest& PublicKey)
{
	TArray<uint8> Key;
	if (AssignedSeat == RTSLobby::Guest && (not M_Agreement || not M_Agreement->Derive(PublicKey.Text(), Match, Reservation, Key)))
	{
		return;
	}
	M_Agreement.Reset();
	auto* const Service = RTSLobby::Service(*this);
	if (AssignedSeat == Seat() && Service->Grant(Match, AssignedSeat, Hash.Text(), Grant)
		&& (AssignedSeat == RTSLobby::Host || Service->StoreReturn(Reservation, BytesToHex(Key.GetData(), Key.Num()))))
	{
		ServerReceipt(Match, Service->Revision(), Grant);
	}
}

void ARTSCoopLobbyPlayerController::ServerReceipt_Implementation(const FGuid Match, const uint32 Revision,
	const FGuid Grant)
{
	auto* const Service = RTSLobby::Service(*this);
	auto& Lock = Service->Lock();
	if (Lock.Matches(Match, Revision) && Lock.Receipt(Seat(), Grant) && Lock.Receipts == 3)
	{
		Service->Start();
	}
}

void ARTSCoopLobbyPlayerController::ClientUnlocked_Implementation(const FGuid Lobby, const uint32 Revision,
	const FString& Reason)
{
	auto* const Service = RTSLobby::Service(*this);
	if (not HasAuthority())
	{
		Service->Unlock(Reason);
	}
	if (auto* const Smoke = Service->Smoke())
	{
		Smoke->Refused(Reason, Revision);
	}
}

void ARTSCoopLobbyPlayerController::ClientHostLeft_Implementation()
{
	RTSLobby::Service(*this)->Leave(TEXT("HostLeft"));
}

ARTSCoopLobbyGameMode::ARTSCoopLobbyGameMode()
{
	GameStateClass = ARTSCoopLobbyGameState::StaticClass();
	PlayerControllerClass = ARTSCoopLobbyPlayerController::StaticClass();
	PlayerStateClass = ARTSCoopLobbyPlayerState::StaticClass();
	DefaultPawnClass = nullptr;
	bStartPlayersAsSpectators = true;
	HUDClass = nullptr;
	bUseSeamlessTravel = false;
}

void ARTSCoopLobbyGameMode::InitGameState()
{
	Super::InitGameState();
	auto& View = GetGameState<ARTSCoopLobbyGameState>()->View;
	View.Lobby = FGuid::NewGuid();
	if (RTSLobby::Fixture())
	{
		View.Setup.Shared.Map = ERTSCoopMap::Fixture;
		return;
	}
	RTSLobby::Service(*this)->TakeFirstSetup(View.Setup.Shared);
}

bool ARTSCoopLobbyGameMode::Accepting(const FString& Options) const
{
	const auto& View = GetGameState<ARTSCoopLobbyGameState>()->View;
	return not bM_Closing && not bM_Joining && not View.bLocked && View.Present == RTSLobby::Host
		&& RTSLobby::Service(*this)->State() == ERTSLobbyState::Lobby
		&& RTSLobby::Service(*this)->Compatible(Options, View.Lobby);
}

bool ARTSCoopLobbyGameMode::Full() const
{
	return GetGameState<ARTSCoopLobbyGameState>()->View.Present == 3 && RTSLobby::Players(*GetWorld()).Num() == 2;
}

void ARTSCoopLobbyGameMode::PreLogin(const FString& Options, const FString& Address,
	const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage)
{
	if (not Accepting(Options))
	{
		ErrorMessage = RTSLan::MatchesKey(Options) ? TEXT("LobbyClosedOrIncompatible") : TEXT("LobbyVersion");
		return;
	}
	Super::PreLogin(Options, Address, UniqueId, ErrorMessage);
}

APlayerController* ARTSCoopLobbyGameMode::Login(UPlayer* NewPlayer, const ENetRole InRemoteRole, const FString& Portal,
	const FString& Options, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage)
{
	const bool bRemote = Cast<UNetConnection>(NewPlayer) != nullptr;
	if (bRemote ? not Accepting(Options) : GetGameState<ARTSCoopLobbyGameState>()->View.Present != 0)
	{
		ErrorMessage = TEXT("SeatReserved");
		return nullptr;
	}
	bM_Joining = bRemote;
	M_GuestName = bRemote ? RTSPlayerName::Decode(UGameplayStatics::ParseOption(Options, TEXT("RTSName"))) : FString();
	auto* const Result = Super::Login(NewPlayer, InRemoteRole, Portal, Options, UniqueId, ErrorMessage);
	bM_Joining &= IsValid(Result);
	return Result;
}

void ARTSCoopLobbyGameMode::PostLogin(APlayerController* NewPlayer)
{
	auto* const State = NewPlayer->GetPlayerState<ARTSCoopLobbyPlayerState>();
	auto* const Public = GetGameState<ARTSCoopLobbyGameState>();
	const uint8 Seat = NewPlayer->IsLocalController() ? RTSLobby::Host : RTSLobby::Guest;
	bM_Joining = false;
	if (not IsValid(State) || Public->View.bLocked || (Public->View.Present & Seat))
	{
		NewPlayer->Destroy();
		return;
	}
	State->Seat = Seat;
	const FString OwnName = RTSLobby::Fixture() ? FString() : RTSPlayerName::Saved();
	const FString Chosen = Seat == RTSLobby::Host ? OwnName : M_GuestName;
	const uint32 Code = Seat == RTSLobby::Host ? Public->View.Lobby.A : FGuid::NewGuid().A;
	State->SetPlayerName(Chosen.IsEmpty() ? RTSLobby::Callsign(Seat, Code) : Chosen);
	Public->View.Occupy(Seat, State->GetPlayerName());
	Public->ForceNetUpdate();
	Super::PostLogin(NewPlayer);
	if (Seat == RTSLobby::Guest)
	{
		RTSLobby::Service(*this)->Publish(Public->View);
	}
}

void ARTSCoopLobbyGameMode::Logout(AController* Exiting)
{
	auto* const Player = Cast<ARTSCoopLobbyPlayerController>(Exiting);
	auto* const Service = RTSLobby::Service(*this);
	if (Player && Player->Seat() == RTSLobby::Guest && not bM_Closing
		&& Service->State() != ERTSLobbyState::Travelling && not GetWorld()->bIsTearingDown)
	{
		auto& View = GetGameState<ARTSCoopLobbyGameState>()->View;
		View.Occupy(RTSLobby::Guest, FString());
		Abort(TEXT("GuestLeft"));
	}
	Super::Logout(Exiting);
}

void ARTSCoopLobbyGameMode::Request(ARTSCoopLobbyPlayerController& Player, const FRTSLobbyRequest& Input)
{
	auto* const Public = GetGameState<ARTSCoopLobbyGameState>();
	auto& View = Public->View;
	const auto Before = View;
	const bool bStart = Input.Action == ERTSLobbyAction::Start;
	FString Reason = View.Apply(Player.Seat(), Input);
	if (Reason.IsEmpty() && bStart && (not Full() || not View.Setup.Shared.Installed()))
	{
		View = Before;
		Reason = TEXT("Content");
	}
	auto* const Service = RTSLobby::Service(*this);
	if (not Reason.IsEmpty())
	{
		if (auto* const Smoke = Service->Smoke())
		{
			Smoke->Rejected(Reason, View == Before);
		}
		Player.ClientRefused(View.Lobby, View.Revision, Reason);
		return;
	}
	Public->ForceNetUpdate();
	if (auto* const Smoke = Service->Smoke())
	{
		Smoke->Accepted(Before, View, Player.Seat(), Input.Action);
	}
	if (bStart || Before.Setup.Shared.Map != View.Setup.Shared.Map)
	{
		Service->Publish(View);
	}
}

void ARTSCoopLobbyGameMode::Freeze()
{
	auto& View = GetGameState<ARTSCoopLobbyGameState>()->View;
	auto& Lock = RTSLobby::Service(*this)->Lock();
	if (not View.bLocked || not Full())
	{
		Abort(TEXT("Seat"));
		return;
	}
	const auto* const Instance = Cast<URTSGameInstance>(GetGameInstance());
	if (not Instance)
	{
		Abort(TEXT("Balance"));
		return;
	}
	View.Setup.Balance = Instance->GetVehicleBalance();
	Lock.Freeze(View);
	const auto Recipients = RTSLobby::Players(*GetWorld());
	for (const auto& Weak : Recipients)
	{
		if (auto* const Player = Weak.Get(); Player && Lock.Nonce.IsValid())
		{
			Player->ClientFreeze(View.Lobby, View.Revision, View.Setup, FRTSLobbyDigest::From(Lock.Hash));
		}
	}
}

void ARTSCoopLobbyGameMode::Grants()
{
	auto* const Service = RTSLobby::Service(*this);
	if (not Service->IssueReturn())
	{
		Abort(TEXT("ReturnCredential"));
		return;
	}
	auto& Seat = *Service->Return->Seat;
	const auto& Lock = RTSLobby::Service(*this)->Lock();
	const auto Recipients = RTSLobby::Players(*GetWorld());
	const auto* const Guest = Recipients.FindByPredicate([](const auto& Weak)
	{
		return Weak.Get() && Weak.Get()->Seat() == RTSLobby::Guest;
	});
	FRTSLanAgreement Agreement;
	FString PublicKey;
	if (not Guest || not Agreement.Generate(PublicKey)
		|| not Agreement.Derive(Guest->Get()->M_GuestPublic, Lock.Nonce, Seat.Reservation, Seat.Secret))
	{
		Abort(TEXT("ReturnAgreement"));
		return;
	}
	const auto Public = FRTSLobbyDigest::From(PublicKey);
	for (const auto& Weak : Recipients)
	{
		if (auto* const Player = Weak.Get(); Player && Lock.Nonce.IsValid())
		{
			Player->ClientTravelGrant(Lock.Nonce, Player->Seat(), FRTSLobbyDigest::From(Lock.Hash),
				Player->Seat() == RTSLobby::Host ? Lock.HostGrant : Lock.GuestGrant, Seat.Reservation, Public);
		}
	}
}

void ARTSCoopLobbyGameMode::Abort(const FString& Reason)
{
	auto* const Service = RTSLobby::Service(*this);
	auto* const Public = GetGameState<ARTSCoopLobbyGameState>();
	Service->Lock().Abort(Public->View);
	Service->Unlock(Reason);
	Public->ForceNetUpdate();
	const auto Recipients = RTSLobby::Players(*GetWorld());
	for (const auto& Weak : Recipients)
	{
		if (auto* const Player = Weak.Get())
		{
			Player->ClientUnlocked(Public->View.Lobby, Public->View.Revision, Reason);
		}
	}
	Service->Publish(Public->View);
}

void ARTSCoopLobbyGameMode::Close()
{
	bM_Closing = true;
	const auto Recipients = RTSLobby::Players(*GetWorld());
	for (const auto& Weak : Recipients)
	{
		if (auto* const Player = Weak.Get(); Player && not Player->IsLocalController())
		{
			Player->ClientHostLeft();
		}
	}
}
