#include "CoopAttackMarker.h"

#include "../../Enemy/Scripts/CoopEnemySources.h"
#include "RTS_Survival/GameUI/MiniMap/CustomIcons/MinimapIconTypes.h"

FCoopGroupArt FCoopGroupArt::Of(const uint32 Icon)
{
	using EIcon = EMinimapIconType;
	switch (ECoopGroupIcon(FMath::Min(Icon, uint32(MAX_uint8))))
	{
	case ECoopGroupIcon::Rail:
		return {EIcon::None, EIcon::Train};
	case ECoopGroupIcon::Battalion:
		return {EIcon::None, EIcon::HeavyTankBattalion};
	case ECoopGroupIcon::Boss:
		return {EIcon::None, EIcon::EnemyBoss};
	default:
		return {EIcon::IncomingWave, EIcon::IncomingWaveBadge};
	}
}

TOptional<ECoopGroupIcon> FCoopAttackMarkers::IconOf(const ECoopSource Source)
{
	switch (Source)
	{
	case ECoopSource::Rail:
		return ECoopGroupIcon::Rail;
	case ECoopSource::Repeat:
		return ECoopGroupIcon::Wave;
	case ECoopSource::Muster:
		return ECoopGroupIcon::Battalion;
	default:
		return {};
	}
}

FCoopRow FCoopAttackMarkers::Row(const uint32 Id, const ECoopGroupIcon Icon, const EBerlinStage Stage,
	const FCoopPatrolMarker& Track)
{
	if (not Track.bPresent || Track.Location.ContainsNaN())
	{
		return {ECoopRow::Remove, Id, {uint32(ECoopRow::Marker)}};
	}
	// A metre is less than a minimap pixel. Coarser steps keep idling columns from dirtying the journal.
	constexpr double Step = 100.;
	const auto Snap = [](const double Value)
	{
		return uint32(FMath::RoundToInt(Value / Step) * int32(Step));
	};
	return {ECoopRow::Marker, Id, {uint32(Stage), uint32(Icon), FRotator::CompressAxisToShort(Track.Heading),
		Snap(Track.Location.X), Snap(Track.Location.Y), 0, 0, 0, 0, 0}};
}

void FCoopAttackMarkers::Add(const FCoopDeparture& Departure)
{
	const auto Icon = IconOf(Departure.Kind);
	if (not Icon.IsSet())
	{
		return;
	}
	auto& Group = M_Groups.AddDefaulted_GetRef();
	Group.Icon = Icon.GetValue();
	Group.Source = Departure.Source;
	Group.Seat = Departure.Seat;
	Group.Tickets = Departure.Tickets;
	if (Departure.Boss)
	{
		// The solo mission marks the last train's heavy tank on top of its column's train icon.
		FCoopAttackGroup Boss = Group;
		Boss.Icon = ECoopGroupIcon::Boss;
		Boss.Tickets = {Departure.Boss};
		M_Groups.Add(MoveTemp(Boss));
	}
}

TOptional<uint32> FCoopAttackMarkers::FreeSlot() const
{
	for (uint32 Slot = 0; Slot < Count; ++Slot)
	{
		const bool bTaken = M_Groups.ContainsByPredicate([Slot](const FCoopAttackGroup& Group)
		{
			return Group.Slot == Slot;
		});
		if (not bTaken)
		{
			return Slot;
		}
	}
	return {};
}

void FCoopAttackMarkers::Sample(const TFunctionRef<bool(FCoopAttackGroup&)> Follow, TArray<FCoopRow>& Rows)
{
	for (auto It = M_Groups.CreateIterator(); It; ++It)
	{
		if (Follow(*It))
		{
			continue;
		}
		if (It->Slot.IsSet())
		{
			Rows.Add({ECoopRow::Remove, First + It->Slot.GetValue(), {uint32(ECoopRow::Marker)}});
		}
		It.RemoveCurrent();
	}
	for (auto& Group : M_Groups)
	{
		if (not Group.Slot.IsSet())
		{
			Group.Slot = FreeSlot();
		}
		if (Group.Slot.IsSet())
		{
			Rows.Add(Row(First + Group.Slot.GetValue(), Group.Icon, EBerlinStage::None, Group.Track));
		}
	}
}

void FCoopAttackMarkers::Reset()
{
	M_Groups.Reset();
}
