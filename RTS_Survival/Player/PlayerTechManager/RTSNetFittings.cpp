// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Units/Tanks/Net/RTSNetFittings.h"

#include "Components/ChildActorComponent.h"
#include "Components/SkinnedMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Containers/StaticArray.h"
#include "Engine/SkinnedAsset.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "TimerManager.h"
#include "RTSNetRecoveryYard.h"
#include "RTSNetSquadFittings.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BxpBonuses/SchuerzenRackBonus/SchuerzenRackBonusSubsystem.h"
#include "RTS_Survival/FactionSystem/TeamColor/FRTS_TeamColor.h"
#include "RTS_Survival/Game/GameSettings/VeterancyFXSettings.h"
#include "RTS_Survival/Game/Net/Events/RTSNetCues.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventPlayers.h"
#include "RTS_Survival/Game/Net/Events/RTSNetFeedback.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Net/Start/RTSMatchStart.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/TurretSwapComponent/TurretSwapComp.h"
#include "RTS_Survival/RTSComponents/ExperienceComponent/ExperienceComponent.h"
#include "RTS_Survival/RTSComponents/ExperienceComponent/VeterancyCamo/VeterancyCamoData.h"
#include "RTS_Survival/RTSComponents/SelectionComponent.h"
#include "RTS_Survival/Resources/Harvester/Harvester.h"
#include "RTS_Survival/Subsystems/RadiusSubsystem/RTSRadiusPoolSubsystem/RTSRadiusPoolSubsystem.h"
#include "RTS_Survival/TechTree/Technologies/FieldKits/RadixRepairCellKit/TE_RadixRepairCellKit.h"
#include "RTS_Survival/TechTree/Technologies/FieldKits/RecoveryCrewKit/TE_RecoveryCrewKit.h"
#include "RTS_Survival/TechTree/Technologies/FieldKits/SperberNightSight/TE_SperberNightSightKit.h"
#include "RTS_Survival/TechTree/Technologies/GerTechnologies/FlameDamage/TE_FlameDamage.h"
#include "RTS_Survival/TechTree/Technologies/GerTechnologies/HarvesterSpeed/TE_HarvesterSpeed.h"
#include "RTS_Survival/TechTree/Technologies/GerTechnologies/LightRadixiteArmor/TE_LightRadixiteArmor.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Weapons/InfantryWeapon/InfantryWeaponMaster.h"
#include "RTS_Survival/Weapons/Net/WeaponPlayers.h"
#include "RTS_Survival/Weapons/Turret/EmbeddedInfantry/EmbeddedGrenadeLauncherTurret.h"
#include "RTS_Survival/Weapons/Turret/EmbeddedInfantry/EmbeddedTurretMountComponent.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "UObject/UnrealType.h"

namespace RTSNetFittings
{
	using FMount = UEmbeddedTurretMountComponent;
	using FTurret = ACPPTurretsMaster;

	// Use the same class map as the host's tech manager, without consulting the local player's research.
	template<typename TEffect>
	const TEffect* Defaults(const AActor& Actor, const ETechnology Technology)
	{
		const auto* const World = Actor.GetWorld();
		const auto* const Controller = World ? Cast<ACPPController>(World->GetFirstPlayerController()) : nullptr;
		if (not IsValid(Controller))
		{
			return nullptr;
		}
		const auto SoftClass = Controller->GetTechnologyEffectsMap().FindRef(Technology);
		const auto* const Class = SoftClass.IsNull() ? nullptr : SoftClass.LoadSynchronous();
		return IsValid(Class) ? Cast<TEffect>(Class->GetDefaultObject()) : nullptr;
	}

	const UTE_FlameDamage* FlameDefaults(const AActor& Actor)
	{
		return Defaults<UTE_FlameDamage>(Actor, ETechnology::Tech_FlameDamage);
	}

	bool CanShare(const AActor& Actor)
	{
		return FRTSNetRole::GetIsConnectedClient(Actor)
			|| not FRTSPlayers::IsHostileToHuman(FRTSPlayers::GetOwningPlayerOfActor(&Actor))
			|| FRTSNetFeedback::Allowed(&Actor);
	}

	const FName CellName(TEXT("RadixRepairCellMesh"));

	UStaticMeshComponent* AddProp(AActor& Owner, USceneComponent& Parent, UStaticMesh& Mesh,
		const FName Name, const FName Socket, const FTransform& Relative)
	{
		auto* const Prop = NewObject<UStaticMeshComponent>(&Owner, Name);
		if (not IsValid(Prop))
		{
			return nullptr;
		}
		Prop->SetStaticMesh(&Mesh);
		Prop->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Prop->SetGenerateOverlapEvents(false);
		Prop->SetCanEverAffectNavigation(false);
		Prop->SetReceivesDecals(false);
		Prop->SetupAttachment(&Parent, Socket);
		Prop->SetRelativeTransform(Relative);
		Prop->RegisterComponent();
		Owner.AddInstanceComponent(Prop);
		return Prop;
	}

