// Copyright (C) Bas Blokzijl - All rights reserved.

#include "StatTablesDumpSubsystem.h"

#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Crc.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UObject/Class.h"
#include "UObject/PropertyPortFlags.h"
#include "UObject/UnrealType.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/Game/GameState/CPPGameState.h"
#include "RTS_Survival/Game/RTSGameInstance/RTSGameInstance.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/AttachedRockets/RocketAbilityTypes.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/DigInComponent/DigInType/DigInType.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponSystems.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSStatTablesDump, Log, All);

#if RTS_WITH_MAP_TESTS

namespace StatTablesDumpPrivate
{
	// Followed by the absolute path of the file to write: -StatTablesDump=D:/Dumps/before.txt
	const TCHAR* const DumpSwitchWithValue = TEXT("StatTablesDump=");
	const TCHAR* const ExitReason = TEXT("StatTablesDump");
	constexpr int32 ExitFrames = 30;
	constexpr float StartDelayGameSeconds = 5.f;
	// Game seconds the dump waits for the player profile; on a map that never loads one it is taken then.
	constexpr float ProfileWaitGameSeconds = 30.f;
	constexpr double StartTimeoutRealSeconds = 240.0;

	constexpr int32 Owners[] = {0, 1, 2, 3, 4, 222};
	// The owner every other owner is compared with in the aliasing section.
	constexpr int32 AliasReferenceOwner = 2;

	const TCHAR* const NoOwner = TEXT("-");
	const TCHAR* const StateSet = TEXT("set");
	// Only the weapon getter tells a key without an entry apart from an entry.
	const TCHAR* const StateMissing = TEXT("missing");
	// The other getters hand out a default struct for a key without an entry.
	const TCHAR* const StateMissingOrDefault = TEXT("missing_or_default");
	const TCHAR* const StateEmptyOrMissing = TEXT("empty_or_missing");

	const TCHAR* const KindWeapon = TEXT("weapon");
	const TCHAR* const KindTank = TEXT("tank");
	const TCHAR* const KindStandaloneTurret = TEXT("standalone_turret");
	const TCHAR* const KindNomadic = TEXT("nomadic");
	const TCHAR* const KindSquad = TEXT("squad");
	const TCHAR* const KindDigIn = TEXT("dig_in");
	const TCHAR* const KindAttachedRocket = TEXT("attached_rocket");
	const TCHAR* const KindAircraft = TEXT("aircraft");
	const TCHAR* const KindBxpPlayer = TEXT("bxp_player");
	const TCHAR* const KindBxpEnemy = TEXT("bxp_enemy");
	const TCHAR* const KindTankNoOwner = TEXT("tank_no_owner");
	const TCHAR* const KindTankAbilities = TEXT("tank_abilities");
	const TCHAR* const KindNomadicAbilities = TEXT("nomadic_abilities");
	const TCHAR* const KindSquadAbilities = TEXT("squad_abilities");
	const TCHAR* const KindBxpAbilities = TEXT("bxp_abilities");
	const TCHAR* const KindFallbackWeapon = TEXT("fallback_weapon");

	const TCHAR* const OwnedKinds[] = {
		KindWeapon, KindTank, KindStandaloneTurret, KindNomadic, KindSquad, KindDigIn, KindAttachedRocket,
		KindAircraft
	};

	FString MakeGroupKey(const TCHAR* Section, const TCHAR* Kind, const FString& Owner)
	{
		return FString::Printf(TEXT("%s|%s|%s"), Section, Kind, *Owner);
	}

	/** The text of the dump file, with the entries of each kind and owner kept apart to compare owners. */
	struct FStatTablesDumpText
	{
		FString Text;
		int32 LineCount = 0;
		// Per section, kind and owner: every key with its value, in key order.
		TMap<FString, FString> EntriesPerGroup;

		void AddLine(const FString& Line)
		{
			Text += Line;
			Text += TEXT("\n");
			++LineCount;
		}

