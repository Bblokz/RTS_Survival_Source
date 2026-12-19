#include "RTSReturnSeat.h"
#include "Engine/World.h"
#include "Engine/NetConnection.h"
#include "Engine/NetDriver.h"
#include "Kismet/GameplayStatics.h"
THIRD_PARTY_INCLUDES_START
#pragma push_macro("UI")
#undef UI
#define UI RTSReturnOpenSSLUI
#include <openssl/hmac.h>
#include <openssl/rand.h>
#pragma pop_macro("UI")
THIRD_PARTY_INCLUDES_END

namespace RTSReturnAuth
{
	constexpr int32 NonceBytes = 16;
	constexpr int32 DigestChars = 64;
	constexpr int32 HelloSize = NonceBytes * 3 + sizeof(uint32) + sizeof(uint16) + DigestChars + FRTSReturnSeat::KeySize;

	void Wipe(TArray<uint8>& Bytes)
	{
		if (Bytes.Num())
		{
			OPENSSL_cleanse(Bytes.GetData(), Bytes.Num());
			Bytes.Empty();
		}
	}

	void Guid(FRTSStartWire& Wire, const FGuid Value)
	{
		Wire.Put(Value.A);
		Wire.Put(Value.B);
		Wire.Put(Value.C);
		Wire.Put(Value.D);
	}

	TArray<uint8> Sign(const TArray<uint8>& Key, const FString& Domain, const FString& Challenge,
		const TArray<uint8>& Context)
	{
		if (Key.Num() != FRTSReturnSeat::KeySize || Challenge.IsEmpty())
		{
			return {};
		}
		FRTSStartWire Wire;
		Wire.PutText(Domain);
		Wire.PutText(Challenge);
		Wire.Data.Append(Context);
		TArray<uint8> Result;
		Result.SetNumZeroed(FRTSReturnSeat::KeySize);
		unsigned int Length = 0;
		if (not Wire.bValid || not HMAC(EVP_sha256(), Key.GetData(), Key.Num(), Wire.Data.GetData(),
			Wire.Data.Num(), Result.GetData(), &Length) || Length != FRTSReturnSeat::KeySize)
		{
			return {};
		}
		return Result;
	}

	FString Option(const FString& URL)
	{
		int32 First = INDEX_NONE;
		return URL.FindChar(TEXT('?'), First)
			? UGameplayStatics::ParseOption(URL.Mid(First), TEXT("RTSReturnProof")) : FString();
	}
}

bool FRTSReturnSeat::Issue()
{
	Forget();
	Reservation = FGuid::NewGuid();
	Secret.SetNumZeroed(KeySize);
	if (not Setup.Legal() || not Reservation.IsValid() || RAND_bytes(Secret.GetData(), KeySize) != 1)
	{
		Forget();
		return false;
	}
	return true;
}

void FRTSReturnSeat::Abandon()
{
	RTSReturnAuth::Wipe(Pending);
	AcceptedProof.Empty();
	RTSReturnAuth::Wipe(CandidateKey);
	Connection.Reset();
}

void FRTSReturnSeat::Forget()
{
	Abandon();
	RTSReturnAuth::Wipe(Secret);
	Reservation.Invalidate();
	Failures.Reset();
	Consumed.Reset();
}

void FRTSReturnSeat::Rotate()
{
	if (Pending.Num() == KeySize)
	{
		RTSReturnAuth::Wipe(Secret);
		Secret = MoveTemp(Pending);
		Abandon();
	}
}

TArray<uint8> FRTSReturnSeat::Hello(const FString& Challenge, const FGuid Attempt, const TArray<uint8>& Key) const
{
	if (not Reservation.IsValid() || not Attempt.IsValid() || not Setup.Legal())
	{
		return {};
	}
	FRTSStartWire Wire;
	RTSReturnAuth::Guid(Wire, Setup.MatchNonce);
	RTSReturnAuth::Guid(Wire, Reservation);
	RTSReturnAuth::Guid(Wire, Attempt);
	Wire.Put(Setup.Protocol);
	Wire.PutText(Setup.Hash());
	const auto Proof = RTSReturnAuth::Sign(Key, TEXT("ResumeHello"), Challenge, Wire.Data);
	if (Proof.IsEmpty())
	{
		return {};
	}
	Wire.Data.Append(Proof);
	return MoveTemp(Wire.Data);
}

