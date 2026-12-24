#include "RTS_Survival/Units/Tanks/Net/RTSNetUnitValues.h"
#include "RTS_Survival/Resources/ResourceDropOff/ResourceDropOff.h"
#include "RTS_Survival/Units/Aircraft/AirBase/AircraftOwnerComp/AircraftOwnerComp.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicDeployAnimation/NomadicDeployAnimationComponent.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicBuildingDecor/NomadicBuildingDecorComponent.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicBuildingTurret/NomadicBuildingTurretComponent.h"
#include "RTS_Survival/Game/Net/State/RTSNetRuntimeActorKinds.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/RTSComponents/TimeProgressBarWidget.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/TrackedTankMaster.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicAttachments/NomadicAttachmentHelpers/FNomadicAttachmentHelpers.h"
#include "RTS_Survival/RTSComponents/ExperienceComponent/VeterancyCamo/FRTS_VeterancyCamo.h"
#include "RTS_Survival/GameUI/CrewRepairProgress/W_CrewRepairProgress.h"
#include "RTS_Survival/GameUI/MainGameUI.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "Components/WidgetComponent.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeSubsystem.h"

void ATrackedTankMaster::NetCopy_ApplyRank(const int32 Level, const EVeterancyIconSet Icons, const bool bPromoted)
{
	OnLevelUp_UpdateHealthbarRankIcon(Level, Icons);
	FRTS_VeterancyCamo::ApplyForLevel(this, Level);
	if (bPromoted)
	{
		HandleVoiceLineOnLevelUp();
		BP_OnUnitLevelUp();
	}
}

namespace TrackedTankModeByte
{
	constexpr uint8 DigInPhaseMask = 0x3;
	constexpr int32 DeployedPartsShift = 2;
	constexpr uint8 DeployedPartsMask = (1 << DeployedPartChannels::Count) - 1;
	// The wire format of the Mode field: this bit announces a second byte.
	constexpr uint8 HasSecondByte = 0x80;
}

int32 ATrackedTankMaster::NetCopy_ReadMode(const TArrayView<uint8> Out) const
{
	using namespace TrackedTankModeByte;
	if (Out.IsEmpty())
	{
		return 0;
	}
	Out[0] = static_cast<uint8>((M_NetDigInPhase & DigInPhaseMask) | (M_DeployedParts << DeployedPartsShift));
	if (M_LostPlates == 0 || Out.Num() < 2)
	{
		return 1;
	}
	Out[0] |= HasSecondByte;
	Out[1] = M_LostPlates;
	return 2;
}

void ATrackedTankMaster::NetCopy_ApplyMode(const TConstArrayView<uint8> Bytes)
{
	using namespace TrackedTankModeByte;
	if (Bytes.IsEmpty())
	{
		return;
	}
	const uint8 Mode = Bytes[0];
	const uint8 LostPlates = (Mode & HasSecondByte) != 0 && Bytes.Num() > 1 ? Bytes[1] : 0;
	// Before the dig-in phase: plates that are gone must not be seen swinging out.
	SetPartsAndPlates((Mode >> DeployedPartsShift) & DeployedPartsMask, LostPlates);
	NetCopy_ApplyDigIn(Mode & DigInPhaseMask);
}

void ATrackedTankMaster::NetCopy_ApplyDigIn(const uint8 Phase)
{
	constexpr uint8 Complete = 2;
	if (M_NetDigInPhase == Phase)
	{
		return;
	}
	SetDigInPhase(Phase);
	if (Phase == Complete)
	{
		PlayDigInCompletedLine();
	}
}

bool ANomadicVehicle::GetIsValidConversionProgressBar() const
{
	if (IsValid(M_ConversionProgressBar))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_ConversionProgressBar",
		"GetIsValidConversionProgressBar", this);
	return false;
}

