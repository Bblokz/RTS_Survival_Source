#include "RTSCoopMatchSetup.h"
#include "RTS_Survival/Game/UserSettings/PlayerName/RTSPlayerName.h"
#include "RTS_Survival/Game/Net/Start/RTSStartWire.h"
#include "RTS_Survival/Game/Net/Smoke/Coop/Berlin/BerlinLan.h"
#include "Misc/CommandLine.h"
#include "Misc/NetworkVersion.h"
#include "Misc/Parse.h"

namespace RTSLobby
{
	FString CleanName(const FString& Input)
	{
		const FString Result = RTSPlayerName::Clean(Input);
		return Result.IsEmpty() ? TEXT("Player") : Result;
	}

	FString Content()
	{
		return FString::Printf(TEXT("CoopBerlin-v4-%u"), FNetworkVersion::GetLocalNetworkVersion());
	}

	bool Fixture()
	{
#if !UE_BUILD_SHIPPING
		FString Scenario;
		FParse::Value(FCommandLine::Get(), TEXT("M3Case="), Scenario);
		return (Scenario == TEXT("Lobby") || Scenario == TEXT("LobbyBadHash") || Scenario.StartsWith(TEXT("Resume")))
			&& (FParse::Param(FCommandLine::Get(), TEXT("NetSmokeHost"))
				|| FParse::Param(FCommandLine::Get(), TEXT("NetSmokeClient")));
#else
		return false;
#endif
	}

	FString RunTag()
	{
#if RTS_WITH_MAP_TESTS
		if (const FString Drive = BerlinLan::RunTag(); not Drive.IsEmpty())
		{
			return Drive;
		}
#endif
		FString Tag;
		if (Fixture())
		{
			FParse::Value(FCommandLine::Get(), TEXT("NetSmokeRunId="), Tag);
		}
		return Tag;
	}

	bool LegalColours(const uint8 First, const uint8 Second, const uint8 Enemy)
	{
		return First && Second && First <= LastColour && Second <= LastColour && Enemy <= LastColour
			&& First != Second && First != Enemy && Second != Enemy;
	}

	static FGuid Catalogue()
	{
		return FGuid::NewDeterministicGuid(Content());
	}
}

namespace RTSLobby
{
	static uint16 Order(const FTrainingOption& Unit)
	{
		constexpr int32 TypeShift = 8;
		return uint16(uint16(Unit.UnitType) << TypeShift | Unit.SubtypeValue);
	}

	// The shape only; RTSLobbyContent.cpp checks that the variants exist.
	static bool LegalVariants(const TArray<FUnitVariantSelection>& Variants)
	{
		if (Variants.Num() > VariantLimit)
		{
			return false;
		}
		for (int32 Index = 0; Index < Variants.Num(); ++Index)
		{
			const auto& Entry = Variants[Index];
			// Building expansions have no class per player in a match, so their variants stay out.
			const bool bTrained = Entry.Unit.UnitType == EAllUnitType::UNType_Tank
				|| Entry.Unit.UnitType == EAllUnitType::UNType_Squad;
			if (not bTrained || Entry.Variant == EUnitVariant::Base
				|| int32(Entry.Variant) >= UnitVariants::MaxVariantsPerUnit
				|| (Index > 0 && Order(Variants[Index - 1].Unit) >= Order(Entry.Unit)))
			{
				return false;
			}
		}
		return true;
	}

	static bool SameVariants(const TArray<FUnitVariantSelection>& First, const TArray<FUnitVariantSelection>& Second)
	{
		if (First.Num() != Second.Num())
		{
			return false;
		}
		for (int32 Index = 0; Index < First.Num(); ++Index)
		{
			if (not (First[Index].Unit == Second[Index].Unit) || First[Index].Variant != Second[Index].Variant)
			{
				return false;
			}
		}
		return true;
	}
}

