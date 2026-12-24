#pragma once

#include "RTSOrderCodec.h"

struct FRTSOrderQuota
{
	static constexpr double OrdersPerSecond = 20;
	static constexpr double BytesPerSecond = 32768;
	static constexpr double BurstSeconds = 2;
	double Last = 0;
	double Orders = OrdersPerSecond * BurstSeconds;
	double Bytes = BytesPerSecond * BurstSeconds;

	/** @brief Account for framing even when rejecting an over-quota request.
	 * @param Now Monotonic seconds.
	 * @param Size Payload bytes.
	 * @param bFirst Charge one logical request.
	 * @return Retry milliseconds, or zero when admitted.
	 */
	uint16 Charge(double Now, int32 Size, bool bFirst);
};

struct FRTSOrderWork
{
	uint32 Id = 0;
	TArray<uint8> Digest;
	FRTSOrderIntent Intent;
	FRTSOrderReceipt Result;
};

/** @brief One inbox per authenticated generation. Only Drain may enter gameplay. */
class FRTSOrderInbox
{
public:
	/** @brief Admit one bounded link payload before touching the world.
	 * @param Wire Unpacked part.
	 * @param Now Monotonic time.
	 * @param Answer Immediate rejection or duplicate, zero ID when deferred.
	 * @param bPaused A pause that holds orders, not one a player made. Preserve the rejection even if play resumes before the last part arrives.
	 * @return False requests a link close.
	 */
	bool Receive(FRTSStartWire Wire, double Now, FRTSOrderReceipt& Answer, bool bPaused = false);
	bool Query(FRTSStartWire Wire, double Now, FRTSStartWire& Reply);
	void Drain(TFunctionRef<void(FRTSOrderWork&)> Execute, TFunctionRef<void(const FRTSOrderReceipt&)> Deliver);
	bool Expire(double Now, FRTSOrderReceipt& Answer);
	uint32 Processed() const { return M_Processed; }
	bool Malformed();

private:
	struct FAssembly
	{
		uint32 Id = 0;
		double Deadline = 0;
		uint32 Total = 0;
		TArray<uint8> Digest;
		TArray<uint8> Bytes;
		uint16 Retry = 0;
		bool bPaused = false;
	};
	struct FCached
	{
		TArray<uint8> Digest;
		FRTSOrderReceipt Receipt;
	};
	static constexpr uint32 History = 256;
	FRTSOrderQuota M_Quota;
	FAssembly M_Current;
	uint32 M_Received = 0;
	uint32 M_Processed = 0;
	int32 M_Strikes = 0;
	bool bM_Draining = false;
	TArray<FRTSOrderWork> M_Pending;
	TMap<uint32, FCached> M_Cache;

	bool Complete(FRTSOrderReceipt& Answer);
	bool Replay(const FAssembly& Request, FRTSOrderReceipt& Answer);
	void Record(const TArray<uint8>& Digest, const FRTSOrderReceipt& Answer);
};
