#pragma once

#include "CoreMinimal.h"

/** @brief One ephemeral X25519 key per freeze attempt. Only the public half enters an RPC. */
class FRTSLanAgreement
{
public:
	~FRTSLanAgreement();
	bool Generate(FString& Public);
	/** @brief Bind the admission secret to this match and both ephemeral keys.
	 * @param Peer Remote public key, hex encoded.
	 * @param Match Frozen match nonce.
	 * @param Reservation New return reservation.
	 * @param Out Receives the credential only on success.
	 * @return False for invalid or low-order keys.
	 */
	bool Derive(const FString& Peer, FGuid Match, FGuid Reservation, TArray<uint8>& Out) const;
private:
	TArray<uint8> M_Private;
	FString M_Public;
};
