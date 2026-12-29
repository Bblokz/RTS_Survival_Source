// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertTraining.h"

#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"

#include "EngineUtils.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainerComponent.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingLayout/TrainingLayoutTypes.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingMenuManager.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Missions/Velbert/Director/VelbertDirector.h"
#include "RTS_Survival/Missions/Velbert/Parts/VelbertSitesPart.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Requirement/RTSRequirement.h"
#include "RTS_Survival/Resources/Harvester/Harvester.h"
#include "RTS_Survival/Resources/Resource.h"
#include "RTS_Survival/Resources/ResourceComponent/ResourceComponent.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS
namespace VelbertTrainingPrivate
{
	constexpr double CmPerMetre = 100.0;

	/** A building of the player with the asked unit on its menu. */
	struct FTrainingPlace
	{
		ANomadicVehicle* Building = nullptr;
		UTrainerComponent* Trainer = nullptr;
	};

	/** What a trainer has queued and why it does not go on. */
	struct FQueueLook
	{
		TMap<FTrainingOption, int32> Counts;
		int32 ActiveIndex = INDEX_NONE;
		int32 SecondsLeft = 0;
		bool bIsShortOfResources = false;
	};

	template <typename TSubtype>
	bool TryReadSubtype(const FString& Name, const EAllUnitType Type, FTrainingOption& OutOption)
	{
		const int64 Value = StaticEnum<TSubtype>()->GetValueByNameString(Name);
		if (Value == INDEX_NONE)
		{
			return false;
		}
		OutOption = FTrainingOption(Type, static_cast<uint8>(Value));
		return not OutOption.IsNone();
	}

	bool TryReadOption(const FString& Name, FTrainingOption& OutOption)
	{
		return TryReadSubtype<ETankSubtype>(Name, EAllUnitType::UNType_Tank, OutOption)
			|| TryReadSubtype<ESquadSubtype>(Name, EAllUnitType::UNType_Squad, OutOption)
			|| TryReadSubtype<ENomadicSubtype>(Name, EAllUnitType::UNType_Nomadic, OutOption);
	}

	/** @return The name a script writes: Tank_Stug, not the Train_Tank_Stug of the menu's table. */
	FString GetUnitName(const FTrainingOption& Option)
	{
		FString Name = Option.GetTrainingName();
		(void)Name.RemoveFromStart(TEXT("Train_"));
		return Name;
	}

	/** @return The trucks and buildings of the player; a truck that is still being trained is hidden and left out. */
	TArray<ANomadicVehicle*> FindOwnNomadics(const AVelbertDirector& Director)
	{
		TArray<ANomadicVehicle*> Found;
		for (TActorIterator<ANomadicVehicle> It(Director.GetWorld()); It; ++It)
		{
			const bool bIsOwn = RTSFunctionLibrary::RTSIsValid(*It) && not It->IsHidden() && IsValid(It->GetRTSComponent())
				&& FRTSPlayers::GetOwningPlayerOfActor(*It) == UVelbertSitesPart::HumanPlayer;
			if (bIsOwn)
			{
				Found.Add(*It);
			}
		}
		return Found;
	}

	FString GetPlaceInMetres(const AActor& Actor)
	{
		const FVector Place = Actor.GetActorLocation() / CmPerMetre;
		return FString::Printf(TEXT("%.0f,%.0f"), Place.X, Place.Y);
	}

	FString GetStock(const AVelbertDirector& Director)
	{
		const UPlayerResourceManager* const Resources = FRTS_Statics::GetPlayerResourceManager(&Director);
		if (not IsValid(Resources))
		{
			return TEXT("unknown");
		}
		return FString::Printf(TEXT("%d/%d/%d"), Resources->GetResourceAmount(ERTSResourceType::Resource_Radixite),
		                       Resources->GetResourceAmount(ERTSResourceType::Resource_Metal),
		                       Resources->GetResourceAmount(ERTSResourceType::Resource_VehicleParts));
	}