		void AddEntry(const TCHAR* Section, const TCHAR* Kind, const FString& Owner, const FString& Key,
		              const TCHAR* State, const FString& Value)
		{
			FString Line = FString::Printf(TEXT("%s|%s|owner=%s|key=%s|%s|"), Section, Kind, *Owner, *Key, State);
			Line += Value;
			AddLine(Line);

			FString& GroupEntries = EntriesPerGroup.FindOrAdd(MakeGroupKey(Section, Kind, Owner));
			GroupEntries += Key;
			GroupEntries += TEXT("|");
			GroupEntries += State;
			GroupEntries += TEXT("|");
			GroupEntries += Value;
			GroupEntries += TEXT("\n");
		}
	};

	/** @return Every reflected field of the struct as one line of text; fields that are zero or empty are left out. */
	template <typename TStruct>
	FString ExportStruct(const TStruct& Value)
	{
		FString Text;
		TStruct::StaticStruct()->ExportText(Text, &Value, nullptr, nullptr, PPF_None, nullptr);
		Text.ReplaceCharInline(TEXT('\n'), TEXT(' '));
		Text.ReplaceCharInline(TEXT('\r'), TEXT(' '));
		return Text;
	}

	FString ExportAbilities(const TArray<FUnitAbilityEntry>& Abilities)
	{
		FString Text = FString::Printf(TEXT("num=%d"), Abilities.Num());
		for (const FUnitAbilityEntry& EachAbility : Abilities)
		{
			Text += TEXT(" ");
			Text += ExportStruct(EachAbility);
		}
		return Text;
	}

	// The last entry of a reflected enum is its generated _MAX value, which is not a key.
	int32 GetNumKeys(const UEnum& Enum)
	{
		return Enum.ContainsExistingMax() ? Enum.NumEnums() - 1 : Enum.NumEnums();
	}

	FString GetKeyLabel(const UEnum& Enum, const int32 EnumIndex)
	{
		return FString::Printf(TEXT("%s(%lld)"), *Enum.GetNameStringByIndex(EnumIndex),
		                       Enum.GetValueByIndex(EnumIndex));
	}

	/**
	 * @brief Writes one line per key of the enum with the struct the getter hands out for it.
	 * @param Getter Called with every key; returns the struct by value.
	 */
	template <typename TEnum, typename TStruct, typename TGetter>
	void DumpStructKind(FStatTablesDumpText& Dump, const TCHAR* Section, const TCHAR* Kind, const FString& Owner,
	                    TGetter&& Getter)
	{
		const UEnum* Enum = StaticEnum<TEnum>();
		if (Enum == nullptr)
		{
			Dump.AddLine(FString::Printf(TEXT("%s|%s|owner=%s|key=-|enum_not_reflected|"), Section, Kind, *Owner));
			return;
		}
		const FString DefaultText = ExportStruct(TStruct());
		const int32 NumKeys = GetNumKeys(*Enum);
		for (int32 EnumIndex = 0; EnumIndex < NumKeys; ++EnumIndex)
		{
			const TEnum Key = static_cast<TEnum>(Enum->GetValueByIndex(EnumIndex));
			const TStruct Value = Getter(Key);
			const FString ValueText = ExportStruct(Value);
			Dump.AddEntry(Section, Kind, Owner, GetKeyLabel(*Enum, EnumIndex),
			              ValueText == DefaultText ? StateMissingOrDefault : StateSet, ValueText);
		}
	}

	/** @param Getter Called with every key of the enum; returns the abilities as an array by value. */
	template <typename TEnum, typename TGetter>
	void DumpAbilitiesKind(FStatTablesDumpText& Dump, const TCHAR* Section, const TCHAR* Kind, TGetter&& Getter)
	{
		const UEnum* Enum = StaticEnum<TEnum>();
		if (Enum == nullptr)
		{
			Dump.AddLine(FString::Printf(TEXT("%s|%s|owner=%s|key=-|enum_not_reflected|"), Section, Kind, NoOwner));
			return;
		}
		const int32 NumKeys = GetNumKeys(*Enum);
		for (int32 EnumIndex = 0; EnumIndex < NumKeys; ++EnumIndex)
		{
			const TEnum Key = static_cast<TEnum>(Enum->GetValueByIndex(EnumIndex));
			const TArray<FUnitAbilityEntry> Abilities = Getter(Key);
			Dump.AddEntry(Section, Kind, NoOwner, GetKeyLabel(*Enum, EnumIndex),
			              Abilities.Num() == 0 ? StateEmptyOrMissing : StateSet, ExportAbilities(Abilities));
		}
	}

