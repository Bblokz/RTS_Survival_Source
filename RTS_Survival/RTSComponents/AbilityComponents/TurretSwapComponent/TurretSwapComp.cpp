#include "RTS_Survival/RTSComponents/AbilityComponents/TurretSwapComponent/TurretSwapComp.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"

#include "Components/ChildActorComponent.h"
#include "RTS_Survival/Environment/Net/RTSNetUnitBars.h"
#include "RTS_Survival/Game/Net/Events/RTSNetCues.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventPlayers.h"
#include "RTS_Survival/Units/Tanks/Net/RTSNetFittings.h"
#include "RTS_Survival/Weapons/Net/WeaponPlayers.h"
#include "RTS_Survival/Behaviours/BehaviourComp.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/GameUI/Pooled_TimedProgressBars/Pooling/Manager/RTSTimedProgressBarManager.h"
#include "RTS_Survival/GameUI/Pooled_TimedProgressBars/Pooling/WorldSubSystem/RTSTimedProgressBarWorldSubsystem.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/Abilities.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"

UTurretSwapComp::UTurretSwapComp()
{
	PrimaryComponentTick.bCanEverTick = false;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

void UTurretSwapComp::InitTurretSwapComponent(UChildActorComponent* ChildActorComponent)
{
	M_TurretChildActorComponent = ChildActorComponent;
	if (not GetIsValidChildActorComponent())
	{
		return;
	}

	ACPPTurretsMaster* CurrentTurret = Cast<ACPPTurretsMaster>(M_TurretChildActorComponent->GetChildActor());
	if (not IsValid(CurrentTurret))
	{
		RTSFunctionLibrary::ReportError("UTurretSwapComp::InitTurretSwapComponent expects a turret child actor.");
		return;
	}
	if (not M_OriginalTurretClass)
	{
		M_OriginalTurretClass = CurrentTurret->GetClass();
		M_AlternateTurretClass = M_TurretSwapAbilitySettings.SwapTurretClass;
	}
	if (FRTSNetRole::GetIsConnectedClient(*this) && M_ReceivedVariant != RTSNetFittings::Unknown)
	{
		NetCopy_ReplaceTurret(M_ReceivedVariant);
	}
}

void UTurretSwapComp::ExecuteTurretSwap()
{
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	if (not GetIsValidChildActorComponent() || not GetIsValidSwapTurretClass())
	{
		if (GetIsValidOwnerCommandsInterface())
		{
			M_OwnerCommandsInterface->DoneExecutingCommand(EAbilityID::IdSwapTurret);
		}
		return;
	}

	ACPPTurretsMaster* CurrentTurret = Cast<ACPPTurretsMaster>(M_TurretChildActorComponent->GetChildActor());
	if (not IsValid(CurrentTurret))
	{
		RTSFunctionLibrary::ReportError(
			"UTurretSwapComp::ExecuteTurretSwap failed, current child actor is not a turret.");
		if (GetIsValidOwnerCommandsInterface())
		{
			M_OwnerCommandsInterface->DoneExecutingCommand(EAbilityID::IdSwapTurret);
		}
		return;
	}

	CurrentTurret->DisableTurret();
	ApplyMaterialOverrideToTurret(CurrentTurret);
	StartSwapProgressAndTimer();
}

void UTurretSwapComp::TerminateTurretSwap()
{
	StopProgressBar();

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_SwapTimerHandle);
	}
}

ETurretSwapAbility UTurretSwapComp::GetCurrentActiveSwapAbilityType() const
{
	return M_TurretSwapAbilitySettings.ActiveSwapAbilityType;
}

void UTurretSwapComp::BeginPlay()
{
	Super::BeginPlay();

	AActor* OwnerActor = GetOwner();
	if (not IsValid(OwnerActor))
	{
		return;
	}

	if (OwnerActor->GetClass()->ImplementsInterface(UCommands::StaticClass()))
	{
		M_OwnerCommandsInterface.SetObject(OwnerActor);
		M_OwnerCommandsInterface.SetInterface(Cast<ICommands>(OwnerActor));
	}

	UWorld* const World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}

	URTSTimedProgressBarWorldSubsystem* const TimedProgressBarSubsystem =
		World->GetSubsystem<URTSTimedProgressBarWorldSubsystem>();

	if (not IsValid(TimedProgressBarSubsystem))
	{
		// RTSFunctionLibrary::ReportError(TEXT("TimedProgressBarSubsystem missing"));
		return;
	}

	URTSTimedProgressBarManager* const TimedProgressBarManager = TimedProgressBarSubsystem->
		GetTimedProgressBarManager();
	if (not IsValid(TimedProgressBarManager))
	{
		// RTSFunctionLibrary::ReportError(TEXT("TimedProgressBarManager invalid"));
		return;
	}

	M_TimedProgressBarManager = TimedProgressBarManager;
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	BeginPlay_AddAbility();
}

