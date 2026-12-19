#include "RTSLanAgreement.h"
THIRD_PARTY_INCLUDES_START
#pragma push_macro("UI")
#undef UI
#define UI RTSLanOpenSSLUI
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <openssl/rand.h>
#pragma pop_macro("UI")
THIRD_PARTY_INCLUDES_END

namespace RTSLanKey
{
	constexpr int32 Size = 32;
}

FRTSLanAgreement::~FRTSLanAgreement()
{
	if (M_Private.Num())
	{
		OPENSSL_cleanse(M_Private.GetData(), M_Private.Num());
	}
}

bool FRTSLanAgreement::Generate(FString& Public)
{
	using namespace RTSLanKey;
	M_Public.Reset();
	M_Private.SetNumUninitialized(Size);
	if (RAND_bytes(M_Private.GetData(), Size) != 1)
	{
		return false;
	}
	EVP_PKEY* const Local = EVP_PKEY_new_raw_private_key(EVP_PKEY_X25519, nullptr, M_Private.GetData(), Size);
	uint8 Raw[Size];
	size_t Length = Size;
	const bool bValid = Local && EVP_PKEY_get_raw_public_key(Local, Raw, &Length) == 1 && Length == Size;
	EVP_PKEY_free(Local);
	if (bValid)
	{
		M_Public = Public = BytesToHex(Raw, Size);
	}
	return bValid;
}

bool FRTSLanAgreement::Derive(const FString& Peer, const FGuid Match, const FGuid Reservation, TArray<uint8>& Out) const
{
	using namespace RTSLanKey;
	uint8 Bytes[Size];
	if (M_Public.IsEmpty() || Peer.Len() != Size * 2 || Peer == M_Public || not Match.IsValid()
		|| not Reservation.IsValid() || HexToBytes(Peer, Bytes) != Size || BytesToHex(Bytes, Size) != Peer)
	{
		return false;
	}
	EVP_PKEY* const Remote = EVP_PKEY_new_raw_public_key(EVP_PKEY_X25519, nullptr, Bytes, Size);
	EVP_PKEY* const Local = EVP_PKEY_new_raw_private_key(EVP_PKEY_X25519, nullptr, M_Private.GetData(), Size);
	EVP_PKEY_CTX* const Context = Local ? EVP_PKEY_CTX_new(Local, nullptr) : nullptr;
	uint8 Shared[Size];
	size_t Length = Size;
	const bool bValid = Remote && Context && EVP_PKEY_derive_init(Context) == 1
		&& EVP_PKEY_derive_set_peer(Context, Remote) == 1 && EVP_PKEY_derive(Context, Shared, &Length) == 1
		&& Length == Size && not FMemory::MemIsZero(Shared, Size);
	EVP_PKEY_CTX_free(Context);
	EVP_PKEY_free(Remote);
	EVP_PKEY_free(Local);
	const FString Keys = M_Public < Peer ? M_Public + Peer : Peer + M_Public;
	const FString Label = TEXT("RTS-Return-v18/") + Match.ToString() + Reservation.ToString() + Keys;
	const FTCHARToUTF8 Message(*Label);
	unsigned int Count = 0;
	uint8 Secret[Size];
	const bool bDerived = bValid && HMAC(EVP_sha256(), Shared, Size, reinterpret_cast<const uint8*>(Message.Get()),
		Message.Length(), Secret, &Count) && Count == Size;
	OPENSSL_cleanse(Shared, Size);
	if (bDerived)
	{
		Out.Reset(Size);
		Out.Append(Secret, Size);
	}
	OPENSSL_cleanse(Secret, Size);
	return bDerived;
}
