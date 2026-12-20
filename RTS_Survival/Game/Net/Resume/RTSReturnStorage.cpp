#include "RTSReturnSeat.h"
#include "HAL/FileManager.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#if PLATFORM_WINDOWS
#include "Windows/WindowsHWrapper.h"
#include "Windows/AllowWindowsPlatformTypes.h"
#include <dpapi.h>
#include "Windows/HideWindowsPlatformTypes.h"
#endif

namespace RTSReturnStorage
{
	constexpr int32 MaxFile = 16384;
	// A seat kept by an older version has other fields; reading those as this setup would be garbage.
	constexpr uint32 Format = 0x52545300 + RTSLobby::Schema;
	FString Path()
	{
#if !UE_BUILD_SHIPPING
		FString Run;
		FGuid Id;
		if (FParse::Value(FCommandLine::Get(), TEXT("NetSmokeRunId="), Run) && FGuid::Parse(Run, Id))
		{
			return FPaths::ProjectSavedDir() / TEXT("Multiplayer") / Id.ToString(EGuidFormats::Digits) / TEXT("ReservedSeat.bin");
		}
#endif
		return FPaths::ProjectSavedDir() / TEXT("Multiplayer/ReservedSeat.bin");
	}

	bool Transform(TArray<uint8>& Input, TArray<uint8>& Output, const bool bProtect)
	{
#if PLATFORM_WINDOWS
		DATA_BLOB Source, Destination;
		Source.cbData = Input.Num();
		Source.pbData = Input.GetData();
		const bool bSuccess = bProtect
			? CryptProtectData(&Source, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &Destination) != 0
			: CryptUnprotectData(&Source, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &Destination) != 0;
		SecureZeroMemory(Input.GetData(), Input.Num());
		if (not bSuccess)
		{
			return false;
		}
		if (Destination.cbData <= MaxFile)
		{
			Output.Append(Destination.pbData, Destination.cbData);
		}
		SecureZeroMemory(Destination.pbData, Destination.cbData);
		LocalFree(Destination.pbData);
#endif
		return not Output.IsEmpty();
	}

	void Serialize(FArchive& Archive, FRTSReturnSeat& Seat)
	{
		Archive.ArMaxSerializeSize = MaxFile;
		uint32 Version = Format;
		Archive << Version;
		if (Version != Format)
		{
			Archive.SetError();
			return;
		}
		Archive << Seat.Revision << Seat.Reservation << Seat.Secret << Seat.Pending << Seat.BackendRoute;
		FRTSCoopMatchSetup::StaticStruct()->SerializeBin(Archive, &Seat.Setup);
	}
}

bool FRTSReturnSeat::Save() const
{
	using namespace RTSReturnStorage;
	if (not Setup.Legal() || not Reservation.IsValid() || Secret.Num() != KeySize || BackendRoute.IsEmpty())
	{
		return false;
	}
	TArray<uint8> Plain, Protected;
	FMemoryWriter Writer(Plain, true);
	auto Copy = *this;
	Serialize(Writer, Copy);
	Copy.Forget();
	const FString File = Path();
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(File), true);
	const FString Temporary = File + TEXT(".new");
	return not Writer.IsError() && Transform(Plain, Protected, true)
		&& FFileHelper::SaveArrayToFile(Protected, *Temporary)
		&& IFileManager::Get().Move(*File, *Temporary, true);
}

bool FRTSReturnSeat::Recover()
{
	using namespace RTSReturnStorage;
	TArray<uint8> Protected, Plain;
	const FString File = Path();
	const int64 Size = IFileManager::Get().FileSize(*File);
	if (Size <= 0 || Size > MaxFile || not FFileHelper::LoadFileToArray(Protected, *File)
		|| not Transform(Protected, Plain, false))
	{
		return false;
	}
	FRTSReturnSeat Loaded;
	FMemoryReader Reader(Plain, true);
	Serialize(Reader, Loaded);
	FMemory::Memzero(Plain.GetData(), Plain.Num());
	if (Reader.IsError() || not Reader.AtEnd() || not Loaded.Setup.Legal() || not Loaded.Reservation.IsValid()
		|| Loaded.Secret.Num() != KeySize || (Loaded.Pending.Num() && Loaded.Pending.Num() != KeySize)
		|| Loaded.BackendRoute.IsEmpty() || not Loaded.Revision)
	{
		Loaded.Forget();
		return false;
	}
	Forget();
	*this = MoveTemp(Loaded);
	return true;
}

void FRTSReturnSeat::Erase()
{
	IFileManager::Get().Delete(*RTSReturnStorage::Path());
}
