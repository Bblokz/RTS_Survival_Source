// Copyright (C) Bas Blokzijl - All rights reserved.

// The part of ABuildingExpansion a networked match adds: what the host reads of an expansion for the clients,
// and how a client's host-driven copy shows it. Nothing here runs in a standalone game: the host part is called
// by the host's state pass only, the client part by the client's runtime actor table only.

#include "BuildingExpansion.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshSocket.h"
#include "RTS_Survival/Buildings/FieldTrench/RTSFieldTrench.h"
#include "RTS_Survival/Buildings/FieldTrench/Anchors/FieldTrenchAnchorComponent.h"
#include "RTS_Survival/Game/Net/Players/RTSControllerBinding.h"
#include "RTS_Survival/Game/Net/Events/RTSNetCues.h"
#include "RTS_Survival/Game/Net/Start/RTSMatchStart.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/GameUI/MainGameUI.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/Game/Net/RTSNetHostDrivenCopy.h"
#include "RTS_Survival/RTSComponents/ExperienceComponent/ExperienceComponent.h"
#include "RTS_Survival/RTSComponents/ExperienceComponent/RTSExperienceLevels.h"
#include "RTS_Survival/RTSComponents/ExperienceComponent/VeterancyCamo/FRTS_VeterancyCamo.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/TimeProgressBarWidget.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicDeployAnimation/NomadicDeployAnimationComponent.h"

namespace BuildingExpansionNetCopyPrivate
{
	// Command line of a client: a copy does not run the Blueprint events of construction start, finish and
	// pack-up. For telling apart, in a test, what the events show from what they may do beside showing.
	const TCHAR* const NoBlueprintEventsSwitch = TEXT("RTSNetCopyNoBlueprintEvents");
	// The host tells the progress in steps; the deploy animation of a copy may run this far past the last word
	// and is put back when it is further off than the second value.
	constexpr float DeployLeadProgress = 0.1f;
	constexpr float DeployMaxErrorProgress = 0.2f;

	bool GetRunsBlueprintEvents()
	{
		static const bool bRuns = not FParse::Param(FCommandLine::Get(), NoBlueprintEventsSwitch);
		return bRuns;
	}

	bool GetIsUnfinishedStatus(const EBuildingExpansionStatus Status)
	{
		return Status == EBuildingExpansionStatus::BXS_BeingBuild || Status == EBuildingExpansionStatus::BXS_BeingUnpacked
			|| Status == EBuildingExpansionStatus::BXS_BeingPackedUp;
	}
}

void ABuildingExpansion::NetCopy_ReadLook(FBxpNetCopyLook& OutLook) const
{
	OutLook.Status = M_StatusBuildingExpansion;
	OutLook.bIsFieldDefense = bM_IsFieldDefense;
	const URTSExperienceComp* const Experience = GetExperienceComponent();
	OutLook.VeterancyLevel = IsValid(Experience) ? Experience->GetCurrentLevel() : INDEX_NONE;
	const bool bCopy = FRTSNetHostDrivenCopy::GetIsCopy(*this);
	if (bCopy)
	{
		OutLook.VeterancyLevel = M_NetCopyShownLevel;
	}
	OutLook.Progress = 1.f;
	if (not BuildingExpansionNetCopyPrivate::GetIsUnfinishedStatus(M_StatusBuildingExpansion))
	{
		return;
	}
	const bool bIsPackUp = M_StatusBuildingExpansion == EBuildingExpansionStatus::BXS_BeingPackedUp;
	const auto* const Bar = M_ProgressBarWidget.Get();
	OutLook.bIsWaiting = not bIsPackUp && IsValid(Bar) && Bar->GetIsHeld();
	if (IsValid(M_DeployAnimationComponent) && M_DeployAnimationComponent->GetHasDeployAnimation())
	{
		OutLook.Progress = FMath::Clamp(M_DeployAnimationComponent->GetProgress(), 0.f, 1.f);
		return;
	}
	const int32 NumCachedMaterials = M_CachedOriginalMaterials.Num();
	if (NumCachedMaterials <= 0)
	{
		// Nothing to reveal slot by slot: the copy shows the unfinished mesh until the status changes.
		OutLook.Progress = bIsPackUp ? 1.f : 0.f;
		return;
	}
	if (bCopy && GetIsValidBuildingMeshComponent())
	{
		// Copy materials are applied directly, without advancing the host construction cursor.
		int32 Revealed = 0;
		while (Revealed < NumCachedMaterials && Revealed < BuildingMeshComponent->GetNumMaterials()
			&& BuildingMeshComponent->GetMaterial(Revealed) == M_CachedOriginalMaterials[Revealed])
		{
			++Revealed;
		}
		OutLook.Progress = static_cast<float>(Revealed) / NumCachedMaterials;
		return;
	}
	// Construction reveals the slots below the index; a pack-up has covered the slots above it.
	const int32 NumSlotsShown = bIsPackUp ? M_MaterialIndex + 1 : M_MaterialIndex;
	OutLook.Progress = FMath::Clamp(static_cast<float>(NumSlotsShown) / static_cast<float>(NumCachedMaterials), 0.f, 1.f);
}

