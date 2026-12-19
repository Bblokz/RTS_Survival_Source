#pragma once

#include "GameFramework/GameModeBase.h"
#include "RTSCoopMatchSetup.h"
#include "RTSLobbySmoke.generated.h"

class URTSLobbyService;
class ARTSCoopLobbyPlayerController;

/** @brief Start both Null processes on an inert browser map before either has a game driver. */
UCLASS()
class ARTSCoopBrowserMode final : public AGameModeBase
{
	GENERATED_BODY()
public:
	ARTSCoopBrowserMode();
	virtual void StartPlay() override;
};

/** @brief Advance only on observed authority changes or the guest's replicated view. */
class FRTSLobbySmoke
{
public:
	FRTSLobbySmoke();
	void Drive(URTSLobbyService& Service, UWorld& World);
	void Listening();
	void Refused(const FString& Reason, uint32 Revision);
	void Rejected(const FString& Reason, bool bUnchanged);
	void Row(const FString& Check, const FString& Expected, const FString& Observed);
	bool BadHash() const { return M_Case == TEXT("LobbyBadHash"); }
	int32 Channels() const { return M_Channels; }
	/**
	 * @brief A guest ready on the newly seen revision provides a host-clock upper bound on convergence.
	 * @param Before Snapshot before validation.
	 * @param After Accepted result.
	 * @param Seat Server-assigned sender.
	 * @param Action Accepted request type.
	 */
	void Accepted(const FRTSLobbyView& Before, const FRTSLobbyView& After, uint8 Seat, ERTSLobbyAction Action);
private:
	void Discover(URTSLobbyService& Service);
	void Probe(ARTSCoopLobbyPlayerController& Player, const FRTSLobbyView& View);
	void Advance(ARTSCoopLobbyPlayerController& Player, const FRTSLobbyView& View);
	void Finish();
	FString M_Case;
	bool bM_Host = false;
	bool bM_Probed = false;
	bool bM_Finished = false;
	bool bM_Aborted = false;
	bool bM_Started = false;
	int32 M_Searches = 0;
	int32 M_Rejected = 0;
	int32 M_Refused = 0;
	uint32 M_Sequence = 0;
	uint32 M_Observed = 0;
	uint32 M_Both = 0;
	uint32 M_Confirmed = 0;
	uint32 M_Acted = 0;
	double M_EditTime = 0;
	double M_Start = 0;
	int32 M_Channels = 0;
};
