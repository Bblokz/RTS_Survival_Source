#pragma once

#include "GameFramework/GameModeBase.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "RTSCoopMatchSetup.h"
#include "RTSCoopLobby.generated.h"

USTRUCT()
struct FRTSLobbyDigest
{
	GENERATED_BODY()

	UPROPERTY()
	FGuid First;

	UPROPERTY()
	FGuid Second;

	static FRTSLobbyDigest From(const FString& Hash);
	FString Text() const;
};

/** @brief Replicate a single latest snapshot even when several edits land in one frame. */
UCLASS()
class ARTSCoopLobbyGameState final : public AGameStateBase
{
	GENERATED_BODY()
public:
	UPROPERTY(Replicated)
	FRTSLobbyView View;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
};

/** @brief Assign seats on the server independently of controller indices. */
UCLASS()
class ARTSCoopLobbyPlayerState final : public APlayerState
{
	GENERATED_BODY()
public:
	UPROPERTY(Replicated)
	uint8 Seat = 0;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
};

/** @brief Route local and remote choices through the same authoritative handlers. */
UCLASS()
class ARTSCoopLobbyPlayerController final : public APlayerController
{
	GENERATED_BODY()
public:
	virtual void BeginPlay() override;
	virtual void PreClientTravel(const FString& PendingURL, ETravelType TravelType, bool bSeamless) override;
	uint8 Seat() const;

	UFUNCTION(Server, Reliable)
	void ServerRequest(const FRTSLobbyRequest& Input);

	UFUNCTION(Client, Reliable)
	void ClientRefused(FGuid Lobby, uint32 Revision, const FString& Reason);

	UFUNCTION(Client, Reliable)
	void ClientFreeze(FGuid Lobby, uint32 Revision, const FRTSCoopMatchSetup& Setup, const FRTSLobbyDigest& Hash);

	UFUNCTION(Server, Reliable)
	void ServerAckSetup(FGuid Match, uint32 Revision, const FRTSLobbyDigest& Hash, bool bAccepted, const FRTSLobbyDigest& PublicKey);

	UFUNCTION(Client, Reliable)
	void ClientTravelGrant(FGuid Match, uint8 AssignedSeat, const FRTSLobbyDigest& Hash, FGuid Grant,
		FGuid Reservation, const FRTSLobbyDigest& PublicKey);

	UFUNCTION(Server, Reliable)
	void ServerReceipt(FGuid Match, uint32 Revision, FGuid Grant);

	UFUNCTION(Client, Reliable)
	void ClientUnlocked(FGuid Lobby, uint32 Revision, const FString& Reason);

	UFUNCTION(Client, Reliable)
	void ClientHostLeft();
private:
	friend class ARTSCoopLobbyGameMode;
	TSharedPtr<class FRTSLanAgreement> M_Agreement;
	FString M_GuestPublic;
};

/** @brief Use only on the small listen map so no gameplay controller or simulation starts there. */
UCLASS()
class ARTSCoopLobbyGameMode final : public AGameModeBase
{
	GENERATED_BODY()
public:
	ARTSCoopLobbyGameMode();
	virtual void InitGameState() override;
	virtual void PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId,
		FString& ErrorMessage) override;
	virtual APlayerController* Login(UPlayer* NewPlayer, ENetRole InRemoteRole, const FString& Portal,
		const FString& Options, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage) override;
	virtual void PostLogin(APlayerController* NewPlayer) override;
	virtual void Logout(AController* Exiting) override;
	/**
	 * @brief Apply choices only from the authenticated controller's own seat.
	 * @param Player Owning controller receiving any refusal.
	 * @param Input Expected lobby revision and requested change.
	 */
	void Request(ARTSCoopLobbyPlayerController& Player, const FRTSLobbyRequest& Input);
	void Freeze();
	void Abort(const FString& Reason);
	void Grants();
	void Close();
	bool Accepting(const FString& Options) const;
	bool Full() const;
private:
	bool bM_Closing = false;
	bool bM_Joining = false;
	// Sent by the guest that is logging in; only one can be at a time.
	FString M_GuestName;
};
