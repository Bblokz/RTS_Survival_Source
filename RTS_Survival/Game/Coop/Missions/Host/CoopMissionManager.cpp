#include "CoopMissionManager.h"
#include "../../Berlin/Effects/CoopBerlinEffects.h"
#include "RTS_Survival/Game/Coop/Contracts/CoopCosts.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/SupplyPoints/SupplyPoint.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

namespace CoopStageContent
{
	constexpr int32 Count = FBerlinRules::StageCount;
	constexpr auto Root = TEXT("/Game/RTS_Survival/Blueprints/Missions/COOP/Coop_Berlin/Stages/");
	constexpr auto Source = TEXT("Mission_Berlin_");
	constexpr auto Copy = TEXT("Mission_CoopBerlin_");

	UClass* Parent(const EBerlinStage Id)
	{
		switch (Id)
		{
		case EBerlinStage::KeepHQ:
			return UCoopKeepHQ::StaticClass();
		case EBerlinStage::StayUndetected:
			return UCoopStayUndetected::StaticClass();
		case EBerlinStage::Counterattack:
			return UCoopCounterattack::StaticClass();
		case EBerlinStage::ForgeStation:
			return UCoopForgeStation::StaticClass();
		default:
			return UCoopMissionStage::StaticClass();
		}
	}

	bool Spatial(const EBerlinStage Id)
	{
		return Id == EBerlinStage::ReachLeitturm || Id == EBerlinStage::HoldRelay
			|| (Id >= EBerlinStage::RailYard && Id != EBerlinStage::ForgeStation);
	}

	bool Local(const EBerlinAction Action, ECoopStageEvent& Event)
	{
		switch (Action)
		{
		case EBerlinAction::Activate:
			Event = ECoopStageEvent::Activated;
			break;
		case EBerlinAction::Complete:
			Event = ECoopStageEvent::Completed;
			break;
		case EBerlinAction::Fail:
			Event = ECoopStageEvent::Failed;
			break;
		case EBerlinAction::RoofGuns:
			Event = ECoopStageEvent::RoofGuns;
			break;
		case EBerlinAction::NeutralFlag:
			Event = ECoopStageEvent::LowerFlag;
			break;
		case EBerlinAction::RaiseFlag:
			Event = ECoopStageEvent::RaiseFlag;
			break;
		case EBerlinAction::RevealPatrols:
			Event = ECoopStageEvent::RevealPatrols;
			break;
		case EBerlinAction::Lore:
			Event = ECoopStageEvent::Lore;
			break;
		case EBerlinAction::Grant:
			Event = ECoopStageEvent::Grant;
			break;
		default:
			return false;
		}
		return true;
	}
}

UWorld* UCoopMissionStage::GetWorld() const
{
	if (HasAnyFlags(RF_ClassDefaultObject | RF_BeginDestroyed | RF_FinishDestroyed))
	{
		return nullptr;
	}
	const ACoopMissionManager* Manager = GetTypedOuter<ACoopMissionManager>();
	return IsValid(Manager) ? Manager->GetWorld() : nullptr;
}

FString ACoopMissionManager::Suffix(const uint32 Id)
{
	static const TCHAR* const Names[] =
	{
		TEXT(""), TEXT("Arrival"), TEXT("KeepHQ"), TEXT("Patrols"), TEXT("StayUndetected"),
		TEXT("StopRunners"), TEXT("ReachLeitturm"), TEXT("HoldRelay"), TEXT("ResponseForce"),
		TEXT("Counterattack"), TEXT("RailYard"), TEXT("RaidReichstag"), TEXT("ForgeStation"),
		TEXT("CellarPeople"), TEXT("DemeterPod"), TEXT("Ju52Crash"), TEXT("FieldHospital"), TEXT("SupplyPoint")
	};
	return Id < UE_ARRAY_COUNT(Names) ? Names[Id] : TEXT("");
}

