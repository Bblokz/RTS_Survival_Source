// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSSellRules.h"

#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Components/PrimitiveComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/Pawn.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/Buildings/FieldTrench/Modifications/RTSTrenchModification.h"
#include "RTS_Survival/Buildings/FieldTrench/RTSFieldTrench.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/GameUI/Pooled_AnimatedVerticalText/RTSVerticalAnimatedText/RTSVerticalAnimatedText.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainerComponent.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Player/SellMode/RTSSellTeardownFx.h"
#include "RTS_Survival/Resources/ResourceDropOff/ResourceDropOff.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/UnitData/BuildingExpansionData.h"
#include "RTS_Survival/UnitData/NomadicVehicleData.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTSBlueprintFunctionLibrary.h"
#include "RTS_Survival/Utils/RTSRichTextConverters/FRTSRichTextConverter.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace RTSSellRulesPrivate
{
	// Turret -> gun pit -> nothing more: two parent steps cover every structure part seen so far.
	constexpr int32 MaxParentSteps = 4;

	// The dust of a nomadic building's deploy: the sale reads as the structure being taken down.
	const TCHAR* const SaleDustPath = TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/NomadicDeploy/FX/"
		"NS_Deploy_HeavyDust.NS_Deploy_HeavyDust");
	// The dust system is authored for a building about this wide (cm); smaller structures get a smaller cloud.
	constexpr float SaleDustReferenceExtent = 900.f;
	constexpr float SaleDustMinScale = 0.45f;
	constexpr float SaleDustMaxScale = 1.6f;

	// The "+ 112 Radixite" pop-up over a sold structure; the drop off's income text uses the same motion.
	constexpr float RefundTextRiseCm = 150.f;
	constexpr float RefundTextVisibleSeconds = 3.5f;
	constexpr float RefundTextFadeSeconds = 1.5f;
	constexpr float RefundTextHeightAboveBoundsCm = 100.f;

	/** Capacity and stock a sale takes out of the player's storage, per resource. */
	struct FSellStorageChange
	{
		TMap<ERTSResourceType, int32> CapacityRemoved;
		TMap<ERTSResourceType, int32> HeldLost;
	};

	TMap<ERTSResourceType, int32> ScaleCost(const TMap<ERTSResourceType, int32>& Cost)
	{
		TMap<ERTSResourceType, int32> Scaled;
		for (const TPair<ERTSResourceType, int32>& Pair : Cost)
		{
			// Rounded down: a sale never pays back more than the share.
			const int32 Amount = FMath::FloorToInt32(static_cast<float>(Pair.Value) * RTSSellRules::RefundFraction);
			if (Amount > 0)
			{
				Scaled.Add(Pair.Key, Amount);
			}
		}
		return Scaled;
	}

	void AddCost(TMap<ERTSResourceType, int32>& InOutTotal, const TMap<ERTSResourceType, int32>& Cost)
	{
		for (const TPair<ERTSResourceType, int32>& Pair : Cost)
		{
			InOutTotal.FindOrAdd(Pair.Key) += Pair.Value;
		}
	}

	/** @brief A whole drop off leaves (its owner is sold): all its capacity and all it holds. */
	void AddDropOffRemoval(const UResourceDropOff& DropOff, FSellStorageChange& InOutChange)
	{
		if (not DropOff.GetIsOwnedByHumanPlayer())
		{
			return;
		}
		for (const TPair<ERTSResourceType, FHarvesterCargoSlot>& Slot : DropOff.GetResourceDropOffCapacity())
		{
			InOutChange.CapacityRemoved.FindOrAdd(Slot.Key) += Slot.Value.MaxCapacity;
			if (Slot.Value.CurrentAmount > 0)
			{
				InOutChange.HeldLost.FindOrAdd(Slot.Key) += Slot.Value.CurrentAmount;
			}
		}
	}

	/** @brief An expansion leaves a drop off that stays: mirrors UResourceDropOff::RemoveExpansionStorage. */
	void AddExpansionStorageRemoval(const ABuildingExpansion& Expansion, FSellStorageChange& InOutChange)
	{
		const UResourceDropOff* DropOff = Expansion.GetExtraStorageDropOff();
		if (not IsValid(DropOff) || not DropOff->GetIsOwnedByHumanPlayer())
		{
			return;
		}
		const TMap<ERTSResourceType, FHarvesterCargoSlot> Slots = DropOff->GetResourceDropOffCapacity();
		for (const TPair<ERTSResourceType, int32>& Extra : Expansion.GetExtraResourceStorage())
		{
			const FHarvesterCargoSlot* Slot = Slots.Find(Extra.Key);
			if (not Slot)
			{
				continue;
			}
			const int32 CapacityRemoved = FMath::Min(Extra.Value, Slot->MaxCapacity);
			const int32 Lost = FMath::Max(0, Slot->CurrentAmount - (Slot->MaxCapacity - CapacityRemoved));
			InOutChange.CapacityRemoved.FindOrAdd(Extra.Key) += CapacityRemoved;
			if (Lost > 0)
			{
				InOutChange.HeldLost.FindOrAdd(Extra.Key) += Lost;
			}
		}
	}

	/** @brief Fills RefundLostToFullStorage: what of the refunds will not fit once the sold storage is gone. */
	void ComputeStorageOverflow(const UObject* WorldContext, const FSellStorageChange& Change, FRTSSellQuote& InOutQuote)
	{
		InOutQuote.StoredResourcesLost = Change.HeldLost;
		const UPlayerResourceManager* ResourceManager = FRTS_Statics::GetPlayerResourceManager(WorldContext);
		if (not IsValid(ResourceManager))
		{
			return;
		}
		TMap<ERTSResourceType, int32> Incoming = InOutQuote.Refund;
		AddCost(Incoming, InOutQuote.TrainingRefund);
		for (const TPair<ERTSResourceType, int32>& Pair : Incoming)
		{
			const int32 StorageAfter = ResourceManager->GetResourceStorage(Pair.Key) - Change.CapacityRemoved.FindRef(
				Pair.Key);
			const int32 AmountAfter = FMath::Max(0, ResourceManager->GetResourceAmount(Pair.Key) - Change.HeldLost.
			                                     FindRef(Pair.Key));
			const int32 FreeSpace = FMath::Max(0, StorageAfter - AmountAfter);
			const int32 Lost = FMath::Max(0, Pair.Value - FreeSpace);
			if (Lost > 0)
			{
				InOutQuote.RefundLostToFullStorage.Add(Pair.Key, Lost);
			}
		}
	}

	TMap<ERTSResourceType, int32> GetExpansionPrice(const ABuildingExpansion& Expansion)
	{
		// A field defense refunds what its queue item really cost; anything else its current price.
		if (Expansion.GetPaidFieldDefenseCost().Num() > 0)
		{
			return Expansion.GetPaidFieldDefenseCost();
		}
		bool bIsValidData = false;
		const FBxpData BxpData = FRTS_Statics::BP_GetPlayerBxpData(Expansion.GetBuildingExpansionType(), &Expansion,
		                                                            bIsValidData);
		return bIsValidData ? BxpData.Cost.ResourceCosts : TMap<ERTSResourceType, int32>();
	}

	bool GetIsHeadquarters(const ANomadicVehicle& Nomadic)
	{
		const URTSComponent* RTSComponent = Nomadic.GetRTSComponent();
		if (not IsValid(RTSComponent))
		{
			return false;
		}
		const ENomadicSubtype Subtype = RTSComponent->GetSubtypeAsNomadicSubtype();
		return Subtype == ENomadicSubtype::Nomadic_GerHq || Subtype == ENomadicSubtype::Nomadic_RusHq;
	}

	ERTSSellRefusal GetExpansionStatusRefusal(const EBuildingExpansionStatus Status)
	{
		switch (Status)
		{
		case EBuildingExpansionStatus::BXS_Built:
			return ERTSSellRefusal::None;
		case EBuildingExpansionStatus::BXS_BeingPackedUp:
		case EBuildingExpansionStatus::BXS_PackedUp:
		case EBuildingExpansionStatus::BXS_BeingUnpacked:
		case EBuildingExpansionStatus::BXS_LookingForUnpackingLocation:
			return ERTSSellRefusal::Converting;
		default:
			return ERTSSellRefusal::UnderConstruction;
		}
	}

	/**
	 * @brief A field defense placed in a level or spawned finished (a drop) never goes through owner construction and
	 * keeps its initial NotUnlocked / UnlockedButNotBuild status while standing, so those count as built here.
	 */
	ERTSSellRefusal GetFieldDefenseStatusRefusal(const EBuildingExpansionStatus Status)
	{
		switch (Status)
		{
		case EBuildingExpansionStatus::BXS_NotUnlocked:
		case EBuildingExpansionStatus::BXS_UnlockedButNotBuild:
			return ERTSSellRefusal::None;
		default:
			return GetExpansionStatusRefusal(Status);
		}
	}

	ERTSSellRefusal GetNomadicStatusRefusal(const ENomadStatus Status)
	{
		switch (Status)
		{
		case ENomadStatus::Building:
			return ERTSSellRefusal::None;
		case ENomadStatus::Truck:
			// A truck is a unit, not a structure: no outline, no refusal text.
			return ERTSSellRefusal::NotSellable;
		default:
			return ERTSSellRefusal::Converting;
		}
	}

	bool GetIsExpansionItemBusy(const FBuildingExpansionItem& Item)
	{
		switch (Item.ExpansionStatus)
		{
		case EBuildingExpansionStatus::BXS_LookingForPlacement:
		case EBuildingExpansionStatus::BXS_BeingBuild:
		case EBuildingExpansionStatus::BXS_BeingPackedUp:
		case EBuildingExpansionStatus::BXS_LookingForUnpackingLocation:
		case EBuildingExpansionStatus::BXS_BeingUnpacked:
			return true;
		default:
			return false;
		}
	}

	FRTSSellQuote QuoteOwnedExpansion(ABuildingExpansion& Expansion, const ANomadicVehicle* OwnerBuilding,
	                                  FRTSSellQuote Quote)
	{
		Quote.Kind = ERTSSellTargetKind::BuildingExpansion;
		if (not IsValid(OwnerBuilding))
		{
			// Owned by something that is no base building (a script or test owner): not for sale.
			Quote.Refusal = ERTSSellRefusal::NotSellable;
			return Quote;
		}
		if (GetIsHeadquarters(*OwnerBuilding))
		{
			Quote.Refusal = ERTSSellRefusal::HeadquartersExpansion;
			return Quote;
		}
		if (OwnerBuilding->GetNomadicStatus() != ENomadStatus::Building || OwnerBuilding->GetIsBeingSold())
		{
			Quote.Refusal = ERTSSellRefusal::Converting;
			return Quote;
		}
		Quote.Refusal = GetExpansionStatusRefusal(Expansion.GetStatus());
		return Quote;
	}

	FRTSSellQuote QuoteExpansion(ABuildingExpansion& Expansion, FRTSSellQuote Quote)
	{
		Quote.DisplayName = FText::FromString(Global_GetBxpDisplayString(Expansion.GetBuildingExpansionType()));
		const TScriptInterface<IBuildingExpansionOwner> Owner = Expansion.GetBuildingExpansionOwner();
		if (IsValid(Owner.GetObject()))
		{
			Quote = QuoteOwnedExpansion(Expansion, Cast<ANomadicVehicle>(Owner.GetObject()), Quote);
		}
		else
		{
			// Standing on its own: a field defense (pit, emplacement, bunker) from the HQ queue, a drop or the map.
			Quote.Kind = ERTSSellTargetKind::FieldDefense;
			Quote.Refusal = GetFieldDefenseStatusRefusal(Expansion.GetStatus());
		}
		if (not Quote.GetIsSellable())
		{
			return Quote;
		}
		Quote.Refund = ScaleCost(GetExpansionPrice(Expansion));
		if (UTrainerComponent* Trainer = Expansion.GetTrainerComponent())
		{
			// A supply crane's field defense queue is refunded like a building's training queue.
			Quote.TrainingRefund = Trainer->GetPaidProgressOfQueue();
		}
		FSellStorageChange StorageChange;
		AddExpansionStorageRemoval(Expansion, StorageChange);
		ComputeStorageOverflow(&Expansion, StorageChange, Quote);
		return Quote;
	}

	/** @return The building's price plus that of every standing expansion; false when an expansion is busy. */
	bool CollectBuildingPrice(ANomadicVehicle& Nomadic, TMap<ERTSResourceType, int32>& OutPrice,
	                          FSellStorageChange& InOutStorageChange, int32& OutExpansionCount)
	{
		const URTSComponent* RTSComponent = Nomadic.GetRTSComponent();
		bool bIsValidData = false;
		const FNomadicData NomadicData = FRTS_Statics::BP_GetNomadicDataOfPlayer(
			RTSPlayers::HumanPlayer, RTSComponent->GetSubtypeAsNomadicSubtype(), &Nomadic, bIsValidData);
		if (bIsValidData)
		{
			AddCost(OutPrice, NomadicData.Cost.ResourceCosts);
		}
		const UResourceDropOff* OwnDropOff = Nomadic.GetResourceDropOff();
		for (const FBuildingExpansionItem& Item : Nomadic.GetBuildingExpansions())
		{
			if (GetIsExpansionItemBusy(Item))
			{
				return false;
			}
			if (not IsValid(Item.Expansion) || Item.ExpansionStatus != EBuildingExpansionStatus::BXS_Built)
			{
				continue;
			}
			AddCost(OutPrice, GetExpansionPrice(*Item.Expansion));
			++OutExpansionCount;
			// Storage the expansion adds to the building's own drop off leaves with that drop off below.
			if (Item.Expansion->GetExtraStorageDropOff() != OwnDropOff)
			{
				AddExpansionStorageRemoval(*Item.Expansion, InOutStorageChange);
			}
		}
		return true;
	}

	FRTSSellQuote QuoteNomadic(ANomadicVehicle& Nomadic, FRTSSellQuote Quote)
	{
		Quote.Kind = ERTSSellTargetKind::NomadicBuilding;
		const URTSComponent* RTSComponent = Nomadic.GetRTSComponent();
		if (not IsValid(RTSComponent) || Nomadic.GetIsBeingSold())
		{
			Quote.Refusal = ERTSSellRefusal::NotSellable;
			return Quote;
		}
		Quote.DisplayName = FText::FromString(Global_GetNomadicDisplayName(RTSComponent->GetSubtypeAsNomadicSubtype()));
		Quote.Refusal = GetNomadicStatusRefusal(Nomadic.GetNomadicStatus());
		if (Quote.Refusal == ERTSSellRefusal::None && GetIsHeadquarters(Nomadic))
		{
			Quote.Refusal = ERTSSellRefusal::Headquarters;
		}
		if (Quote.Refusal != ERTSSellRefusal::None)
		{
			return Quote;
		}
		TMap<ERTSResourceType, int32> Price;
		FSellStorageChange StorageChange;
		if (not CollectBuildingPrice(Nomadic, Price, StorageChange, Quote.IncludedExpansionCount))
		{
			Quote.Refusal = ERTSSellRefusal::ExpansionBusy;
			return Quote;
		}
		Quote.Refund = ScaleCost(Price);
		if (UTrainerComponent* Trainer = Nomadic.GetTrainerComponent())
		{
			Quote.TrainingRefund = Trainer->GetPaidProgressOfQueue();
		}
		if (const UResourceDropOff* DropOff = Nomadic.GetResourceDropOff())
		{
			AddDropOffRemoval(*DropOff, StorageChange);
		}
		ComputeStorageOverflow(&Nomadic, StorageChange, Quote);
		return Quote;
	}

	/** @return The pieces a sale of the trench piece takes away, as their visible meshes. */
	TArray<UPrimitiveComponent*> GetTrenchSaleComponents(const ARTSFieldTrench& Trench, const FFieldTrenchPieceSale& Sale)
	{
		TArray<UPrimitiveComponent*> Components;
		for (const int32 PieceIndex : Sale.RemovedPieceIndices)
		{
			if (Trench.GetPieces().IsValidIndex(PieceIndex) && IsValid(Trench.GetPieces()[PieceIndex].Component))
			{
				Components.Add(Trench.GetPieces()[PieceIndex].Component);
			}
		}
		return Components;
	}

	FBox GetComponentsBounds(const TArray<UPrimitiveComponent*>& Components)
	{
		FBox Bounds(ForceInit);
		for (const UPrimitiveComponent* Component : Components)
		{
			Bounds += Component->Bounds.GetBox();
		}
		return Bounds;
	}

	/** @brief The trench positions on the pieces that go are sold with them: what was paid for them counts too. */
	void AddPaidTrenchPositions(
		const ARTSFieldTrench& Trench,
		const FFieldTrenchPieceSale& Sale,
		TMap<ERTSResourceType, int32>& InOutPaid)
	{
		for (const int32 RemovedIndex : Sale.RemovedPieceIndices)
		{
			const ARTSTrenchModification* Position = Trench.GetModificationOfPiece(RemovedIndex);
			if (not IsValid(Position))
			{
				continue;
			}
			for (const TPair<ERTSResourceType, int32>& Pair : Position->GetPaidCost())
			{
				InOutPaid.FindOrAdd(Pair.Key) += Pair.Value;
			}
		}
	}

	/**
	 * @brief A piece of a trench the player dug: sold at once while the trench is finished. Every piece that goes and
	 * was paid for when dug pays back the share of one piece's price; caps the trench put down itself refund nothing.
	 */
	FRTSSellQuote QuoteTrenchPiece(ARTSFieldTrench& Trench, UPrimitiveComponent* HitComponent, FRTSSellQuote Quote)
	{
		Quote.TargetComponent = HitComponent;
		if (not FRTSPlayers::IsHumanPlayer(Trench.GetOwningPlayer()))
		{
			return Quote;
		}
		Quote.DisplayName = NSLOCTEXT("RTSSell", "FieldTrenchPiece", "Field Trench");
		Quote.Kind = ERTSSellTargetKind::FieldTrenchPiece;
		if (Trench.GetHasUnbuiltPieces())
		{
			Quote.Refusal = ERTSSellRefusal::UnderConstruction;
			return Quote;
		}
		FFieldTrenchPieceSale Sale;
		if (not Trench.PlanPieceSale(Trench.FindPieceIndexOfComponent(HitComponent), Sale))
		{
			// The trench itself is under the cursor, but no piece of it (a component that is no piece).
			Quote.Kind = ERTSSellTargetKind::None;
			Quote.Refusal = ERTSSellRefusal::NotSellable;
			return Quote;
		}
		Quote.Refusal = ERTSSellRefusal::None;
		if (const ARTSTrenchModification* Position = Trench.GetModificationOfPiece(Sale.SoldPieceIndex))
		{
			Quote.DisplayName = NSLOCTEXT("RTSSell", "TrenchModification", "Trench Position");
			Quote.Refund = ScaleCost(Position->GetPaidCost());
			ComputeStorageOverflow(&Trench, FSellStorageChange(), Quote);
			return Quote;
		}
		Quote.TrenchPiecesRemoved = Sale.GetRemovedPieceCount();
		TMap<ERTSResourceType, int32> PaidForRemovedPieces;
		for (const TPair<ERTSResourceType, int32>& Pair : Trench.GetCostPerPiece())
		{
			PaidForRemovedPieces.Add(Pair.Key, Pair.Value * Sale.RefundedPieceCount);
		}
		AddPaidTrenchPositions(Trench, Sale, PaidForRemovedPieces);
		Quote.Refund = ScaleCost(PaidForRemovedPieces);
		ComputeStorageOverflow(&Trench, FSellStorageChange(), Quote);
		return Quote;
	}

	FBox GetEffectBounds(const AActor& Target)
	{
		constexpr bool bOnlyCollidingComponents = true;
		FVector Origin;
		FVector Extent;
		Target.GetActorBounds(bOnlyCollidingComponents, Origin, Extent);
		return FBox(Origin - Extent, Origin + Extent);
	}

	void SpawnSaleDust(UWorld* World, const FBox& Bounds)
	{
		UNiagaraSystem* const Dust = LoadObject<UNiagaraSystem>(nullptr, SaleDustPath);
		if (not IsValid(Dust) || not Bounds.IsValid)
		{
			return;
		}
		const float Extent = FVector2D(Bounds.GetExtent()).Size();
		const float Scale = FMath::Clamp(Extent / SaleDustReferenceExtent, SaleDustMinScale, SaleDustMaxScale);
		const FVector GroundCentre(Bounds.GetCenter().X, Bounds.GetCenter().Y, Bounds.Min.Z);
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, Dust, GroundCentre, FRotator::ZeroRotator,
		                                               FVector(Scale));
	}

	void ShowRefundText(const UObject* WorldContext, const FBox& Bounds, const TMap<ERTSResourceType, int32>& Granted)
	{
		FString Text;
		for (const TPair<ERTSResourceType, int32>& Pair : Granted)
		{
			if (Pair.Value <= 0)
			{
				continue;
			}
			const FString Line = "+ " + FString::FromInt(Pair.Value) + " " + Global_GetResourceTypeDisplayString(Pair.Key);
			Text += (Text.IsEmpty() ? "" : "\n") + FRTSRichTextConverter::MakeRTSRich(
				Line, FRTSRichTextConverter::ConvertResourceToRTSRichText(Pair.Key));
		}
		if (Text.IsEmpty() || not Bounds.IsValid)
		{
			return;
		}
		FRTSVerticalAnimTextSettings Settings;
		Settings.DeltaZ = RefundTextRiseCm;
		Settings.VisibleDuration = RefundTextVisibleSeconds;
		Settings.FadeOutDuration = RefundTextFadeSeconds;
		const FVector Location(Bounds.GetCenter().X, Bounds.GetCenter().Y, Bounds.Max.Z + RefundTextHeightAboveBoundsCm);
		constexpr bool bAutoWrap = false;
		constexpr float WrapAt = 0.f;
		URTSBlueprintFunctionLibrary::RTSSpawnVerticalAnimatedTextAtLocation(
			WorldContext, Text, Location, bAutoWrap, WrapAt, ETextJustify::Center, Settings);
	}

	bool TearDownTarget(AActor& Target, const ERTSSellTargetKind Kind)
	{
		if (Kind == ERTSSellTargetKind::NomadicBuilding)
		{
			ANomadicVehicle* const Nomadic = Cast<ANomadicVehicle>(&Target);
			return IsValid(Nomadic) && Nomadic->SellBuilding();
		}
		ABuildingExpansion* const Expansion = Cast<ABuildingExpansion>(&Target);
		if (UTrainerComponent* const Trainer = IsValid(Expansion) ? Expansion->GetTrainerComponent() : nullptr)
		{
			// Pays back the supply crane's queue and removes the pits it planned or was building.
			Trainer->CancelQueueForOwnerSale();
		}
		// An expansion's EndPlay takes back its storage and bonuses, leaves the unit manager and frees its slot.
		return Target.Destroy();
	}
}