EUnitVariant FRTSCoopChoices::Variant(const FTrainingOption& Unit) const
{
	const auto* const Entry = Variants.FindByPredicate([&Unit](const FUnitVariantSelection& Candidate)
	{
		return Candidate.Unit == Unit;
	});
	return Entry ? Entry->Variant : EUnitVariant::Base;
}

void FRTSCoopChoices::Choose(const FTrainingOption& Unit, const EUnitVariant Variant)
{
	Variants.RemoveAll([&Unit](const FUnitVariantSelection& Candidate)
	{
		return Candidate.Unit == Unit;
	});
	if (Variant == EUnitVariant::Base)
	{
		return;
	}
	FUnitVariantSelection Entry;
	Entry.Unit = Unit;
	Entry.Variant = Variant;
	int32 Index = 0;
	while (Index < Variants.Num() && RTSLobby::Order(Variants[Index].Unit) < RTSLobby::Order(Unit))
	{
		++Index;
	}
	Variants.Insert(Entry, Index);
}

bool FRTSCoopChoices::Legal() const
{
	return (Faction == ERTSFaction::GerBreakthroughDoctrine || Faction == ERTSFaction::GerStrikeDivision
		|| Faction == ERTSFaction::GerItalianFaction)
		&& Commander >= ERTSCommander::BalancedCommander && Commander <= ERTSCommander::SkyDropQuartermaster
		&& (Support == ERTSCard::Card_Train_Scavengers || Support == ERTSCard::Card_Train_JagerKar98)
		&& Armour == ERTSCard::Card_Train_Pz38T && RTSLobby::LegalVariants(Variants);
}

bool FRTSCoopChoices::operator==(const FRTSCoopChoices& Other) const
{
	return Faction == Other.Faction && Palette == Other.Palette && Commander == Other.Commander
		&& Support == Other.Support && Armour == Other.Armour && RTSLobby::SameVariants(Variants, Other.Variants);
}

bool FRTSCoopShared::Legal() const
{
	return (Map == ERTSCoopMap::Berlin || Map == ERTSCoopMap::Paris || (Map == ERTSCoopMap::Fixture && RTSLobby::Fixture())
			|| (Map == ERTSCoopMap::Custom && Custom.Legal() && (not Custom.bIsSkirmish || Skirmish.Legal(Custom.StartCount))))
		&& Difficulty <= ERTSGameDifficulty::Ironman && Personality <= ESkirmishPersonality::Steamroller;
}

bool FRTSCoopShared::operator==(const FRTSCoopShared& Other) const
{
	return Map == Other.Map && EnemyPalette == Other.EnemyPalette
		&& Difficulty == Other.Difficulty && Personality == Other.Personality
		&& (Map != ERTSCoopMap::Custom || Custom == Other.Custom)
		&& (not IsSkirmish() || Skirmish == Other.Skirmish);
}

namespace RTSLobby
{
	// Both PCs hash the package, so both need the switch.
	static FString ParisPackage()
	{
#if !UE_BUILD_SHIPPING
		if (FParse::Param(FCommandLine::Get(), TEXT("RTSParisTestMap")))
		{
			return TEXT("/Game/RTS_Survival/Maps/UnitTests/UT_CoopParis");
		}
		// A trial version of the map, before it replaces the real one.
		FString Trial;
		if (FParse::Value(FCommandLine::Get(), TEXT("RTSParisMap="), Trial))
		{
			return Trial;
		}
#endif
		return TEXT("/Game/RTS_Survival/Maps/COOP/Coop_Paris");
	}
}

FRTSMatchSides FRTSCoopShared::Sides() const
{
	if (IsSkirmish())
	{
		return Skirmish.Sides();
	}
	FRTSMatchSides Result;
	if (Map == ERTSCoopMap::Paris)
	{
		// The Purple Death fights everyone, so it has a seat and a team of its own. It has no base, controller or lobby row.
		constexpr uint8 GrowthTeam = 3;
		Result.Teams[RTSPlayers::MaxPlayers] = GrowthTeam;
	}
	return Result;
}