bool ACoopMissionManager::ValidInventory(const TArray<FString>& Sources, const TArray<FString>& Copies,
                                        const TArray<FString>& Dependencies)
{
	using namespace CoopStageContent;
	if (Sources.Num() != Count + 1 || Copies.Num() != Count)
	{
		return false;
	}
	for (int32 Id = 1; Id <= Count + 1; ++Id)
	{
		if (not Sources.Contains(Source + Suffix(Id)) || (Id <= Count && not Copies.Contains(Copy + Suffix(Id))))
		{
			return false;
		}
	}
	for (const FString& Path : Dependencies)
	{
		if (Path.Contains(Source) || Path.Contains(TEXT("BP_MissionManager")) || Path.Contains(TEXT("Mission_CoopBerlin_SupplyPoint")))
		{
			return false;
		}
	}
	return true;
}

bool ACoopMissionManager::GetIsValidStage(const int32 Index) const
{
	if (M_Stages.IsValidIndex(Index) && IsValid(M_Stages[Index]))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, TEXT("M_Stages"), TEXT("GetIsValidStage"), this);
	return false;
}

const UCoopMissionStage* ACoopMissionManager::FindStage(const int32 Id) const
{
	for (int32 Index = 0; Index < M_Stages.Num(); ++Index)
	{
		if (GetIsValidStage(Index) && M_Stages[Index]->CoopId == Id)
		{
			return M_Stages[Index].Get();
		}
	}
	return nullptr;
}

bool ACoopMissionManager::ValidateStages() const
{
	using namespace CoopStageContent;
	if (M_Stages.Num() != Count)
	{
		return false;
	}
	for (int32 Id = 1; Id <= Count; ++Id)
	{
		const UCoopMissionStage* Stage = FindStage(Id);
		if (not Stage || Stage->GetOuter() != this || Stage->GetClass()->GetSuperClass() != Parent(EBerlinStage(Id))
			|| Stage->GetClass()->GetOutermost()->GetName() != FString(Root) + Copy + Suffix(Id)
			|| Stage->CompletionMs < 0 || (not Stage->bCoopHidden && Stage->CoopTitle.IsEmpty()))
		{
			return false;
		}
		if (Spatial(EBerlinStage(Id)) && (not FMath::IsFinite(Stage->RadiusCm) || Stage->RadiusCm <= 0 || Stage->Centre.ContainsNaN()))
		{
			return false;
		}
	}
	return true;
}

bool ACoopMissionManager::Release(const uint64 Generation, FBerlinRules Rules)
{
	if (bM_Released || not HasAuthority() || GetNetMode() != NM_ListenServer || not ValidateStages())
	{
		return false;
	}
	M_Areas.Reset();
	for (const TObjectPtr<UCoopMissionStage>& Stage : M_Stages)
	{
		const EBerlinStage Id = EBerlinStage(Stage->CoopId);
		if (CoopStageContent::Spatial(Id))
		{
			M_Areas.Add(FArea{Id, Stage->Centre, FMath::Square(Stage->RadiusCm)});
		}
		Rules.Completion[Stage->CoopId] = Stage->CompletionMs;
		if (Stage->bCoopHidden)
		{
			Rules.Hidden |= CoopBerlin::Bit(EBerlinStage(Stage->CoopId));
		}
	}
	const auto* Forge = Cast<UCoopForgeStation>(FindStage(int32(EBerlinStage::ForgeStation)));
	const auto* Rail = Cast<UCoopCounterattack>(FindStage(int32(EBerlinStage::Counterattack)));
	if (not Forge || not Rail)
	{
		return false;
	}
	Rules.IntelDelay = Forge->IntelDelayMs;
	Rules.DropDelay = Forge->ReliefDelayMs;
	Rules.ReliefDelay = Rail->ReliefDelayMs;
	Rules.bRailVictory = Rail->bCoopVictoryOnClear;
	Rules.PatrolDelay = M_PatrolDelayMs;
	Rules.RelayDuration = M_TransferMs;
	Rules.FinishDelay = M_FinishMs;
	Rules.BaseHold = M_HoldMs;
	Rules.Sabotage = M_SabotageMs;
	Rules.SecondSquad = M_SecondSquadMs;
#if RTS_WITH_MAP_TESTS
	uint32 TestRepeatSeconds = 0;
	if (FParse::Value(FCommandLine::Get(), TEXT("BerlinRailRepeatSeconds="), TestRepeatSeconds))
	{
		constexpr uint32 Milliseconds = 1000;
		Rules.RailRepeat = TestRepeatSeconds * Milliseconds;
	}
#endif
	bM_Released = M_Host.Start(Generation, Rules);
	return bM_Released;
}

