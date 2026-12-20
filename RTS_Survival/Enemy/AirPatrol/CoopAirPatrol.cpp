#include "RTS_Survival/Game/Coop/Enemy/Policy/CoopEnemyPolicy.h"
#include "AI/Navigation/NavigationTypes.h"
#include "Sound/SoundAttenuation.h"
#include "EnemyAirPatrolBase.h"
#include "RTS_Survival/Enemy/AirDrop/EnemyAirDrop.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishEnemyController.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"

void FCoopEnemyPolicy::Air(FCoopScriptJob& Job)
{
	auto* Base = M_Map.Pads.Get();
	if (not IsValid(Base) || not Base->GetIsValidPatrolData() || not Base->GetAreFlightsAllowed()
		|| Base->bM_FlightInProgress || not Base->M_ActiveDrops.IsEmpty())
	{
		return;
	}
	const auto Pads = Base->GetWorldPoints(Base->LandingPoints);
	if (Pads.IsEmpty())
	{
		return;
	}
	// The co-op journal presents the whole patrol on both seats, including subsequent loads.
	Base->Minimap.bShowOnMinimap = false;
	Base->M_Difficulty = Difficulty();
	Base->M_EnemyController = M_Controller.Get();
	Base->M_PatrolUnits.Reset();
	Base->M_ExpectedUnits = Job.Reserved.Num();
	Base->bM_FlightInProgress = true;
	TArray<FEnemyAirDropUnits> Loads;
	Loads.SetNum(Pads.Num());
	int32 Pad = 0;
	for (const uint64 Key : Job.Reserved)
	{
		const auto Type = M_Claims.Rows.FindRef(Key).Type;
		auto& Entry = Loads[Pad].BaseUnits.AddDefaulted_GetRef();
		Entry.UnitOptions.Add(Type.UnitType == EAllUnitType::UNType_Squad
			? FEnemyPlacementUnit::MakeSquad(static_cast<ESquadSubtype>(Type.SubtypeValue))
			: FEnemyPlacementUnit::MakeVehicle(static_cast<ETankSubtype>(Type.SubtypeValue)));
		Pad = (Pad + 1) % Pads.Num();
	}
	Job.bAllPadsLaunched = false;
	bool bLaunched = true;
	for (int32 Index = 0; Index < Pads.Num(); ++Index)
	{
		if (not Loads[Index].BaseUnits.IsEmpty())
		{
			bLaunched &= Base->SpawnPadDrop(Pads[Index],Loads[Index],Index);
		}
	}
	Job.bAllPadsLaunched = bLaunched;
	++Base->M_FlightCount;
	if (Base->M_ActiveDrops.IsEmpty())
	{
		Base->bM_FlightInProgress = false;
		AirFinished();
	}
}

void FCoopEnemyPolicy::AirFinished()
{
	for (const auto& Entry : M_Jobs)
	{
		auto& Job = *Entry.Value;
		if (Job.Spec.Kind != ECoopSource::Air || not Job.bAllPadsLaunched)
		{
			continue;
		}
		// Once every plane actually flew, undelivered cargo is a combat loss.
		Job.bAllPadsLaunched = false;
		const auto Lost = MoveTemp(Job.Reserved);
		for (const uint64 Key : Lost)
		{
			Job.Batch.RemoveSingle(Key);
			Retire(Key);
		}
	}
}

bool FCoopEnemyPolicy::AirDelivered(AActor* Unit)
{
	auto* Component = IsValid(Unit) ? Unit->FindComponentByClass<URTSComponent>() : nullptr;
	if (not IsValid(Component))
	{
		return false;
	}
	const FTrainingOption Option(Component->GetUnitType(),static_cast<uint8>(Component->GetUnitSubType()));
	const auto Sources = M_Map.Sources;
	for (const auto& Spec : Sources)
	{
		if (Spec.Kind == ECoopSource::Air)
		{
			return BindExternal(Spec.Id,Unit,Option);
		}
	}
	return false;
}

bool FCoopEnemyPolicy::AirReleased() const
{
	return not Quiet();
}

bool FCoopEnemyPolicy::ReserveEscort(AActor& Drop, const uint8 Subtype)
{
	FCoopClaim Row;
	Row.Type = FTrainingOption(EAllUnitType::UNType_Tank,Subtype);
	Row.Charge.CV = M_Map.Value(Row.Type);
	if (Row.Charge.CV <= 0 || (Quiet() && (not Local(Drop.GetActorLocation())
		|| M_Claims.ArmyCV + Row.Charge.CV > M_Limits.Army(M_Now))))
	{
		return false;
	}
	Row.Source = TEXT("Escort");
	Row.Issuer = ECoopIssuer::Army;
	Row.bPurchased = true;
	M_Escorts.Add(&Drop,M_Claims.Allocate(Row));
	return true;
}

void FCoopEnemyPolicy::FinishEscort(AActor& Drop, AActor* Escort)
{
	uint64 Key = 0;
	if (M_Escorts.RemoveAndCopyValue(&Drop,Key) && not M_Claims.Bind(Key,Escort))
	{
		Retire(Key);
	}
}
