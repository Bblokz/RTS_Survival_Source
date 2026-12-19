#pragma once

#include "../Lobby/RTSCoopMatchSetup.h"
#include "../Start/RTSStartWire.h"

class UNetConnection;

/** @brief The lobby retains this value across replica world destruction. Never serialize it as a URL. */
struct FRTSReturnSeat
{
	static constexpr int32 KeySize = 32;
	FRTSCoopMatchSetup Setup;
	uint32 Revision = 0;
	FGuid Reservation;
	TArray<uint8> Secret, Pending;
	FString BackendRoute;
	TArray<int64> Failures;
	TSet<FGuid> Consumed;
	FString AcceptedProof;
	TArray<uint8> CandidateKey;
	bool bUsedPending = false;
	bool Accepted();
	TWeakObjectPtr<UNetConnection> Connection;

	bool Issue();
	void Forget();
	bool Save() const;
	bool Recover();
	static void Erase();
	bool Stage(const FString& Challenge, FGuid Attempt);
	void Rotate();
	/** @brief Bind the response to the pending driver challenge.
	 * @param Challenge Supplied by the connection.
	 * @param Attempt Fresh guest nonce.
	 * @param Key Current or provisionally rotated key.
	 * @return Empty on crypto failure.
	 */
	TArray<uint8> Hello(const FString& Challenge, FGuid Attempt, const TArray<uint8>& Key) const;
	/** @brief Consume only one attempt until explicitly abandoned or rotated.
	 * @param Challenge Backend challenge for this connection.
	 * @param Message Exact canonical response.
	 * @param Now Host monotonic microseconds.
	 * @return True only for a valid new attempt.
	 */
	bool Verify(const FString& Challenge, const TArray<uint8>& Message, int64 Now);
	FString LoginOptions(const FString& Challenge, bool bTryPending);
	bool PreLogin(UWorld& World, const FString& Options);
	bool Consume(UNetConnection& Candidate, const FString& Options);
	void Abandon();
};