AActor* RTSSellRules::ResolveSellTarget(AActor* HitActor)
{
	AActor* Current = HitActor;
	for (int32 Step = 0; Step < RTSSellRulesPrivate::MaxParentSteps && IsValid(Current); ++Step)
	{
		if (Current->IsA(ABuildingExpansion::StaticClass()) || Current->IsA(ANomadicVehicle::StaticClass()) ||
			Current->IsA(ARTSFieldTrench::StaticClass()))
		{
			return Current;
		}
		if (Current->IsA(APawn::StaticClass()) || Current->IsA(ACharacter::StaticClass()))
		{
			// A unit on its own is never a target; a crew attached to a pit or bunker points at that structure,
			// so sweeping across the crew does not drop the outline.
			Current = Current->GetAttachParentActor();
			continue;
		}
		AActor* const ParentActor = Current->GetParentActor();
		Current = IsValid(ParentActor) ? ParentActor : Current->GetAttachParentActor();
	}
	return nullptr;
}

FRTSSellQuote RTSSellRules::MakeQuote(AActor* Target)
{
	return MakeQuote(Target, nullptr);
}

FRTSSellQuote RTSSellRules::MakeQuote(AActor* Target, UPrimitiveComponent* HitComponent)
{
	using namespace RTSSellRulesPrivate;
	FRTSSellQuote Quote;
	Quote.Target = Target;
	// A trench has no RTS component to tell its owner; it keeps the player it was dug for itself.
	if (ARTSFieldTrench* const Trench = Cast<ARTSFieldTrench>(Target); IsValid(Trench) && not Trench->IsActorBeingDestroyed())
	{
		return QuoteTrenchPiece(*Trench, HitComponent, Quote);
	}
	if (not RTSFunctionLibrary::RTSIsValid(Target)
		|| not FRTSPlayers::IsHumanPlayer(FRTSPlayers::GetOwningPlayerOfActor(Target)))
	{
		return Quote;
	}
	if (ABuildingExpansion* const Expansion = Cast<ABuildingExpansion>(Target))
	{
		return QuoteExpansion(*Expansion, Quote);
	}
	if (ANomadicVehicle* const Nomadic = Cast<ANomadicVehicle>(Target))
	{
		return QuoteNomadic(*Nomadic, Quote);
	}
	return Quote;
}

