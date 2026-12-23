// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainerComponent.h"

#include "Engine/World.h"
#include "TimerManager.h"
#include "RTS_Survival/Enemy/TrainingAndUnitCreation/EnemyBuildingTrainer/EnemyBuildingTrainerComponent.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventNotes.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventPlayers.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/GameUI/TrainingUI/Interface/Trainer.h"
#include "RTS_Survival/RTSComponents/TimeProgressBarWidget.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"

namespace TrainerNet
{
	// State, unit type, subtype, item number, whether the item before it was finished, seconds left, seconds in all.
	enum EByte : int32 { State, Type, Subtype, Job, Finished, Left, Total = Left + 2, Size = Total + 2 };
	constexpr uint8 Idle = 0;
	constexpr uint8 Runs = 1;
	constexpr uint8 Waits = 2;

	void Put(TArray<uint8>& Out, const int32 At, const int32 Seconds)
	{
		const uint16 Sent = uint16(FMath::Clamp(Seconds, 0, int32(MAX_uint16)));
		Out[At] = uint8(Sent);
		Out[At + 1] = uint8(Sent >> 8);
	}

	int32 Take(const TArray<uint8>& Bytes, const int32 At)
	{
		return Bytes[At] | (int32(Bytes[At + 1]) << 8);
	}

	bool HasItem(const TArray<uint8>& Bytes)
	{
		return Bytes.Num() == Size && Bytes[State] != Idle;
	}

	FTrainingOption Option(const TArray<uint8>& Bytes)
	{
		return FTrainingOption(EAllUnitType(Bytes[Type]), Bytes[Subtype]);
	}

	void ApplyTraining(AActor& Building, uint16, const TConstArrayView<uint8> Bytes)
	{
		// The enemy's buildings have a trainer of their own, which only shows that it works.
		if (auto* const Enemy = Building.FindComponentByClass<UEnemyBuildingTrainerComponent>())
		{
			Enemy->NetCopy_ShowActivity(Bytes);
			return;
		}
		auto* const Trainer = Cast<ITrainer>(&Building);
		if (auto* const Component = Trainer ? Trainer->GetTrainerComponent() : nullptr; IsValid(Component))
		{
			Component->NetCopy_ShowTraining(Bytes);
		}
	}

	const bool Registered = []
	{
		FRTSNetFacetHandlers::Register(ERTSNetFacet::Training, ApplyTraining);
		return true;
	}();
}

void UTrainerComponent::NetNoteTraining(const bool bLeftQueue, const bool bFinished)
{
	UWorld* const World = GetWorld();
	if (not FRTSPlayerStates::NetworkWorlds || not World || World->bIsTearingDown
		|| not FRTSNetRole::GetIsNetworkedMatch(World) || FRTSNetRole::GetIsConnectedClient(World))
	{
		return;
	}
	if (bLeftQueue && not bM_NetTrainingFinished)
	{
		// The queue timer stops right after an item is finished. That is one departure, not two.
		++M_NetTrainingJob;
		bM_NetTrainingFinished = bFinished;
	}
	if (bM_NetTrainingNoted)
	{
		return;
	}
	bM_NetTrainingNoted = true;
	World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this]
	{
		NetSendTraining();
	}));
}

void UTrainerComponent::NetSendTraining()
{
	using namespace TrainerNet;
	bM_NetTrainingNoted = false;
	const bool bWasFinished = bM_NetTrainingFinished;
	bM_NetTrainingFinished = false;
	const AActor* const Building = GetOwner();
	if (not IsValid(Building) || Building->IsActorBeingDestroyed())
	{
		return;
	}
	TArray<uint8> Told;
	Told.SetNumZeroed(Size);
	Told[Job] = M_NetTrainingJob;
	Told[Finished] = bWasFinished ? 1 : 0;
	if (const FTrainingQueueItem* const Item = M_TTrainingQueue.Peek())
	{
		Told[State] = GetIsActiveItemCountingDown() ? Runs : Waits;
		Told[Type] = uint8(Item->ItemID.UnitType);
		Told[Subtype] = Item->ItemID.SubtypeValue;
		Put(Told, Left, Item->RemainingTrainingTime);
		Put(Told, Total, Item->TotalTrainingTime);
	}
	if (Told == M_NetTraining || (M_NetTraining.IsEmpty() && Told[State] == Idle))
	{
		return;
	}
	M_NetTraining = MoveTemp(Told);
	FRTSNetEventNotes::NoteObjectState(*Building, uint8(ERTSNetFacet::Training), M_NetTraining);
}