void UTurretSwapComp::BeginPlay_AddAbility()
{
	UWorld* World = GetWorld();
	if (not World)
	{
		return;
	}

	FTimerDelegate NextTickDelegate;
	TWeakObjectPtr<UTurretSwapComp> WeakThis(this);
	NextTickDelegate.BindLambda([WeakThis]()
	{
		if (not WeakThis.IsValid())
		{
			return;
		}

		WeakThis->AddAbilityToCommands();
	});
	World->GetTimerManager().SetTimerForNextTick(NextTickDelegate);
}

void UTurretSwapComp::AddAbilityToCommands()
{
	if (not GetIsValidOwnerCommandsInterface())
	{
		return;
	}

	M_OwnerCommandsInterface->AddAbility(MakeAbilityEntry(), M_TurretSwapAbilitySettings.PreferredAbilityIndex);
}

FUnitAbilityEntry UTurretSwapComp::MakeAbilityEntry() const
{
	FUnitAbilityEntry AbilityEntry;
	AbilityEntry.AbilityId = EAbilityID::IdSwapTurret;
	AbilityEntry.CustomType = static_cast<int32>(M_TurretSwapAbilitySettings.ActiveSwapAbilityType);
	AbilityEntry.CooldownDuration = M_TurretSwapAbilitySettings.Cooldown;
	return AbilityEntry;
}

void UTurretSwapComp::StartSwapProgressAndTimer()
{
	const float SwapTime = M_TurretSwapAbilitySettings.TimingProgress.SwapTime;
	if (SwapTime <= 0.0f)
	{
		ExecuteSwapNow();
		return;
	}

	M_ProgressBarActivationId = ShowSwapBar(0.f, SwapTime);
	// The guest has an independent pool. A failed local activation must not suppress the remote timer.
	URTSNetUnitBars::Started(GetOwner(), ERTSNetUnitBar::TurretSwap, SwapTime);

	UWorld* World = GetWorld();
	if (not World)
	{
		return;
	}

	FTimerDelegate SwapDelegate;
	TWeakObjectPtr<UTurretSwapComp> WeakThis(this);
	SwapDelegate.BindLambda([WeakThis]()
	{
		if (not WeakThis.IsValid())
		{
			return;
		}

		WeakThis->ExecuteSwapNow();
	});
	World->GetTimerManager().SetTimer(M_SwapTimerHandle, SwapDelegate, SwapTime, false);
}

void UTurretSwapComp::ExecuteSwapNow()
{
	StopProgressBar();

	if (not GetIsValidChildActorComponent() || not GetIsValidSwapTurretClass())
	{
		if (GetIsValidOwnerCommandsInterface())
		{
			M_OwnerCommandsInterface->DoneExecutingCommand(EAbilityID::IdSwapTurret);
		}
		return;
	}

	ACPPTurretsMaster* OldTurret = Cast<ACPPTurretsMaster>(M_TurretChildActorComponent->GetChildActor());
	if (not IsValid(OldTurret))
	{
		RTSFunctionLibrary::ReportError("UTurretSwapComp::ExecuteSwapNow expected old turret before swap.");
		if (GetIsValidOwnerCommandsInterface())
		{
			M_OwnerCommandsInterface->DoneExecutingCommand(EAbilityID::IdSwapTurret);
		}
		return;
	}

	UpdateOwnerTurretArrays(OldTurret, nullptr);
	M_TurretChildActorComponent->SetChildActorClass(M_TurretSwapAbilitySettings.SwapTurretClass);

	ACPPTurretsMaster* NewTurret = Cast<ACPPTurretsMaster>(M_TurretChildActorComponent->GetChildActor());
	if (not IsValid(NewTurret))
	{
		RTSFunctionLibrary::ReportError("UTurretSwapComp::ExecuteSwapNow failed to spawn new turret.");
		if (GetIsValidOwnerCommandsInterface())
		{
			M_OwnerCommandsInterface->DoneExecutingCommand(EAbilityID::IdSwapTurret);
		}
		return;
	}

	CompleteSwapWithNewTurret(NewTurret);
}