bool ABuildingExpansion::NetCopy_GetIsBuildingAttachment(const AActor& Actor) const
{
	return M_SpawnedAttachments.Contains(&Actor);
}

void ABuildingExpansion::NetCopy_ApplyLook(const FBxpNetCopyLook& Look)
{
	using namespace BuildingExpansionNetCopyPrivate;
	// Only a copy the host drives: an expansion of the game's own rules is never handed a look.
	if (not FRTSNetHostDrivenCopy::GetIsCopy(*this) || not GetIsValidBuildingMeshComponent())
	{
		return;
	}
	const bool bIsFirstLook = not bM_NetCopyHasShownStatus;
	const EBuildingExpansionStatus ShownBefore = M_NetCopyShownStatus;
	bM_NetCopyHasShownStatus = true;
	M_NetCopyShownStatus = Look.Status;
	// Straight into the members: the functions that set them also tell an owner and switch weapons.
	M_StatusBuildingExpansion = Look.Status;
	bM_IsFieldDefense = Look.bIsFieldDefense;
	const bool bStatusChanged = bIsFirstLook || ShownBefore != Look.Status;
	switch (Look.Status)
	{
	case EBuildingExpansionStatus::BXS_BeingBuild:
	case EBuildingExpansionStatus::BXS_BeingUnpacked:
		NetCopy_ShowUnfinished(Look, false);
		if (bStatusChanged && GetRunsBlueprintEvents())
		{
			// Packed while it was being built, and called back: the same event as on the host.
			if (not bIsFirstLook && ShownBefore == EBuildingExpansionStatus::BXS_BeingPackedUp)
			{
				BP_OnCancelledPackUpBxp();
				break;
			}
			BP_OnStartBxpConstruction();
		}
		break;
	case EBuildingExpansionStatus::BXS_BeingPackedUp:
		NetCopy_ShowUnfinished(Look, true);
		if (bStatusChanged && GetRunsBlueprintEvents())
		{
			BP_OnStartPackUpBxp();
		}
		break;
	case EBuildingExpansionStatus::BXS_Built:
		if (bStatusChanged)
		{
			NetCopy_ShowBuilt();
		}
		break;
	default:
		// Waiting for a place or packed: the copy is hidden by its state. Never built through an owner: the
		// copy stands as its class makes it, like an expansion placed in the map.
		break;
	}
	// Not from the level alone: "no rank yet" and "nothing shown yet" are the same number.
	const bool bPromoted = not bIsFirstLook && Look.VeterancyLevel > M_NetCopyShownLevel;
	NetCopy_ShowLevel(Look.VeterancyLevel);
	const auto* const Experience = bPromoted ? FindComponentByClass<URTSExperienceComp>() : nullptr;
	if (IsValid(Experience))
	{
		Experience->NetCopy_PlayPromotion();
		FRTSNetCues::ProofSome(this, TEXT("bxp_promotion"));
	}
}