uint8 FRTSCoopShared::AIPalette(const int32 Player) const
{
	if (IsSkirmish())
	{
		return Skirmish.At(Player).bPlays ? Skirmish.At(Player).Palette : 0;
	}
	return Player == FRTSCoopSkirmish::FirstAI ? EnemyPalette : 0;
}

bool FRTSCoopShared::UsesColour(const uint8 Palette) const
{
	return Palette == AIPalette(FRTSCoopSkirmish::FirstAI) || Palette == AIPalette(RTSPlayers::MaxPlayers);
}

FString FRTSCoopShared::Package() const
{
	if (Map == ERTSCoopMap::Custom)
	{
		return Custom.Package();
	}
	if (Map == ERTSCoopMap::Paris)
	{
		return RTSLobby::ParisPackage();
	}
	#if !UE_BUILD_SHIPPING
	FString Scenario;
	if (Map == ERTSCoopMap::Fixture && RTSLobby::Fixture() && not FParse::Param(FCommandLine::Get(), TEXT("NetSmokeLive"))
		&& FParse::Value(FCommandLine::Get(), TEXT("M3Case="), Scenario) && Scenario.StartsWith(TEXT("Resume")))
	{
		// Select only local, known test content. No remote package string is accepted.
		return Scenario == TEXT("ResumeScale") ? TEXT("/Game/RTS_Survival/Maps/UnitTests/RTS_M3ResumeScale")
			: TEXT("/Game/RTS_Survival/Maps/UnitTests/RTS_M3Resume");
	}
#endif
	return Map == ERTSCoopMap::Berlin ? TEXT("/Game/RTS_Survival/Maps/COOP/Coop_Berlin")
		: TEXT("/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall");
}

FString FRTSCoopShared::Label() const
{
	if (Map == ERTSCoopMap::Custom)
	{
		return RTSLobby::CustomMapLabel;
	}
	if (Map == ERTSCoopMap::Paris)
	{
		return RTSLobby::ParisLabel;
	}
	return Map == ERTSCoopMap::Berlin ? TEXT("Berlin") : TEXT("Fixture");
}

FRTSCoopMatchSetup::FRTSCoopMatchSetup()
{
	Protocol = FRTSNetWireSetup::CurrentProtocolVersion;
	WorldFormat = FRTSNetWorldRecordWire::FormatVersion;
	Guest.Seat = Guest.StartId = Guest.Choices.Palette = RTSLobby::Guest;
}

const FRTSCoopSeat& FRTSCoopMatchSetup::Row(const uint8 Seat) const
{
	return Seat == RTSLobby::Host ? Host : Guest;
}

bool FRTSCoopMatchSetup::LegalColours() const
{
	const uint8 Third = Shared.AIPalette(FRTSCoopSkirmish::FirstAI);
	const uint8 Fourth = Shared.AIPalette(RTSPlayers::MaxPlayers);
	const uint8 First = Host.Choices.Palette;
	const uint8 Second = Guest.Choices.Palette;
	const bool bFourthPlays = Shared.IsSkirmish() && Shared.Skirmish.At(RTSPlayers::MaxPlayers).bPlays;
	return RTSLobby::LegalColours(First, Second, Third) && RTSLobby::LegalColours(First, Second, Fourth)
		&& (not bFourthPlays || Third != Fourth);
}

uint8 FRTSCoopMatchSetup::FreeColour() const
{
	uint8 Colour = 1;
	while (Colour < RTSLobby::LastColour
		&& (Colour == Host.Choices.Palette || Colour == Guest.Choices.Palette || Shared.UsesColour(Colour)))
	{
		++Colour;
	}
	return Colour;
}