	void DumpWeaponsOfOwner(FStatTablesDumpText& Dump, const TCHAR* Section, const int32 Owner,
	                        ACPPGameState& GameState)
	{
		const FString OwnerLabel = FString::FromInt(Owner);
		const UEnum* Enum = StaticEnum<EWeaponName>();
		if (Enum == nullptr)
		{
			Dump.AddLine(FString::Printf(TEXT("%s|%s|owner=%s|key=-|enum_not_reflected|"), Section, KindWeapon,
			                             *OwnerLabel));
			return;
		}
		const int32 NumKeys = GetNumKeys(*Enum);
		for (int32 EnumIndex = 0; EnumIndex < NumKeys; ++EnumIndex)
		{
			const EWeaponName Key = static_cast<EWeaponName>(Enum->GetValueByIndex(EnumIndex));
			const FWeaponData* WeaponData = GameState.GetWeaponDataOfPlayer(Owner, Key);
			if (WeaponData == nullptr)
			{
				Dump.AddEntry(Section, KindWeapon, OwnerLabel, GetKeyLabel(*Enum, EnumIndex), StateMissing,
				              TEXT("<missing>"));
				continue;
			}
			Dump.AddEntry(Section, KindWeapon, OwnerLabel, GetKeyLabel(*Enum, EnumIndex), StateSet,
			              ExportStruct(*WeaponData));
		}
	}

	void DumpTablesOfOwner(FStatTablesDumpText& Dump, const TCHAR* Section, const int32 Owner,
	                       ACPPGameState& GameState)
	{
		const FString OwnerLabel = FString::FromInt(Owner);
		DumpWeaponsOfOwner(Dump, Section, Owner, GameState);
		DumpStructKind<ETankSubtype, FTankData>(
			Dump, Section, KindTank, OwnerLabel, [&GameState, Owner](const ETankSubtype Key)
			{
				return GameState.GetTankDataOfPlayer(Owner, Key);
			});
		DumpStructKind<EStandaloneTurretSubtype, FStandaloneTurretData>(
			Dump, Section, KindStandaloneTurret, OwnerLabel, [&GameState, Owner](const EStandaloneTurretSubtype Key)
			{
				return GameState.GetStandaloneTurretDataOfPlayer(Owner, Key);
			});
		DumpStructKind<ENomadicSubtype, FNomadicData>(
			Dump, Section, KindNomadic, OwnerLabel, [&GameState, Owner](const ENomadicSubtype Key)
			{
				return GameState.GetNomadicDataOfPlayer(Owner, Key);
			});
		DumpStructKind<ESquadSubtype, FSquadData>(
			Dump, Section, KindSquad, OwnerLabel, [&GameState, Owner](const ESquadSubtype Key)
			{
				return GameState.GetSquadDataOfPlayer(Owner, Key);
			});
		DumpStructKind<EDigInType, FDigInData>(
			Dump, Section, KindDigIn, OwnerLabel, [&GameState, Owner](const EDigInType Key)
			{
				return GameState.GetDigInDataOfPlayer(Owner, Key);
			});
		DumpStructKind<ERocketAbility, FAttachedRocketsData>(
			Dump, Section, KindAttachedRocket, OwnerLabel, [&GameState, Owner](const ERocketAbility Key)
			{
				return GameState.GetAttachedRocketDataOfPlayer(Owner, Key);
			});
		// The aircraft getter takes the subtype first and the owner as uint8.
		const uint8 AircraftOwner = static_cast<uint8>(Owner);
		DumpStructKind<EAircraftSubtype, FAircraftData>(
			Dump, Section, KindAircraft, OwnerLabel, [&GameState, AircraftOwner](const EAircraftSubtype Key)
			{
				return GameState.GetAircraftDataOfPlayer(Key, AircraftOwner);
			});
	}