bool RTSSellRules::ExecuteSale(AActor* Target, FRTSSellQuote& OutQuote)
{
	using namespace RTSSellRulesPrivate;
	OutQuote = MakeQuote(Target);
	if (not OutQuote.GetIsSellable())
	{
		return false;
	}
	UWorld* const World = Target->GetWorld();
	const FBox EffectBounds = GetEffectBounds(*Target);
	// While the structure still stands: the sink copies its meshes, the smoke ring rises around its footprint.
	TArray<AActor*> SoldActors;
	GatherActorsSoldWithTarget(*Target, SoldActors);
	RTSSellTeardownFx::Play(*Target, SoldActors);
	if (not TearDownTarget(*Target, OutQuote.Kind))
	{
		RTSFunctionLibrary::ReportError("A sellable structure could not be torn down; nothing was refunded."
			"\n Target: " + Target->GetName() + "\n At function RTSSellRules::ExecuteSale");
		return false;
	}
	// After the teardown: the sold storage is gone, so the refund cannot land in it. The training refund was paid
	// by the teardown (UTrainerComponent::CancelQueueForOwnerSale).
	if (UPlayerResourceManager* const ResourceManager = FRTS_Statics::GetPlayerResourceManager(World))
	{
		ResourceManager->RefundCosts(OutQuote.Refund);
	}
	SpawnSaleDust(World, EffectBounds);
	ShowRefundText(World, EffectBounds, GetGrantedResources(OutQuote));
	return true;
}

