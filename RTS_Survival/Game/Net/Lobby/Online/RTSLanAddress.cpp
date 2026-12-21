#include "RTSLanAddress.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "IPAddress.h"
#include "Misc/ConfigCacheIni.h"
#include "SocketSubsystem.h"

namespace RTSLan
{
	constexpr int32 DefaultPort = 7777;
	constexpr auto AddressSection = TEXT("RTS.Coop");
	constexpr auto AddressKey = TEXT("LastAddress");

	static bool Decimal(const FString& Value)
	{
		for (const TCHAR Letter : Value)
		{
			if (Letter < TEXT('0') || Letter > TEXT('9'))
			{
				return false;
			}
		}
		return not Value.IsEmpty();
	}

	static bool IsIPv4(const TArray<FString>& Labels)
	{
		constexpr int32 OctetCount = 4;
		constexpr int32 MaxDigits = 3;
		if (Labels.Num() != OctetCount)
		{
			return false;
		}
		for (const FString& Label : Labels)
		{
			if (Label.Len() > MaxDigits || not Decimal(Label) || (Label.Len() > 1 && Label.StartsWith(TEXT("0")))
				|| FCString::Atoi(*Label) > MAX_uint8)
			{
				return false;
			}
		}
		constexpr int32 MulticastStart = 224;
		const int32 FirstOctet = FCString::Atoi(*Labels[0]);
		return FirstOctet > 0 && FirstOctet < MulticastStart;
	}

	static bool ValidLabel(const FString& Label)
	{
		constexpr int32 MaxLabel = 63;
		constexpr TCHAR MaxAscii = 0x7f;
		if (Label.IsEmpty() || Label.Len() > MaxLabel || Label.StartsWith(TEXT("-")) || Label.EndsWith(TEXT("-")))
		{
			return false;
		}
		for (const TCHAR Letter : Label)
		{
			if (Letter > MaxAscii || (not FChar::IsAlnum(Letter) && Letter != TEXT('-')))
			{
				return false;
			}
		}
		return true;
	}

	FString ParseAddress(const FString& Input)
	{
		constexpr int32 MaxHost = 253;
		constexpr int32 MaxPortDigits = 5;
		FString Host = Input.TrimStartAndEnd();
		int32 Separator = INDEX_NONE;
		int32 Port = DefaultPort;
		if (Host.FindChar(TEXT(':'), Separator))
		{
			const FString Number = Host.Mid(Separator + 1);
			if (Number.Len() > MaxPortDigits || not Decimal(Number))
			{
				return {};
			}
			Port = FCString::Atoi(*Number);
			Host.LeftInline(Separator);
		}
		// UE interprets a single character followed by a colon as a drive letter.
		if (Port <= 0 || Port > MAX_uint16 || Host.Len() <= 1 || Host.Len() > MaxHost)
		{
			return {};
		}
		TArray<FString> Labels;
		Host.ParseIntoArray(Labels, TEXT("."), false);
		if (Labels.IsEmpty() || (Decimal(Labels.Last()) && not IsIPv4(Labels)))
		{
			return {};
		}
		for (const FString& Label : Labels)
		{
			if (not ValidLabel(Label))
			{
				return {};
			}
		}
		return TravelPrefix + Host + TEXT(":") + LexToString(Port);
	}

	TArray<FString> HostAddresses(UWorld& World)
	{
		auto* const Driver = World.GetNetDriver();
		auto* const Sockets = Driver ? Driver->GetSocketSubsystem() : nullptr;
		const auto Local = Driver ? Driver->GetLocalAddr() : nullptr;
		TArray<TSharedPtr<FInternetAddr>> Adapters;
		TArray<FString> Result;
		if (not Sockets || not Local || not Sockets->GetLocalAdapterAddresses(Adapters))
		{
			return Result;
		}
		const int32 Port = Local->GetPort();
		const FString Suffix = Port == DefaultPort ? FString() : TEXT(":") + LexToString(Port);
		for (const auto& Adapter : Adapters)
		{
			const FString Address = Adapter ? Adapter->ToString(false) : FString();
			if (Address.IsEmpty() || Address.Contains(TEXT(":")) || Address.StartsWith(TEXT("127."))
				|| Address.StartsWith(TEXT("169.254.")) || Address == TEXT("0.0.0.0"))
			{
				continue;
			}
			Result.AddUnique(Address + Suffix);
		}
		return Result;
	}

	FString LastAddress()
	{
		FString Address;
		if (GConfig)
		{
			GConfig->GetString(AddressSection, AddressKey, Address, GGameUserSettingsIni);
		}
		return Address;
	}

	void RememberAddress(const FString& Input)
	{
		const FString Address = Input.TrimStartAndEnd();
		if (not GConfig || ParseAddress(Address).IsEmpty() || Address == LastAddress())
		{
			return;
		}
		GConfig->SetString(AddressSection, AddressKey, *Address, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
}