	void DumpTablesWithoutOwner(FStatTablesDumpText& Dump, const TCHAR* Section, ACPPGameState& GameState)
	{
		DumpStructKind<EBuildingExpansionType, FBxpData>(
			Dump, Section, KindBxpPlayer, NoOwner, [&GameState](const EBuildingExpansionType Key)
			{
				return GameState.GetPlayerBxpData(Key, nullptr);
			});
		DumpStructKind<EBuildingExpansionType, FBxpData>(
			Dump, Section, KindBxpEnemy, NoOwner, [&GameState](const EBuildingExpansionType Key)
			{
				return GameState.GetEnemyBxpData(Key, nullptr);
			});
		DumpStructKind<ETankSubtype, FTankData>(
			Dump, Section, KindTankNoOwner, NoOwner, [&GameState](const ETankSubtype Key)
			{
				return GameState.GetTankData(Key);
			});
		DumpAbilitiesKind<ETankSubtype>(Dump, Section, KindTankAbilities, [&GameState](const ETankSubtype Key)
		{
			return GameState.GetTankAbilities(Key);
		});
		DumpAbilitiesKind<ENomadicSubtype>(Dump, Section, KindNomadicAbilities, [&GameState](const ENomadicSubtype Key)
		{
			return GameState.GetNomadicAbilities(Key);
		});
		DumpAbilitiesKind<ESquadSubtype>(Dump, Section, KindSquadAbilities, [&GameState](const ESquadSubtype Key)
		{
			return GameState.GetSquadAbilities(Key);
		});
		DumpAbilitiesKind<EBuildingExpansionType>(
			Dump, Section, KindBxpAbilities, [&GameState](const EBuildingExpansionType Key)
			{
				return GameState.GetBxpAbilities(Key);
			});

		const FWeaponData* FallbackWeapon = GameState.GetDefaultFallBackWeapon();
		Dump.AddEntry(Section, KindFallbackWeapon, NoOwner, TEXT("-"),
		              FallbackWeapon == nullptr ? StateMissing : StateSet,
		              FallbackWeapon == nullptr ? FString(TEXT("<missing>")) : ExportStruct(*FallbackWeapon));
	}

	void DumpGameState(FStatTablesDumpText& Dump, const TCHAR* Section, const FString& Description,
	                   ACPPGameState& GameState)
	{
		Dump.AddLine(FString::Printf(TEXT("# section %s: %s"), Section, *Description));
		for (const int32 Owner : Owners)
		{
			DumpTablesOfOwner(Dump, Section, Owner, GameState);
		}
		DumpTablesWithoutOwner(Dump, Section, GameState);
	}

	/** @return The label of the first weapon the reference owner has data for; OutWeapon is only set then. */
	FString FindFirstExistingWeapon(ACPPGameState& GameState, EWeaponName& OutWeapon)
	{
		const UEnum* Enum = StaticEnum<EWeaponName>();
		if (Enum == nullptr)
		{
			return FString();
		}
		const int32 NumKeys = GetNumKeys(*Enum);
		for (int32 EnumIndex = 0; EnumIndex < NumKeys; ++EnumIndex)
		{
			const EWeaponName Key = static_cast<EWeaponName>(Enum->GetValueByIndex(EnumIndex));
			if (GameState.GetWeaponDataOfPlayer(AliasReferenceOwner, Key) != nullptr)
			{
				OutWeapon = Key;
				return GetKeyLabel(*Enum, EnumIndex);
			}
		}
		return FString();
	}

