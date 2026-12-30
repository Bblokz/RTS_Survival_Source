#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Engine/EngineBaseTypes.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Online/IRTSSessionBackend.h"
#include "RTSLobbyService.generated.h"

class ARTSCoopLobbyPlayerController;
class ARTSCoopLobbyGameMode;
class FRTSLobbySmoke;
class UNetConnection;
class UNetDriver;

enum class ERTSLobbyState : uint8
{
	Idle, Searching, Results, Joining, Creating, Lobby, Locking, Travelling, InMatch, Leaving
};

/** @brief Open from the menu and keep only the agreed values and private admission data across travel. */
UCLASS()
class URTSLobbyService final : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	TSharedPtr<struct FRTSReturnLobby> Return;
	bool IssueReturn();
	bool StoreReturn(FGuid Reservation, const FString& Secret);
	bool RetryReturn();
	bool RecoverReturn();
	void ClearReturn();
	virtual void Deinitialize() override;
	void Open();
	void Host();
	/**
	 * @brief The skirmish lobby of one player opens to the LAN: no browser first, and closing leads back to that lobby.
	 * @param First What the new lobby starts with.
	 * @param OutReason Status code when it cannot open.
	 * @return Whether the lobby is opening.
	 */
	bool HostSkirmish(const FRTSCoopShared& First, FString& OutReason);
	/** Gives the choices of HostSkirmish to the new lobby, once. */
	bool TakeFirstSetup(FRTSCoopShared& OutShared);
	void Refresh();
	void AutoSearch(double Now);
	bool Browsing() const;
	uint32 SearchRevision() const { return M_SearchRevision; }
	void JoinAddress(const FString& Address);
	const FString& DirectRoute() const { return M_DirectRoute; }
	void Join(FGuid Handle);
	void Cancel();
	void Leave(const FString& Reason);
	void Back();
	void Enter(ARTSCoopLobbyPlayerController& Player);
	void Publish(const FRTSLobbyView& View);
	void Start();
	void GuestTravel();
	bool IsMatchTravel(const FString& URL) const;
	bool Compatible(const FString& Options, FGuid Lobby) const;
	void Unlock(const FString& Reason);
	// Brings the own seat in line with the saved lobby profile, again after every refusal a newer view can solve.
	void SendProfile();
	/**
	 * @brief Keep a lost race between the profile and the other player's change off the screen.
	 * @param Reason Public refusal code.
	 * @return True when the profile is sent again by itself.
	 */
	bool ProfileRefused(const FString& Reason);
	/**
	 * @brief Resolve local content before promising to load a frozen setup.
	 * @param Setup Complete authoritative selection.
	 * @param Revision Setup version used for both acknowledgements.
	 * @param Hash Canonical host digest.
	 * @return Whether this peer can enter the selected map.
	 */
	bool Cache(const FRTSCoopMatchSetup& Setup, uint32 Revision, const FString& Hash);
	/**
	 * @brief Acknowledge only a private grant for the locally cached selection.
	 * @param Match Frozen nonce.
	 * @param Seat Recipient assigned by authority.
	 * @param Hash Digest of the agreed bytes.
	 * @param Handle Secret for this travel only.
	 * @return True for the first valid delivery.
	 */
	bool Grant(FGuid Match, uint8 Seat, const FString& Hash, FGuid Handle);
	void Error(const FString& Reason);
	ERTSLobbyState State() const { return M_State; }
	const FString& Status() const { return M_Status; }
	const TArray<FRTSLobbyListing>& Listings() const { return M_List; }
	FRTSLobbyLock& Lock() { return M_Lock; }
	uint32 Revision() const { return M_Revision; }
	bool Hosting() const { return bM_Host; }
	FRTSLobbySmoke* Smoke() const { return M_Smoke.Get(); }

	static bool IsLobby(const UWorld* World);
	static URTSLobbyService* Active(const UWorld* World);
	static const FRTSCoopMatchSetup* Frozen(const UWorld* World);
	bool Verify(UWorld& World);
	/**
	 * @brief Recheck the proof on the exact connection before allowing a controller to spawn.
	 * @param Options Engine login options.
	 * @param Connection Null in PreLogin and the actual connection in Login.
	 * @param bConsume Commit the reservation only at Login.
	 * @return Whether the player owns the still available guest seat.
	 */
	bool Admit(const FString& Options, const UNetConnection* Connection, bool bConsume);
	FString LoginProof(const FString& Challenge) const;
	void Released();
	void Failed();