bool FRTSReturnSeat::Stage(const FString& Challenge, const FGuid Attempt)
{
	const auto Message = Hello(Challenge, Attempt, Secret);
	if (Message.IsEmpty())
	{
		return false;
	}
	Pending = RTSReturnAuth::Sign(Secret, TEXT("Rotate"), Challenge, Message);
	return Pending.Num() == KeySize;
}

bool FRTSReturnSeat::Verify(const FString& Challenge, const TArray<uint8>& Message, const int64 Now)
{
	constexpr int32 Limit = 3;
	constexpr int64 Interval = 10 * RTSStart::Second;
	Failures.RemoveAll([Now](const int64 Stamp)
	{
		return Now - Stamp >= Interval;
	});
	if (Failures.Num() >= Limit || not AcceptedProof.IsEmpty())
	{
		return false;
	}
	Failures.Add(Now);
	if (Message.Num() != RTSReturnAuth::HelloSize)
	{
		return false;
	}
	FRTSStartWire Wire;
	Wire.Data = Message;
	Wire.Cursor = RTSReturnAuth::NonceBytes * 2;
	FGuid Attempt;
	Attempt.A = Wire.Number();
	Attempt.B = Wire.Number();
	Attempt.C = Wire.Number();
	Attempt.D = Wire.Number();
	const auto Expected = Hello(Challenge, Attempt, Secret);
	if (Consumed.Contains(Attempt) || Expected.Num() != Message.Num() || CRYPTO_memcmp(Expected.GetData(), Message.GetData(), Message.Num())
		|| not Stage(Challenge, Attempt))
	{
		return false;
	}
	Consumed.Add(Attempt);
	Failures.Pop();
	AcceptedProof = BytesToHex(Message.GetData(), Message.Num());
	return true;
}

FString FRTSReturnSeat::LoginOptions(const FString& Challenge, const bool bTryPending)
{
	const FGuid Attempt = FGuid::NewGuid();
	const auto& Key = bTryPending ? Pending : Secret;
	const auto Message = Hello(Challenge, Attempt, Key);
	if (Message.IsEmpty())
	{
		return {};
	}
	// Keep both persistent candidates intact until the authenticated server accepts this attempt.
	AcceptedProof = BytesToHex(Message.GetData(), Message.Num());
	CandidateKey = RTSReturnAuth::Sign(Key, TEXT("Rotate"), Challenge, Message);
	bUsedPending = bTryPending;
	return CandidateKey.Num() == KeySize ? TEXT("RTSReturnProof=") + AcceptedProof : FString();
}

bool FRTSReturnSeat::Accepted()
{
	if (CandidateKey.Num() != KeySize)
	{
		return false;
	}
	if (bUsedPending)
	{
		RTSReturnAuth::Wipe(Secret);
		Secret = MoveTemp(Pending);
	}
	Pending = MoveTemp(CandidateKey);
	return Save();
}

bool FRTSReturnSeat::PreLogin(UWorld& World, const FString& Options)
{
	auto* const Driver = World.GetNetDriver();
	const FString Proof = RTSReturnAuth::Option(Options);
	if (not Driver || Proof.Len() != RTSReturnAuth::HelloSize * 2)
	{
		return Verify({}, {}, RTSStart::Now());
	}
	TArray<uint8> Message;
	Message.SetNumZeroed(RTSReturnAuth::HelloSize);
	if (HexToBytes(Proof, Message.GetData()) != Message.Num() || not BytesToHex(Message.GetData(), Message.Num()).Equals(Proof, ESearchCase::CaseSensitive))
	{
		return Verify({}, {}, RTSStart::Now());
	}
	for (const auto& Candidate : Driver->ClientConnections)
	{
		if (Candidate && RTSReturnAuth::Option(Candidate->RequestURL) == Proof
			&& Verify(Candidate->Challenge, Message, RTSStart::Now()))
		{
			UNetConnection* const PendingConnection = Candidate;
			Connection = PendingConnection;
			return true;
		}
	}
	return false;
}

bool FRTSReturnSeat::Consume(UNetConnection& Candidate, const FString& Options)
{
	if (Connection.Get() != &Candidate || AcceptedProof.IsEmpty() || AcceptedProof != RTSReturnAuth::Option(Options))
	{
		return false;
	}
	Connection.Reset();
	return true;
}