	/** @return Radixite/metal/vehicle parts, in the order of the stock. */
	FString GetPrice(const AVelbertDirector& Director, const FTrainingOption& Option)
	{
		const UPlayerResourceManager* const Resources = FRTS_Statics::GetPlayerResourceManager(&Director);
		if (not IsValid(Resources))
		{
			return TEXT("unknown");
		}
		bool bIsValidPrice = false;
		const TMap<ERTSResourceType, int32> Price = Resources->GetResourceCostsOfTrainingOption(Option, bIsValidPrice);
		if (not bIsValidPrice)
		{
			return TEXT("unknown");
		}
		return FString::Printf(TEXT("%d/%d/%d"), Price.FindRef(ERTSResourceType::Resource_Radixite),
		                       Price.FindRef(ERTSResourceType::Resource_Metal),
		                       Price.FindRef(ERTSResourceType::Resource_VehicleParts));
	}

	FQueueLook LookAtQueue(const UTrainerComponent& Trainer)
	{
		FQueueLook Look;
		Look.Counts = Trainer.GetCurrentTrainingQueueState(Look.ActiveIndex, Look.SecondsLeft, Look.bIsShortOfResources);
		return Look;
	}

	int32 CountAll(const FQueueLook& Look)
	{
		int32 Count = 0;
		for (const TPair<FTrainingOption, int32>& Row : Look.Counts)
		{
			Count += Row.Value;
		}
		return Count;
	}

	bool GetIsOnMenu(const UTrainerComponent& Trainer, const FTrainingOption& Option)
	{
		const TArray<FTrainingSubSectionState>& Tabs = Trainer.GetTrainingSubSections();
		return Tabs.ContainsByPredicate([&Option](const FTrainingSubSectionState& Tab)
		{
			return Tab.Options.Contains(Option);
		});
	}

	/** @return Whether the player could open this building's menu now. */
	bool GetIsOpen(const FTrainingPlace& Place)
	{
		return Place.Building->GetNomadicStatus() == ENomadStatus::Building && Place.Trainer->GetIsAbleToTrain();
	}

	/**
	 * @brief Picks the building a player would click: open, not standing still in the dark, with the shortest queue.
	 * @return The best place; closed only when no building with this unit is open, empty when no menu has the unit.
	 */
	FTrainingPlace FindPlaceFor(const AVelbertDirector& Director, const FTrainingOption& Option)
	{
		constexpr int32 ClosedPenalty = 10000;
		constexpr int32 StandingStillPenalty = 100;
		FTrainingPlace Best;
		int32 LeastWait = MAX_int32;
		const TArray<ANomadicVehicle*> Nomadics = FindOwnNomadics(Director);
		for (ANomadicVehicle* const Building : Nomadics)
		{
			const FTrainingPlace Place{Building, Building->GetTrainerComponent()};
			if (not IsValid(Place.Trainer) || not GetIsOnMenu(*Place.Trainer, Option))
			{
				continue;
			}
			const int32 Wait = CountAll(LookAtQueue(*Place.Trainer)) + (GetIsOpen(Place) ? 0 : ClosedPenalty)
				+ (Place.Trainer->GetIsPaused() ? StandingStillPenalty : 0);
			if (Wait < LeastWait)
			{
				Best = Place;
				LeastWait = Wait;
			}
		}
		return Best;
	}

	/** @return Why the menu did not take the click. */
	FString DescribeRefusal(const FTrainingPlace& Place, const FTrainingOptionState& State, const bool bIsLockedByMission)
	{
		if (bIsLockedByMission)
		{
			return TEXT("locked by the mission");
		}
		URTSRequirement* const Requirement = State.RTSRequirement;
		constexpr bool bIsForQueuedItem = false;
		if (not IsValid(Requirement) || Requirement->CheckIsRequirementMet(Place.Trainer, bIsForQueuedItem))
		{
			return TEXT("the menu did not take the click");
		}
		const FTrainingOption Needed = Requirement->GetRequiredUnit();
		const FString Kind = UEnum::GetValueAsString(Requirement->GetRequirementType());
		return FString::Printf(TEXT("requirement not met: %s, first of it %s"), *Kind,
		                       Needed.IsNone() ? TEXT("no unit") : *GetUnitName(Needed));
	}

