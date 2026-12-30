#include "RTSResumeStream.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Net/PDMergeReplication.h"
#include "RTSResumeGiveUp.h"
#include "../Start/RTSMatchStart.h"
#include "RTS_Survival/Game/Coop/Contracts/CoopMatchContext.h"
#include "../State/RTSNetStateChannel.h"
#include "../State/RTSNetHostRuntimeActors.h"
#include "../State/RTSNetHostPawnRegistry.h"
#include "../../Players/RTSPlayerStatesSubsystem.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/SquadController.h"
#include "Engine/NetConnection.h"
#include "Engine/NetDriver.h"
#include "Engine/PackageMapClient.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"

namespace RTSResumeStream
{
	constexpr uint64 SoldierBit = uint64(1) << 63;
	constexpr double Milliseconds = 1000.;

	TArray<uint8> Table(UWorld& World)
	{
		FRTSStartWire Wire;
		if (const auto* const Slots = URTSPlayerStatesSubsystem::Match(&World))
		{
			Wire.PutText(Slots->Digest());
		}
		return MoveTemp(Wire.Data);
	}

	void Vector(FRTSStartWire& Body, const FVector& Value)
	{
		Body.Put(uint32(FMath::RoundToInt(Value.X)));
		Body.Put(uint32(FMath::RoundToInt(Value.Y)));
		Body.Put(uint32(FMath::RoundToInt(Value.Z)));
	}

	FVector Vector(FRTSStartWire& Body)
	{
		FVector Result;
		Result.X = int32(Body.Number());
		Result.Y = int32(Body.Number());
		Result.Z = int32(Body.Number());
		return Result;
	}

	/** @brief Text for the end of a world section: what was refused, and which objects have a state but no address. */
	ERTSApplyResult GiveUpWorld(const ERTSSnapshotSection Section, const int64 Records, const int64 Soldiers,
	                            const TSet<TPair<FObjectKey, uint8>>& Dirty)
	{
		constexpr int32 MostNamed = 5;
		FString Text = FString::Printf(TEXT("world_end refused_records=%lld refused_soldiers=%lld states_without_address=%d"),
		                               Records, Soldiers, Dirty.Num());
		int32 Named = 0;
		for (const TPair<FObjectKey, uint8>& State : Dirty)
		{
			if (Named++ >= MostNamed)
			{
				break;
			}
			Text += FString::Printf(TEXT(" [facet=%d %s]"), int32(State.Value),
			                        *RTSResumeGiveUp::Describe(Cast<AActor>(State.Key.ResolveObjectPtr())));
		}
		return RTSResumeGiveUp::At(Section, Text);
	}

	TArray<uint8> Pose(const AActor& Actor, const FVector& Velocity, const uint64 Parent)
	{
		FRTSStartWire Body;
		Vector(Body, Actor.GetActorLocation());
		Vector(Body, Velocity);
		const FRotator Rotation = Actor.GetActorRotation();
		Body.Put(FRotator::CompressAxisToShort(Rotation.Pitch), 2);
		Body.Put(FRotator::CompressAxisToShort(Rotation.Yaw), 2);
		Body.Put(FRotator::CompressAxisToShort(Rotation.Roll), 2);
		Body.Put(Parent, 8);
		return MoveTemp(Body.Data);
	}
}

FRTSResumeStream::FRTSResumeStream(FRTSResumeStreamState& Storage, ARTSNetStateChannel& Channel,
	IRTSResumeProviders& Sources)
	: State(Storage), Stream(Channel), Providers(Sources), World(*Channel.GetWorld())
{
}

ERTSApplyResult FRTSResumeStream::Capture(FRTSSnapshotWriter& Writer)
{
	using ESection = ERTSSnapshotSection;
	using EResult = ERTSApplyResult;
	if (State.bFinished)
	{
		return EResult::Applied;
	}
	State.Stamp = Writer.Manifest.Cut.Movement / RTSResumeStream::Milliseconds;
	if (State.Step < 2)
	{
		const auto Result = CaptureStream(Writer);
		if (Result != EResult::Applied)
		{
			return Result;
		}
		State.Step = 2;
	}
	const auto External = Providers.Capture(State.Section, Writer);
	if (External != EResult::Applied)
	{
		return External;
	}
	if (State.Section == ESection::Private)
	{
		auto* Start = FRTSMatchStart::Find(&World);
		if (not Writer.Add(State.Section, RTSResumeRows::Mission, RTSResumeRows::ObjectiveKey, State.Mission.WorldRecord()))
		{
			return RTSResumeGiveUp::At(State.Section, TEXT("mission"));
		}
		if (Start && Start->Coop && not Writer.Add(State.Section, RTSResumeRows::Mission,
			RTSResumeRows::CoopKey, Start->Coop->Snapshot()))
		{
			return RTSResumeGiveUp::At(State.Section, TEXT("coop"));
		}
	}
	if (State.Section == ESection::Poses)
	{
		State.bFinished = Writer.Seal();
		return State.bFinished ? EResult::Applied : RTSResumeGiveUp::At(State.Section, TEXT("seal"));
	}
	State.Section = ESection(uint8(State.Section) + 1);
	State.Step = State.Cursor = 0;
	State.Sequence = 0;
	return EResult::Waiting;
}