void ABuildingExpansion::NetCopy_SetMeshWithItsMaterials(UStaticMesh* Mesh)
{
	if (not IsValid(Mesh))
	{
		return;
	}
	// As SetMeshToBuildingMesh and SetMeshToConstructionMesh, without the navigation footprint: paths are the host's.
	BuildingMeshComponent->SetStaticMesh(Mesh);
	const int32 NumMaterials = Mesh->GetStaticMaterials().Num();
	for (int32 Slot = 0; Slot < NumMaterials; ++Slot)
	{
		if (UMaterialInterface* const Material = Mesh->GetMaterial(Slot))
		{
			BuildingMeshComponent->SetMaterial(Slot, Material);
		}
	}
}

void ABuildingExpansion::NetCopy_ShowUnfinished(const FBxpNetCopyLook& Look, const bool bIsPackUp)
{
	using namespace BuildingExpansionNetCopyPrivate;
	const bool bUsesDeploy = IsValid(M_DeployAnimationComponent) && M_DeployAnimationComponent->GetHasDeployAnimation();
	const bool bStartsNow = not bM_NetCopyShowsUnfinished || bM_NetCopyShowsPackUp != bIsPackUp;
	if (bStartsNow && bIsPackUp)
	{
		// What stood on the built expansion goes, as at the start of the host's pack-up.
		M_VatLoopMeshes.Hide();
		CraneRig_HideAtRest();
		DestroyBuildingAttachments();
		// Trench ports, the second gun of a pit and the look of a converter leave with it.
		OnBxpPackingUp.Broadcast();
	}
	if (bUsesDeploy)
	{
		if (bStartsNow)
		{
			// The mesh under the animation gives the collision only: a field defense deploys onto its building
			// mesh, everything else onto the construction mesh.
			const bool bDeploysOntoBuildingMesh = Look.bIsFieldDefense && not bIsPackUp;
			NetCopy_SetMeshWithItsMaterials(bDeploysOntoBuildingMesh ? M_BuildingMesh : M_ConstructionMesh);
			BuildingMeshComponent->SetVisibility(false);
		}
		const float ShownProgress = M_DeployAnimationComponent->GetProgress();
		const bool bIsFarOff = FMath::Abs(ShownProgress - Look.Progress) > DeployMaxErrorProgress;
		if (bStartsNow || bIsFarOff || not M_DeployAnimationComponent->GetIsPlaying())
		{
			// The animation runs by itself between two words of the host; nothing is called when it ends.
			M_DeployAnimationComponent->PlayFromProgress(Look.Progress, not bIsPackUp, M_BuildingTime,
			                                             FOnNomadicDeployAnimationFinished());
		}
		if (not bIsPackUp)
		{
			// A construction that waits for its payment on the host stops here too.
			M_DeployAnimationComponent->SetProgressCap(FMath::Min(Look.Progress + (Look.bIsWaiting ? 0.f : DeployLeadProgress), 1.f));
			NetCopy_SyncBar(Look);
		}
		bM_NetCopyShowsUnfinished = true;
		bM_NetCopyShowsPackUp = bIsPackUp;
		return;
	}
	if (bStartsNow)
	{
		if (not bM_NetCopyShowsUnfinished)
		{
			NetCopy_SetMeshWithItsMaterials(M_ConstructionMesh);
			// The slots as they are when all of it stands; shown again slot by slot.
			CacheOriginalMaterials();
			CreateSmokeSystems(M_AmountSmokes);
			M_NetCopySlotsShown = INDEX_NONE;
		}
	}
	bM_NetCopyShowsUnfinished = true;
	bM_NetCopyShowsPackUp = bIsPackUp;
	NetCopy_ShowSlots(Look.Progress);
	if (not bIsPackUp)
	{
		NetCopy_SyncBar(Look);
	}
}