void UTurretSwapComp::CompleteSwapWithNewTurret(ACPPTurretsMaster* NewTurret)
{
	if (not IsValid(NewTurret))
	{
		return;
	}

	UpdateOwnerTurretArrays(nullptr, NewTurret);
	NoteStandingTurret();
	SwapCommandCardSubtypeAndStartCooldown();
	SwapActiveAndSwapBackAbilityTypes();
	SetOwnerTurretsAutoEngage();
	RefreshOwnerBehaviours();

	if (GetIsValidOwnerCommandsInterface())
	{
		M_OwnerCommandsInterface->DoneExecutingCommand(EAbilityID::IdSwapTurret);
	}
}

void UTurretSwapComp::UpdateOwnerTurretArrays(ACPPTurretsMaster* OldTurret, ACPPTurretsMaster* NewTurret) const
{
	AActor* OwnerActor = GetOwner();
	if (not IsValid(OwnerActor))
	{
		return;
	}

	ATankMaster* TankOwner = Cast<ATankMaster>(OwnerActor);
	if (IsValid(TankOwner))
	{
		if (IsValid(OldTurret))
		{
			TankOwner->RemoveTurret(OldTurret);
		}

		if (IsValid(NewTurret))
		{
			RegisterTankTurret(*TankOwner, *NewTurret);
		}
		return;
	}

	ABuildingExpansion* BxpOwner = Cast<ABuildingExpansion>(OwnerActor);
	if (not IsValid(BxpOwner))
	{
		return;
	}

	if (IsValid(OldTurret))
	{
		BxpOwner->RemoveTurret(OldTurret);
	}

	if (IsValid(NewTurret))
	{
		BxpOwner->SetupTurret(NewTurret);
	}
}

void UTurretSwapComp::ApplyMaterialOverrideToTurret(ACPPTurretsMaster* TurretToUpdate) const
{
	if (not IsValid(TurretToUpdate))
	{
		return;
	}

	UMaterialInterface* OverrideMaterial = M_TurretSwapAbilitySettings.TimingProgress.OldTurretMaterialOverride;
	if (not IsValid(OverrideMaterial))
	{
		return;
	}

	TurretToUpdate->ApplyMaterialToAllMeshComponents(OverrideMaterial);
}

void UTurretSwapComp::SwapCommandCardSubtypeAndStartCooldown()
{
	if (not GetIsValidOwnerCommandsInterface())
	{
		return;
	}

	FUnitAbilityEntry SwapAbilityEntry;
	SwapAbilityEntry.AbilityId = EAbilityID::IdSwapTurret;
	SwapAbilityEntry.CustomType = static_cast<int32>(M_TurretSwapAbilitySettings.SwapBackAbilityType);
	SwapAbilityEntry.CooldownDuration = M_TurretSwapAbilitySettings.Cooldown;
	M_OwnerCommandsInterface->SwapAbility(EAbilityID::IdSwapTurret, SwapAbilityEntry);
	M_OwnerCommandsInterface->StartCooldownOnAbility(
		EAbilityID::IdSwapTurret,
		static_cast<int32>(M_TurretSwapAbilitySettings.SwapBackAbilityType));
}

void UTurretSwapComp::StopProgressBar()
{
	URTSNetUnitBars::Stopped(GetOwner(), ERTSNetUnitBar::TurretSwap);
	if (M_ProgressBarActivationId == 0)
	{
		return;
	}

	if (not GetIsValidTimedProgressBarManager())
	{
		M_ProgressBarActivationId = 0;
		return;
	}

	URTSTimedProgressBarManager* ProgressBarManager = M_TimedProgressBarManager.Get();
	if (not IsValid(ProgressBarManager))
	{
		M_ProgressBarActivationId = 0;
		return;
	}

	ProgressBarManager->ForceProgressBarDormant(M_ProgressBarActivationId);
	M_ProgressBarActivationId = 0;
}

void UTurretSwapComp::RefreshOwnerBehaviours() const
{
	AActor* OwnerActor = GetOwner();
	if (not IsValid(OwnerActor))
	{
		return;
	}

	UBehaviourComp* BehaviourComp = OwnerActor->FindComponentByClass<UBehaviourComp>();
	if (not IsValid(BehaviourComp))
	{
		return;
	}

	BehaviourComp->RefreshAllBehaviours();
}

