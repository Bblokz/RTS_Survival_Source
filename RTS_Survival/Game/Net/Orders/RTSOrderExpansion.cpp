#include "RTSPlacementValidator.h"
#include "RTSOrderResolver.h"
#include "RTSOrderReservation.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMeshSocket.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/Buildings/BuildingExpansion/Interface/BuildingExpansionOwner.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"

int32 RTSOrderSockets::Nearest(const TArray<FVector>& Points, const FVector& Wanted)
{
	// A guest sees its building a few centimetres off, because poses are rounded on the wire.
	constexpr double SnapTolerance = 50.;
	int32 Best = INDEX_NONE;
	double BestSquared = FMath::Square(SnapTolerance);
	for (int32 Index = 0; Index < Points.Num(); ++Index)
	{
		const double Squared = FVector::DistSquared(Points[Index], Wanted);
		if (Squared <= BestSquared)
		{
			Best = Index;
			BestSquared = Squared;
		}
	}
	return Best;
}

namespace RTSOrderExpansion
{
	using T = ERTSPlayerCommandType;
	using S = EBuildingExpansionStatus;
	using namespace RTSPlayerCommandFlags;

	bool Cancel(AActor& Actor, FRTSPlayerCommand& Command)
	{
		auto* const Building = Cast<ABuildingExpansion>(&Actor);
		if (not Building)
		{
			return false;
		}
		const auto Parent = Building->GetBuildingExpansionOwner();
		auto* const Source = Cast<AActor>(Parent.GetObject());
		if (not Parent || not IsValid(Source) || FRTSOrderResolver::Owner(*Source) != Command.IssuingPlayer
			|| not Parent->GetBuildingExpansions().ContainsByPredicate([Building](const FBuildingExpansionItem& Item)
			{
				return Item.Expansion == Building;
			}))
		{
			return false;
		}
		const S Status = Building->GetBuildingExpansionStatus();
		const bool bPlacement = Command.Type == T::CancelBxpPlacement;
		const bool bPacked = Status == S::BXS_LookingForUnpackingLocation || Status == S::BXS_BeingUnpacked;
		const bool bPaying = Building->GetIsUnfinishedPaidConstruction();
		if (bPlacement ? Status != S::BXS_LookingForPlacement && Status != S::BXS_LookingForUnpackingLocation
			: Status != S::BXS_BeingUnpacked && (Status != S::BXS_BeingBuild || not bPaying))
		{
			return false;
		}
		Command.Target.Actor = Building;
		Command.SubObject.LocalObjectPointer = Source;
		Command.SetFlag(PackedExpansion, bPacked);
		Command.SetFlag(DestroyExpansion, not bPlacement);
		Command.SetFlag(Refund, not bPlacement && not bPacked && bPaying);
		Command.SecondSubObject.LocalObjectPointer = FRTSPlayerStates::GetResourceManagerOfPlayer(Source, Command.IssuingPlayer);
		return not Command.HasFlag(Refund) || Command.SecondSubObject.LocalObjectPointer.Get();
	}

	bool Pick(IBuildingExpansionOwner& Parent, const FRTSOrderIntent& Order, FBxpOptionData& Option, bool& bPacked)
	{
		const auto* const Item = Parent.GetBuildingExpansionItemAtIndex(Order.Option);
		if (not Item || IsValid(Item->Expansion) || not Parent.IsBuildingAbleToExpand())
		{
			return false;
		}
		bPacked = Item->ExpansionStatus == S::BXS_PackedUp;
		if (bPacked)
		{
			Option.ExpansionType = Item->ExpansionType;
			Option.BxpConstructionRules = Item->BxpConstructionRules;
			return uint8(Option.ExpansionType) == Order.Subtype;
		}
		if (Item->ExpansionStatus != S::BXS_UnlockedButNotBuild)
		{
			return false;
		}
		const auto Choices = Parent.GetUnlockedBuildingExpansionTypes();
		for (const auto& Choice : Choices)
		{
			if (uint8(Choice.ExpansionType) == Order.Subtype)
			{
				Option = Choice;
				return true;
			}
		}
		return false;
	}

	bool Attached(IBuildingExpansionOwner& Parent, const FRTSOrderIntent& Order, FBxpOptionData& Option, FRTSPlayerCommand& Command)
	{
		const auto* const Mesh = Parent.GetAttachToMeshComponent();
		if (not IsValid(Mesh))
		{
			return false;
		}
		auto& Rules = Option.BxpConstructionRules;
		if (Rules.ConstructionType == EBxpConstructionType::AtBuildingOrigin)
		{
			Command.Location = Mesh->GetComponentLocation();
			Command.Rotation = FRotator(0, Mesh->GetComponentRotation().Yaw, 0);
			return not Parent.GetBuildingExpansions().ContainsByPredicate([&Option](const FBuildingExpansionItem& Item)
			{
				return Item.ExpansionType == Option.ExpansionType && IsValid(Item.Expansion);
			});
		}
		if (Rules.ConstructionType != EBxpConstructionType::Socket)
		{
			return false;
		}
		const auto Free = Parent.GetFreeSocketList(Order.Option);
		TArray<FVector> Points;
		for (const auto* const Socket : Free)
		{
			const bool bUsable = IsValid(Socket) && (Rules.SocketName.IsNone() || Socket->SocketName == Rules.SocketName);
			Points.Add(bUsable ? Mesh->GetSocketLocation(Socket->SocketName) : FVector(MAX_dbl));
		}
		const int32 Chosen = RTSOrderSockets::Nearest(Points, Order.Point);
		if (Chosen == INDEX_NONE)
		{
			return false;
		}
		const FName Name = Free[Chosen]->SocketName;
		Command.Location = Points[Chosen];
		Command.Rotation = Mesh->GetSocketRotation(Name);
		Command.SocketName = Rules.SocketName = Name;
		return true;
	}