	void PlaceSandbags(AEmbeddedGrenadeLauncherTurret& Gunner)
	{
		// OnMountedOnHost also grants a volley ability. Only its prop belongs on a replica.
		const auto* const Asset = FindFProperty<FObjectPropertyBase>(Gunner.GetClass(), TEXT("HostSandbagsMesh"));
		const auto* const Socket = FindFProperty<FNameProperty>(Gunner.GetClass(), TEXT("HostSandbagsSocketName"));
		auto* const Mesh = Asset ? Cast<UStaticMesh>(Asset->GetObjectPropertyValue_InContainer(&Gunner)) : nullptr;
		if (not IsValid(Mesh) || not Socket)
		{
			return;
		}
		const FName Name = Socket->GetPropertyValue_InContainer(&Gunner);
		USceneComponent* Parent = Gunner.GetParentComponent();
		while (IsValid(Parent) && not Parent->DoesSocketExist(Name))
		{
			Parent = Parent->GetAttachParent();
		}
		if (not IsValid(Parent))
		{
			return;
		}
		AddProp(Gunner, *Parent, *Mesh, TEXT("HostSandbags"), Name, FTransform::Identity);
	}

	UStaticMeshComponent* CellOn(const AActor& Actor)
	{
		const auto* const Logic = Actor.FindComponentByClass<URadixRepairCellComponent>();
		auto* const Mesh = Logic ? Logic->GetCellMeshComponent() : nullptr;
		return IsValid(Mesh) ? Mesh : Actor.FindComponentByTag<UStaticMeshComponent>(CellName);
	}

	const UObject* MeshAsset(const UMeshComponent& Mesh)
	{
		if (const auto* const Rigid = Cast<UStaticMeshComponent>(&Mesh))
		{
			return Rigid->GetStaticMesh();
		}
		const auto* const Skinned = Cast<USkinnedMeshComponent>(&Mesh);
		return Skinned ? Skinned->GetSkinnedAsset() : nullptr;
	}

	void AttachCell(ATankMaster& Tank, UMeshComponent& Hull, UStaticMesh& Mesh, const FTransform& Relative,
		UStaticMeshComponent* Existing)
	{
		if (IsValid(Existing))
		{
			Existing->AttachToComponent(&Hull, FAttachmentTransformRules::KeepRelativeTransform);
			Existing->SetRelativeTransform(Relative);
			Existing->SetVisibility(true);
			return;
		}
		if (auto* const Prop = AddProp(Tank, Hull, Mesh, CellName, NAME_None, Relative))
		{
			Prop->ComponentTags.Add(CellName);
		}
	}

	void PlaceCell(ATankMaster& Tank, UStaticMeshComponent* Existing)
	{
		const auto* const Kit = Defaults<UTE_RadixRepairCellKit>(Tank, ETechnology::Tech_FieldKit_RadixRepairCell);
		if (not Kit || not IsValid(Kit->GetCellSettings().CellMesh))
		{
			return;
		}
		const auto& Settings = Kit->GetCellSettings();
		TInlineComponentArray<UMeshComponent*> Hulls(&Tank);
		for (auto* const Hull : Hulls)
		{
			const auto* const Asset = IsValid(Hull) ? MeshAsset(*Hull) : nullptr;
			if (not Asset || not Hull->IsVisible())
			{
				continue;
			}
			const auto* const Placement = Settings.Placements.FindByPredicate([Asset](const FRadixRepairCellPlacement& Place)
			{
				return Place.HullMesh.ToSoftObjectPath() == FSoftObjectPath(Asset);
			});
			if (Placement)
			{
				AttachCell(Tank, *Hull, *Settings.CellMesh, Placement->CellTransform, Existing);
				return;
			}
		}
	}

	void Silence(FTurret& Turret)
	{
		if (not FRTSNetRole::GetIsConnectedClient(Turret))
		{
			return;
		}
		const auto Weapons = Turret.GetWeapons();
		for (auto* const Weapon : Weapons)
		{
			if (not IsValid(Weapon))
			{
				continue;
			}
			// StopFire clears guest burst timers and the virtual laser/flame stop effects.
			Weapon->StopFire(false, false);
		}
	}

	// The normal level-up helper defers its swaps. A paused replica must have the replacement dressed
	// before aim and ammo bind to it. Preserve any pre-existing dynamic parameters, including damage.
	void SetCamo(UMeshComponent& Mesh, const int32 Index, const FVeterancyCamoSwap& Swap)
	{
		const auto* const Asset = MeshAsset(Mesh);
		const auto* const Marked = Asset
			? Swap.MarkedMaterialPerMesh.Find(TSoftObjectPtr<UObject>(FSoftObjectPath(Asset))) : nullptr;
		auto* const Camo = (Marked && not Marked->IsNull() ? *Marked : Swap.PlainVeterancyMaterial).LoadSynchronous();
		if (not IsValid(Camo))
		{
			return;
		}
		auto* const Dynamic = Cast<UMaterialInstanceDynamic>(Mesh.GetMaterial(Index));
		const auto* const Instance = Cast<UMaterialInstance>(Camo);
		if (not Dynamic || not Instance)
		{
			Mesh.SetMaterial(Index, Camo);
			return;
		}
		for (const auto& Value : Instance->TextureParameterValues)
		{
			Dynamic->SetTextureParameterValueByInfo(Value.ParameterInfo, Value.ParameterValue);
		}
		for (const auto& Value : Instance->VectorParameterValues)
		{
			Dynamic->SetVectorParameterValueByInfo(Value.ParameterInfo, Value.ParameterValue);
		}
		for (const auto& Value : Instance->ScalarParameterValues)
		{
			Dynamic->SetScalarParameterValueByInfo(Value.ParameterInfo, Value.ParameterValue);
		}
	}

