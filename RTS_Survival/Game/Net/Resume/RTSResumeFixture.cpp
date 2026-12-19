#include "RTSResumeSmoke.h"

#if RTS_WITH_MAP_TESTS
#include "../Start/RTSMatchStart.h"
#include "../Players/RTSOwnerSession.h"
#include "../State/RTSNetHostRuntimeActors.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "RTS_Survival/Buildings/FieldTrench/RTSFieldTrench.h"
#include "RTS_Survival/Buildings/BarbedWireLine/RTSBarbedWireLine.h"
#include "RTS_Survival/Resources/RadixitePool/RadixitePoolCrystalsComponent.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/FieldConstructionAbilityComponent/FieldConstructionActor/FieldMine.h"

namespace RTSResumeFixture
{
	struct FCounts
	{
		int32 Pieces = 0, Walls = 0, Wrecks = 0, Mines = 0, Pools = 0;

		void Track(const AActor& Actor, const ERTSNetRuntimeActorKind Kind)
		{
			using EKind = ERTSNetRuntimeActorKind;
			Walls += int32(Kind == EKind::DigInWall || Kind == EKind::TeamWeaponDigInWall);
			Wrecks += int32(Kind == EKind::Remnant || Kind == EKind::AircraftWreck);
			Mines += int32(Actor.IsA<AFieldMine>());
			if (const auto* Trench = Cast<ARTSFieldTrench>(&Actor))
			{
				Pieces += Trench->GetPieceCount();
			}
			if (const auto* Barrier = Cast<ARTSBarbedWireLine>(&Actor))
			{
				Pieces += Barrier->GetPieceCount();
			}
		}

		void Gather(UWorld& World)
		{
			if (const auto* Runtime = FRTSNetHostRuntimeActors::Find(&World))
			{
				Runtime->ForEachTracked([this](const AActor& Actor, const uint32 Id, const ERTSNetRuntimeActorKind Kind)
				{
					if (Id)
					{
						Track(Actor, Kind);
					}
				});
			}
			for (TActorIterator<AActor> It(&World); It; ++It)
			{
				const auto* Pool = It->FindComponentByClass<URadixitePoolCrystalsComponent>();
				Pools += int32(Pool && Pool->GetSlotCount() > 0);
			}
		}
	};
}

void FRTSResumeSmoke::ObserveFixture(UWorld& World)
{
	auto* Start = FRTSMatchStart::Find(&World);
	FRTSOwnerView View;
	if (not Start || not Start->Owner || not View.Capture(*Start))
	{
		return;
	}
	M_Training = FJobObservation();
	M_Research = FJobObservation();
	M_Training.Before = Start->Owner->Smoke.CompletedJobs;
	M_Research.Before = Start->Owner->Smoke.ResearchCompletions;
	int32 Training = 0, Research = 0;
	for (const auto& Pair : View.Frame.Values)
	{
		const auto& Timer = Pair.Value.Timer;
		if (not Timer.Duration || Timer.bHeld)
		{
			continue;
		}
		if (Pair.Key.Field == EOwnerField::Job)
		{
			++Training;
			M_Training.Deadline = Timer.Deadline();
		}
		if (Pair.Key.Field == EOwnerField::Pending)
		{
			++Research;
			M_Research.Deadline = Timer.Deadline();
		}
	}
	if (Case == TEXT("ResumeScale"))
	{
		return;
	}
	RTSResumeFixture::FCounts Counts;
	Counts.Gather(World);
	Row(TEXT("Line"), TEXT("39"), LexToString(Counts.Pieces));
	Row(TEXT("Wall"), TEXT("1"), LexToString(Counts.Walls));
	Row(TEXT("Wreck"), TEXT("1"), LexToString(Counts.Wrecks));
	Row(TEXT("Mine"), TEXT("1"), LexToString(Counts.Mines));
	Row(TEXT("Pool"), TEXT("1"), LexToString(Counts.Pools));
	Row(TEXT("Training"), TEXT("1"), LexToString(Training));
	Row(TEXT("Research"), TEXT("1"), LexToString(Research));
}

void FRTSResumeSmoke::FJobObservation::Sample(const uint64 Simulation, const uint32 CurrentTick, const int32 Completions)
{
	if (Deadline && Simulation >= Deadline && DueTick == INDEX_NONE)
	{
		DueTick = CurrentTick;
	}
	if (Completions > Before && CompletedTick == INDEX_NONE)
	{
		CompletedTick = CurrentTick;
	}
}

void FRTSResumeSmoke::ObserveJobs(FRTSMatchStart& Start)
{
	if (not bHost || not bDropped || not Start.Owner)
	{
		return;
	}
	const auto& Counters = Start.Owner->Smoke;
	const uint64 Stamp = FRTSOwnerView::Simulation(Start);
	M_Training.Sample(Stamp, Start.SimulationTick(), Counters.CompletedJobs);
	M_Research.Sample(Stamp, Start.SimulationTick(), Counters.ResearchCompletions);
}

bool FRTSResumeSmoke::ObserveCompletions(UWorld& World)
{
	constexpr int64 MinimumWindow = 2 * RTSStart::Second;
	if (RTSStart::Now() - Release < MinimumWindow)
	{
		return false;
	}
	if (not bHost)
	{
		return true;
	}
	const auto* Owners = FRTSOwnerSession::Find(&World);
	if (not Owners || M_Training.DueTick < 0 || M_Research.DueTick < 0
		|| M_Training.CompletedTick < 0 || M_Research.CompletedTick < 0)
	{
		return false;
	}
	const auto TrainingError = LexToString(M_Training.CompletedTick - M_Training.DueTick);
	const auto ResearchError = LexToString(M_Research.CompletedTick - M_Research.DueTick);
	Row(TEXT("TrainingCount"), TEXT("1"), LexToString(Owners->Smoke.CompletedJobs - M_Training.Before));
	Row(TEXT("ResearchCount"), TEXT("1"), LexToString(Owners->Smoke.ResearchCompletions - M_Research.Before));
	Row(TEXT("TrainingError"), TrainingError, TrainingError);
	Row(TEXT("ResearchError"), ResearchError, ResearchError);
	return true;
}
#endif