	bool Register(AActor& Actor, IBuildingExpansionOwner& Owner, ABuildingExpansion* Building,
		UPlayerResourceManager* Resources, const FRTSOrderIntent& Order, const FBxpOptionData& Option,
		const bool bPacked, FRTSPlayerCommand& Command, FRTSOrderReservation& Reservation)
	{
		auto* const Parent = &Owner;
		FBxpOptionData Live;
		bool bStillPacked = false;
		if (not IsValid(&Actor) || not Pick(*Parent, Order, Live, bStillPacked) || bPacked != bStillPacked
			|| FRTSOrderResolver::Owner(Actor) != Command.IssuingPlayer)
		{
			return false;
		}
		TScriptInterface<IBuildingExpansionOwner> Interface;
		Interface.SetObject(&Actor);
		Interface.SetInterface(Parent);
		Reservation.Acquire([Source = TWeakObjectPtr<AActor>(&Actor), Child = TWeakObjectPtr<ABuildingExpansion>(Building),
			Slot = Order.Option, bPacked]()
		{
			auto* const LiveOwner = Cast<IBuildingExpansionOwner>(Source.Get());
			auto* const LiveChild = Child.Get();
			if (LiveOwner && LiveChild && LiveOwner->GetBuildingExpansionAtIndex(Slot) == LiveChild)
			{
				LiveOwner->DestroyBuildingExpansion(LiveChild, bPacked);
			}
		});
		Parent->OnBuildingExpansionCreated(Building, Order.Option, Option, bPacked, Interface);
		if (not IsValid(Building) || not IsValid(&Actor) || not IsValid(Resources)
			|| Building->GetBuildingExpansionStatus() != (bPacked ? S::BXS_LookingForUnpackingLocation : S::BXS_LookingForPlacement)
			|| Parent->GetBuildingExpansionAtIndex(Order.Option) != Building)
		{
			return false;
		}
		Command.SetFlag(PaidConstruction, not bPacked);
		Command.SetFlag(PackedExpansion, bPacked);
		Command.Target.Actor = Building;
		Command.SubObject.LocalObjectPointer = Resources;
		Command.SecondSubObject.LocalObjectPointer = &Actor;
		return IsValid(Building);
	}
}

bool FRTSPlacementValidator::Expansion(AActor& Actor, const FRTSOrderIntent& Order, FRTSPlayerCommand& Command,
	FRTSOrderReservation& Reservation)
{
	using namespace RTSOrderExpansion;
	if (Order.Revision != Order.Sources[0].Capability)
	{
		return false;
	}
	if (Order.Type != T::StartBxpConstruction)
	{
		return Cancel(Actor, Command);
	}
	auto& World = *Actor.GetWorld();
	auto* const Parent = Cast<IBuildingExpansionOwner>(&Actor);
	auto* const Assets = Spawner(World);
	auto* const Resources = FRTSPlayerStates::GetResourceManagerOfPlayer(&Actor, Command.IssuingPlayer);
	FBxpOptionData Option;
	bool bPacked = false;
	if (not Parent || not Assets || not Resources || not Pick(*Parent, Order, Option, bPacked))
	{
		return false;
	}
	if (Option.BxpConstructionRules.ConstructionType == EBxpConstructionType::Free)
	{
		auto* const Mesh = Assets->SyncGetBuildingExpansionPreviewMesh(Option.ExpansionType);
		const FBuildingFootprint& Block = Option.BxpConstructionRules.Footprint;
		FRTSPlacementSite Place;
		Place.Footprint = FVector2D(Block.SizeX, Block.SizeY);
		if (not Mesh || not Ground(World, Command.Location) || not Site(World, Command, *Mesh, true, &Place)
			|| FVector::Dist2D(Parent->GetBxpOwnerLocation(), Command.Location) > Parent->GetBxpExpansionRange())
		{
			return false;
		}
	}
	else if (not Attached(*Parent, Order, Option, Command))
	{
		return false;
	}
	const auto Asset = Assets->BuildingExpansionMap.FindRef(Option.ExpansionType);
	auto* const Class = Asset.LoadSynchronous();
	if (not Class || not Class->IsChildOf(ABuildingExpansion::StaticClass()) || not IsValid(&Actor)
		|| not IsValid(Resources) || FRTSOrderResolver::Owner(Actor) != Command.IssuingPlayer)
	{
		return false;
	}
	auto* const Building = Cast<ABuildingExpansion>(FRTSUnitOwnerSpawning::SpawnUnitForPlayer(World, Class,
		FTransform(Command.Rotation, Command.Location), Command.IssuingPlayer, ESpawnActorCollisionHandlingMethod::AlwaysSpawn));
	if (not IsValid(Building))
	{
		return false;
	}
	Reservation.Acquire([Weak = TWeakObjectPtr<ABuildingExpansion>(Building)]()
	{
		if (auto* const Live = Weak.Get())
		{
			Live->Destroy();
		}
	});
	return Register(Actor, *Parent, Building, Resources, Order, Option, bPacked, Command, Reservation);
}