	void DressMesh(UMeshComponent& Mesh, const UVeterancyCamoData& Data)
	{
		for (int32 Index = 0; Index < Mesh.GetNumMaterials(); ++Index)
		{
			const UMaterialInterface* Material = Mesh.GetMaterial(Index);
			if (const auto* const Dynamic = Cast<UMaterialInstanceDynamic>(Material))
			{
				Material = Dynamic->Parent;
			}
			const auto* const Swap = IsValid(Material) ? Data.FindSwapForCamo(FSoftObjectPath(Material)) : nullptr;
			if (Swap)
			{
				SetCamo(Mesh, Index, *Swap);
			}
		}
	}

	void DressCamo(FTurret& Turret, const AActor& Owner)
	{
		const auto* const Experience = Owner.FindComponentByClass<URTSExperienceComp>();
		if (not Experience || Experience->GetCurrentLevel() < 0)
		{
			return;
		}
		const auto* const Settings = UVeterancyFXSettings::Get();
		const auto* const Data = Settings ? Settings->M_VeterancyCamoData.LoadSynchronous() : nullptr;
		if (not Data || Experience->GetCurrentLevel() < Data->GetVeterancyLevelIndex())
		{
			return;
		}
		TInlineComponentArray<UMeshComponent*> Meshes(&Turret, true);
		for (auto* const Mesh : Meshes)
		{
			if (not IsValid(Mesh))
			{
				continue;
			}
			DressMesh(*Mesh, *Data);
		}
	}

	void PrepareCopy(FTurret& Turret, AActor& Owner)
	{
		if (not FRTSNetRole::GetIsConnectedClient(Owner))
		{
			return;
		}
		if (auto* const Gunner = Cast<AEmbeddedGrenadeLauncherTurret>(&Turret))
		{
			PlaceSandbags(*Gunner);
		}
		Turret.SetActorEnableCollision(false);
		TInlineComponentArray<UPrimitiveComponent*> Parts(&Turret, true);
		for (auto* const Part : Parts)
		{
			if (not IsValid(Part))
			{
				continue;
			}
			Part->SetGenerateOverlapEvents(false);
			Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Part->SetCanEverAffectNavigation(false);
		}
		FRTS_TeamColor::RefreshTeamColorForOwningPlayer(&Turret, FRTSPlayers::GetOwningPlayerOfActor(&Owner));
		DressCamo(Turret, Owner);
	}

	bool HasLamp(const FTurret& Turret)
	{
		return IsValid(Turret.FindComponentByTag<UStaticMeshComponent>(UTE_SperberNightSightKit::LampComponentName));
	}

	void Dress(FTurret& Turret, const uint8 Flags)
	{
		if ((Flags & Lamp) && not HasLamp(Turret))
		{
			const auto* const Kit = Defaults<UTE_SperberNightSightKit>(Turret, ETechnology::Tech_FieldKit_SperberNightSight);
			if (Kit && IsValid(Kit->GetLampMesh()))
			{
				Kit->MountLampOnTurret(&Turret);
			}
		}
		if ((Flags & Flame) && not Turret.ActorHasTag(FlameTag))
		{
			if (const auto* const Kit = FlameDefaults(Turret))
			{
				Kit->ApplyFlameColorToTurret(Turret);
			}
		}
	}

	void RestoreYard(ATankMaster& Tank, const bool bPresent)
	{
		auto* Yard = Tank.FindComponentByClass<URTSNetRecoveryYard>();
		if (not Yard)
		{
			Yard = NewObject<URTSNetRecoveryYard>(&Tank);
			if (not IsValid(Yard))
			{
				return;
			}
			Yard->RegisterComponent();
		}
		Yard->SetCrewPresent(bPresent);
	}

	void RestoreHarvester(ATankMaster& Tank)
	{
		auto* const Harvester = Tank.FindComponentByClass<UHarvester>();
		const auto* const Kit = Defaults<UTE_HarvesterSpeed>(Tank, ETechnology::Tech_HarvesterSpeed);
		if (not Harvester || not Kit || Harvester->ComponentHasTag(HarvestTag))
		{
			return;
		}
		Kit->ApplyAnimationRate(*Harvester);
	}