	/** @brief Clicks and compares the queue; the answer of the click itself is only right for an empty queue. */
	FString ClickAndTell(const AVelbertDirector& Director, UTrainingMenuManager& Menu, const FTrainingPlace& Place,
	                     const FTrainingOption& Option)
	{
		const FString StockBefore = GetStock(Director);
		const int32 QueuedBefore = LookAtQueue(*Place.Trainer).Counts.FindRef(Option);
		bool bIsLockedByMission = false;
		(void)Menu.MapTest_ClickTrainingOption(Place.Trainer, Option, bIsLockedByMission);
		const int32 QueuedAfter = LookAtQueue(*Place.Trainer).Counts.FindRef(Option);
		const FTrainingOptionState State = Menu.GetTrainingOptionState(Option);
		const FString Where = FString::Printf(TEXT("unit=%s building=%s"), *GetUnitName(Option), *Place.Building->GetName());
		if (QueuedAfter <= QueuedBefore)
		{
			return FString::Printf(TEXT("refused %s reason=%s stock=%s"), *Where,
			                       *DescribeRefusal(Place, State, bIsLockedByMission), *GetStock(Director));
		}
		return FString::Printf(TEXT("queued %s price=%s seconds=%d in_queue=%d stock_before=%s stock_after=%s standing_still=%d"),
		                       *Where, *GetPrice(Director, Option), State.TrainingTime, CountAll(LookAtQueue(*Place.Trainer)),
		                       *StockBefore, *GetStock(Director), Place.Trainer->GetIsPaused());
	}

	FString DescribeQueue(const FQueueLook& Look)
	{
		TArray<FString> Rows;
		for (const TPair<FTrainingOption, int32>& Row : Look.Counts)
		{
			if (Row.Value > 0)
			{
				Rows.Add(FString::Printf(TEXT("%s*%d"), *GetUnitName(Row.Key), Row.Value));
			}
		}
		return Rows.IsEmpty() ? FString(TEXT("empty")) : FString::Join(Rows, TEXT("+"));
	}

	/** @return The units and trucks on the menu; the defences a player draws on the ground are left out. */
	FString DescribeMenu(const UTrainerComponent& Trainer)
	{
		TArray<FString> Names;
		const TArray<FTrainingOption> Options = Trainer.GetTrainingOptions();
		for (const FTrainingOption& Option : Options)
		{
			if (not Option.IsNone() && Option.UnitType != EAllUnitType::UNType_BuildingExpansion)
			{
				Names.Add(GetUnitName(Option));
			}
		}
		return FString::Join(Names, TEXT("+"));
	}

	FString DescribeTrainer(const FTrainingPlace& Place, const bool bWithMenu)
	{
		const FQueueLook Look = LookAtQueue(*Place.Trainer);
		FTrainingOption Active;
		float Progress = 0.f;
		int32 TotalSeconds = 0;
		const bool bIsTraining = Place.Trainer->GetActiveTrainingProgressDetails(Active, Progress, TotalSeconds);
		constexpr float Percent = 100.f;
		FString Row = FString::Printf(
			TEXT("%s at %s open=%d standing_still=%d queue=%s active=%s done=%.0f%% left=%ds short_of=%s"),
			*Place.Building->GetName(), *GetPlaceInMetres(*Place.Building), GetIsOpen(Place), Place.Trainer->GetIsPaused(),
			*DescribeQueue(Look), bIsTraining ? *GetUnitName(Active) : TEXT("none"), Progress * Percent, Look.SecondsLeft,
			*UEnum::GetValueAsString(Place.Trainer->GetActiveItemShortfall()));
		if (bWithMenu)
		{
			Row += TEXT(" menu=") + DescribeMenu(*Place.Trainer);
		}
		return Row;
	}

	/** Reads a layout point or metres north,east, such as -230,-215. */
	bool TryReadPlace(const AVelbertDirector& Director, const FString& Word, FVector& OutGround)
	{
		FString North;
		FString East;
		if (not Word.Split(TEXT(","), &North, &East))
		{
			return Director.TryGetGround(FName(*Word), OutGround);
		}
		OutGround = Director.GetGround(FVector2D(FCString::Atod(*North), FCString::Atod(*East)) * CmPerMetre);
		return true;
	}

