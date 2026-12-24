#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/FactionSystem/Factions/Factions.h"
#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishPersonality.h"
#include "RTS_Survival/GlobalAbilitySystem/RTSCommanders/RTSCommander.h"
#include "RTS_Survival/CardSystem/ERTSCard/ERTSCard.h"
#include "RTS_Survival/Units/Variants/UnitVariantTypes.h"
#include "RTSCoopCustomMap.h"
#include "RTSCoopSkirmish.h"
#include "RTSCoopMatchSetup.generated.h"

namespace RTSLobby
{
	constexpr uint8 Schema = 5;
	constexpr uint8 Host = 1;
	constexpr uint8 Guest = 2;
	constexpr uint8 LastColour = 8;
	constexpr double Timeout = 15.0;
	// Most letters the wire accepts; RTSPlayerName keeps real names shorter.
	constexpr int32 NameLimit = 24;
	// Most changed units the wire accepts; a faction has far fewer units with a choice.
	constexpr int32 VariantLimit = 64;
	constexpr auto HostTip = TEXT("The host does most of the game simulation and should be the person with the most powerful PC.");
	constexpr auto LobbyMap = TEXT("/Game/RTS_Survival/Maps/COOP/Coop_Lobby");
	constexpr auto CustomMapLabel = TEXT("Custom map");
	constexpr auto Menu = TEXT("/Game/RTS_Survival/Blueprints/GameUI/StartGame/StartGame");
	FString CleanName(const FString& Input);
	FString Content();
	bool Fixture();
	FString RunTag();
	bool LegalColours(uint8 First, uint8 Second, uint8 Enemy);
}

UENUM()
enum class ERTSCoopMap : uint8
{
	Invalid = 0,
	Berlin = 1,
	Fixture = 2,
	// A map from the world builder; FRTSCoopShared::Custom says which.
	Custom = 3
};

UENUM()
enum class ERTSLobbyAction : uint8
{
	EditSelf, EditShared, SetReady, Start, SetSkipFilms
};

USTRUCT()
struct FRTSCoopChoices
{
	GENERATED_BODY()

	UPROPERTY()
	ERTSFaction Faction = ERTSFaction::GerBreakthroughDoctrine;

	UPROPERTY()
	uint8 Palette = 1;

	UPROPERTY()
	ERTSCommander Commander = ERTSCommander::BalancedCommander;

	UPROPERTY()
	ERTSCard Support = ERTSCard::Card_Train_Scavengers;

	UPROPERTY()
	ERTSCard Armour = ERTSCard::Card_Train_Pz38T;

	// Units that are not the standard version, sorted by unit and each once, so equal choices have equal bytes.
	UPROPERTY()
	TArray<FUnitVariantSelection> Variants;

	EUnitVariant Variant(const FTrainingOption& Unit) const;
	// Keeps the order; the standard version removes the entry.
	void Choose(const FTrainingOption& Unit, EUnitVariant Variant);
	bool Legal() const;
	bool operator==(const FRTSCoopChoices& Other) const;
};

USTRUCT()
struct FRTSCoopShared
{
	GENERATED_BODY()

	UPROPERTY()
	ERTSCoopMap Map = ERTSCoopMap::Berlin;

	UPROPERTY()
	uint8 EnemyPalette = 0;

	UPROPERTY()
	ERTSGameDifficulty Difficulty = ERTSGameDifficulty::Normal;

	UPROPERTY()
	ESkirmishPersonality Personality = ESkirmishPersonality::Balanced;

	// Only read while Map is Custom.
	UPROPERTY()
	FRTSCoopCustomMap Custom;

	// Only read on a custom skirmish map; the enemy colour and personality above are for the other maps.
	UPROPERTY()
	FRTSCoopSkirmish Skirmish;

	bool IsSkirmish() const { return Map == ERTSCoopMap::Custom && Custom.bIsSkirmish; }
	FRTSMatchSides Sides() const { return IsSkirmish() ? Skirmish.Sides() : FRTSMatchSides(); }
	// Camo for a player that does not take part.
	uint8 AIPalette(int32 Player) const;
	// Whether an AI player has this colour.
	bool UsesColour(uint8 Palette) const;
	bool Legal() const;
	bool operator==(const FRTSCoopShared& Other) const;
	FString Package() const;
	// Whether this PC can play the map; a custom map must be the same file.
	bool Installed() const;
	FString Label() const;
};