	void DressHull(ATankMaster& Tank, const uint8 Flags)
	{
		if ((Flags & Skirts) && not USchuerzenRackBonusSubsystem::GetHasRackSkirts(Tank))
		{
			USchuerzenRackBonusSubsystem::InstallSkirts(Tank);
		}
		if ((Flags & RecoveryYard) || Tank.FindComponentByClass<URTSNetRecoveryYard>())
		{
			RestoreYard(Tank, (Flags & RecoveryYard) != 0);
		}
		if (Flags & HarvestRate)
		{
			RestoreHarvester(Tank);
		}
		auto* const Prop = CellOn(Tank);
		if (Flags & Cell)
		{
			PlaceCell(Tank, Prop);
		}
		else if (IsValid(Prop))
		{
			Prop->SetVisibility(false);
		}
		if ((Flags & Armor) && not Tank.FindComponentByTag<UStaticMeshComponent>(ArmorTag))
		{
			if (const auto* const Kit = Defaults<UTE_LightRadixiteArmor>(Tank, ETechnology::Tech_LightTank_RadixiteArmor))
			{
				Kit->MountArmor(&Tank);
			}
		}
		if ((Flags & HullFlame) && not Tank.ActorHasTag(FlameTag))
		{
			if (const auto* const Kit = FlameDefaults(Tank))
			{
				Kit->ApplyFlameColorToTankHullWeapons(Tank);
			}
		}
	}

	// RemoveSingleSwap changes even the positions of untouched turrets. Name fixed sockets and rider
	// components separately so runtime child names and the order in which the kits arrived never matter.
	struct FMounts
	{
		TArray<FMount*> Riders;
		TArray<FTurret*> Fixed;
		TArray<FTurret*> Current;

		explicit FMounts(const AActor& Actor)
		{
			if (const auto* const Tank = Cast<ATankMaster>(&Actor))
			{
				Current = Tank->GetTurrets();
			}
			else if (const auto* const Expansion = Cast<ABuildingExpansion>(&Actor))
			{
				Current = Expansion->GetTurrets();
			}
			Actor.GetComponents<FMount>(Riders);
			Riders.Sort([](const FMount& Left, const FMount& Right)
			{
				return Left.GetFName().LexicalLess(Right.GetFName());
			});
			for (auto* const Turret : Current)
			{
				if (IsValid(Turret) && RiderIndex(Turret) == INDEX_NONE)
				{
					Fixed.Add(Turret);
				}
			}
			Fixed.Sort([](const FTurret& Left, const FTurret& Right)
			{
				return GetNameSafe(Left.GetParentComponent()) < GetNameSafe(Right.GetParentComponent());
			});
		}

		int32 RiderIndex(const FTurret* Turret) const
		{
			return Riders.IndexOfByPredicate([Turret](const FMount* Mount)
			{
				return Mount->GetMountedTurret() == Turret;
			});
		}

		bool Describe(FTurret* Turret, FSlot& Slot) const
		{
			if (not IsValid(Turret))
			{
				return false;
			}
			Slot.Flags = (HasLamp(*Turret) ? Lamp : 0) | (Turret->ActorHasTag(FlameTag) ? Flame : 0);
			const int32 Index = RiderIndex(Turret);
			if (Index == INDEX_NONE)
			{
				Slot.Index = uint8(Fixed.IndexOfByKey(Turret));
				return Slot.Index < MaxTurrets;
			}
			const int32 Pick = Riders[Index]->NetClassIndex();
			if (Index > MAX_uint8 || Pick < 0 || Pick > MAX_uint8)
			{
				return false;
			}
			Slot.Flags |= Rider;
			Slot.Index = uint8(Index);
			Slot.ClassIndex = uint8(Pick);
			return true;
		}

		bool Matches(const FLayout& Layout) const
		{
			int32 FixedCount = 0;
			for (const FSlot Slot : Layout.Slots)
			{
				const bool bRider = (Slot.Flags & Rider) != 0;
				FixedCount += bRider ? 0 : 1;
				if (bRider ? not Riders.IsValidIndex(Slot.Index) : not Fixed.IsValidIndex(Slot.Index))
				{
					return false;
				}
			}
			return FixedCount == Fixed.Num();
		}

		/** @return False when the unit does not have the host's fixed turrets, for example before a mode change. */
		bool Restore(AActor& Actor, const FLayout& Layout) const
		{
			if (not Matches(Layout))
			{
				return false;
			}
			for (int32 Index = 0; Index < Riders.Num(); ++Index)
			{
				const FSlot* const Slot = Layout.FindSlot(Index, Rider);
				Riders[Index]->NetCopy_SetClassIndex(Slot ? int32(Slot->ClassIndex) : INDEX_NONE);
			}
			TArray<FTurret*> Ordered;
			for (const FSlot Slot : Layout.Slots)
			{
				auto* const Turret = (Slot.Flags & Rider) ? Riders[Slot.Index]->GetMountedTurret() : Fixed[Slot.Index];
				if (not IsValid(Turret))
				{
					return false;
				}
				Dress(*Turret, Slot.Flags);
				Ordered.Add(Turret);
			}
			if (Current != Ordered)
			{
				FMount::NetCopy_Order(Actor, Ordered);
				RTSWeaponReplay::ReapplyMounts(Actor);
			}
			return true;
		}
	};