	/**
	 * @brief States per owner and kind whether the dumped text equals that of the reference owner, and whether the
	 * weapon getter hands both owners the same object.
	 * @param DumpedSection The section of the dump that was taken from GameState.
	 */
	void DumpAliasing(FStatTablesDumpText& Dump, const TCHAR* DumpedSection, ACPPGameState& GameState)
	{
		const FString ReferenceOwnerLabel = FString::FromInt(AliasReferenceOwner);
		EWeaponName FirstWeapon = EWeaponName::DEFAULT_WEAPON;
		const FString FirstWeaponLabel = FindFirstExistingWeapon(GameState, FirstWeapon);
		for (const int32 Owner : Owners)
		{
			if (Owner == AliasReferenceOwner)
			{
				continue;
			}
			const FString OwnerLabel = FString::FromInt(Owner);
			for (const TCHAR* const Kind : OwnedKinds)
			{
				const FString* OwnerEntries = Dump.EntriesPerGroup.Find(MakeGroupKey(DumpedSection, Kind, OwnerLabel));
				const FString* ReferenceEntries = Dump.EntriesPerGroup.Find(
					MakeGroupKey(DumpedSection, Kind, ReferenceOwnerLabel));
				const bool bEqual = OwnerEntries != nullptr && ReferenceEntries != nullptr
					&& OwnerEntries->Equals(*ReferenceEntries, ESearchCase::CaseSensitive);
				Dump.AddLine(FString::Printf(TEXT("C|%s_equals_owner_%d|owner=%s|key=section_%s|%d"), Kind,
				                             AliasReferenceOwner, *OwnerLabel, DumpedSection, bEqual ? 1 : 0));
			}
			if (FirstWeaponLabel.IsEmpty())
			{
				Dump.AddLine(FString::Printf(TEXT("C|weapon_same_object_as_owner_%d|owner=%s|key=section_%s|no_weapon"),
				                             AliasReferenceOwner, *OwnerLabel, DumpedSection));
				continue;
			}
			const bool bSameObject = GameState.GetWeaponDataOfPlayer(Owner, FirstWeapon)
				== GameState.GetWeaponDataOfPlayer(AliasReferenceOwner, FirstWeapon);
			Dump.AddLine(FString::Printf(TEXT("C|weapon_same_object_as_owner_%d|owner=%s|key=section_%s|%s=%d"),
			                             AliasReferenceOwner, *OwnerLabel, DumpedSection, *FirstWeaponLabel,
			                             bSameObject ? 1 : 0));
		}

		const FString* PlayerBxpEntries = Dump.EntriesPerGroup.Find(MakeGroupKey(DumpedSection, KindBxpPlayer, NoOwner));
		const FString* EnemyBxpEntries = Dump.EntriesPerGroup.Find(MakeGroupKey(DumpedSection, KindBxpEnemy, NoOwner));
		const bool bBxpEqual = PlayerBxpEntries != nullptr && EnemyBxpEntries != nullptr
			&& PlayerBxpEntries->Equals(*EnemyBxpEntries, ESearchCase::CaseSensitive);
		Dump.AddLine(FString::Printf(TEXT("C|bxp_player_equals_bxp_enemy|owner=%s|key=section_%s|%d"), NoOwner,
		                             DumpedSection, bBxpEqual ? 1 : 0));
	}

	// What decides the content of the tables besides the code: all of it is the same for two runs to compare.
	void DumpHeader(FStatTablesDumpText& Dump, const UWorld& World, const ACPPGameState& GameState)
	{
		Dump.AddLine(TEXT("# RTS stat tables dump, format 1: section|kind|owner|key|state|value"));
		Dump.AddLine(FString::Printf(TEXT("# map=%s"), *World.GetMapName()));
		Dump.AddLine(FString::Printf(TEXT("# live_game_state_class=%s"), *GameState.GetClass()->GetName()));
		Dump.AddLine(FString::Printf(TEXT("# live_vehicle_balance=%d"),
		                             static_cast<int32>(GameState.GetVehicleBalance())));
		const URTSGameInstance* GameInstance = Cast<URTSGameInstance>(World.GetGameInstance());
		const bool bHasFaction = IsValid(GameInstance) && GameInstance->GetHasPlayerFaction();
		Dump.AddLine(FString::Printf(TEXT("# player_faction=%d"),
		                             bHasFaction ? static_cast<int32>(GameInstance->GetPlayerFaction()) : -1));
		// Below 1 the player's field defenses in bxp_player of section A are discounted.
		Dump.AddLine(FString::Printf(TEXT("# live_player_field_defense_cost_mlt=%f"),
		                             GameState.GetPlayerFieldDefenseCostMlt()));
	}

