#include "RTSLobbyProfile.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DataTable.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/CardSystem/PlayerProfile/PlayerProfileLoader/FRTS_Profile.h"
#include "RTS_Survival/CardSystem/PlayerProfile/SavePlayerProfile/USavePlayerProfile.h"
#include "RTS_Survival/FactionSystem/FactionSelection/FactionPlayerController.h"
#include "RTS_Survival/FactionSystem/FactionSelection/TeamColorPicker/FactionTeamColorPickerLayout.h"
#include "RTS_Survival/Game/Net/Lobby/RTSCoopMatchSetup.h"
#include "RTS_Survival/Player/PlayerUnitVariantManager/PlayerUnitVariantManager.h"
#include "RTS_Survival/Units/Variants/UnitVariantDataAsset.h"
#include "RTS_Survival/Units/Variants/UnitVariantSettings.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace RTSLobbyProfile
{
	constexpr int32 LocalUser = 0;

	static FString SlotSuffix()
	{
		FString Suffix;
#if !UE_BUILD_SHIPPING
		// Tests give every process a file of its own and leave the player's alone.
		FParse::Value(FCommandLine::Get(), TEXT("RTSLobbyProfile="), Suffix);
#endif
		return Suffix;
	}

	static FString Slot(const TCHAR* Name)
	{
		const FString Suffix = SlotSuffix();
		return Suffix.IsEmpty() ? FString(Name) : FString::Printf(TEXT("%s_%s"), Name, *Suffix);
	}

	static FString MainSlot()
	{
		return Slot(TEXT("LobbyProfile"));
	}

	static FString BackupSlot()
	{
		return Slot(TEXT("LobbyProfileBackup"));
	}

	static bool Read(const FString& Name, FRTSLobbyProfile& OutProfile)
	{
		if (not UGameplayStatics::DoesSaveGameExist(Name, LocalUser))
		{
			return false;
		}
		const auto* const File = Cast<URTSLobbyProfileSave>(UGameplayStatics::LoadGameFromSlot(Name, LocalUser));
		if (not IsValid(File) || File->Version <= 0)
		{
			return false;
		}
		OutProfile = File->Profile;
		return true;
	}

	// The choices made on the older skirmish screens, taken over once: the first change writes the own file.
	static void TakeOver(FRTSLobbyProfile& Profile)
	{
		const auto* const Old = FRTS_Profile::LoadPlayerProfile();
		if (not IsValid(Old))
		{
			return;
		}
		Profile.Variants = Old->M_UnitVariantSelections;
		FLinearColor Chosen;
		if (FRTS_Profile::LoadSavedPlayerTeamColor(Chosen))
		{
			Profile.Palette = PaletteOf(Chosen);
		}
	}

	static void DropUnknown(FRTSLobbyProfile& Profile)
	{
		const FRTSLobbyProfile Standard;
		FRTSCoopChoices Known;
		Known.Faction = Profile.Faction;
		if (not Known.Legal())
		{
			Profile.Faction = Standard.Faction;
		}
		Known = FRTSCoopChoices();
		Known.Commander = Profile.Commander;
		if (not Known.Legal())
		{
			Profile.Commander = Standard.Commander;
		}
		Known = FRTSCoopChoices();
		Known.Support = Profile.Support;
		if (not Known.Legal())
		{
			Profile.Support = Standard.Support;
		}
		Profile.Palette = Profile.Palette <= RTSLobby::LastColour ? Profile.Palette : Standard.Palette;

		const auto* const Data = UUnitVariantSettings::Get()->LoadVariantDataAsset();
		if (not IsValid(Data))
		{
			// Only the file of a broken install; keep the choices for when it is repaired.
			return;
		}
		TArray<FUnitVariantSelection> Kept;
		Swap(Kept, Profile.Variants);
		for (const auto& Entry : Kept)
		{
			const FTrainingOption Unit = UPlayerUnitVariantManager::GetSpawnerKey(Entry.Unit);
			if (UPlayerUnitVariantManager::GetIsUnitTypeSupported(Unit.UnitType)
				&& Data->GetIsVariantImplemented(Unit, Entry.Variant))
			{
				Profile.Choose(Unit, Entry.Variant);
			}
		}
	}

	static FRTSLobbyProfile Load()
	{
		FRTSLobbyProfile Profile;
		if (not IsStored())
		{
			return Profile;
		}
		if (not Read(MainSlot(), Profile) && not Read(BackupSlot(), Profile) && SlotSuffix().IsEmpty())
		{
			TakeOver(Profile);
		}
		DropUnknown(Profile);
		UE_LOG(LogTemp, Display, TEXT("RTS_LOBBY_PROFILE loaded faction=%d commander=%d palette=%d support=%d variants=%d"),
			int32(Profile.Faction), int32(Profile.Commander), int32(Profile.Palette), int32(Profile.Support),
			Profile.Variants.Num());
		return Profile;
	}

	static FRTSLobbyProfile& Current()
	{
		static FRTSLobbyProfile Profile = Load();
		return Profile;
	}

	const FRTSLobbyProfile& Get()
	{
		return Current();
	}

	void Save(const FRTSLobbyProfile& Profile)
	{
		Current() = Profile;
		if (not IsStored())
		{
			return;
		}
		auto* const File = NewObject<URTSLobbyProfileSave>();
		File->Version = URTSLobbyProfileSave::CurrentVersion;
		File->Profile = Profile;
		// The backup follows a good main file, so one of the two always stays readable.
		if (not UGameplayStatics::SaveGameToSlot(File, MainSlot(), LocalUser)
			|| not UGameplayStatics::SaveGameToSlot(File, BackupSlot(), LocalUser))
		{
			RTSFunctionLibrary::ReportError(TEXT("The lobby profile could not be written; it holds until the game closes."
				"\nAt function: RTSLobbyProfile::Save"));
		}
	}

	bool IsStored()
	{
		return not SlotSuffix().IsEmpty() || (not RTSLobby::Fixture() && RTSLobby::RunTag().IsEmpty());
	}

	TArray<FTrainingOption> Units(const ERTSFaction Faction)
	{
		TArray<FTrainingOption> Result;
		const auto* const Data = UUnitVariantSettings::Get()->LoadVariantDataAsset();
		if (not IsValid(Data))
		{
			return Result;
		}
		for (const auto& Trained : AFactionPlayerController::GetFactionUnitsFromTrainingLayout(Faction))
		{
			const FTrainingOption Unit = UPlayerUnitVariantManager::GetSpawnerKey(Trained);
			if (Data->GetImplementedVariantCount(Unit) > 1)
			{
				Result.AddUnique(Unit);
			}
		}
		return Result;
	}

	TArray<FUnitVariantSelection> Variants(const FRTSLobbyProfile& Profile, const ERTSFaction Faction)
	{
		FRTSCoopChoices Choices;
		for (const auto& Unit : Units(Faction))
		{
			Choices.Choose(Unit, Profile.Variant(Unit));
		}
		return MoveTemp(Choices.Variants);
	}

	FLinearColor Colour(const FRTSLobbyProfile& Profile)
	{
		const auto Colours = FactionTeamColorPickerLayout::GetTeamColorOptions();
		return Colours.IsValidIndex(Profile.Palette) ? Colours[Profile.Palette].Color : FLinearColor::Transparent;
	}

	uint8 PaletteOf(const FLinearColor& Colour)
	{
		const auto Colours = FactionTeamColorPickerLayout::GetTeamColorOptions();
		for (int32 Index = 1; Index < Colours.Num(); ++Index)
		{
			if (Colour.A > 0.f && Colours[Index].Color.Equals(Colour))
			{
				return uint8(Index);
			}
		}
		return 0;
	}
}

EUnitVariant FRTSLobbyProfile::Variant(const FTrainingOption& Unit) const
{
	const auto* const Entry = Variants.FindByPredicate([&Unit](const FUnitVariantSelection& Candidate)
	{
		return Candidate.Unit == Unit;
	});
	return Entry ? Entry->Variant : EUnitVariant::Base;
}

void FRTSLobbyProfile::Choose(const FTrainingOption& Unit, const EUnitVariant Variant)
{
	Variants.RemoveAll([&Unit](const FUnitVariantSelection& Candidate)
	{
		return Candidate.Unit == Unit;
	});
	if (Variant != EUnitVariant::Base)
	{
		auto& Entry = Variants.AddDefaulted_GetRef();
		Entry.Unit = Unit;
		Entry.Variant = Variant;
	}
}