	constexpr uint8 KitMesh = 1;
	constexpr int32 SlotCount = FRTSNetSquadSlotId::MaxSlots;
	constexpr int32 LengthBytes = 1;
	static_assert(SlotCount + LengthBytes <= Capacity);

	using FSquadGuns = TStaticArray<AInfantryWeaponMaster*, SlotCount>;

	FSquadGuns GuestGuns(const ASquadController& Squad)
	{
		FSquadGuns Guns(InPlace, nullptr);
		const auto* const Start = FRTSMatchStart::Find(Squad.GetWorld());
		const auto* const Stream = Start ? Start->Channel.Get() : nullptr;
		if (not Stream)
		{
			return Guns;
		}
		const auto& Table = Stream->GetClientSquads().GetTable();
		for (int32 Index = 0; Index < Table.Num(); ++Index)
		{
			const auto& Row = Table.GetSoldier(Index);
			const auto* const Puppet = Cast<ASquadUnit>(Row.Puppet.Get());
			if (Puppet && Row.SlotId.GetIsValid() && Stream->GetClientSquads().FindSquadActor(Row.SlotId.SquadId) == &Squad)
			{
				Guns[Row.SlotId.Slot] = Puppet->GetInfantryWeapon();
			}
		}
		return Guns;
	}

	FSquadGuns HostGuns(const ASquadController& Squad)
	{
		FSquadGuns Guns(InPlace, nullptr);
		const auto* const Start = FRTSMatchStart::Find(Squad.GetWorld());
		const auto* const Stream = Start ? Start->Channel.Get() : nullptr;
		if (not Stream)
		{
			return Guns;
		}
		const auto& Host = Stream->GetHostSquads();
		const auto Soldiers = Squad.GetSquadUnitsForNetRoster();
		for (const auto* const Soldier : Soldiers)
		{
			if (not IsValid(Soldier) || Soldier->IsHidden() || not CanShare(*Soldier))
			{
				continue;
			}
			const auto* const Slot = Host.FindEventSlot(*Soldier);
			if (Slot && Slot->GetIsValid() && Host.GetRoster().GetIsSlotSentShown(Slot->SquadId, Slot->Slot))
			{
				Guns[Slot->Slot] = Soldier->GetInfantryWeapon();
			}
		}
		return Guns;
	}

	// The weapon's normal entry point checks local research and loads asynchronously. Read the Blueprint's
	// own two reflected properties so an ally's rifle can also be dressed during a paused rejoin.
	const FSoftObjectPtr* KitAsset(const AInfantryWeaponMaster& Gun)
	{
		const auto* const Property = FindFProperty<FSoftObjectProperty>(Gun.GetClass(), TEXT("FieldKitMesh"));
		return Property ? Property->ContainerPtrToValuePtr<FSoftObjectPtr>(&Gun) : nullptr;
	}

	bool HasKit(const AInfantryWeaponMaster& Gun)
	{
		if (Gun.GetHasFieldKitWeaponMesh() || not FRTSNetRole::GetIsConnectedClient(Gun))
		{
			return Gun.GetHasFieldKitWeaponMesh();
		}
		const auto* const Asset = KitAsset(Gun);
		return Asset && Asset->IsValid() && Asset->Get() == Gun.GetWeaponMesh();
	}

	void DressGun(AInfantryWeaponMaster& Gun, const uint8 Flags)
	{
		if ((Flags & Flame) && not Gun.ActorHasTag(FlameTag))
		{
			if (const auto* const Kit = FlameDefaults(Gun))
			{
				Kit->ApplyFlameColorToInfantryWeapon(Gun);
			}
		}
		if (not (Flags & KitMesh) || HasKit(Gun))
		{
			return;
		}
		const auto* const Asset = KitAsset(Gun);
		auto* const Mesh = Asset ? Cast<UStaticMesh>(Asset->LoadSynchronous()) : nullptr;
		const auto* const Property = FindFProperty<FObjectPropertyBase>(Gun.GetClass(), TEXT("WeaponMesh"));
		auto* const Component = Property
			? Cast<UStaticMeshComponent>(Property->GetObjectPropertyValue_InContainer(&Gun)) : nullptr;
		if (not IsValid(Component) || not IsValid(Mesh))
		{
			return;
		}
		Component->SetStaticMesh(Mesh);
	}

	int32 ReadSquad(const ASquadController& Squad, const TArrayView<uint8> Out)
	{
		if (Out.Num() < SlotCount + LengthBytes)
		{
			return 0;
		}
		const auto Guns = FRTSNetRole::GetIsConnectedClient(Squad) ? GuestGuns(Squad) : HostGuns(Squad);
		int32 Size = LengthBytes;
		for (int32 Index = 0; Index < SlotCount; ++Index)
		{
			const auto* const Gun = Guns[Index];
			const uint8 Flags = IsValid(Gun) ? (HasKit(*Gun) ? KitMesh : 0) | (Gun->ActorHasTag(FlameTag) ? Flame : 0) : 0;
			Out[LengthBytes + Index] = Flags;
			if (Flags)
			{
				Size = LengthBytes + Index + 1;
			}
		}
		Out[0] = uint8(Size - LengthBytes);
		return Size;
	}

