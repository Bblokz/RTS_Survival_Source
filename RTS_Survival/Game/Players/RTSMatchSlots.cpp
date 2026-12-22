#include "RTSMatchSlots.h"
#include "RTS_Survival/Game/Net/Lobby/RTSCoopMatchSetup.h"
#include "RTS_Survival/Game/Net/Start/RTSStartWire.h"
#include "RTS_Survival/FactionSystem/FactionSelection/TeamColorPicker/FactionTeamColorPickerLayout.h"

bool FRTSSeatBinding::Bind(const uint32 NewGeneration)
{
	if (NewGeneration <= Generation || (State != ERTSSeatState::Configured && State != ERTSSeatState::Suspended
		&& State != ERTSSeatState::Delegated))
	{
		return false;
	}
	Generation = NewGeneration;
	State = ERTSSeatState::Bound;
	return true;
}

bool FRTSSeatBinding::Activate()
{
	if (State != ERTSSeatState::Bound)
	{
		return false;
	}
	State = ERTSSeatState::Active;
	return true;
}

bool FRTSSeatBinding::CanAttach(const uint32 ExpectedGeneration) const
{
	return Generation == ExpectedGeneration && (State == ERTSSeatState::Bound || State == ERTSSeatState::Active);
}

bool FRTSSeatBinding::Suspend(const uint32 ExpectedGeneration)
{
	if (not CanAttach(ExpectedGeneration))
	{
		return false;
	}
	State = ERTSSeatState::Suspended;
	return true;
}

bool FRTSSeatBinding::Delegate()
{
	if (State != ERTSSeatState::Suspended)
	{
		return false;
	}
	State = ERTSSeatState::Delegated;
	return true;
}

namespace RTSMatchRows
{
	constexpr uint8 SovietFaction = 0xFF;
	constexpr uint8 HumanRole = 1;
	constexpr uint8 SovietRole = 2;

	uint8 FactionCode(const ERTSFaction Faction)
	{
		switch (Faction)
		{
		case ERTSFaction::GerBreakthroughDoctrine:
			return 1;
		case ERTSFaction::GerStrikeDivision:
			return 2;
		case ERTSFaction::GerItalianFaction:
			return 3;
		default:
			return 0;
		}
	}
}

bool FRTSMatchSlots::Configure(const FRTSCoopMatchSetup& Setup, const uint32 Revision, const uint8 ViewerSeat)
{
	const auto Project = [](const FRTSCoopSeat& Seat)
	{
		return FRTSSeatChoice{Seat.Seat, Seat.Choices.Faction, Seat.Choices.Palette, Seat.StartId};
	};
	constexpr int32 Fourth = RTSPlayers::MaxPlayers;
	return Setup.Legal() && ConfigureRows(Revision, Project(Setup.Host), Project(Setup.Guest),
		Setup.Shared.AIPalette(Soviet), ViewerSeat, Setup.Shared.Sides(), Setup.Shared.AIPalette(Fourth));
}

bool FRTSMatchSlots::ConfigureSmoke(const uint8 ViewerSeat, const bool bCamo)
{
	constexpr uint8 Red = 1, Blue = 2, Green = 3, Camo = 0;
	constexpr uint32 InitialRevision = 1;
	return ConfigureRows(InitialRevision, {Host, ERTSFaction::GerBreakthroughDoctrine, Red, Host},
		{Guest, ERTSFaction::GerStrikeDivision, Blue, Guest}, bCamo ? Camo : Green, ViewerSeat);
}

bool FRTSMatchSlots::ConfigureRows(const uint32 Revision, const FRTSSeatChoice First,
	const FRTSSeatChoice Second, const uint8 EnemyPalette, const uint8 ViewerSeat, const FRTSMatchSides& Sides,
	const uint8 FourthPalette)
{
	using namespace RTSMatchRows;
	const auto Options = FactionTeamColorPickerLayout::GetTeamColorOptions();
	if (M_Viewer || not Revision || First.Owner != Host || Second.Owner != Guest || First.Start != Host || Second.Start != Guest
		|| not FRTSPlayers::IsHumanPlayer(ViewerSeat, Roles) || not FactionCode(First.Faction)
		|| not FactionCode(Second.Faction) || not First.Palette || not Second.Palette
		|| First.Palette == Second.Palette || First.Palette == EnemyPalette || Second.Palette == EnemyPalette
		|| not Options.IsValidIndex(First.Palette) || not Options.IsValidIndex(Second.Palette)
		|| not Options.IsValidIndex(EnemyPalette) || not Options.IsValidIndex(FourthPalette)
		|| not Sides.GetPlays(Host) || not Sides.GetPlays(Guest))
	{
		return false;
	}
	M_Viewer = ViewerSeat;
	M_Sides = Sides;
	M_Choices[Host] = First;
	M_Choices[Guest] = Second;
	M_Choices[Soviet] = {Soviet, ERTSFaction::NotInitialised, EnemyPalette, 0};
	M_Choices[RTSPlayers::MaxPlayers] = {RTSPlayers::MaxPlayers, ERTSFaction::NotInitialised, FourthPalette, 0};
	for (uint8 Owner = Host; Owner <= RTSPlayers::MaxPlayers; ++Owner)
	{
		if (not Sides.GetPlays(Owner))
		{
			continue;
		}
		M_Paint[Owner] = Options[M_Choices[Owner].Palette].Color;
		M_Bindings[Owner].State = ERTSSeatState::Configured;
	}
	Encode(Revision);
	return true;
}