USTRUCT()
struct FRTSCoopSeat
{
	GENERATED_BODY()

	UPROPERTY()
	uint8 Seat = 1;

	UPROPERTY()
	uint8 StartId = 1;

	UPROPERTY()
	FRTSCoopChoices Choices;
};

USTRUCT()
struct FRTSCoopMatchSetup
{
	GENERATED_BODY()

	FRTSCoopMatchSetup();

	UPROPERTY()
	uint8 Schema = RTSLobby::Schema;

	UPROPERTY()
	uint32 Protocol = 0;

	UPROPERTY()
	uint32 WorldFormat = 0;

	UPROPERTY()
	FGuid ContentId;

	UPROPERTY()
	FGuid MatchNonce;

	UPROPERTY()
	uint32 Seed = 0;

	UPROPERTY()
	bool bEvents = true;

	UPROPERTY()
	ERTSVehicleBalance Balance = ERTSVehicleBalance::Realistic;

	UPROPERTY()
	FRTSCoopShared Shared;

	UPROPERTY()
	FRTSCoopSeat Host;

	UPROPERTY()
	FRTSCoopSeat Guest;

	// Both players voted for it in the lobby. Frozen with the rest, so a returning guest plays by the same agreement.
	UPROPERTY()
	bool bSkipFilms = false;

	bool Legal() const;
	bool HasContent() const;
	TArray<uint8> Bytes() const;
	FString Hash() const;
	const FRTSCoopSeat& Row(uint8 Seat) const;
	// Everybody has a colour of their own; only an AI player may keep its camo.
	bool LegalColours() const;
	// The first colour that nobody has.
	uint8 FreeColour() const;
};

USTRUCT()
struct FRTSLobbyRequest
{
	GENERATED_BODY()

	UPROPERTY()
	FGuid Lobby;

	UPROPERTY()
	uint32 Revision = 0;

	UPROPERTY()
	ERTSLobbyAction Action = ERTSLobbyAction::SetReady;

	UPROPERTY()
	bool bReady = false;

	UPROPERTY()
	FRTSCoopChoices Self;

	UPROPERTY()
	FRTSCoopShared Shared;

	UPROPERTY()
	bool bSkipFilms = false;
};

USTRUCT()
struct FRTSLobbyView
{
	GENERATED_BODY()

	FGuid Lobby;
	uint32 Revision = 0;
	uint8 Present = 0;
	uint8 Ready = 0;
	// Seats that want no cinematics; always a subset of Present. Only both votes together count.
	uint8 SkipFilms = 0;
	bool bLocked = false;
	FString HostName;
	FString GuestName;
	FRTSCoopMatchSetup Setup;

	bool NetSerialize(FArchive& Archive, UPackageMap*, bool& bSuccess);
	bool operator==(const FRTSLobbyView& Other) const;
	void Changed();
	void Occupy(uint8 Seat, const FString& Name);
	FRTSLobbyRequest Request(uint8 Seat, ERTSLobbyAction Action) const;
	/**
	 * @brief Keep rejected edits atomic and invalidate ready votes only on a material change.
	 * @param Seat Assigned by the lobby controller's player state.
	 * @param Input Revision-scoped client intent.
	 * @return Empty on acceptance, otherwise a public refusal code.
	 */
	FString Apply(uint8 Seat, const FRTSLobbyRequest& Input);

private:
	void VoteSkipFilms(uint8 Seat, bool bSkip);
};

template<>
struct TStructOpsTypeTraits<FRTSLobbyView> : TStructOpsTypeTraitsBase2<FRTSLobbyView>
{
	enum
	{
		WithNetSerializer = true,
		WithIdenticalViaEquality = true
	};
};

struct FRTSLobbyLock
{
	FGuid Nonce;
	uint32 Revision = 0;
	FString Hash;
	uint8 Acks = 0;
	uint8 Receipts = 0;
	FGuid HostGrant;
	FGuid GuestGrant;

	void Freeze(FRTSLobbyView& View);
	void Abort(FRTSLobbyView& View);
	bool Matches(FGuid Match, uint32 Version) const;
	bool Ack(uint8 Seat, const FString& Digest);
	bool Receipt(uint8 Seat, FGuid Grant);
	bool Consume(uint8 Seat, FGuid Grant);
};