ERTSApplyResult FRTSResumeStream::CaptureStream(FRTSSnapshotWriter& Writer)
{
	using ESection = ERTSSnapshotSection;
	using EResult = ERTSApplyResult;
	if (State.Section == ESection::World || State.Section == ESection::Results)
	{
		return CaptureWorld(Writer);
	}
	if (State.Section == ESection::Units)
	{
		return CaptureUnits(Writer);
	}
	if (State.Section == ESection::Poses || State.Step)
	{
		return CaptureActors(Writer);
	}
	if (State.Section != ESection::Identity)
	{
		return EResult::Applied;
	}
	auto* const Connection = Stream.GetNetConnection();
	if (not Connection)
	{
		return RTSResumeGiveUp::At(State.Section, TEXT("connection"));
	}
	Stream.M_FrameHostSeconds = State.Stamp;
	auto& Units = Stream.M_HostUnits;
	auto& Squads = Stream.M_HostSquads;
	const double Rate = World.GetWorldSettings()->GetEffectiveTimeDilation();
	Squads.SetUpPendingActors();
	Units.ReadInto(*Connection, Stream.M_MoveSender, State.Stamp, Rate, 0.);
	Squads.Update(*Connection, Stream.M_SoldierSender, State.Stamp, Rate, 0.);
	if (Squads.GetStats().NumSquadsNamed != Squads.GetStats().NumSquads)
	{
		return EResult::Waiting;
	}
	for (const auto& Pawn : Units.M_Pawns)
	{
		auto* const Actor = Pawn.Actor.Get();
		const auto Id = Actor ? FRTSNetHostUnits::GetUnitIdOfActor(*Connection, *Actor).Value : 0;
		if (not Id || not Connection->FindActorChannelRef(TWeakObjectPtr<AActor>(Actor)))
		{
			return EResult::Waiting;
		}
		State.Actors.Add(Id, Actor);
	}
	State.Actors.GetKeys(State.Keys);
	State.Keys.Sort();
	++State.Step;
	return Writer.Add(State.Section, RTSResumeRows::Slots, 0, RTSResumeStream::Table(World))
		? CaptureActors(Writer) : RTSResumeGiveUp::At(State.Section, TEXT("slots"));
}

ERTSApplyResult FRTSResumeStream::CaptureActors(FRTSSnapshotWriter& Writer)
{
	using EResult = ERTSApplyResult;
	for (int32 Index = 0; Index < RTSResumeWire::Slice && State.Keys.IsValidIndex(State.Cursor); ++Index)
	{
		const uint64 Key = State.Keys[State.Cursor++];
		const auto* const Actor = State.Actors.FindRef(Key).Get();
		if (not Actor)
		{
			return RTSResumeGiveUp::At(State.Section, FString::Printf(TEXT("actor_gone key=%llu"), Key));
		}
		const bool bPawn = State.Section == ERTSSnapshotSection::Identity;
		auto* const Parent = Actor->GetAttachParentActor();
		const uint64 ParentId = Parent ? Stream.OrderAddress(*Parent).Key() : 0;
		FRTSStartWire Body;
		Body.PutText(Actor->GetClass()->GetPathName());
		const auto Bytes = bPawn ? MoveTemp(Body.Data) : RTSResumeStream::Pose(*Actor, Actor->GetVelocity(), ParentId);
		if ((not bPawn && Parent && not ParentId)
			|| not Writer.Add(State.Section, bPawn ? RTSResumeRows::Pawn : RTSResumeRows::Pose, Key, Bytes))
		{
			return RTSResumeGiveUp::At(State.Section, FString::Printf(TEXT("actor key=%llu parent=(%s) parent_address=%llu"), Key,
			                                                          *RTSResumeGiveUp::Describe(Parent), ParentId), Actor);
		}
	}
	return State.Cursor == State.Keys.Num() ? EResult::Applied : EResult::Waiting;
}