void ACoopMissionManager::ObserveUnit(const FCoopUnitObservation& Unit, FBerlinMissionFrame& Frame) const
{
	if (not bM_Released || not Unit.Unit || not Unit.bAlive || not Unit.Owner || Unit.Owner > 3 || Unit.Position.ContainsNaN())
	{
		return;
	}
	const bool bEnemy = Unit.Owner == 3;
	const uint8 Mask = uint8(1u << (Unit.Owner - 1));
	for (const FArea& Area : M_Areas)
	{
		const EBerlinStage Id = Area.Id;
		if ((bEnemy && Id != EBerlinStage::HoldRelay) || M_Host.State(Id) >= ECoopStageState::Completed
			|| FVector2D::DistSquared(Unit.Position, Area.Centre) > Area.RadiusSquared)
		{
			continue;
		}
		if (Id == EBerlinStage::HoldRelay && Unit.bInfantry)
		{
			Frame.bEnemyInfantry |= bEnemy;
			Frame.Infantry |= bEnemy ? 0 : Mask;
		}
		else if (not bEnemy)
		{
			Frame.Near[uint32(Id)] |= Mask;
		}
	}
}

void ACoopMissionManager::Dispatch(const FBerlinEffect& Effect, TArray<FBerlinEffect>& External)
{
	RTS_COOP_COST(Mission);
	ECoopStageEvent Event;
	if (not CoopStageContent::Local(Effect.Action, Event))
	{
		External.Add(Effect);
		return;
	}
	if (const auto Handler = M_Effects)
	{
		Handler->Dispatch(*this, Effect);
	}
	if (not bM_Released || not IsValid(this))
	{
		return;
	}
	for (int32 Index = 0; Index < M_Stages.Num(); ++Index)
	{
		if (GetIsValidStage(Index) && M_Stages[Index]->CoopId == int32(Effect.Stage))
		{
			M_Stages[Index]->CoopEffect(Event, Effect.Owner, Effect.Occurrence);
			return;
		}
	}
}

bool ACoopMissionManager::Advance(FBerlinMissionFrame& Frame, TArray<FBerlinEffect>& External, CoopMissionWire::FParts& Out)
{
	RTS_COOP_COST(Mission);
	if (not bM_Released || bM_Dispatching || not HasAuthority())
	{
		return false;
	}
	TGuardValue<bool> Guard(bM_Dispatching, true);
	TArray<FBerlinEffect> Effects;
	External.Reset();
	// The session has now merged the target death facts for this step.
	FCoopEffectState::PrepareForge(Frame, M_Host.State(EBerlinStage::ForgeStation));
	if (not M_Host.Step(Frame, Effects, Out))
	{
		return false;
	}
	for (const FBerlinEffect& Effect : Effects)
	{
		if (not bM_Released || not IsValid(this))
		{
			return false;
		}
		Dispatch(Effect, External);
	}
	return true;
}

const FCoopMissionHost& ACoopMissionManager::Host() const
{
	return M_Host;
}

bool ACoopMissionManager::GetIsValidRelay() const
{
	if (M_Relay.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, TEXT("M_Relay"), TEXT("GetIsValidRelay"), this);
	return false;
}

void ACoopMissionManager::SetRelayOwner(const uint8 RelayOwner)
{
	if (not GetIsValidRelay() || RelayOwner > CoopBerlin::Seats)
	{
		return;
	}
	// Supply ownership drives map replication, the flag clock and the match palette observer.
	M_Relay->ForceCaptureByPlayer(RelayOwner);
}

void ACoopMissionManager::CloseEffects()
{
	bM_Released = false;
	M_Relay.Reset();
	if (M_Effects)
	{
		M_Effects->Close();
		M_Effects.Reset();
	}
}

void ACoopMissionManager::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	CloseEffects();
	Super::EndPlay(EndPlayReason);
}