void UTurretSwapComp::SetOwnerTurretsAutoEngage() const
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	AActor* OwnerActor = GetOwner();
	if (not IsValid(OwnerActor))
	{
		return;
	}

	ATankMaster* TankOwner = Cast<ATankMaster>(OwnerActor);
	if (IsValid(TankOwner))
	{
		TankOwner->SetTurretsToAutoEngage(true);
		return;
	}

	ABuildingExpansion* BxpOwner = Cast<ABuildingExpansion>(OwnerActor);
	if (not IsValid(BxpOwner))
	{
		return;
	}

	BxpOwner->SetTurretsToAutoEngage();
}

void UTurretSwapComp::SwapActiveAndSwapBackAbilityTypes()
{
	const ETurretSwapAbility OldActiveType = M_TurretSwapAbilitySettings.ActiveSwapAbilityType;
	M_TurretSwapAbilitySettings.ActiveSwapAbilityType = M_TurretSwapAbilitySettings.SwapBackAbilityType;
	M_TurretSwapAbilitySettings.SwapBackAbilityType = OldActiveType;
}

bool UTurretSwapComp::GetIsValidChildActorComponent() const
{
	if (IsValid(M_TurretChildActorComponent))
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this,
		"M_TurretChildActorComponent",
		"UTurretSwapComp::GetIsValidChildActorComponent",
		this);
	return false;
}

bool UTurretSwapComp::GetIsValidOwnerCommandsInterface() const
{
	if (IsValid(M_OwnerCommandsInterface.GetObject()))
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this,
		"M_OwnerCommandsInterface",
		"UTurretSwapComp::GetIsValidOwnerCommandsInterface",
		this);
	return false;
}

bool UTurretSwapComp::GetIsValidTimedProgressBarManager() const
{
	if (M_TimedProgressBarManager.IsValid())
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this,
		"M_TimedProgressBarManager",
		"UTurretSwapComp::GetIsValidTimedProgressBarManager",
		this);
	return false;
}

bool UTurretSwapComp::GetIsValidSwapTurretClass() const
{
	if (M_TurretSwapAbilitySettings.SwapTurretClass != nullptr)
	{
		return true;
	}

	RTSFunctionLibrary::ReportError("UTurretSwapComp::GetIsValidSwapTurretClass swap turret class is null.");
	return false;
}

int32 UTurretSwapComp::ShowSwapBar(const float Ratio, const float SecondsLeft) const
{
	if (not GetIsValidChildActorComponent() || not GetIsValidTimedProgressBarManager())
	{
		return 0;
	}
	const auto& Style = M_TurretSwapAbilitySettings.TimingProgress;
	constexpr bool bUsePercentageText = false;
	return M_TimedProgressBarManager->ActivateTimedProgressBarAnchored(M_TurretChildActorComponent,
		Style.AttachedAnimProgressBarOffset, Ratio, SecondsLeft, bUsePercentageText, Style.BarType,
		Style.bUseDescriptionText, Style.BarText, Style.BarScaleMlt);
}

uint8 UTurretSwapComp::NetVariant() const
{
	if (not M_TurretChildActorComponent || not GetIsValidChildActorComponent())
	{
		return RTSNetFittings::Unknown;
	}
	const auto* const Turret = M_TurretChildActorComponent->GetChildActor();
	if (not IsValid(Turret) || not M_OriginalTurretClass)
	{
		return RTSNetFittings::Unknown;
	}
	return Turret->GetClass() == M_OriginalTurretClass.Get() ? RTSNetFittings::Original : RTSNetFittings::Alternate;
}

void UTurretSwapComp::NoteStandingTurret() const
{
	if (not FRTSNetCues::GetIsProofOn() || not FRTSNetRole::GetIsNetworkedMatch(GetWorld()))
	{
		return;
	}
	const uint8 Variant = NetVariant();
	if (Variant == RTSNetFittings::Unknown || M_LastProvenVariant == Variant)
	{
		return;
	}
	M_LastProvenVariant = Variant;
	const auto* const Turret = M_TurretChildActorComponent->GetChildActor();
	FRTSNetCues::Proof(GetOwner(), TEXT("turret_swap"), Turret->GetClass()->GetName());
}

void UTurretSwapComp::WaitForVariant(const TConstArrayView<uint8> Fittings)
{
	M_PendingFittings.Reset();
	M_PendingFittings.Append(Fittings.GetData(), Fittings.Num());
}