void ABuildingExpansion::NetCopy_SyncBar(const FBxpNetCopyLook& Look) const
{
	if (GetIsValidProgressBarWidget() && M_BuildingTime > 0.f)
	{
		M_ProgressBarWidget->SyncProgressBar(M_BuildingTime, Look.Progress * M_BuildingTime, Look.bIsWaiting);
	}
}

void ABuildingExpansion::NetCopy_ShowSlots(const float Progress)
{
	const int32 NumCachedMaterials = M_CachedOriginalMaterials.Num();
	const int32 NumSlotsShown = FMath::Clamp(FMath::RoundToInt32(Progress * NumCachedMaterials), 0, NumCachedMaterials);
	if (M_NetCopySlotsShown != INDEX_NONE && M_NetCopySlotsShown != NumSlotsShown)
	{
		// Same spread of smoke puffs as the host gives each slot it reveals or covers.
		constexpr int32 FewerSmokes = -1;
		constexpr int32 MoreSmokes = 2;
		CreateSmokeSystems(M_AmountSmokes + FMath::RandRange(FewerSmokes, MoreSmokes));
	}
	M_NetCopySlotsShown = NumSlotsShown;
	const bool bHasConstructionMaterial = IsValid(M_ConstructionAnimationMaterial);
	for (int32 Slot = 0; Slot < NumCachedMaterials; ++Slot)
	{
		UMaterialInterface* const SlotMaterial = Slot < NumSlotsShown || not bHasConstructionMaterial
			                                         ? M_CachedOriginalMaterials[Slot]
			                                         : M_ConstructionAnimationMaterial;
		if (BuildingMeshComponent->GetMaterial(Slot) != SlotMaterial)
		{
			BuildingMeshComponent->SetMaterial(Slot, SlotMaterial);
		}
	}
}

void ABuildingExpansion::NetCopy_ShowBuilt()
{
	using namespace BuildingExpansionNetCopyPrivate;
	const bool bWasPackingUp = bM_NetCopyShowsUnfinished && bM_NetCopyShowsPackUp;
	if (bM_NetCopyShowsUnfinished)
	{
		if (IsValid(M_DeployAnimationComponent) && M_DeployAnimationComponent->GetHasDeployAnimation())
		{
			M_DeployAnimationComponent->StopAndHide();
		}
		BuildingMeshComponent->SetVisibility(true);
		ResetCachedMaterials();
		bM_NetCopyShowsUnfinished = false;
		bM_NetCopyShowsPackUp = false;
	}
	if (GetIsValidProgressBarWidget())
	{
		M_ProgressBarWidget->StopProgressBar();
	}
	// The look of OnFinishedExpansionConstruction and none of its rules: no storage, discount, cooldown or
	// reload bonus, no behaviours, no weapons switched on.
	NetCopy_SetMeshWithItsMaterials(M_BuildingMesh);
	for (int32 Slot = 0; Slot < M_AuthoredBuildingMaterials.Num() && Slot < BuildingMeshComponent->GetNumMaterials(); ++Slot)
	{
		if (UMaterialInterface* const AuthoredMaterial = M_AuthoredBuildingMaterials[Slot])
		{
			BuildingMeshComponent->SetMaterial(Slot, AuthoredMaterial);
		}
	}
	if (M_SpawnedAttachments.IsEmpty())
	{
		SpawnBuildingAttachments();
	}
	M_VatLoopMeshes.ShowAndRestart(GetWorld());
	CraneRig_ShowAtRest();
	// The build menu of a supply crane; its queue and its prices stay the host's.
	InitFieldDefenseTrainer();
	// Trench ports, the second gun of a pit, hit shapes and the look of a converter follow this. Each listener
	// leaves its rules to the host.
	OnBxpConstructed.Broadcast();
	if (FindComponentByClass<UFieldTrenchAnchorComponent>())
	{
		ARTSFieldTrench::NetCopy_ClaimPortsOfAll(GetWorld());
	}
	if (GetRunsBlueprintEvents())
	{
		// A called-back pack-up brings back what its start hid; nothing was built, so not the event of that.
		if (bWasPackingUp)
		{
			FRTSNetCues::ProofSome(this, TEXT("packup_called_back"));
			BP_OnCancelledPackUpBxp();
		}
		else
		{
			BP_OnFinishedExpansionConstruction();
		}
	}
	// A veteran expansion that was unpacked again: the construction look put the plain materials back.
	if (M_NetCopyShownLevel != INDEX_NONE)
	{
		FRTS_VeterancyCamo::ApplyForLevel(this, M_NetCopyShownLevel);
	}
}