void UTrainerComponent::NetCopy_ShowTraining(const TConstArrayView<uint8> State)
{
	using namespace TrainerNet;
	if (State.Num() != Size || not FRTSNetRole::GetIsConnectedClient(*this) || not GetWorld())
	{
		return;
	}
	const TArray<uint8> Before = MoveTemp(M_NetTraining);
	M_NetTraining = TArray<uint8>(State.GetData(), State.Num());
	M_NetTrainingTold = GetWorld()->GetTimeSeconds();
	const bool bNewItem = not HasItem(Before) || not HasItem(M_NetTraining) || Before[Job] != M_NetTraining[Job];
	auto* const Building = Cast<ANomadicVehicle>(GetOwner());
	if (bNewItem && HasItem(Before) && IsValid(Building))
	{
		Building->NetCopy_ShowTrainingEnded(Option(Before), M_NetTraining[Finished] != 0);
	}
	if (bNewItem && HasItem(M_NetTraining) && M_OwningTrainer.IsValid())
	{
		M_OwningTrainer->OnTrainingProgressStartedOrResumed(Option(M_NetTraining));
	}
	if (HasItem(Before) || HasItem(M_NetTraining))
	{
		NetCopy_SyncTrainingBar();
	}
}

void UTrainerComponent::NetCopy_SyncTrainingBar() const
{
	using namespace TrainerNet;
	auto* const Bar = M_OwnerProgressBar.Get();
	const auto* const Building = Cast<ANomadicVehicle>(GetOwner());
	// A truck that sets up or packs up shows that on the same bar.
	if (not IsValid(Bar) || (IsValid(Building) && Building->GetNomadicStatus() != ENomadStatus::Building))
	{
		return;
	}
	const int32 TotalSeconds = M_NetTraining.Num() == Size ? Take(M_NetTraining, Total) : 0;
	if (not HasItem(M_NetTraining) || TotalSeconds <= 0)
	{
		Bar->StopProgressBar();
		return;
	}
	Bar->SyncProgressBar(TotalSeconds, NetCopy_GetTrainedSeconds(), M_NetTraining[State] == Waits);
}

bool UTrainerComponent::NetCopy_GetTrainingRuns() const
{
	return M_NetTraining.Num() == TrainerNet::Size && M_NetTraining[TrainerNet::State] == TrainerNet::Runs;
}

float UTrainerComponent::NetCopy_GetTrainedSeconds() const
{
	using namespace TrainerNet;
	const UWorld* const World = GetWorld();
	if (not HasItem(M_NetTraining) || not World)
	{
		return 0.f;
	}
	const float SinceTold = NetCopy_GetTrainingRuns() ? float(World->GetTimeSeconds() - M_NetTrainingTold) : 0.f;
	const int32 TotalSeconds = Take(M_NetTraining, Total);
	return FMath::Clamp(TotalSeconds - Take(M_NetTraining, Left) + SinceTold, 0.f, float(TotalSeconds));
}

bool UTrainerComponent::GetShownTrainingProgress(FTrainingOption& OutOption, float& OutProgress,
                                                 int32& OutTotalSeconds) const
{
	using namespace TrainerNet;
	if (not FRTSNetRole::GetIsConnectedClient(*this) || not HasItem(M_NetTraining))
	{
		return GetActiveTrainingProgressDetails(OutOption, OutProgress, OutTotalSeconds);
	}
	OutOption = Option(M_NetTraining);
	OutTotalSeconds = Take(M_NetTraining, Total);
	OutProgress = OutTotalSeconds > 0 ? NetCopy_GetTrainedSeconds() / OutTotalSeconds : 0.f;
	return OutTotalSeconds > 0;
}