void UTurretSwapComp::NetCopy_ReplaceTurret(const uint8 Variant)
{
	M_ReceivedVariant = Variant;
	const auto Desired = Variant == RTSNetFittings::Original ? M_OriginalTurretClass : M_AlternateTurretClass;
	if (not Desired || not IsValid(GetOwner()) || not GetIsValidChildActorComponent())
	{
		return;
	}
	auto* const Old = Cast<ACPPTurretsMaster>(M_TurretChildActorComponent->GetChildActor());
	const bool bReplace = not IsValid(Old) || Old->GetClass() != Desired.Get();
	if (bReplace)
	{
		if (IsValid(Old))
		{
			RTSNetFittings::Silence(*Old);
			UpdateOwnerTurretArrays(Old, nullptr);
		}
		M_TurretChildActorComponent->SetChildActorClass(Desired);
		if (not IsValid(GetOwner()) || not GetIsValidChildActorComponent())
		{
			return;
		}
		auto* const Replacement = Cast<ACPPTurretsMaster>(M_TurretChildActorComponent->GetChildActor());
		if (not IsValid(Replacement))
		{
			return;
		}
		RTSNetFittings::PrepareCopy(*Replacement, *GetOwner());
		UpdateOwnerTurretArrays(nullptr, Replacement);
		RTSWeaponReplay::ReapplyMounts(*GetOwner());
	}
	if (NetVariant() != Variant)
	{
		return;
	}
	NoteStandingTurret();
	if (not M_PendingFittings.IsEmpty())
	{
		const TArray<uint8> Pending = MoveTemp(M_PendingFittings);
		RTSNetFittings::Apply(*GetOwner(), Pending, 0.f);
	}
}

/** @brief Keep the copy independent of the command card and its cooldown. */
struct FRTSNetTurretSwap
{
	static int32 Read(const AActor& Actor, const uint8, const TArrayView<uint8> Out)
	{
		const auto* const Swap = Actor.FindComponentByClass<UTurretSwapComp>();
		if (not Swap)
		{
			return 0;
		}
		// A rejoin reads back what the host sent, even if this copy could not mount that turret.
		const uint8 Variant = FRTSNetRole::GetIsConnectedClient(Actor) ? Swap->M_ReceivedVariant : Swap->NetVariant();
		if (Variant == RTSNetFittings::Unknown || Out.IsEmpty() || not RTSNetFittings::CanShare(Actor))
		{
			return 0;
		}
		if (not FRTSNetRole::GetIsConnectedClient(Actor))
		{
			Swap->NoteStandingTurret();
		}
		Out[0] = Variant;
		return 1;
	}

	static void Apply(AActor& Actor, const TConstArrayView<uint8> Bytes, const float)
	{
		auto* const Swap = Actor.FindComponentByClass<UTurretSwapComp>();
		if (Swap && Bytes.Num() == 1 && Bytes[0] <= RTSNetFittings::Alternate && FRTSNetRole::GetIsConnectedClient(Actor))
		{
			Swap->NetCopy_ReplaceTurret(Bytes[0]);
		}
	}

	static int32 Show(AActor& Actor, const float Ratio, const float SecondsLeft)
	{
		const auto* const Swap = Actor.FindComponentByClass<UTurretSwapComp>();
		if (Swap && Swap->M_TurretChildActorComponent)
		{
			// The host shows the outgoing turret in this material until the new one stands.
			Swap->ApplyMaterialOverrideToTurret(Cast<ACPPTurretsMaster>(Swap->M_TurretChildActorComponent->GetChildActor()));
		}
		const int32 Activation = Swap ? Swap->ShowSwapBar(Ratio, SecondsLeft) : 0;
		return Activation > 0 ? Activation : INDEX_NONE;
	}
};

namespace RTSNetTurretSwap
{
	const bool Registered = []
	{
		FRTSNetLookFields::Register(ERTSNetLookField::TurretSwap, FRTSNetTurretSwap::Read, FRTSNetTurretSwap::Apply);
		URTSNetUnitBars::Register(ERTSNetUnitBar::TurretSwap, FRTSNetTurretSwap::Show);
		return true;
	}();
}

void UTurretSwapComp::RegisterTankTurret(ATankMaster& Tank, ACPPTurretsMaster& Turret) const
{
	if (not FRTSNetRole::GetIsConnectedClient(*this))
	{
		Tank.SetupTurret(&Turret);
		return;
	}
	// Only the ammo widget needs binding. SetupTurret also refreshes gameplay behaviours.
	Tank.Turrets.AddUnique(&Turret);
	Turret.OnSetupTurret(&Tank);
}