void ABuildingExpansion::NetCopy_ShowLevel(const int32 Level)
{
	if (Level == INDEX_NONE || Level == M_NetCopyShownLevel)
	{
		return;
	}
	M_NetCopyShownLevel = Level;
	// The rank icon and the camo only: a promotion's behaviours are the host's.
	if (GetIsValidHealthComponent())
	{
		const EVeterancyIconSet Icons = URTSExperienceComp::ResolveVeterancyIconSet(
			EAllUnitType::UNType_BuildingExpansion, static_cast<uint8>(GetBuildingExpansionType()));
		HealthComponent->UpdateRankIcon(Level, Icons);
	}
	FRTS_VeterancyCamo::ApplyForLevel(this, Level);
}

namespace BuildingExpansionNetCopyPrivate
{
	constexpr int32 SlotBytes = 2;
	constexpr int32 AddressBytes = sizeof(uint64);

	/** @brief Another base truck than the seat's HQ is named by its address, low byte first. @return False without one. */
	bool WriteBase(TArray<uint8>& Extra, const ANomadicVehicle& Base)
	{
		const auto* const Start = FRTSMatchStart::Find(Base.GetWorld());
		const auto* const Stream = Start ? Start->Channel.Get() : nullptr;
		const FRTSNetAddress Address = IsValid(Stream) ? Stream->OrderAddress(Base) : FRTSNetAddress();
		if (Address.Id == 0)
		{
			return false;
		}
		constexpr int32 BitsPerByte = 8;
		for (int32 Index = 0; Index < AddressBytes; ++Index)
		{
			Extra.Add(static_cast<uint8>(Address.Key() >> (Index * BitsPerByte)));
		}
		return true;
	}

	ANomadicVehicle* ReadBase(const AActor& Expansion, const TArray<uint8>& Extra, const uint8 Player)
	{
		if (Extra.Num() == SlotBytes)
		{
			return FRTSControllerBinding::Headquarters(&Expansion, Player);
		}
		constexpr int32 BitsPerByte = 8;
		uint64 Key = 0;
		for (int32 Index = 0; Index < AddressBytes; ++Index)
		{
			Key |= uint64(Extra[SlotBytes + Index]) << (Index * BitsPerByte);
		}
		constexpr uint64 KindMask = 3;
		constexpr int32 KindBits = 2;
		const FRTSNetAddress Address{Key >> KindBits, static_cast<ERTSNetAddressKind>(Key & KindMask)};
		const auto* const Start = FRTSMatchStart::Find(Expansion.GetWorld());
		const auto* const Stream = Start ? Start->Channel.Get() : nullptr;
		return IsValid(Stream) && Address.IsWellFormed() ? Cast<ANomadicVehicle>(Stream->OrderActor(Address)) : nullptr;
	}

	// Zero in the second byte denotes a free or origin placement.
	void WriteHQSlot(TArray<uint8>& Extra, const int32 Index, const int32 Socket)
	{
		if (Index < 0 || Index > MAX_uint8 || Socket < INDEX_NONE || Socket >= MAX_uint8)
		{
			return;
		}
		Extra.Add(static_cast<uint8>(Index));
		Extra.Add(static_cast<uint8>(Socket + 1));
	}