bool FRTSCoopMatchSetup::Legal() const
{
	return Schema == RTSLobby::Schema && Protocol == FRTSNetWireSetup::CurrentProtocolVersion
		&& WorldFormat == FRTSNetWorldRecordWire::FormatVersion && ContentId == RTSLobby::Catalogue()
		&& (Balance == ERTSVehicleBalance::Realistic || Balance == ERTSVehicleBalance::Arcade)
		&& MatchNonce.IsValid() && bEvents == (not FParse::Param(FCommandLine::Get(), TEXT("RTSNetEventsOff")))
		&& Host.Seat == RTSLobby::Host && Host.StartId == Host.Seat
		&& Guest.Seat == RTSLobby::Guest && Guest.StartId == Guest.Seat
		&& Shared.Legal() && Host.Choices.Legal() && Guest.Choices.Legal() && LegalColours();
}

TArray<uint8> FRTSCoopMatchSetup::Bytes() const
{
	FRTSStartWire Wire;
	Wire.Put(Schema, 1);
	Wire.Put(Protocol);
	Wire.Put(WorldFormat);
	Wire.PutText(ContentId.ToString());
	Wire.PutText(Shared.Package());
	Wire.PutText(MatchNonce.ToString());
	Wire.Put(Seed);
	Wire.Put(bEvents, 1);
	Wire.Put(uint8(Balance), 1);
	Wire.Put(Shared.EnemyPalette, 1);
	Wire.Put(uint8(Shared.Difficulty), 1);
	Wire.Put(uint8(Shared.Personality), 1);
	Wire.Put(bSkipFilms, 1);
	for (const auto* const Player : {&Host, &Guest})
	{
		Wire.Put(Player->Seat, 1);
		Wire.Put(Player->StartId, 1);
		const auto& Choices = Player->Choices;
		Wire.Put(uint8(Choices.Faction), 1);
		Wire.Put(Choices.Palette, 1);
		Wire.Put(uint8(Choices.Commander), 1);
		Wire.Put(uint8(Choices.Support), 1);
		Wire.Put(uint8(Choices.Armour), 1);
		Wire.Put(uint8(Choices.Variants.Num()), 1);
		for (const auto& Entry : Choices.Variants)
		{
			Wire.Put(uint8(Entry.Unit.UnitType), 1);
			Wire.Put(Entry.Unit.SubtypeValue, 1);
			Wire.Put(uint8(Entry.Variant), 1);
		}
	}
	if (Shared.Map == ERTSCoopMap::Custom)
	{
		Shared.Custom.Put(Wire);
	}
	if (Shared.IsSkirmish())
	{
		Shared.Skirmish.Put(Wire);
	}
	return MoveTemp(Wire.Data);
}

FString FRTSCoopMatchSetup::Hash() const
{
	return FRTSStartWire::Hash(Bytes());
}

namespace RTSLobby
{
	static void TransferName(FArchive& Archive, FString& Value)
	{
		uint8 Count = uint8(Value.Len());
		Archive << Count;
		if (Count > NameLimit)
		{
			Archive.SetError();
			return;
		}
		if (Archive.IsLoading())
		{
			Value.Reset(Count);
		}
		for (uint8 Index = 0; Index < Count; ++Index)
		{
			uint16 Letter = Archive.IsSaving() ? Value[Index] : 0;
			Archive << Letter;
			if (Archive.IsLoading())
			{
				Value.AppendChar(TCHAR(Letter));
			}
		}
	}

	static void TransferChoices(FArchive& Archive, FRTSCoopChoices& Choices)
	{
		Archive << Choices.Faction << Choices.Palette << Choices.Commander
			<< Choices.Support << Choices.Armour;
		uint8 Count = uint8(Choices.Variants.Num());
		Archive << Count;
		if (Count > VariantLimit)
		{
			Archive.SetError();
			return;
		}
		if (Archive.IsLoading())
		{
			Choices.Variants.SetNum(Count);
		}
		for (auto& Entry : Choices.Variants)
		{
			Archive << Entry.Unit.UnitType << Entry.Unit.SubtypeValue << Entry.Variant;
		}
	}
}