bool RTSSellRules::ExecuteSale(AActor* Target, UPrimitiveComponent* HitComponent, FRTSSellQuote& OutQuote)
{
	using namespace RTSSellRulesPrivate;
	ARTSFieldTrench* const Trench = Cast<ARTSFieldTrench>(Target);
	if (not IsValid(Trench))
	{
		return ExecuteSale(Target, OutQuote);
	}
	OutQuote = MakeQuote(Target, HitComponent);
	if (not OutQuote.GetIsSellable())
	{
		return false;
	}
	const int32 PieceIndex = Trench->FindPieceIndexOfComponent(HitComponent);
	FFieldTrenchPieceSale Sale;
	Trench->PlanPieceSale(PieceIndex, Sale);
	// While the pieces still stand. The sinking copy of a whole structure is not played: only part of the trench goes.
	const FBox EffectBounds = GetComponentsBounds(GetTrenchSaleComponents(*Trench, Sale));
	UWorld* const World = Trench->GetWorld();
	if (Trench->GetModificationOfPiece(Sale.SoldPieceIndex))
	{
		Trench->RemoveModification(Sale.SoldPieceIndex);
	}
	else if (not Trench->SellPiece(PieceIndex))
	{
		RTSFunctionLibrary::ReportError("A sellable trench piece could not be sold; nothing was refunded."
			"\n Trench: " + Trench->GetName() + "\n At function RTSSellRules::ExecuteSale");
		return false;
	}
	if (UPlayerResourceManager* const ResourceManager = FRTS_Statics::GetPlayerResourceManager(World))
	{
		ResourceManager->RefundCosts(OutQuote.Refund);
	}
	SpawnSaleDust(World, EffectBounds);
	ShowRefundText(World, EffectBounds, GetGrantedResources(OutQuote));
	return true;
}