	void RefreshHQItem(ANomadicVehicle& Base, const int32 Index, const FBuildingExpansionItem Item)
	{
		const int32 Owner = FRTSPlayers::GetOwningPlayerOfActor(&Base);
		if (not FRTSPlayerStates::IsLocalPlayer(&Base, Owner))
		{
			return;
		}
		auto* const Controller = FRTSPlayerStates::GetControllerOfPlayer(&Base, Owner);
		auto* const UI = IsValid(Controller) ? Controller->GetMainMenuUI() : nullptr;
		if (not IsValid(UI))
		{
			return;
		}
		UI->RequestUpdateSpecificBuildingExpansionItem(&Base, Item.ExpansionType, Item.ExpansionStatus,
			Item.BxpConstructionRules, Index);
	}
}

void ABuildingExpansion::NetCopy_ReadHQSlot(TArray<uint8>& OutExtra) const
{
	const auto* const Base = Cast<ANomadicVehicle>(GetBuildingExpansionOwner().GetObject());
	if (not IsValid(Base) || not FRTSPlayers::HasMatchRoles())
	{
		return;
	}
	const int32 Player = FRTSPlayers::GetOwningPlayerOfActor(this);
	if (not FRTSPlayers::IsHumanPlayer(Player) || FRTSPlayers::GetOwningPlayerOfActor(Base) != Player)
	{
		return;
	}
	const auto& Slots = Base->GetBuildingExpansions();
	const int32 Index = Slots.IndexOfByPredicate([this](const FBuildingExpansionItem& Item)
	{
		return Item.Expansion == this;
	});
	if (not Slots.IsValidIndex(Index))
	{
		return;
	}
	const FName Name = Slots[Index].BxpConstructionRules.SocketName;
	const auto* const Mesh = Base->GetBuildingStaticMesh();
	const int32 Socket = Name.IsNone() || not IsValid(Mesh) ? INDEX_NONE :
		Mesh->Sockets.IndexOfByPredicate([Name](const UStaticMeshSocket* Entry)
		{
			return IsValid(Entry) && Entry->SocketName == Name;
		});
	BuildingExpansionNetCopyPrivate::WriteHQSlot(OutExtra, Index, Socket);
	if (OutExtra.IsEmpty() || FRTSControllerBinding::Headquarters(this, static_cast<uint8>(Player)) == Base)
	{
		return;
	}
	if (not BuildingExpansionNetCopyPrivate::WriteBase(OutExtra, *Base))
	{
		// Two bytes alone would put it on the HQ.
		OutExtra.Reset();
	}
}

bool ABuildingExpansion::NetCopy_ApplyHQSlot(const TArray<uint8>& Extra)
{
	if (not FRTSNetHostDrivenCopy::GetIsCopy(*this) || not FRTSPlayers::HasMatchRoles())
	{
		return true;
	}
	if (Extra.IsEmpty())
	{
		if (GetBuildingExpansionOwner().GetObject())
		{
			NetCopy_ClearHQSlot();
		}
		return true;
	}
	using namespace BuildingExpansionNetCopyPrivate;
	const int32 Player = FRTSPlayers::GetOwningPlayerOfActor(this);
	if ((Extra.Num() != SlotBytes && Extra.Num() != SlotBytes + AddressBytes) || not FRTSPlayers::IsHumanPlayer(Player))
	{
		return false;
	}
	auto* const Base = ReadBase(*this, Extra, static_cast<uint8>(Player));
	auto* const Item = IsValid(Base) ? Base->GetBuildingExpansionItemAtIndex(Extra[0]) : nullptr;
	if (not Item || FRTSPlayers::GetOwningPlayerOfActor(Base) != Player)
	{
		return false;
	}
	const int32 Socket = int32(Extra[1]) - 1;
	const auto* const Mesh = Base->GetBuildingStaticMesh();
	if (Socket != INDEX_NONE && (not IsValid(Mesh) || not Mesh->Sockets.IsValidIndex(Socket)
		|| not IsValid(Mesh->Sockets[Socket])))
	{
		return false;
	}
	const auto Options = Base->GetUnlockedBuildingExpansionTypes();
	const auto* const Option = Options.FindByPredicate([this](const FBxpOptionData& Choice)
	{
		return Choice.ExpansionType == GetBuildingExpansionType();
	});
	if (not Option)
	{
		return false;
	}
	// Project the host's relationship without invoking construction, payment or converter callbacks.
	const bool bChanged = Item->Expansion != this || Item->ExpansionStatus != GetBuildingExpansionStatus();
	M_Owner = Base;
	Item->Expansion = this;
	Item->ExpansionType = Option->ExpansionType;
	Item->ExpansionStatus = GetBuildingExpansionStatus();
	Item->BxpConstructionRules = Option->BxpConstructionRules;
	Item->BxpConstructionRules.SocketName = Socket == INDEX_NONE ? NAME_None : Mesh->Sockets[Socket]->SocketName;
	if (bChanged)
	{
		BuildingExpansionNetCopyPrivate::RefreshHQItem(*Base, Extra[0], *Item);
	}
	return true;
}