	/** @return The truck of this kind that waits for an order; a new one first drives to the rally point. */
	ANomadicVehicle* FindWaitingTruck(const TArray<ANomadicVehicle*>& Nomadics, const ENomadicSubtype Kind)
	{
		ANomadicVehicle* const* const Found = Nomadics.FindByPredicate([Kind](ANomadicVehicle* const Truck)
		{
			return Truck->GetRTSComponent()->GetSubtypeAsNomadicSubtype() == Kind && Truck->GetIsInTruckMode()
				&& Truck->GetIsUnitIdle();
		});
		return Found ? *Found : nullptr;
	}

	/** @return Another truck or building of the player that stands too near for a second building, or null. */
	const ANomadicVehicle* FindNeighbour(const TArray<ANomadicVehicle*>& Nomadics, const ANomadicVehicle& Truck, const FVector& Place)
	{
		// Between the middles of two buildings; the widest are about 20 m.
		constexpr double LeastGapCm = 2500.0;
		const ANomadicVehicle* const* const Found = Nomadics.FindByPredicate([&Truck, &Place](const ANomadicVehicle* const Other)
		{
			return Other != &Truck && FVector::DistSquared2D(Other->GetActorLocation(), Place) < FMath::Square(LeastGapCm);
		});
		return Found ? *Found : nullptr;
	}

	ACPPResourceMaster* FindNearestField(const AVelbertDirector& Director, const FVector& From, const ERTSResourceType Type)
	{
		ACPPResourceMaster* Nearest = nullptr;
		double LeastSquared = TNumericLimits<double>::Max();
		for (TActorIterator<ACPPResourceMaster> It(Director.GetWorld()); It; ++It)
		{
			const UResourceComponent* const Store = It->GetResourceComponent();
			if (not IsValid(Store) || Store->GetResourceType() != Type || not Store->StillContainsResources())
			{
				continue;
			}
			const double Squared = FVector::DistSquared2D(It->GetActorLocation(), From);
			if (Squared < LeastSquared)
			{
				Nearest = *It;
				LeastSquared = Squared;
			}
		}
		return Nearest;
	}

	TArray<ATankMaster*> FindIdleHarvesters(const AVelbertDirector& Director, const ERTSResourceType Type)
	{
		TArray<ATankMaster*> Found;
		for (TActorIterator<ATankMaster> It(Director.GetWorld()); It; ++It)
		{
			const bool bIsOwn = RTSFunctionLibrary::RTSIsValid(*It) && not It->IsHidden()
				&& FRTSPlayers::GetOwningPlayerOfActor(*It) == UVelbertSitesPart::HumanPlayer;
			const UHarvester* const Harvester = bIsOwn ? It->FindComponentByClass<UHarvester>() : nullptr;
			if (IsValid(Harvester) && Harvester->GetCanHarvestResource(Type) && It->GetIsUnitIdle())
			{
				Found.Add(*It);
			}
		}
		return Found;
	}
}
#endif

FString VelbertTraining::Order(AVelbertDirector& Director, const TArray<FString>& Words)
{
#if RTS_WITH_MAP_TESTS
	using namespace VelbertTrainingPrivate;
	FTrainingOption Option;
	if (not Words.IsValidIndex(1) || not TryReadOption(Words[1], Option))
	{
		return TEXT("refused reason=no such unit, needs a subtype name such as Tank_PzI_Harvester");
	}
	UTrainingMenuManager* const Menu = FRTS_Statics::GetTrainingMenuManager(&Director);
	if (not IsValid(Menu))
	{
		return TEXT("refused reason=the training menu does not exist");
	}
	const FTrainingPlace Place = FindPlaceFor(Director, Option);
	if (not Place.Building)
	{
		return FString::Printf(TEXT("refused unit=%s reason=on no menu of your trucks and buildings"), *Words[1]);
	}
	if (not GetIsOpen(Place))
	{
		return FString::Printf(TEXT("refused unit=%s building=%s reason=not unfolded yet"), *Words[1], *Place.Building->GetName());
	}
	const int32 Queued = CountAll(LookAtQueue(*Place.Trainer));
	if (Words.IsValidIndex(2) && Queued >= FCString::Atoi(*Words[2]))
	{
		return FString::Printf(TEXT("enough queued: %d at %s"), Queued, *Place.Building->GetName());
	}
	return ClickAndTell(Director, *Menu, Place, Option);
#else
	return FString();
#endif
}