void FRTSMatchSlots::Encode(const uint32 Revision)
{
	using namespace RTSMatchRows;
	FRTSStartWire Writer;
	Writer.Put(Revision);
	Writer.Put(M_Sides.GetRoles().Active, 1);
	Writer.Put(Roles.Human, 1);
	for (uint8 Owner = Host; Owner <= RTSPlayers::MaxPlayers; ++Owner)
	{
		if (not M_Sides.GetPlays(Owner))
		{
			continue;
		}
		const auto& Row = M_Choices[Owner];
		const bool bIsAI = Owner >= Soviet;
		Writer.Put(Owner, 1);
		Writer.Put(M_Sides.Teams[Owner], 1);
		Writer.Put(bIsAI ? SovietRole : HumanRole, 1);
		Writer.Put(bIsAI ? SovietFaction : FactionCode(Row.Faction), 1);
		Writer.Put(Row.Palette, 1);
		Writer.Put(Row.Start);
	}
	M_Digest = Writer.Digest();
	M_Shared = MoveTemp(Writer.Data);
}

bool FRTSMatchSlots::ValidOwner(const int32 Owner)
{
	return Owner == RTSPlayers::NeutralOwner || FRTSPlayers::IsPlayerInMask(Owner, Active());
}

uint8 FRTSMatchSlots::EnemySpawnOwner(const int32 LegacyOwner)
{
	// Internal enemy data may specify a legacy default. Network owners never enter this adapter.
	if (LegacyOwner > Soviet && ValidOwner(LegacyOwner))
	{
		return static_cast<uint8>(LegacyOwner);
	}
	return LegacyOwner == RTSPlayers::FirstAIPlayer || LegacyOwner == INDEX_NONE || LegacyOwner == Soviet
		? Soviet : RTSPlayers::NeutralOwner;
}

const FRTSSeatChoice* FRTSMatchSlots::Find(const int32 Owner) const
{
	return M_Viewer && M_Sides.GetPlays(Owner) ? &M_Choices[Owner] : nullptr;
}

FLinearColor FRTSMatchSlots::Paint(const int32 Owner) const
{
	return Find(Owner) ? M_Paint[Owner] : FLinearColor::Transparent;
}

FLinearColor FRTSMatchSlots::Icon(const int32 Owner) const
{
	// An unpainted Soviet force still needs visible markers. Neutral captures lose the previous tint.
	return Owner >= Soviet && Find(Owner) && Paint(Owner).A == 0 ? FLinearColor::Gray : Paint(Owner);
}

FRTSSeatBinding* FRTSMatchSlots::Binding(const int32 Owner)
{
	return Find(Owner) ? &M_Bindings[Owner] : nullptr;
}

bool FRTSMatchSlots::Controls(const int32 Driver, const int32 Owner) const
{
	if (not Find(Driver) || not Find(Owner) || M_Bindings[Driver].State != ERTSSeatState::Active)
	{
		return false;
	}
	return Driver == Owner || (Driver == Host && Owner == Guest && not HumansAreRivals()
		&& M_Bindings[Guest].State == ERTSSeatState::Delegated);
}

bool FRTSMatchSlots::CanInspect(const int32 Driver, const int32 Owner) const
{
	return FRTSPlayers::IsHumanPlayer(Driver, Roles) && FRTSPlayers::IsHumanPlayer(Owner, Roles)
		&& M_Sides.GetAreAllied(Driver, Owner)
		&& (Controls(Driver, Owner) || (Controls(Driver, Driver) && Controls(Owner, Owner)));
}

uint8 FRTSMatchSlots::ControlMask(const int32 Driver) const
{
	uint8 Mask = 0;
	if (Controls(Driver, Host))
	{
		Mask |= FRTSPlayers::GetPlayerBit(Host);
	}
	if (Controls(Driver, Guest))
	{
		Mask |= FRTSPlayers::GetPlayerBit(Guest);
	}
	return Mask;
}

void FRTSMatchSlots::WriteTable(FRTSStartWire& Body) const
{
	Body.Data.Append(M_Shared);
	Body.Put(Guest, 1);
}

void FRTSMatchSlots::WriteApplied(FRTSStartWire& Body) const
{
	Body.PutText(M_Digest);
	Body.Put(Guest, 1);
}

namespace RTSMatchRows
{
	bool Matches(const FRTSStartWire& Body, const FRTSStartWire& Expected)
	{
		return Body.bValid && Body.Cursor >= 0 && Body.Data.Num() - Body.Cursor == Expected.Data.Num()
			&& FMemory::Memcmp(Body.Data.GetData() + Body.Cursor, Expected.Data.GetData(), Expected.Data.Num()) == 0;
	}
}

bool FRTSMatchSlots::ApplyTable(const FRTSStartWire& Body, FRTSStartWire& Reply)
{
	FRTSStartWire Expected;
	WriteTable(Expected);
	if (M_Viewer != Guest || bM_Agreed || not RTSMatchRows::Matches(Body, Expected))
	{
		return false;
	}
	WriteApplied(Reply);
	bM_Agreed = true;
	return true;
}

bool FRTSMatchSlots::AcceptApplied(const FRTSStartWire& Body)
{
	FRTSStartWire Expected;
	WriteApplied(Expected);
	if (M_Viewer != Host || bM_Agreed || not RTSMatchRows::Matches(Body, Expected))
	{
		return false;
	}
	bM_Agreed = true;
	return true;
}