void ABuildingExpansion::NetCopy_ClearHQSlot()
{
	auto* const Base = Cast<ANomadicVehicle>(GetBuildingExpansionOwner().GetObject());
	M_Owner = nullptr;
	if (not IsValid(Base))
	{
		return;
	}
	auto& Items = Base->GetBuildingExpansions();
	const int32 Index = Items.IndexOfByPredicate([this](const FBuildingExpansionItem& Item)
	{
		return Item.Expansion == this;
	});
	if (not Items.IsValidIndex(Index))
	{
		return;
	}
	Items[Index] = FBuildingExpansionItem();
	BuildingExpansionNetCopyPrivate::RefreshHQItem(*Base, Index, Items[Index]);
}

void ABuildingExpansion::NetCopy_PrepareRemoval()
{
	if (not FRTSNetHostDrivenCopy::GetIsCopy(*this))
	{
		return;
	}
	DestroyBuildingAttachments();
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "RTS_Survival/Game/Net/State/RTSNetRuntimeActorRecords.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSCoopHQSlotTest, "RTS.Coop.Berlin.HQExpansionSlot",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSCoopHQSlotTest::RunTest(const FString&)
{
	using namespace BuildingExpansionNetCopyPrivate;
	constexpr int32 FirstSlot = 0;
	constexpr int32 FirstSocket = 0;
	for (uint8 Owner = FRTSMatchSlots::Host; Owner <= FRTSMatchSlots::Guest; ++Owner)
	{
		FRTSNetRuntimeActorState State;
		State.OwningPlayer = Owner;
		State.Status = uint8(EBuildingExpansionStatus::BXS_Built);
		WriteHQSlot(State.Extra, FirstSlot, FirstSocket);
		TArray<uint8> Bytes;
		FRTSNetRuntimeActorWire::AppendState(Bytes, State);
		FRTSNetRuntimeActorState Copy;
		int32 Offset = 0;
		TestTrue(TEXT("Seat and first socket survive the runtime channel"),
			FRTSNetRuntimeActorWire::TryReadState(Bytes.GetData(), Bytes.Num(), Offset, Copy)
			&& Offset == Bytes.Num() && Copy == State && Copy.Extra.Num() == 2
			&& Copy.Extra[0] == FirstSlot && Copy.Extra[1] == FirstSocket + 1);
	}
	TArray<uint8> Extra;
	WriteHQSlot(Extra, INDEX_NONE, FirstSocket);
	WriteHQSlot(Extra, FirstSlot, MAX_uint8);
	TestTrue(TEXT("Invalid slot and overflowing socket cannot alias a free placement"), Extra.IsEmpty());
	WriteHQSlot(Extra, FirstSlot, INDEX_NONE);
	TestTrue(TEXT("Free placement keeps its slot"), Extra.Num() == 2 && Extra[0] == FirstSlot && Extra[1] == 0);
	return true;
}
#endif