	void RestoreSquad(ASquadController& Squad, const TConstArrayView<uint8> Bytes)
	{
		if (Bytes.IsEmpty() || Bytes[0] > SlotCount || Bytes.Num() != Bytes[0] + LengthBytes)
		{
			return;
		}
		auto* Copy = Squad.FindComponentByClass<URTSNetSquadFittings>();
		if (not Copy && Bytes[0])
		{
			Copy = NewObject<URTSNetSquadFittings>(&Squad);
			if (not IsValid(Copy))
			{
				return;
			}
			Copy->RegisterComponent();
		}
		if (Copy)
		{
			Copy->Show(Bytes);
		}
	}

	// Client: what the host sent last for a vehicle. A rejoin reads this back, so a part that could not be
	// mounted here is only a missing part and never a refused rejoin.
	TMap<TWeakObjectPtr<const AActor>, TArray<uint8>> Received;

	void Remember(const AActor& Actor, const TConstArrayView<uint8> Bytes)
	{
		for (auto It = Received.CreateIterator(); It; ++It)
		{
			if (not It.Key().IsValid())
			{
				It.RemoveCurrent();
			}
		}
		Received.Add(TWeakObjectPtr<const AActor>(&Actor), TArray<uint8>(Bytes.GetData(), Bytes.Num()));
	}

	bool GetWaitsForSkirts(const AActor& Tank)
	{
		// The fittings of a hostile vehicle are not told.
		if (not FRTSNetRole::GetIsConnectedClient(Tank) || Received.Contains(TWeakObjectPtr<const AActor>(&Tank))
			|| FRTSPlayers::IsHostileToHuman(FRTSPlayers::GetOwningPlayerOfActor(&Tank)))
		{
			return false;
		}
		constexpr float LongestWaitSeconds = 5.f;
		if (Tank.GetGameTimeSinceCreation() > LongestWaitSeconds)
		{
			return false;
		}
		TInlineComponentArray<UStaticMeshComponent*> Meshes(&Tank);
		return Meshes.ContainsByPredicate([](const UStaticMeshComponent* const Mesh)
		{
			return IsValid(Mesh) && USchuerzenRackBonusSubsystem::GetHasPanelHull(Mesh->GetStaticMesh());
		});
	}

	int32 ReadReceived(const AActor& Actor, const TArrayView<uint8> Out)
	{
		const auto* const Bytes = Received.Find(TWeakObjectPtr<const AActor>(&Actor));
		if (not Bytes || Bytes->Num() > Out.Num())
		{
			return 0;
		}
		FMemory::Memcpy(Out.GetData(), Bytes->GetData(), Bytes->Num());
		return Bytes->Num();
	}

	int32 Capture(const AActor& Actor, const TArrayView<uint8> Out)
	{
		if (const auto* const Squad = Cast<ASquadController>(&Actor))
		{
			return ReadSquad(*Squad, Out);
		}
		if (not Actor.IsA<ATankMaster>() && not Actor.IsA<ABuildingExpansion>())
		{
			return 0;
		}
		const auto* const Swap = Actor.FindComponentByClass<UTurretSwapComp>();
		const FMounts Mounts(Actor);
		FLayout Layout;
		const auto* const Prop = CellOn(Actor);
		const auto* const Crew = Actor.FindComponentByClass<URecoveryCrewComponent>();
		const auto* const Yard = Actor.FindComponentByClass<URTSNetRecoveryYard>();
		const bool bPresent = Crew ? Crew->GetCrewState() != ERecoveryCrewState::NoCrew : Yard && Yard->HasCrew();
		Layout.Flags = (IsValid(Prop) && Prop->IsVisible() ? Cell : 0)
			| (Actor.FindComponentByTag<UStaticMeshComponent>(ArmorTag) ? Armor : 0)
			| (bPresent ? RecoveryYard : 0)
			| (Actor.FindComponentByTag<UHarvester>(HarvestTag) ? HarvestRate : 0)
			| (USchuerzenRackBonusSubsystem::GetHasRackSkirts(Actor) ? Skirts : 0)
			| (Actor.ActorHasTag(FlameTag) ? HullFlame : 0) | (Swap && Swap->NetVariant() == Alternate ? Swapped : 0);
		for (auto* const Turret : Mounts.Current)
		{
			if (not Mounts.Describe(Turret, Layout.Slots.AddDefaulted_GetRef()))
			{
				return 0;
			}
		}
		// An empty set clears the last visible part. Zero bytes would leave the sender's previous row alive.
		return Layout.Pack(Out);
	}