FString VelbertTraining::ListTrainers(AVelbertDirector& Director, const TArray<FString>& Words)
{
#if RTS_WITH_MAP_TESTS
	using namespace VelbertTrainingPrivate;
	TArray<FString> Rows;
	const TArray<ANomadicVehicle*> Nomadics = FindOwnNomadics(Director);
	for (ANomadicVehicle* const Building : Nomadics)
	{
		const FTrainingPlace Place{Building, Building->GetTrainerComponent()};
		if (IsValid(Place.Trainer))
		{
			Rows.Add(DescribeTrainer(Place, Words.Contains(TEXT("Menu"))));
		}
	}
	return FString::Printf(TEXT("trainers=%d stock=%s | %s"), Rows.Num(), *GetStock(Director), *FString::Join(Rows, TEXT(" | ")));
#else
	return FString();
#endif
}

FString VelbertTraining::Unfold(AVelbertDirector& Director, const TArray<FString>& Words)
{
#if RTS_WITH_MAP_TESTS
	using namespace VelbertTrainingPrivate;
	FTrainingOption Option;
	FVector Place;
	const bool bIsRead = Words.IsValidIndex(2) && TryReadSubtype<ENomadicSubtype>(Words[1], EAllUnitType::UNType_Nomadic, Option)
		&& TryReadPlace(Director, Words[2], Place);
	if (not bIsRead)
	{
		return TEXT("refused reason=needs a truck and a place: Unfold Nomadic_GerBarracks -230,-215");
	}
	const TArray<ANomadicVehicle*> Nomadics = FindOwnNomadics(Director);
	ANomadicVehicle* const Truck = FindWaitingTruck(Nomadics, static_cast<ENomadicSubtype>(Option.SubtypeValue));
	if (not Truck)
	{
		return FString::Printf(TEXT("refused truck=%s reason=none waits, it is not trained yet or still drives"), *Words[1]);
	}
	if (const ANomadicVehicle* const Neighbour = FindNeighbour(Nomadics, *Truck, Place))
	{
		return FString::Printf(TEXT("refused truck=%s reason=too near to %s at %s"), *Truck->GetName(), *Neighbour->GetName(),
		                       *GetPlaceInMetres(*Neighbour));
	}
	constexpr bool bSetUnitToIdle = true;
	const ECommandQueueError Error = Truck->CreateBuildingAtLocation(Place, FRotator::ZeroRotator, bSetUnitToIdle);
	return FString::Printf(TEXT("%s truck=%s metres=%.0f result=%s"),
	                       Error == ECommandQueueError::NoError ? TEXT("ordered") : TEXT("refused"), *Truck->GetName(),
	                       FVector::Dist2D(Truck->GetActorLocation(), Place) / CmPerMetre, *UEnum::GetValueAsString(Error));
#else
	return FString();
#endif
}

FString VelbertTraining::Harvest(AVelbertDirector& Director, const TArray<FString>& Words)
{
#if RTS_WITH_MAP_TESTS
	using namespace VelbertTrainingPrivate;
	const bool bIsMetal = Words.Contains(TEXT("Metal"));
	if (not bIsMetal && not Words.Contains(TEXT("Radixite")))
	{
		return TEXT("refused reason=needs Radixite or Metal, and how many go");
	}
	const ERTSResourceType Type = bIsMetal ? ERTSResourceType::Resource_Metal : ERTSResourceType::Resource_Radixite;
	const TArray<ATankMaster*> Harvesters = FindIdleHarvesters(Director, Type);
	const int32 Wanted = Words.IsValidIndex(2) ? FCString::Atoi(*Words[2]) : Harvesters.Num();
	constexpr bool bSetUnitToIdle = true;
	int32 Sent = 0;
	for (ATankMaster* const Harvester : Harvesters)
	{
		ACPPResourceMaster* const Field = FindNearestField(Director, Harvester->GetActorLocation(), Type);
		if (Sent >= Wanted || not IsValid(Field))
		{
			break;
		}
		Sent += Harvester->HarvestResource(Field, bSetUnitToIdle) == ECommandQueueError::NoError ? 1 : 0;
	}
	return FString::Printf(TEXT("harvesters idle=%d sent=%d to=%s"), Harvesters.Num(), Sent, bIsMetal ? TEXT("Metal") : TEXT("Radixite"));
#else
	return FString();
#endif
}