ERTSApplyResult FRTSResumeStream::CaptureWorld(FRTSSnapshotWriter& Writer)
{
	using EResult = ERTSApplyResult;
	auto& Roster = Stream.M_HostSquads.GetRoster();
	auto& Records = Stream.M_HostWorldRecords;
	auto* const Runtime = FRTSNetHostRuntimeActors::Find(&World);
	if (not Runtime)
	{
		return RTSResumeGiveUp::At(State.Section, TEXT("runtime_actors"));
	}
	const bool bResults = State.Section == ERTSSnapshotSection::Results;
	if (not State.Step)
	{
		if (bResults)
		{
			if (not PDMerge::Net::PrepareReplicationCut(Stream, Writer.Manifest.Cut.Simulation))
			{
				return RTSResumeGiveUp::At(State.Section, TEXT("merge_vision_layout"));
			}
			Records.CollectPools(Runtime->GetPools(), State.Stamp, World.GetTimeSeconds());
			FRTSNetObjectStates::Feed(Stream);
		}
		else
		{
			Stream.FeedRemovedMapSquads(World);
			Stream.FeedRemovedMapActors(World);
			Runtime->Update(FPlatformTime::Seconds());
		}
		++State.Step;
	}
	TArray<uint8> Data;
	for (int32 Index = 0; Index < RTSResumeWire::Slice && Roster.GetHasUnsent(); ++Index)
	{
		if (not Roster.BuildMessage(Data, State.Stamp) || not Writer.Add(State.Section, RTSResumeRows::Roster,
			++State.Sequence, Data))
		{
			return RTSResumeGiveUp::At(State.Section, TEXT("roster_message"));
		}
	}
	if (Roster.GetHasUnsent())
	{
		return EResult::Waiting;
	}
	if (not bResults)
	{
		Stream.M_RuntimeActorFeed.Collect(Runtime->GetLedger(), [&Records](const TArray<uint8>& Body)
		{
			Records.AddRuntimeActorRecord(Body);
		}, RTSResumeWire::Slice);
	}
	const uint8 Kind = bResults ? RTSResumeRows::Result : RTSResumeRows::World;
	for (int32 Index = 0; Index < RTSResumeWire::Slice && Records.GetHasUnsent(); ++Index)
	{
		if (not Records.BuildMessage(Data) || not Writer.Add(State.Section, Kind, ++State.Sequence, Data))
		{
			return RTSResumeGiveUp::At(State.Section, TEXT("record_message"));
		}
	}
	if (Records.GetHasUnsent() || Stream.M_RuntimeActorFeed.GetIsBehind(Runtime->GetLedger()))
	{
		return EResult::Waiting;
	}
	if (Records.GetStats().RecordsRefused || Roster.GetStats().SoldiersRefused || (not Stream.M_ObjectFeed.Dirty.IsEmpty() && bResults))
	{
		return RTSResumeStream::GiveUpWorld(State.Section, Records.GetStats().RecordsRefused, Roster.GetStats().SoldiersRefused,
		                                    Stream.M_ObjectFeed.Dirty);
	}
	if (not bResults)
	{
		CollectSoldiers();
	}
	return EResult::Applied;
}

void FRTSResumeStream::CollectSoldiers()
{
	for (const auto& Squad : Stream.M_HostSquads.M_Squads)
	{
		for (const auto& Member : Squad.Members)
		{
			FRTSNetSquadSlotId Slot;
			Slot.SquadId = Squad.SquadId;
			Slot.Slot = Member.Slot;
			State.Actors.Add(RTSResumeStream::SoldierBit | Slot.ToUnitId().Value, Member.Soldier.Get());
		}
	}
	State.Actors.GetKeys(State.Keys);
	State.Keys.Sort();
}

bool FRTSResumeStream::BindPawn(const uint64 Key)
{
	const auto* const Driver = World.GetNetDriver();
	auto* const Cache = Driver ? Driver->GuidCache.Get() : nullptr;
	FNetworkGUID Guid;
	Guid.ObjectId = Key;
	auto* const Actor = Cache ? Cast<AActor>(Cache->GetObjectFromNetGUID(Guid, true)) : nullptr;
	if (not IsValid(Actor) || Actor->GetWorld() != &World || not FRTSNetHostPawnRegistry::GetIsUnitPawn(*Actor))
	{
		return false;
	}
	State.Actors.Add(Key, Actor);
	return true;
}