	void Proof(const AActor& Actor, const TConstArrayView<uint8> Bytes)
	{
		// Polling observes successful mounts, including deferred ones. Log each transition only once.
		static TMap<TWeakObjectPtr<const AActor>, FString> Last;
		const TWeakObjectPtr<const AActor> Key(&Actor);
		const FString Value = BytesToHex(Bytes.GetData(), Bytes.Num());
		if (Last.FindRef(Key) == Value)
		{
			return;
		}
		for (auto It = Last.CreateIterator(); It; ++It)
		{
			if (not It.Key().IsValid())
			{
				It.RemoveCurrent();
			}
		}
		Last.Add(Key, Value);
		FRTSNetCues::Proof(&Actor, TEXT("fittings"), Value);
	}

	int32 Read(const AActor& Actor, const uint8, const TArrayView<uint8> Out)
	{
		if (Actor.IsA<ASquadController>() && FRTSNetRole::GetIsConnectedClient(Actor))
		{
			if (const auto* const Copy = Actor.FindComponentByClass<URTSNetSquadFittings>())
			{
				return Copy->Read(Out);
			}
			if (Out.IsEmpty())
			{
				return 0;
			}
			Out[0] = 0;
			return LengthBytes;
		}
		if (not Actor.IsA<ASquadController>() && not Actor.IsA<ATankMaster>() && not Actor.IsA<ABuildingExpansion>())
		{
			return 0;
		}
		if (FRTSNetRole::GetIsConnectedClient(Actor))
		{
			return ReadReceived(Actor, Out);
		}
		if (not CanShare(Actor))
		{
			return 0;
		}
		const int32 Size = Capture(Actor, Out);
		if (Size && FRTSNetCues::GetIsProofOn())
		{
			Proof(Actor, Out.Left(Size));
		}
		return Size;
	}

	void ProveDisplayed(const AActor& Actor, TConstArrayView<uint8> Bytes);
	void RestoreVehicle(AActor& Actor, TConstArrayView<uint8> Bytes);

	// Client: layouts that wait for turrets which a mode change still has to add or remove here.
	struct FRetry
	{
		FTimerHandle Timer;
		int32 Tries = 0;
	};
	TMap<TWeakObjectPtr<const AActor>, FRetry> Retries;

	void Retry(AActor& Actor)
	{
		const auto* const Known = Received.Find(TWeakObjectPtr<const AActor>(&Actor));
		if (not Known)
		{
			return;
		}
		// Restoring stores the bytes again.
		const TArray<uint8> Bytes = *Known;
		RestoreVehicle(Actor, Bytes);
		ProveDisplayed(Actor, Bytes);
	}

	void RetryLater(AActor& Actor)
	{
		constexpr float RetrySeconds = 0.25f;
		constexpr int32 MaxTries = 40;
		for (auto It = Retries.CreateIterator(); It; ++It)
		{
			if (not It.Key().IsValid())
			{
				It.RemoveCurrent();
			}
		}
		FRetry& Waiting = Retries.FindOrAdd(TWeakObjectPtr<const AActor>(&Actor));
		if (Waiting.Tries >= MaxTries)
		{
			return;
		}
		++Waiting.Tries;
		const TWeakObjectPtr<AActor> Weak(&Actor);
		Actor.GetWorldTimerManager().SetTimer(Waiting.Timer, FTimerDelegate::CreateLambda([Weak]()
		{
			if (Weak.IsValid())
			{
				Retry(*Weak);
			}
		}), RetrySeconds, false);
	}

	void RestoreVehicle(AActor& Actor, const TConstArrayView<uint8> Bytes)
	{
		FLayout Layout;
		if (not Layout.Unpack(Bytes))
		{
			return;
		}
		Remember(Actor, Bytes);
		if (auto* const Swap = Actor.FindComponentByClass<UTurretSwapComp>())
		{
			if (Swap->NetVariant() != ((Layout.Flags & Swapped) ? Alternate : Original))
			{
				Swap->WaitForVariant(Bytes);
				return;
			}
			Swap->ClearPendingFittings();
		}
		if (auto* const Tank = Cast<ATankMaster>(&Actor))
		{
			DressHull(*Tank, Layout.Flags);
		}
		const FMounts Mounts(Actor);
		if (not Mounts.Restore(Actor, Layout))
		{
			RetryLater(Actor);
			return;
		}
		Retries.Remove(TWeakObjectPtr<const AActor>(&Actor));
	}

	void Apply(AActor& Actor, const TConstArrayView<uint8> Bytes, const float)
	{
		if (not FRTSNetRole::GetIsConnectedClient(Actor))
		{
			return;
		}
		if (auto* const Squad = Cast<ASquadController>(&Actor))
		{
			RestoreSquad(*Squad, Bytes);
		}
		else if (Actor.IsA<ATankMaster>() || Actor.IsA<ABuildingExpansion>())
		{
			Retries.Remove(TWeakObjectPtr<const AActor>(&Actor));
			RestoreVehicle(Actor, Bytes);
		}
		ProveDisplayed(Actor, Bytes);
	}