void RTSSellRules::GatherComponentsSoldWithQuote(const FRTSSellQuote& Quote, TArray<UPrimitiveComponent*>& OutComponents)
{
	const ARTSFieldTrench* const Trench = Cast<ARTSFieldTrench>(Quote.Target.Get());
	if (Quote.Kind != ERTSSellTargetKind::FieldTrenchPiece || not IsValid(Trench))
	{
		return;
	}
	FFieldTrenchPieceSale Sale;
	if (Trench->PlanPieceSale(Trench->FindPieceIndexOfComponent(Quote.TargetComponent.Get()), Sale))
	{
		if (const ARTSTrenchModification* Position = Trench->GetModificationOfPiece(Sale.SoldPieceIndex))
		{
			Position->GetComponents<UPrimitiveComponent>(OutComponents, true);
			return;
		}
		OutComponents.Append(RTSSellRulesPrivate::GetTrenchSaleComponents(*Trench, Sale));
	}
}

void RTSSellRules::GatherActorsSoldWithTarget(AActor& Target, TArray<AActor*>& OutActors)
{
	OutActors.AddUnique(&Target);
	// A building sells its built expansions along with it.
	if (const ANomadicVehicle* const Nomadic = Cast<ANomadicVehicle>(&Target))
	{
		for (const FBuildingExpansionItem& Item : Nomadic->GetBuildingExpansions())
		{
			if (IsValid(Item.Expansion))
			{
				OutActors.AddUnique(Item.Expansion);
			}
		}
	}
	// Turrets, guns and attachments are actors of their own on the structure; units sheltering in it are not sold.
	// Only actors whose root hangs on the structure: a pooled text popup attaches one component of the shared pool's
	// owner to the building, and that owner is no part of it.
	for (int32 Index = 0; Index < OutActors.Num(); ++Index)
	{
		TArray<AActor*> Attached;
		OutActors[Index]->GetAttachedActors(Attached, /*bResetArray=*/ true, /*bRecursivelyIncludeAttachedActors=*/ false);
		for (AActor* const AttachedActor : Attached)
		{
			if (IsValid(AttachedActor) && not AttachedActor->IsA<APawn>() &&
				AttachedActor->GetAttachParentActor() == OutActors[Index])
			{
				OutActors.AddUnique(AttachedActor);
			}
		}
	}
}