int32 ANomadicVehicle::NetCopy_ReadNomadMode(const TArrayView<uint8> Out) const
{
	if (Out.IsEmpty())
	{
		return 0;
	}
	Out[0] = uint8(M_NomadStatus);
	const bool bTimed = M_NomadStatus == ENomadStatus::CreatingTruck
		|| M_NomadStatus == ENomadStatus::CreatingBuildingTruckAnim
		|| M_NomadStatus == ENomadStatus::CreatingBuildingMeshAnim;
	if (not bTimed || Out.Num() < 2 || not GetIsValidConversionProgressBar())
	{
		return 1;
	}
	constexpr uint8 Timed = 0x80;
	Out[0] |= Timed;
	Out[1] = uint8(FMath::Clamp(FMath::FloorToInt(M_ConversionProgressBar->GetTimeElapsed()), 0, int32(MAX_uint8)));
	return 2;
}

void ANomadicVehicle::NetCopy_ShowConversion(const float Elapsed)
{
	const bool bPacking = M_NomadStatus == ENomadStatus::CreatingTruck;
	const bool bDeploying = M_NomadStatus == ENomadStatus::CreatingBuildingMeshAnim;
	const bool bBuilding = bPacking || bDeploying || M_NomadStatus == ENomadStatus::Building;
	if (auto* const Chassis = GetTankMesh())
	{
		Chassis->SetVisibility(not bBuilding);
	}
	auto* const Building = GetBuildingMeshComponent();
	if (not IsValid(Building))
	{
		return;
	}
	if (bBuilding)
	{
		Building->SetStaticMesh(M_BuildingMesh);
	}
	Building->SetVisibility(bBuilding);
	if (not GetIsValidDeployAnimationComponent())
	{
		return;
	}
	if (not bPacking && not bDeploying)
	{
		M_DeployAnimationComponent->StopAndHide();
		return;
	}
	const float Duration = bPacking ? M_ConvertToVehicleTime : M_MeshAnimationTime;
	const float Time = bPacking ? Elapsed : Elapsed - M_ConstructionMontageTime;
	const float Progress = FMath::Clamp(Time / FMath::Max(Duration, KINDA_SMALL_NUMBER), 0.f, 1.f);
	Building->SetVisibility(not M_DeployAnimationComponent->GetHasDeployAnimation());
	M_DeployAnimationComponent->PlayFromProgress(bPacking ? 1.f - Progress : Progress,
		not bPacking, Duration, FOnNomadicDeployAnimationFinished());
}

bool ANomadicVehicle::NetCopy_GetIsBuildingAttachment(const AActor& Actor) const
{
	return M_SpawnedAttachments.Contains(&Actor);
}

void ANomadicVehicle::NetCopy_ShowBuildingParts()
{
	const bool bExpanded = M_NomadStatus == ENomadStatus::Building;
	TInlineComponentArray<UNomadicBuildingDecorComponent*> Decorations(this);
	for (const auto* const Decoration : Decorations)
	{
		Decoration->NetCopy_ShowExpanded(bExpanded);
	}
	TInlineComponentArray<UNomadicBuildingTurretComponent*> Guns(this);
	for (auto* const Gun : Guns)
	{
		Gun->NetCopy_ShowExpanded(bExpanded);
	}
	DestroyAllBuildingAttachments();
	if (not bExpanded || not IsValid(GetBuildingMeshComponent()))
	{
		return;
	}
	CreateChildActorAttachments();
	const auto Spawned = M_SpawnedAttachments;
	for (AActor* const Attachment : Spawned)
	{
		// The host sends its own copy of these, a standalone turret for example.
		if (IsValid(Attachment)
			&& FRTSNetRuntimeActorKinds::ClassifySpawned(*Attachment) != ERTSNetRuntimeActorKind::None)
		{
			M_SpawnedAttachments.Remove(Attachment);
			Attachment->Destroy();
		}
	}
	CreateUnloadStation();
	CreateNiagaraAttachments();
	CreateSoundAttachments();
}