bool FRTSResumeStream::BuildSoldiers()
{
	auto& Squads = Stream.M_ClientSquads;
	Squads.RemoveMapSquads(World);
	double BuildSeconds = 0;
	const double Now = FPlatformTime::Seconds();
	const auto& Roster = Squads.GetRoster();
	while (State.Cursor < Squads.M_Table.Num())
	{
		auto& Member = Squads.M_Table.GetSoldier(State.Cursor);
		const auto Slot = Member.SlotId;
		auto* const Squad = Squads.FindOrResolveSquad(World, Slot.SquadId, Now);
		if (not IsValid(Squad))
		{
			return false;
		}
		FRTSMoveSample Seed;
		Seed.Position = Squad->GetActorLocation();
		Seed.bIsValid = true;
		auto* const Puppet = Squads.FindOrBuildPuppet(World, Member, Seed, Now, BuildSeconds);
		if (not IsValid(Puppet))
		{
			return false;
		}
		if (Roster.GetIsSlotHidden(Slot.SquadId, Slot.Slot))
		{
			Squads.SetPuppetHidden(Member, *Puppet, true);
		}
		State.Actors.Add(RTSResumeStream::SoldierBit | Slot.ToUnitId().Value, Puppet);
		++State.Cursor;
	}
	return true;
}

bool FRTSResumeStream::ApplyPose(const FRTSResumeRow& Row)
{
	using namespace RTSResumeStream;
	auto* const Actor = State.Actors.FindRef(Row.Key).Get();
	if (not Actor)
	{
		return false;
	}
	FRTSStartWire Body;
	Body.Data = Row.Data;
	FRTSMoveKeyframe Frame;
	Frame.TimeSeconds = State.Stamp;
	Frame.Position = Vector(Body);
	const FVector Velocity = Vector(Body);
	FRotator Rotation;
	Rotation.Pitch = FRotator::DecompressAxisFromShort(uint16(Body.Read(2)));
	Rotation.Yaw = FRotator::DecompressAxisFromShort(uint16(Body.Read(2)));
	Rotation.Roll = FRotator::DecompressAxisFromShort(uint16(Body.Read(2)));
	const uint64 Parent = Body.Read(8);
	if (not Body.Complete())
	{
		return false;
	}
	State.Velocities.Add(Row.Key, Velocity);
	State.Parents.Parents.Add(Row.Key, Parent);
	Frame.YawDegrees = float(Rotation.Yaw);
	Actor->SetActorLocationAndRotation(Frame.Position, Rotation, false, nullptr, ETeleportType::TeleportPhysics);
	if (Row.Key & SoldierBit)
	{
		FRTSNetSquadSlotId Slot;
		auto& Table = Stream.M_ClientSquads.M_Table;
		if (not FRTSNetSquadSlotId::TryFromUnitId({Row.Key & ~SoldierBit}, Slot) || Table.FindIndex(Slot) == INDEX_NONE)
		{
			return false;
		}
		auto& Timeline = Table.GetSoldier(Table.FindIndex(Slot)).Timeline;
		Timeline.Reset();
		Timeline.AddKeyframe(Frame);
		return true;
	}
	auto& Table = Stream.M_ClientUnits.M_Table;
	FRTSMovePrediction Seed;
	Seed.AddKeyframe(Frame);
	const FRTSNetUnitId Id{Row.Key};
	Table.ApplyPrediction(Id, Seed, false, State.Stamp, FPlatformTime::Seconds());
	const int32 Index = Table.FindUnitIndex(Id);
	if (Index == INDEX_NONE)
	{
		return false;
	}
	auto& Timeline = Table.GetUnit(Index).Timeline;
	Timeline.Reset();
	Timeline.AddKeyframe(Frame);
	return true;
}

bool FRTSResumeStream::ObservePose(const uint64 Key, TArray<uint8>& Data) const
{
	const auto* const Actor = State.Actors.FindRef(Key).Get();
	if (not Actor || not State.Velocities.Contains(Key))
	{
		return false;
	}
	Data = RTSResumeStream::Pose(*Actor, State.Velocities.FindRef(Key), State.Parents.Parents.FindRef(Key));
	return true;
}
