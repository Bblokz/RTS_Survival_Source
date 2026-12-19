#pragma once

#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "RTS_Survival/Game/Net/Lobby/RTSCoopMatchSetup.h"
#include "RTS_Survival/GameUI/MiniMap/MiniMapStartDirection/MiniMapStartDirection.h"

class ACPPController;
class ANomadicVehicle;

enum class EOwnerPhase : uint8
{
	Constructed, SeatBound, LocalReady, RemoteReady, BaselineApplied, Interactive, Detached
};

/** @brief A connection can disappear without taking its economic seat with it. */
struct FRTSControllerBinding
{
	EOwnerPhase Phase = EOwnerPhase::Constructed;
	bool WaitingForVoiceBaseline() const
	{
		return Phase != EOwnerPhase::Interactive && Phase != EOwnerPhase::Detached;
	}
	uint8 Seat = 0;
	bool bLocal = false;
	bool bAudio = false;
	uint32 PoolRequests = 0;
	uint32 InputBindings = 0;
	uint32 UserInterfaces = 0;
	uint32 VoiceRequests = 0;
	TWeakObjectPtr<ACPPController> Endpoint;
	FVector Start = FVector::ZeroVector;
	EMiniMapStartDirection Direction = EMiniMapStartDirection::None;
	FRTSCoopChoices Choices;

	/** @brief Match endpoint locality against the admitted viewer before any helper spawns.
	 * @param Owner Registered seat.
	 * @param Viewer Local seat from S3.
	 * @param bLocalPlayer Local player object and local controller are both present.
	 * @return True only for the first valid attachment.
	 */
	bool Bind(uint8 Owner, uint8 Viewer, bool bLocalPlayer);
	bool Attach(ACPPController& Controller);
	bool StartAudio();
	bool ApplyBaseline(bool bReleased);
	void Detach();
	static FRTSControllerBinding* Find(const AActor* Controller);
	static bool Local(const AActor* Controller);
	static FORCEINLINE bool ReadOnly(const UObject* Context)
	{
		return FRTSPlayers::HasMatchRoles() && ReadOnlyInMatch(Context);
	}
	static bool ReadOnlyInMatch(const UObject* Context);
	static bool ResolveStart(UWorld& World, uint8 Owner, FVector& Location, EMiniMapStartDirection& Direction);
	static ANomadicVehicle* Headquarters(const UObject* Context, uint8 Owner);
};
