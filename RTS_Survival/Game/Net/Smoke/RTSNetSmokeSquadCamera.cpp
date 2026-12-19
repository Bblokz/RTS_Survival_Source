// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSNetSmokeSquadCamera.h"

#if RTS_WITH_MAP_TESTS

#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSNetSmokeSquadCamera, Log, All);

namespace RTSNetSmokeSquadCameraPrivate
{
	// The drive spawns four squads (two that march beside the host's camera, one far away, one that stands in
	// the host's view); with fewer after this long the camera is placed over what there is.
	constexpr int32 NumSquadsAwaited = 4;
	constexpr double MaxWaitSeconds = 6.0;
	// Above the squad. With a view of 90 degrees straight down the camera sees a circle of this radius on the
	// ground: the squad's lane of 1800 cm lies inside it from wherever on the lane the squad was when the camera
	// was placed, and the other squads, 8000 cm away or more, lie outside. Under the host's limit for a client's
	// camera (FRTSNetViewRule::MaxHeightAboveGroundCm), or the host would lower it.
	constexpr float CameraHeightCm = 5000.f;
	// Not exactly straight down: the engine's camera limits stop just short of it.
	constexpr float CameraPitchDegrees = -89.f;

	// How long the camera stays above the first squad before it goes to the second: long enough for the rows
	// the view checks need of the first.
	constexpr double SecondsAboveFirstSquad = 22.0;
	// A puppet drawn faster than this marches.
	constexpr double MarchingSpeedCmPerSecond = 200.0;

	struct FCameraState
	{
		TWeakObjectPtr<UWorld> World;
		double FirstSquadSeconds = 0.0;
		double PlacedSeconds = 0.0;
		// Most puppets each squad ever had: a squad with fewer now is the one the drive kills in.
		TMap<uint32, int32> MostSoldiersOfSquad;
		// Track each stop separately so one squad cannot arm another squad's departure.
		TSet<uint32> StoppedSquads;
		bool bHasSeenSquad = false;
		bool bIsPlaced = false;
		bool bIsDone = false;
	};

	struct FSquadCentre
	{
		uint32 SquadId = 0;
		// Not the host's player: the drive gives the far squad to the second player.
		bool bIsOfOtherPlayer = false;
		FVector Sum = FVector::ZeroVector;
		int32 NumSoldiers = 0;
		int32 NumMarching = 0;
	};

	FCameraState& GetState(UWorld& World)
	{
		static FCameraState State;
		if (State.World.Get() != &World)
		{
			State = FCameraState();
			State.World = &World;
		}
		return State;
	}

	/** The middles of the puppets of every squad that was spawned during the match. */
	void ReadSquadCentres(const FRTSNetClientSquads& ClientSquads, TArray<FSquadCentre>& OutCentres)
	{
		for (int32 SoldierIndex = 0; SoldierIndex < ClientSquads.GetTable().Num(); ++SoldierIndex)
		{
			const FRTSNetClientSoldier& Soldier = ClientSquads.GetTable().GetSoldier(SoldierIndex);
			const AActor* const Puppet = Cast<AActor>(Soldier.Puppet.Get());
			const FRTSNetRosterSquadState* const SquadState = ClientSquads.GetRoster().FindSquad(Soldier.SlotId.SquadId);
			if (not IsValid(Puppet) || not Soldier.bHasDrawn || SquadState == nullptr || SquadState->Key.bIsMapName)
			{
				continue;
			}
			const uint32 SquadId = Soldier.SlotId.SquadId;
			FSquadCentre* Centre = OutCentres.FindByPredicate(
				[SquadId](const FSquadCentre& Each) { return Each.SquadId == SquadId; });
			if (Centre == nullptr)
			{
				Centre = &OutCentres.AddDefaulted_GetRef();
				Centre->SquadId = SquadId;
				Centre->bIsOfOtherPlayer = SquadState->OwningPlayer != RTSPlayers::HumanPlayer;
			}
			Centre->Sum += Puppet->GetActorLocation();
			++Centre->NumSoldiers;
			Centre->NumMarching += Puppet->GetVelocity().SizeSquared() > FMath::Square(MarchingSpeedCmPerSecond) ? 1 : 0;
		}
	}

	/**
	 * @return The middle of the second player's squad, which the drive puts far from the host's camera; without
	 * one, of the squad that stands furthest from its nearest neighbour.
	 */
	FVector FindMiddleOfMostRemoteSquad(const TArray<FSquadCentre>& Centres)
	{
		for (const FSquadCentre& Centre : Centres)
		{
			if (Centre.bIsOfOtherPlayer)
			{
				return Centre.Sum / Centre.NumSoldiers;
			}
		}
		FVector MostRemote = Centres[0].Sum / Centres[0].NumSoldiers;
		double MostRemoteSquared = -1.0;
		for (int32 Index = 0; Index < Centres.Num(); ++Index)
		{
			const FVector Middle = Centres[Index].Sum / Centres[Index].NumSoldiers;
			double NearestSquared = TNumericLimits<double>::Max();
			for (int32 Other = 0; Other < Centres.Num(); ++Other)
			{
				const double DistanceSquared = FVector::DistSquared2D(Middle, Centres[Other].Sum / Centres[Other].NumSoldiers);
				NearestSquared = Other != Index ? FMath::Min(NearestSquared, DistanceSquared) : NearestSquared;
			}
			if (Centres.Num() > 1 && NearestSquared > MostRemoteSquared)
			{
				MostRemoteSquared = NearestSquared;
				MostRemote = Middle;
			}
		}
		return MostRemote;
	}