private:
	friend class FRTSLobbyBackendTest;
	friend class FRTSLobbyDiscoveryTest;
	using FCallback = IRTSSessionBackend::FComplete;
	FCallback Wait(void (URTSLobbyService::*Handler)(bool));
	void Created(bool bSuccess);
	void Search(double Now);
	void Found(bool bSuccess);
	FString JoinFailure(const FString& Message) const;
	void Joined(bool bSuccess);
	void Updated(bool bSuccess);
	void Started(bool bSuccess);
	void BeginTravel();
	void Ended(bool bSuccess);
	void Destroyed(bool bSuccess);
	void ResetSetup();
	void Timeout();
	void Unbind();
	void WatchMenu();
	void StopWatchingMenu();
	void Browser();
	/** Ends a match that the escape menu left without telling this service. @return Whether there was one. */
	bool CloseLeftMatch();
	bool Connect();
	/** Back in the menu after a lobby or a match: the screen that it was opened from. */
	void ShowMenuScreen(UWorld& World);
	bool Pump(float Delta);
	void SubmitProfile(UWorld& World);
	// Logs the replicated votes on both machines when they change; there is no screen in an automated match.
	void WatchFilmVotes(const UWorld& World);
	// With -CoopSkipFilms this player votes once in every lobby it enters.
	void VoteFromCommandLine(UWorld& World);
	void NetworkFailure(UWorld* World, UNetDriver* Driver, ENetworkFailure::Type Type, const FString& Message);
	void TravelFailure(UWorld* World, ETravelFailure::Type Type, const FString& Message);

	TSharedPtr<IRTSSessionBackend> M_Backend;
	TSharedPtr<FRTSLobbySmoke> M_Smoke;
	FRTSLobbyOperation M_Operation;
	ERTSLobbyState M_State = ERTSLobbyState::Idle;
	FString M_Status;
	// Also used when storing a return ticket without an OnlineSubsystem session.
	FString M_DirectRoute;
	double M_NextSearch = 0;
	uint32 M_SearchRevision = 0;
	TArray<FRTSLobbyListing> M_List;
	FRTSLobbyLock M_Lock;
	TOptional<FRTSCoopMatchSetup> M_Setup;
	TArray<uint8> M_Bytes;
	FString M_Hash;
	FGuid M_Handle;
	uint32 M_Revision = 0;
	uint32 M_PreviousProtocol = 0;
	uint32 M_PreviousCompatible = 0;
	bool bM_VersionSet = false;
	double M_Deadline = 0;
	TOptional<FRTSCoopShared> M_FirstShared;
	bool bM_FromSkirmish = false;
	bool bM_Host = false;
	bool bM_Return = false;
	bool bM_Destroying = false;
	bool bM_UpdatePending = false;
	bool bM_TravelPending = false;
	bool bM_ProfilePending = false;
	// The view the profile was last sent against; the same one is not tried twice.
	TOptional<uint32> M_ProfileRevision;
	uint8 M_FilmVotes = 0;
	// The lobby -CoopSkipFilms has voted in, so a vote taken back by hand stays back.
	FGuid M_VotedLobby;
	FDelegateHandle M_Failure, M_TravelFailure;
	FDelegateHandle M_MenuWidgetAdded;
	FTSTicker::FDelegateHandle M_Pump;
};
