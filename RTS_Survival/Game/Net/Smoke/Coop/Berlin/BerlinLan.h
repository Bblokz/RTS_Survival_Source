#pragma once

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS
#include "CoreMinimal.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace BerlinLan
{
	// An unrelated Berlin lobby on the same subnet must never receive this drive's requests.
	inline FString RunTag()
	{
		FString Value;
		FGuid Id;
		if (FParse::Param(FCommandLine::Get(), TEXT("CoopBerlinPlay"))
			&& FParse::Value(FCommandLine::Get(), TEXT("NetSmokeRunId="), Value)
			&& FGuid::ParseExact(Value, EGuidFormats::Digits, Id))
		{
			return Value;
		}
		return FString();
	}

	// Keep the port discovered by OSS. The LAN backend appends the normal admission options.
	inline bool ResolveLocal(FString& Route)
	{
		if (RunTag().IsEmpty() || not FParse::Param(FCommandLine::Get(), TEXT("BerlinGuest")))
		{
			return true;
		}
		FString Address;
		FString Port;
		if (not Route.Split(TEXT(":"), &Address, &Port, ESearchCase::CaseSensitive, ESearchDir::FromEnd)
			|| not Port.IsNumeric() || FCString::Atoi(*Port) <= 0 || FCString::Atoi(*Port) > MAX_uint16)
		{
			return false;
		}
		Route = TEXT("127.0.0.1:") + Port;
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE BERLIN_JOIN route=%s"), *Route);
		return true;
	}
}
#endif