void ANomadicVehicle::NetCopy_ShowBuildingForm()
{
	const bool bOpen = M_NomadStatus == ENomadStatus::Building;
	const bool bBuilding = bOpen || M_NomadStatus == ENomadStatus::CreatingBuildingMeshAnim
		|| M_NomadStatus == ENomadStatus::CreatingTruck;
	if (IsValid(M_AircraftOwnerComp) && IsValid(BuildingMeshComponent))
	{
		const bool bRoofIsInDeployMesh = IsValid(M_DeployAnimationComponent)
			&& M_DeployAnimationComponent->GetHasDeployAnimation();
		M_AircraftOwnerComp->NetCopy_ShowRoof(bOpen, M_NomadStatus == ENomadStatus::CreatingTruck, BuildingMeshComponent,
			bRoofIsInDeployMesh ? nullptr : ToRawPtr(M_ConstructionAnimationMaterial));
	}
	if (bBuilding != bM_NetBuildingForm)
	{
		bM_NetBuildingForm = bBuilding;
		MoveTruckUIWithLocalOffsets(bBuilding);
		// Swaps the two sets of ring materials, so it may run only once per change.
		AdjustSelectionDecalToConversion(bBuilding);
	}
	if (bOpen != bM_NetCargoOpen)
	{
		bM_NetCargoOpen = bOpen;
		SetCargoEnabled(bOpen);
		// Otherwise the copy's drop-off stays closed for good, and its full storage is never shown to the guest.
		SetResourceDropOffActive(bOpen);
		if (bOpen && IsValid(M_ResourceDropOff))
		{
			M_ResourceDropOff->NetCopy_RefreshPiles();
		}
		if (bOpen && IsValid(M_TrainerComponent))
		{
			M_TrainerComponent->NetCopy_SyncTrainingBar();
		}
	}
}

void ANomadicVehicle::NetCopy_ShowTrainingEnded(const FTrainingOption& Option, const bool bFinished)
{
	if (UseTrainingPreview())
	{
		// Before the Blueprint, as its event may start the next preview.
		M_TrainingPreviewHelper.OnTrainingCompleted(Option);
	}
	if (bFinished)
	{
		BPOnTrainingComplete(Option);
	}
	else
	{
		BPOnTrainingCancelled(Option);
	}
	FNomadicAttachmentHelpers::StopAttachmentsMontages(&M_SpawnedAttachments);
}

void ANomadicVehicle::NetCopy_ShowConversionButton()
{
	const auto* const Unit = GetRTSComponent();
	const int32 Player = IsValid(Unit) ? Unit->GetOwningPlayer() : INDEX_NONE;
	auto* const LocalController = FRTSPlayerStates::IsLocalPlayer(this, Player)
		? FRTSPlayerStates::GetControllerOfPlayer(this, Player) : nullptr;
	const auto* const Menu = IsValid(LocalController) ? LocalController->GetMainMenuUI() : nullptr;
	if (not IsValid(Menu))
	{
		return;
	}
	switch (M_NomadStatus)
	{
	case ENomadStatus::Truck:
	case ENomadStatus::Building:
		// Opens or closes the expansion slots as well.
		LocalController->TruckConverted(this, M_NomadStatus == ENomadStatus::Building);
		break;
	case ENomadStatus::CreatingTruck:
		Menu->RequestShowCancelVehicleConversion(this);
		break;
	default:
		Menu->RequestShowCancelBuilding(this);
		break;
	}
}