	/** @brief Fills the dump with the header, the live game state, the class default objects and the aliasing. */
	void BuildDumpText(FStatTablesDumpText& Dump, const UWorld& World, ACPPGameState& GameState)
	{
		// The getters report every key without an entry; unsuppressed, each report opens a dialog in an editor build.
		RTSFunctionLibrary::PushModalDialogSuppression();
		DumpHeader(Dump, World, GameState);

		const TCHAR* const LiveSection = TEXT("A");
		const TCHAR* const NativeDefaultsSection = TEXT("B");
		const TCHAR* const LiveClassDefaultsSection = TEXT("B2");
		ACPPGameState* NativeDefaults = GetMutableDefault<ACPPGameState>();
		// A Blueprint game state has a default object of its own, which can hold saved copies of the reflected tables.
		ACPPGameState* LiveClassDefaults = GameState.GetClass() == ACPPGameState::StaticClass()
			                                   ? nullptr
			                                   : Cast<ACPPGameState>(GameState.GetClass()->GetDefaultObject());

		DumpGameState(Dump, LiveSection, TEXT("live game state"), GameState);
		if (IsValid(NativeDefaults))
		{
			DumpGameState(Dump, NativeDefaultsSection, TEXT("class default object of ACPPGameState"), *NativeDefaults);
		}
		if (IsValid(LiveClassDefaults))
		{
			DumpGameState(Dump, LiveClassDefaultsSection, TEXT("class default object of the live game state's class"),
			              *LiveClassDefaults);
		}

		Dump.AddLine(TEXT("# section C: aliasing; 1 = equal text, or the same weapon data object, as owner 2"));
		DumpAliasing(Dump, LiveSection, GameState);
		if (IsValid(NativeDefaults))
		{
			DumpAliasing(Dump, NativeDefaultsSection, *NativeDefaults);
		}
		if (IsValid(LiveClassDefaults))
		{
			DumpAliasing(Dump, LiveClassDefaultsSection, *LiveClassDefaults);
		}
		RTSFunctionLibrary::PopModalDialogSuppression();
	}
}

bool UStatTablesDumpSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* OuterWorld = Cast<UWorld>(Outer);
	if (not IsValid(OuterWorld) || not OuterWorld->IsGameWorld())
	{
		return false;
	}
	FString OutputPath;
	return FParse::Value(FCommandLine::Get(), StatTablesDumpPrivate::DumpSwitchWithValue, OutputPath, false);
}

void UStatTablesDumpSubsystem::Tick(const float DeltaTime)
{
	switch (M_Stage)
	{
	case EStage::WaitingForStart:
		TickWaitingForStart();
		return;
	case EStage::ExitPending:
		if (--M_ExitFramesLeft <= 0)
		{
			M_Stage = EStage::Finished;
			FPlatformMisc::RequestExit(false, StatTablesDumpPrivate::ExitReason);
		}
		return;
	case EStage::Finished:
		return;
	}
}

void UStatTablesDumpSubsystem::TickWaitingForStart()
{
	using namespace StatTablesDumpPrivate;
	const UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	const double NowRealSeconds = FPlatformTime::Seconds();
	if (M_FirstTickRealSeconds < 0.0)
	{
		M_FirstTickRealSeconds = NowRealSeconds;
	}
	if (NowRealSeconds - M_FirstTickRealSeconds > StartTimeoutRealSeconds)
	{
		DumpAndFinish(TEXT("start_timeout"));
		return;
	}
	if (not StartGameAndGetIsReady() || World->GetTimeSeconds() < StartDelayGameSeconds)
	{
		return;
	}
	// The profile loader applies the technologies of the player's cards; they change the player's tables.
	const ACPPController* Controller = FRTS_Statics::GetRTSController(this);
	if (IsValid(Controller) && Controller->GetHasPlayerProfileLoaded())
	{
		DumpAndFinish(TEXT("profile_loaded"));
		return;
	}
	if (World->GetTimeSeconds() < ProfileWaitGameSeconds)
	{
		return;
	}
	DumpAndFinish(TEXT("profile_wait_elapsed"));
}

