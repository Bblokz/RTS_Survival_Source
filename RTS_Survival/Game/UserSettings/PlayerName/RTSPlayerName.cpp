#include "RTSPlayerName.h"
#include "RTS_Survival/Game/UserSettings/RTSGameUserSettings.h"

namespace RTSPlayerName
{
	static bool IsMark(const TCHAR Letter)
	{
		return Letter == TEXT('-') || Letter == TEXT('_') || Letter == TEXT('.') || Letter == TEXT('\'');
	}

	FString Filter(const FString& Input)
	{
		FString Result;
		for (const TCHAR Letter : Input)
		{
			const bool bSpace = Letter == TEXT(' ') && not Result.IsEmpty() && not Result.EndsWith(TEXT(" "));
			if (FChar::IsAlnum(Letter) || IsMark(Letter) || bSpace)
			{
				Result.AppendChar(Letter);
			}
			if (Result.Len() == MaxLength)
			{
				break;
			}
		}
		return Result;
	}

	FString Clean(const FString& Input)
	{
		const FString Result = Filter(Input).TrimEnd();
		for (const TCHAR Letter : Result)
		{
			if (FChar::IsAlnum(Letter))
			{
				return Result;
			}
		}
		return FString();
	}

	FString Encode(const FString& Name)
	{
		const FTCHARToUTF8 Bytes(*Clean(Name));
		return BytesToHex(reinterpret_cast<const uint8*>(Bytes.Get()), Bytes.Length());
	}

	FString Decode(const FString& Code)
	{
		constexpr int32 DigitsPerByte = 2;
		constexpr int32 MaxBytesPerLetter = 4;
		if (Code.IsEmpty() || Code.Len() % DigitsPerByte != 0
			|| Code.Len() > MaxLength * MaxBytesPerLetter * DigitsPerByte)
		{
			return FString();
		}
		for (const TCHAR Digit : Code)
		{
			if (not FChar::IsHexDigit(Digit))
			{
				return FString();
			}
		}
		TArray<uint8> Bytes;
		Bytes.SetNumZeroed(Code.Len() / DigitsPerByte);
		HexToBytes(Code, Bytes.GetData());
		const FUTF8ToTCHAR Text(reinterpret_cast<const ANSICHAR*>(Bytes.GetData()), Bytes.Num());
		return Clean(FString::ConstructFromPtrSize(Text.Get(), Text.Length()));
	}

	FString Saved()
	{
		const auto* const Settings = URTSGameUserSettings::Get();
		// The file can be edited by hand.
		return IsValid(Settings) ? Clean(Settings->GetPlayerName()) : FString();
	}

	bool Save(const FString& Input)
	{
		const FString Name = Clean(Input);
		auto* const Settings = URTSGameUserSettings::GetMutable();
		if (Name.IsEmpty() || not IsValid(Settings))
		{
			return false;
		}
		Settings->SetPlayerName(Name);
		Settings->SaveSettings();
		return true;
	}
}