void ANomadicVehicle::NetCopy_ApplyNomadMode(const TConstArrayView<uint8> Data, const float LateSeconds)
{
	if (Data.IsEmpty() || not IsUnitAlive())
	{
		return;
	}
	const auto Status = ENomadStatus(Data[0] & 0x7f);
	const float Elapsed = Data.Num() == 2 ? Data[1] + LateSeconds : 0.f;
	if (Data.Num() == 2 && GetIsValidConversionProgressBar())
	{
		const float Total = Status == ENomadStatus::CreatingTruck ? M_ConvertToVehicleTime : GetTotalConstructionTime();
		M_ConversionProgressBar->SyncProgressBar(Total, Elapsed, false);
	}
	if (Status == M_NomadStatus)
	{
		return;
	}
#if RTS_WITH_MAP_TESTS
	if (auto* Audit = GetWorld()->GetSubsystem<URTSNetSmokeSubsystem>())
	{
		Audit->MirrorDeployment(*this, int32(M_NomadStatus), int32(Status));
	}
#endif
	const auto Previous = M_NomadStatus;
	M_NomadStatus = Status;
	NetCopy_ShowConversion(Elapsed);
	NetCopy_ShowBuildingParts();
	NetCopy_ShowBuildingForm();
	NetCopy_ShowConversionButton();
	if (Data.Num() == 1 && GetIsValidConversionProgressBar())
	{
		M_ConversionProgressBar->StopProgressBar();
	}
	switch (M_NomadStatus)
	{
	case ENomadStatus::CreatingBuildingTruckAnim:
		BeginBuildingTruckAnimationMontage();
		break;
	case ENomadStatus::CreatingBuildingMeshAnim:
		BPOnStartMeshAnimation();
		break;
	case ENomadStatus::Building:
		if (Previous == ENomadStatus::CreatingTruck)
		{
			// The player called the pack-up off. Nothing was built, so there is nothing to announce.
			BP_OnCancelledConvertingToVehicle();
			break;
		}
		BP_OnFinishedConvertingToBuilding();
		AnnounceConversion();
		break;
	case ENomadStatus::CreatingTruck:
		BP_OnStartedConvertingToVehicle();
		break;
	case ENomadStatus::Truck:
		if (Previous == ENomadStatus::CreatingBuildingRotating || Previous == ENomadStatus::CreatingBuildingTruckAnim)
		{
			// Called off before the building stood: the truck only stops its set-up movement.
			BPStopTruckAnimationMontage();
			break;
		}
		BP_OnFinishedConvertingToVehicle();
		break;
	default:
		break;
	}
}

int32 ATankMaster::NetCopy_ReadCrewTimer(const TArrayView<uint8> Out) const
{
	using namespace RTSNetUnitValues;
	constexpr int32 Length = 5;
	if (Out.Num() < Length)
	{
		return 0;
	}
	const bool bActive = M_CrewRepairState.Status == ECrewRepairStatus::Repairing;
	const float Remaining = bActive ? GetRemainingCrewRepairSeconds() : 0.f;
	const float Total = FMath::Max(M_CrewRepairState.ProgressBarTotalSeconds, Remaining);
	const bool bRunning = bActive && Total > 0.f;
	const int32 Rate = bRunning ? FMath::Clamp(FMath::RoundToInt(RateScale / Total), 1, int32(MAX_int16)) : 0;
	Out[0] = CrewTimer;
	Out[1] = bRunning && GetIsValidRTSComponent() ? uint8(RTSComponent->GetOwningPlayer()) : 0;
	Out[2] = bRunning ? uint8(FMath::RoundToInt((1.f - FMath::Clamp(Remaining / Total, 0.f, 1.f)) * MAX_uint8)) : 0;
	Out[3] = uint8(Rate);
	Out[4] = uint8(Rate >> 8);
	return Length;
}

void ATankMaster::NetCopy_ApplyCrewTimer(const TConstArrayView<uint8> Bytes, const float LateSeconds)
{
	using namespace RTSNetUnitValues;
	if (Bytes.Num() != 5 || Bytes[0] != CrewTimer)
	{
		return;
	}
	const int16 Rate = int16(Bytes[3] | (Bytes[4] << 8));
	if (Rate <= 0 || not IsUnitAlive() || not FRTSPlayerStates::IsLocalPlayer(this, Bytes[1]))
	{
		HideCrewRepairProgressBar();
		return;
	}
	if (not CreateCrewRepairProgressComponent())
	{
		return;
	}
	if (auto* const Widget = GetCrewRepairProgressWidget())
	{
		M_CrewRepairProgressComponent->SetVisibility(true);
		const float Total = RateScale / Rate;
		Widget->SyncRepairProgress((1.f - Progress(Bytes[2], Rate, LateSeconds)) * Total, Total);
	}
}