bool UStatTablesDumpSubsystem::StartGameAndGetIsReady() const
{
	ACPPController* Controller = FRTS_Statics::GetRTSController(this);
	if (not IsValid(Controller))
	{
		return false;
	}
	// The map boots paused behind the start-game widget; start it as the player's "Press To Start" does.
	UPlayerStartGameControl* StartGameControl = Controller->FindComponentByClass<UPlayerStartGameControl>();
	if (IsValid(StartGameControl) && StartGameControl->GetIsWaitingForPlayerToStart())
	{
		StartGameControl->PlayerStartedGame();
	}
	if (Controller->GetIsGameOnPause())
	{
		Controller->PauseGame(ERTSPauseGameOptions::ForceUnpause);
	}
	return true;
}

void UStatTablesDumpSubsystem::DumpAndFinish(const TCHAR* GateThatFired)
{
	using namespace StatTablesDumpPrivate;
	UE_LOG(LogRTSStatTablesDump, Display, TEXT("RTS_STAT_TABLES_DUMP NOTE gate=%s"), GateThatFired);
	const UWorld* World = GetWorld();
	ACPPGameState* GameState = IsValid(World) ? World->GetGameState<ACPPGameState>() : nullptr;
	if (not IsValid(GameState))
	{
		Finish(false, TEXT("reason=no_game_state"));
		return;
	}
	FString OutputPath;
	if (not FParse::Value(FCommandLine::Get(), DumpSwitchWithValue, OutputPath, false) || OutputPath.IsEmpty())
	{
		Finish(false, TEXT("reason=no_output_path"));
		return;
	}

	FStatTablesDumpText Dump;
	BuildDumpText(Dump, *World, *GameState);

	// The count and the hash cover every line above the last one.
	const int32 LineCount = Dump.LineCount;
	const uint32 Hash = FCrc::StrCrc32(*Dump.Text);
	Dump.Text += FString::Printf(TEXT("# END lines=%d crc32=%08X\n"), LineCount, Hash);

	IFileManager::Get().MakeDirectory(*FPaths::GetPath(OutputPath), true);
	if (not FFileHelper::SaveStringToFile(Dump.Text, *OutputPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		Finish(false, FString::Printf(TEXT("reason=could_not_write_file file=%s"), *OutputPath));
		return;
	}
	Finish(true, FString::Printf(TEXT("lines=%d hash=%08X file=%s"), LineCount, Hash, *OutputPath));
}

void UStatTablesDumpSubsystem::Finish(const bool bPassed, const FString& Details)
{
	if (bPassed)
	{
		UE_LOG(LogRTSStatTablesDump, Display, TEXT("RTS_STAT_TABLES_DUMP RESULT PASS %s"), *Details);
	}
	else
	{
		UE_LOG(LogRTSStatTablesDump, Error, TEXT("RTS_STAT_TABLES_DUMP RESULT FAIL %s"), *Details);
	}
	M_ExitFramesLeft = StatTablesDumpPrivate::ExitFrames;
	M_Stage = EStage::ExitPending;
}

#else

bool UStatTablesDumpSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return false;
}

void UStatTablesDumpSubsystem::Tick(const float DeltaTime)
{
}

void UStatTablesDumpSubsystem::TickWaitingForStart()
{
}

bool UStatTablesDumpSubsystem::StartGameAndGetIsReady() const
{
	return false;
}

void UStatTablesDumpSubsystem::DumpAndFinish(const TCHAR* GateThatFired)
{
}

void UStatTablesDumpSubsystem::Finish(const bool bPassed, const FString& Details)
{
}

#endif

TStatId UStatTablesDumpSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UStatTablesDumpSubsystem, STATGROUP_Tickables);
}