	void ProveDisplayed(const AActor& Actor, const TConstArrayView<uint8> Bytes)
	{
		if (not FRTSNetCues::GetIsProofOn() || not IsValid(&Actor))
		{
			return;
		}
		uint8 Actual[Capacity] = {};
		const int32 Size = Capture(Actor, MakeArrayView(Actual));
		if (Size && Size == Bytes.Num() && FMemory::Memcmp(Bytes.GetData(), Actual, Size) == 0)
		{
			Proof(Actor, MakeArrayView(Actual, Size));
		}
	}

	const bool Registered = []
	{
		FRTSNetLookFields::Register(ERTSNetLookField::Fittings, Read, Apply);
		return true;
	}();
}

URTSNetSquadFittings::URTSNetSquadFittings()
{
	constexpr float CheckSeconds = 0.25f;
	PrimaryComponentTick.TickInterval = CheckSeconds;
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

void URTSNetSquadFittings::Show(const TConstArrayView<uint8> Bytes)
{
	if (Bytes.IsEmpty() || Bytes[0] > RTSNetFittings::SlotCount || Bytes.Num() != Bytes[0] + RTSNetFittings::LengthBytes)
	{
		return;
	}
	M_Received.Reset();
	M_Received.Append(Bytes.GetData(), Bytes.Num());
	DressAvailableWeapons();
}

int32 URTSNetSquadFittings::Read(const TArrayView<uint8> Out) const
{
	if (M_Received.IsEmpty() || M_Received.Num() > Out.Num())
	{
		return 0;
	}
	FMemory::Memcpy(Out.GetData(), M_Received.GetData(), M_Received.Num());
	return M_Received.Num();
}

void URTSNetSquadFittings::DressAvailableWeapons()
{
	auto* const Squad = Cast<ASquadController>(GetOwner());
	if (not IsValid(Squad) || M_Received.IsEmpty() || not FRTSNetRole::GetIsConnectedClient(*this))
	{
		SetComponentTickEnabled(false);
		return;
	}
	// Rejoin builds all puppets before applying Looks. In live play a soldier can still come, or pick up another
	// weapon that needs the same parts, so a squad with parts keeps checking.
	const auto Guns = RTSNetFittings::GuestGuns(*Squad);
	bool bMissing = false;
	bool bHasParts = false;
	for (int32 Index = 0; Index < M_Received[0]; ++Index)
	{
		const uint8 Flags = M_Received[Index + RTSNetFittings::LengthBytes];
		if (not Flags)
		{
			continue;
		}
		bHasParts = true;
		if (not IsValid(Guns[Index]))
		{
			bMissing = true;
			continue;
		}
		RTSNetFittings::DressGun(*Guns[Index], Flags);
	}
	if (not bMissing && IsComponentTickEnabled())
	{
		RTSNetFittings::ProveDisplayed(*Squad, M_Received);
	}
	SetComponentTickEnabled(bHasParts);
}

void URTSNetSquadFittings::TickComponent(const float DeltaTime, const ELevelTick TickType,
	FActorComponentTickFunction* TickFunction)
{
	Super::TickComponent(DeltaTime, TickType, TickFunction);
	DressAvailableWeapons();
}

void URTSNetRecoveryYard::SetCrewPresent(const bool bPresent)
{
	auto* const Factory = GetOwner();
	auto* const Selection = IsValid(Factory) ? Factory->FindComponentByClass<USelectionComponent>() : nullptr;
	if (Selection && not Selection->OnUnitSelected.IsBoundToObject(this))
	{
		Selection->OnUnitSelected.AddUObject(this, &URTSNetRecoveryYard::Refresh);
		Selection->OnUnitDeselected.AddUObject(this, &URTSNetRecoveryYard::Hide);
	}
	bM_Present = bPresent;
	Refresh();
}

void URTSNetRecoveryYard::Refresh()
{
	auto* const Factory = GetOwner();
	const auto* const Selection = IsValid(Factory) ? Factory->FindComponentByClass<USelectionComponent>() : nullptr;
	if (not bM_Present || not Selection || not Selection->GetIsSelected() || Factory->IsHidden())
	{
		Hide();
		return;
	}
	if (M_RadiusId > 0 || not GetWorld())
	{
		return;
	}
	auto* const Pool = GetWorld()->GetSubsystem<URTSRadiusPoolSubsystem>();
	const auto* const Kit = RTSNetFittings::Defaults<UTE_RecoveryCrewKit>(*Factory, ETechnology::Tech_FieldKit_RecoveryCrews);
	if (not Pool || not Kit)
	{
		return;
	}
	const auto& Settings = Kit->GetCrewSettings();
	M_RadiusId = Pool->CreateRTSRadius(Factory->GetActorLocation(), Settings.RepairRadiusCm, Settings.YardRadiusType);
}

void URTSNetRecoveryYard::Hide()
{
	auto* const Pool = GetWorld() ? GetWorld()->GetSubsystem<URTSRadiusPoolSubsystem>() : nullptr;
	if (Pool && M_RadiusId > 0)
	{
		Pool->HideRTSRadiusById(M_RadiusId);
	}
	M_RadiusId = INDEX_NONE;
}

void URTSNetRecoveryYard::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Hide();
	Super::EndPlay(EndPlayReason);
}