TMap<ERTSResourceType, int32> RTSSellRules::GetGrantedResources(const FRTSSellQuote& Quote)
{
	TMap<ERTSResourceType, int32> Granted = Quote.Refund;
	RTSSellRulesPrivate::AddCost(Granted, Quote.TrainingRefund);
	for (const TPair<ERTSResourceType, int32>& Lost : Quote.RefundLostToFullStorage)
	{
		if (int32* Amount = Granted.Find(Lost.Key))
		{
			*Amount = FMath::Max(0, *Amount - Lost.Value);
		}
	}
	return Granted;
}

FText RTSSellRules::GetRefusalText(const ERTSSellRefusal Refusal)
{
	switch (Refusal)
	{
	case ERTSSellRefusal::Headquarters:
		return NSLOCTEXT("RTSSell", "RefuseHQ", "The HQ holds your base: pack it up to move it instead.");
	case ERTSSellRefusal::HeadquartersExpansion:
		return NSLOCTEXT("RTSSell", "RefuseHQExpansion", "HQ expansions stay with the HQ.");
	case ERTSSellRefusal::UnderConstruction:
		return NSLOCTEXT("RTSSell", "RefuseConstruction", "Still under construction.");
	case ERTSSellRefusal::Converting:
		return NSLOCTEXT("RTSSell", "RefuseConverting", "Cannot sell while it packs up or unpacks.");
	case ERTSSellRefusal::ExpansionBusy:
		return NSLOCTEXT("RTSSell", "RefuseExpansionBusy", "Finish or cancel its expansion work first.");
	case ERTSSellRefusal::None:
	case ERTSSellRefusal::NotSellable:
		break;
	}
	return FText::GetEmpty();
}