	// Watch a fresh leg of an intact squad. Spawn settling can briefly move even the host-view
	// squad, and a navigation retry can leave the marching squads standing for over 15 seconds.
	const FSquadCentre* FindDepartingSquad(FCameraState& State, const TArray<FSquadCentre>& Centres,
	                                      const double NowSeconds)
	{
		const FSquadCentre* Best = nullptr;
		for (const FSquadCentre& Centre : Centres)
		{
			// Only the original drive lanes qualify. A mobile tank crew can appear later.
			if (not State.MostSoldiersOfSquad.Contains(Centre.SquadId))
			{
				continue;
			}
			int32& MostSoldiers = State.MostSoldiersOfSquad.FindChecked(Centre.SquadId);
			MostSoldiers = FMath::Max(MostSoldiers, Centre.NumSoldiers);
			if (Centre.bIsOfOtherPlayer || Centre.NumSoldiers < MostSoldiers
				|| NowSeconds - State.PlacedSeconds < SecondsAboveFirstSquad)
			{
				continue;
			}
			if (Centre.NumMarching == 0)
			{
				State.StoppedSquads.Add(Centre.SquadId);
				continue;
			}
			if (2 * Centre.NumMarching > Centre.NumSoldiers && State.StoppedSquads.Contains(Centre.SquadId)
				&& (not Best || Centre.NumSoldiers > Best->NumSoldiers))
			{
				Best = &Centre;
			}
		}
		return Best;
	}

	void PlaceCamera(UWorld& World, const FVector& Middle, const int32 NumSquads, const double NowSeconds,
	                 const TCHAR* const Verb)
	{
		APlayerController* const Controller = World.GetFirstPlayerController();
		APawn* const ViewPawn = IsValid(Controller) ? Controller->GetPawnOrSpectator() : nullptr;
		if (not IsValid(ViewPawn))
		{
			// The comparison fails the view checks on this line: the client then looks at none of the squads.
			UE_LOG(LogRTSNetSmokeSquadCamera, Display, TEXT("RTS_NET_SMOKE SQUADCAMERA failed lt=%.3f reason=no_view_pawn"),
			       NowSeconds);
			return;
		}
		const FVector CameraLocation = Middle + FVector(0.f, 0.f, CameraHeightCm);
		ViewPawn->SetActorLocation(CameraLocation, false, nullptr, ETeleportType::TeleportPhysics);
		Controller->SetControlRotation(FRotator(CameraPitchDegrees, 0.f, 0.f));
		UE_LOG(LogRTSNetSmokeSquadCamera, Display,
		       TEXT("RTS_NET_SMOKE SQUADCAMERA %s lt=%.3f x=%.1f y=%.1f z=%.1f pitch=%.1f squads=%d"),
		       Verb, NowSeconds, CameraLocation.X, CameraLocation.Y, CameraLocation.Z, CameraPitchDegrees, NumSquads);
	}
}

void RTSNetSmoke::TickClientSquadCamera(UWorld& World, const ARTSNetStateChannel& Channel, const double NowSeconds)
{
	using namespace RTSNetSmokeSquadCameraPrivate;
	FCameraState& State = GetState(World);
	if (State.bIsDone)
	{
		return;
	}
	TArray<FSquadCentre> Centres;
	ReadSquadCentres(Channel.GetClientSquads(), Centres);
	if (Centres.IsEmpty())
	{
		return;
	}
	if (not State.bHasSeenSquad)
	{
		State.bHasSeenSquad = true;
		State.FirstSquadSeconds = NowSeconds;
	}
	if (State.bIsPlaced)
	{
		// Once, later: over to a squad nobody looked at so far, which then enters this client's view on the march.
		const FSquadCentre* const Target = FindDepartingSquad(State, Centres, NowSeconds);
		if (Target == nullptr)
		{
			return;
		}
		State.bIsDone = true;
		PlaceCamera(World, Target->Sum / Target->NumSoldiers, Centres.Num(), NowSeconds, TEXT("moved"));
		return;
	}
	if (Centres.Num() < NumSquadsAwaited && NowSeconds - State.FirstSquadSeconds < MaxWaitSeconds)
	{
		return;
	}
	for (const FSquadCentre& Centre : Centres)
	{
		State.MostSoldiersOfSquad.Add(Centre.SquadId, Centre.NumSoldiers);
	}
	State.bIsPlaced = true;
	State.PlacedSeconds = NowSeconds;
	PlaceCamera(World, FindMiddleOfMostRemoteSquad(Centres), Centres.Num(), NowSeconds, TEXT("placed"));
}

#endif // RTS_WITH_MAP_TESTS
