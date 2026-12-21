#pragma once

#include "../RTSCoopMatchSetup.h"

class UNetConnection;

struct FRTSLobbyListing
{
	FGuid Handle;
	FString Name;
	FString Map;
	int32 OpenSeats = 0;
	int32 Latency = 0;
	bool bCompatible = false;
};

/** @brief Keep session identities and all network routes behind this adapter. */
class IRTSSessionBackend
{
public:
	using FComplete = TFunction<void(bool)>;
	virtual ~IRTSSessionBackend() = default;
	virtual void OpenLobby(UWorld& World) = 0;
	virtual void Create(const FRTSLobbyView& View, FComplete Done) = 0;
	virtual void Find(FComplete Done) = 0;
	virtual TArray<FRTSLobbyListing> Results() const = 0;
	virtual void Join(FGuid Handle, FComplete Done) = 0;
	/**
	 * @brief Allow a validated manual route when discovery could not create a named session.
	 * @param World Guest menu world.
	 * @param PlayerName Saved display name.
	 * @param DirectRoute Empty for a list join.
	 * @return Whether travel was requested.
	 */
	virtual bool Reconnect(UWorld& World, const FString& PlayerName, const FString& DirectRoute) = 0;
	virtual void Update(const FRTSLobbyView& View, FComplete Done) = 0;
	virtual void Start(FComplete Done) = 0;
	virtual void End(FComplete Done) = 0;
	virtual void Destroy(FComplete Done) = 0;
	virtual void Cancel() = 0;
	virtual bool Travel(UWorld& World, const FRTSCoopMatchSetup& Setup) = 0;
	static TSharedPtr<IRTSSessionBackend> MakeProvider(UWorld& World);
	virtual bool Compatible(const FString& Options, FGuid Lobby) const = 0;
	virtual bool IsMatchTravel(const FString& URL) const = 0;
	virtual FString LoginOptions(FGuid Grant, const FString& Hash, const FString& Challenge) const = 0;
	/**
	 * @brief Bind the one-use seat to the provider connection at login.
	 * @param World Destination with pending connections.
	 * @param Options Engine login options.
	 * @param Connection Exact connection at Login or null at PreLogin.
	 * @param Grant Private reservation issued before travel.
	 * @param Hash Frozen setup digest.
	 * @return True only for a matching credential.
	 */
	virtual bool Authorize(UWorld& World, const FString& Options, const UNetConnection* Connection,
		FGuid Grant, const FString& Hash) const = 0;
};

struct FRTSLobbyOperation
{
	uint64 Generation = 0;
	double Deadline = 0;
	uint64 Begin(double Now)
	{
		Deadline = Now + RTSLobby::Timeout;
		return ++Generation;
	}
	bool Finish(uint64 Ticket)
	{
		if (Ticket != Generation || Deadline == 0)
		{
			return false;
		}
		Deadline = 0;
		return true;
	}
	bool Expired(double Now) const
	{
		return Deadline > 0 && Now >= Deadline;
	}
	void Cancel()
	{
		++Generation;
		Deadline = 0;
	}
};