bool FRTSLobbyView::NetSerialize(FArchive& Archive, UPackageMap*, bool& bSuccess)
{
	Archive << Lobby << Revision << Present << Ready << SkipFilms << bLocked;
	RTSLobby::TransferName(Archive, HostName);
	RTSLobby::TransferName(Archive, GuestName);
	Archive << Setup.Shared.Map << Setup.Shared.Difficulty << Setup.Shared.Personality << Setup.Shared.EnemyPalette;
	if (Setup.Shared.Map == ERTSCoopMap::Custom)
	{
		Setup.Shared.Custom.Transfer(Archive);
	}
	if (Setup.Shared.IsSkirmish())
	{
		Setup.Shared.Skirmish.Transfer(Archive);
	}
	RTSLobby::TransferChoices(Archive, Setup.Host.Choices);
	RTSLobby::TransferChoices(Archive, Setup.Guest.Choices);
	bSuccess = not Archive.IsError() && Present <= 3 && (Ready & Present) == Ready
		&& (SkipFilms & Present) == SkipFilms
		&& Setup.Shared.Legal() && Setup.Host.Choices.Legal() && Setup.Guest.Choices.Legal()
		&& Setup.LegalColours();
	return true;
}

bool FRTSLobbyView::operator==(const FRTSLobbyView& Other) const
{
	return Lobby == Other.Lobby && Revision == Other.Revision && Ready == Other.Ready && SkipFilms == Other.SkipFilms
		&& Present == Other.Present && bLocked == Other.bLocked && HostName == Other.HostName
		&& GuestName == Other.GuestName && Setup.Shared == Other.Setup.Shared
		&& Setup.Host.Choices == Other.Setup.Host.Choices && Setup.Guest.Choices == Other.Setup.Guest.Choices;
}

void FRTSLobbyView::Changed()
{
	++Revision;
	Ready = 0;
}

void FRTSLobbyView::Occupy(const uint8 Seat, const FString& Name)
{
	if (Seat != RTSLobby::Host && Seat != RTSLobby::Guest)
	{
		return;
	}
	(Seat == RTSLobby::Host ? HostName : GuestName) = Name.IsEmpty() ? FString() : RTSLobby::CleanName(Name);
	Present = Name.IsEmpty() ? Present & ~Seat : Present | Seat;
	// Whoever takes the seat next has not voted.
	SkipFilms &= ~Seat;
	if (Name.IsEmpty() && Seat == RTSLobby::Guest)
	{
		Setup.Guest.Choices = FRTSCoopChoices();
		auto& Available = Setup.Guest.Choices.Palette;
		Available = RTSLobby::Guest;
		while (Available == Setup.Host.Choices.Palette || Setup.Shared.UsesColour(Available))
		{
			++Available;
		}
	}
	Changed();
}

FRTSLobbyRequest FRTSLobbyView::Request(const uint8 Seat, const ERTSLobbyAction Action) const
{
	FRTSLobbyRequest Result;
	Result.Lobby = Lobby;
	Result.Revision = Revision;
	Result.Action = Action;
	Result.Self = Setup.Row(Seat).Choices;
	Result.Shared = Setup.Shared;
	Result.bReady = (Ready & Seat) == 0;
	Result.bSkipFilms = (SkipFilms & Seat) == 0;
	return Result;
}

void FRTSLobbyView::VoteSkipFilms(const uint8 Seat, const bool bSkip)
{
	const uint8 Votes = uint8(bSkip ? SkipFilms | Seat : SkipFilms & ~Seat);
	if (Votes == SkipFilms)
	{
		return;
	}
	SkipFilms = Votes;
	// A new revision, so the host cannot start on votes it has not seen. Ready stays: armies and map are the same.
	++Revision;
}

FString FRTSLobbyView::Apply(const uint8 Seat, const FRTSLobbyRequest& Input)
{
	if ((Seat != RTSLobby::Host && Seat != RTSLobby::Guest) || (Present & Seat) == 0)
	{
		return TEXT("Seat");
	}
	// A vote is a plain yes or no for the own seat, right on any revision; both players may vote in the same moment.
	const bool bVote = Input.Action == ERTSLobbyAction::SetSkipFilms;
	if (bLocked || Lobby != Input.Lobby || (Revision != Input.Revision && not bVote))
	{
		return bLocked ? TEXT("Locked") : TEXT("Stale");
	}
	if (bVote)
	{
		VoteSkipFilms(Seat, Input.bSkipFilms);
		return {};
	}
	if (Input.Action == ERTSLobbyAction::SetReady)
	{
		Ready = Input.bReady ? Ready | Seat : Ready & ~Seat;
		return {};
	}
	if (Seat != RTSLobby::Host && Input.Action != ERTSLobbyAction::EditSelf)
	{
		return TEXT("HostOnly");
	}
	if (Input.Action == ERTSLobbyAction::Start)
	{
		if (Present != 3 || Ready != Present)
		{
			return TEXT("NotReady");
		}
		bLocked = true;
		return {};
	}
	auto Next = Setup;
	if (Input.Action == ERTSLobbyAction::EditShared)
	{
		Next.Shared = Input.Shared;
	}
	else if (Input.Action == ERTSLobbyAction::EditSelf)
	{
		(Seat == RTSLobby::Host ? Next.Host : Next.Guest).Choices = Input.Self;
	}
	else
	{
		return TEXT("Action");
	}
	if (not Next.Shared.Legal() || not Next.Row(Seat).Choices.Legal())
	{
		return TEXT("Catalogue");
	}
	if (not Next.LegalColours())
	{
		return TEXT("Colour");
	}
	if (not (Next.Shared == Setup.Shared && Next.Row(Seat).Choices == Setup.Row(Seat).Choices))
	{
		Setup = Next;
		Changed();
	}
	return {};
}

void FRTSLobbyLock::Freeze(FRTSLobbyView& View)
{
	*this = FRTSLobbyLock();
	Nonce = View.Setup.MatchNonce = FGuid::NewGuid();
	View.Setup.ContentId = RTSLobby::Catalogue();
	View.Setup.bEvents = not FParse::Param(FCommandLine::Get(), TEXT("RTSNetEventsOff"));
	View.Setup.Seed = RTSLobby::Fixture() ? 1729u : Nonce.A;
	View.Setup.bSkipFilms = View.SkipFilms == (RTSLobby::Host | RTSLobby::Guest);
	Revision = View.Revision;
	Hash = View.Setup.Hash();
}

void FRTSLobbyLock::Abort(FRTSLobbyView& View)
{
	*this = FRTSLobbyLock();
	View.bLocked = false;
	View.Setup.MatchNonce.Invalidate();
	View.Setup.bSkipFilms = false;
	View.Changed();
}

bool FRTSLobbyLock::Matches(const FGuid Match, const uint32 Version) const
{
	return Nonce.IsValid() && Match == Nonce && Version == Revision;
}

bool FRTSLobbyLock::Ack(const uint8 Seat, const FString& Digest)
{
	if (not Nonce.IsValid() || (Seat != 1 && Seat != 2) || (Acks & Seat) || not Hash.Equals(Digest, ESearchCase::CaseSensitive))
	{
		return false;
	}
	Acks |= Seat;
	if (Acks == 3)
	{
		HostGrant = FGuid::NewGuid();
		GuestGrant = FGuid::NewGuid();
	}
	return true;
}

bool FRTSLobbyLock::Receipt(const uint8 Seat, const FGuid Grant)
{
	if (Acks != 3 || (Seat != 1 && Seat != 2) || (Receipts & Seat) || not Grant.IsValid()
		|| Grant != (Seat == 1 ? HostGrant : GuestGrant))
	{
		return false;
	}
	Receipts |= Seat;
	return true;
}

bool FRTSLobbyLock::Consume(const uint8 Seat, const FGuid Grant)
{
	auto& Expected = Seat == 1 ? HostGrant : GuestGrant;
	if (Receipts != 3 || (Seat != 1 && Seat != 2) || not Grant.IsValid() || Grant != Expected)
	{
		return false;
	}
	Expected.Invalidate();
	return true;
}
