// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Game/Net/State/RTSNetComponentLooks.h"
#include "RTS_Survival/Units/Tanks/WreckTurretToss/WreckPartFlightComponent.h"
#include "RTS_Survival/Units/Tanks/WreckTurretToss/WreckTurretTossComponent.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"
#include "RTS_Survival/Game/Net/State/RTSNetUnitId.h"

namespace RTSNetComponentLooksPrivate
{
	const FName SlotTag(TEXT("RTSNetRuntimeMesh"));
	// A component that sits this close to where its class puts it is where its class puts it.
	constexpr double RelativeLocationToleranceCm = 1.0;
	constexpr double RelativeScaleTolerance = 0.002;

	void AppendNumber(TArray<uint8>& InOutBytes, const uint32 Value)
	{
		uint8 NumberBytes[FRTSNetUnitIdWire::MaxBytes];
		FRTSNetUnitId Number;
		Number.Value = Value;
		InOutBytes.Append(NumberBytes, FRTSNetUnitIdWire::Write(Number, NumberBytes));
	}

	void AppendUint16(TArray<uint8>& InOutBytes, const uint16 Value)
	{
		InOutBytes.Add(static_cast<uint8>(Value & 0xFF));
		InOutBytes.Add(static_cast<uint8>(Value >> 8));
	}

	bool TryReadNumber(const uint8* Bytes, const int32 NumBytes, int32& InOutOffset, uint32& OutValue)
	{
		FRTSNetUnitId Number;
		int32 NumNumberBytes = 0;
		if (not FRTSNetUnitIdWire::TryRead(Bytes + InOutOffset, NumBytes - InOutOffset, Number, NumNumberBytes)
			|| Number.Value > MAX_uint32)
		{
			return false;
		}
		InOutOffset += NumNumberBytes;
		OutValue = static_cast<uint32>(Number.Value);
		return true;
	}

	bool TryReadUint16(const uint8* Bytes, const int32 NumBytes, int32& InOutOffset, uint16& OutValue)
	{
		if (NumBytes - InOutOffset < 2)
		{
			return false;
		}
		OutValue = static_cast<uint16>(Bytes[InOutOffset] | (Bytes[InOutOffset + 1] << 8));
		InOutOffset += 2;
		return true;
	}

	bool TryReadThree(const uint8* Bytes, const int32 NumBytes, int32& InOutOffset, const bool bIsSigned, FIntVector& OutValue)
	{
		uint16 Values[3] = {0, 0, 0};
		for (uint16& Value : Values)
		{
			if (not TryReadUint16(Bytes, NumBytes, InOutOffset, Value))
			{
				return false;
			}
		}
		OutValue = bIsSigned
			           ? FIntVector(static_cast<int16>(Values[0]), static_cast<int16>(Values[1]), static_cast<int16>(Values[2]))
			           : FIntVector(Values[0], Values[1], Values[2]);
		return true;
	}

	int32 ClampOffset(const double Centimetres)
	{
		return FMath::Clamp(FMath::RoundToInt32(Centimetres), -FRTSNetComponentLookWire::LargestOffsetCm,
		                    FRTSNetComponentLookWire::LargestOffsetCm);
	}

	int32 ClampScale(const double Scale)
	{
		return FMath::Clamp(FMath::RoundToInt32(Scale * 1000.0), 0, 65535);
	}

	/** @return Whether the object is an asset both sides can load by its path: not made at runtime. */
	bool GetIsAsset(const UObject* Object)
	{
		return Object != nullptr && Object->IsAsset();
	}
	bool ReadComponent(const AActor& Actor, const UStaticMeshComponent* const Component, const bool bReadsFirstMaterial,
	                   const FRTSNetComponentLookPaths& Paths, FRTSNetComponentLook& Look)
	{
		if (not IsValid(Component) || (Component->IsSimulatingPhysics() && Actor.FindComponentByClass<UWreckPartFlightComponent>()))
		{
			return false;
		}
		// What the class gives the component: its template in the class, or the bare component class for one
		// that was made during play.
		const UStaticMeshComponent* const Archetype = Cast<UStaticMeshComponent>(Component->GetArchetype());
		if (Archetype == nullptr)
		{
			return false;
		}
		UStaticMesh* const Mesh = Component->GetStaticMesh();
		const bool bHasOtherMesh = Mesh != Archetype->GetStaticMesh() && GetIsAsset(Mesh);
		if (bHasOtherMesh)
		{
			Look.MeshNumber = Paths.GetNumber(Mesh->GetPathName());
		}
		const bool bIsRoot = Component == Actor.GetRootComponent();
		// The root's place is the actor's, which the state carries.
		if (not bIsRoot)
		{
			Look.bByIndex = Component->CreationMethod == EComponentCreationMethod::Instance
				|| (Component->CreationMethod != EComponentCreationMethod::SimpleConstructionScript
					&& not Component->HasAnyFlags(RF_DefaultSubObject) && Archetype->HasAnyFlags(RF_ClassDefaultObject));
			Look.bActorSpace = Look.bByIndex || Component->GetAttachParent() == nullptr || Component->IsSimulatingPhysics();
			const FTransform Pose = Look.bActorSpace
				? Component->GetComponentTransform().GetRelativeTransform(Actor.GetActorTransform())
				: Component->GetRelativeTransform();
			if (Look.bActorSpace)
			{
				const FRotator Rotation = Pose.Rotator();
				Look.RotationShort = FIntVector(FRotator::CompressAxisToShort(Rotation.Pitch),
					FRotator::CompressAxisToShort(Rotation.Yaw), FRotator::CompressAxisToShort(Rotation.Roll));
			}
			const FVector RelativeLocation = Pose.GetLocation();
			const FVector RelativeScale = Pose.GetScale3D();
			Look.bHasRelativeLocation = not RelativeLocation.Equals(Archetype->GetRelativeLocation(), RelativeLocationToleranceCm);
			Look.bHasRelativeScale = not RelativeScale.Equals(Archetype->GetRelativeScale3D(), RelativeScaleTolerance);
			Look.RelativeLocationCm = FIntVector(ClampOffset(RelativeLocation.X), ClampOffset(RelativeLocation.Y),
			                                     ClampOffset(RelativeLocation.Z));
			Look.RelativeScaleMilli = FIntVector(ClampScale(RelativeScale.X), ClampScale(RelativeScale.Y),
			                                     ClampScale(RelativeScale.Z));
		}
		if (bReadsFirstMaterial && Mesh != nullptr && Component->GetNumMaterials() > 0)
		{
			UMaterialInterface* const Shown = Component->GetMaterial(0);
			const bool bIsOwnMaterial = Shown == Mesh->GetMaterial(0);
			Look.bClearsMaterial = bIsOwnMaterial;
			if (not bIsOwnMaterial && GetIsAsset(Shown))
			{
				Look.MaterialNumber = Paths.GetNumber(Shown->GetPathName());
			}
		}
		const bool bDiffers = Look.bActorSpace || Look.MeshNumber != 0 || Look.MaterialNumber != 0 || Look.bHasRelativeLocation
			|| Look.bHasRelativeScale || (Look.bClearsMaterial && bHasOtherMesh);
		if (not bDiffers)
		{
			return false;
		}
		// A component that is told at all is told with its place and size: one that rose back to where its class
		// puts it would otherwise stay, on the copy, where the last look left it.
		Look.bHasRelativeLocation = not bIsRoot;
		Look.bHasRelativeScale = not bIsRoot;
		return true;
	}

	FName SlotName(const uint32 Slot)
	{
		return FName(*FString::Printf(TEXT("RTSNetMesh_%u"), Slot));
	}

	void HideUnusedSlots(const TInlineComponentArray<UStaticMeshComponent*>& Components,
	                     const TArray<FRTSNetComponentLook>& Looks)
	{
		for (UStaticMeshComponent* const Existing : Components)
		{
			if (not Existing->ComponentHasTag(SlotTag))
			{
				continue;
			}
			const bool bPresent = Looks.ContainsByPredicate([Existing](const FRTSNetComponentLook& Look)
			{
				return Look.bByIndex && Existing->GetFName() == SlotName(Look.NameNumber);
			});
			if (not bPresent)
			{
				Existing->SetVisibility(false);
			}
		}
	}

	void ShowComponent(AActor& Copy, UStaticMeshComponent* const Component, const FRTSNetComponentLook& Look,
	                   UStaticMesh* const Mesh, UMaterialInterface* const Material)
	{
		if (Mesh != nullptr && Component->GetStaticMesh() != Mesh)
		{
			Component->SetStaticMesh(Mesh);
		}
		if (Material != nullptr)
		{
			Component->SetMaterial(0, Material);
		}
		else if (Look.bClearsMaterial && Component->GetNumMaterials() > 0)
		{
			// Without an override the slot shows the mesh's own material.
			Component->SetMaterial(0, nullptr);
		}
		if (Look.bByIndex && not Component->IsVisible())
		{
			Component->SetVisibility(true);
		}
		if (UWreckPartFlightComponent::NetCopy_BlendSettledPart(*Component, Look))
		{
			return;
		}
		if (Look.bActorSpace && Component != Copy.GetRootComponent() && Copy.GetRootComponent() != nullptr)
		{
			Component->SetMobility(EComponentMobility::Movable);
			if (Component->GetAttachParent() != Copy.GetRootComponent())
			{
				Component->AttachToComponent(Copy.GetRootComponent(), FAttachmentTransformRules::KeepWorldTransform);
			}
			Component->SetRelativeRotation(FRotator(FRotator::DecompressAxisFromShort(Look.RotationShort.X),
				FRotator::DecompressAxisFromShort(Look.RotationShort.Y), FRotator::DecompressAxisFromShort(Look.RotationShort.Z)));
		}
		if (Look.bHasRelativeLocation)
		{
			Component->SetRelativeLocation(FVector(Look.RelativeLocationCm.X, Look.RelativeLocationCm.Y, Look.RelativeLocationCm.Z));
		}
		if (Look.bHasRelativeScale)
		{
			Component->SetRelativeScale3D(FVector(Look.RelativeScaleMilli.X / 1000.0, Look.RelativeScaleMilli.Y / 1000.0,
			                                      Look.RelativeScaleMilli.Z / 1000.0));
		}
	}

}

bool FRTSNetComponentLook::operator==(const FRTSNetComponentLook& Other) const
{
	return bByIndex == Other.bByIndex && bActorSpace == Other.bActorSpace && RotationShort == Other.RotationShort
		&& NameNumber == Other.NameNumber && MeshNumber == Other.MeshNumber && MaterialNumber == Other.MaterialNumber
		&& bClearsMaterial == Other.bClearsMaterial && bHasRelativeLocation == Other.bHasRelativeLocation
		&& RelativeLocationCm == Other.RelativeLocationCm && bHasRelativeScale == Other.bHasRelativeScale
		&& RelativeScaleMilli == Other.RelativeScaleMilli;
}

void FRTSNetComponentLookWire::Write(const TArray<FRTSNetComponentLook>& Looks, TArray<uint8>& OutBytes)
{
	using namespace RTSNetComponentLooksPrivate;
	OutBytes.Reset();
	const int32 NumLooks = FMath::Min(Looks.Num(), MaxLooks);
	if (NumLooks <= 0)
	{
		return;
	}
	OutBytes.Add(static_cast<uint8>(NumLooks));
	for (int32 Index = 0; Index < NumLooks; ++Index)
	{
		const FRTSNetComponentLook& Look = Looks[Index];
		const bool bHasMaterial = Look.MaterialNumber != 0;
		uint8 Flags = 0;
		Flags |= Look.MeshNumber != 0 ? FlagHasMesh : 0;
		Flags |= bHasMaterial ? FlagHasMaterial : 0;
		Flags |= Look.bClearsMaterial && not bHasMaterial ? FlagClearsMaterial : 0;
		Flags |= Look.bHasRelativeLocation ? FlagHasRelativeLocation : 0;
		Flags |= Look.bHasRelativeScale ? FlagHasRelativeScale : 0;
		Flags |= Look.bByIndex ? FlagByIndex : 0;
		Flags |= Look.bActorSpace ? FlagActorSpace : 0;
		OutBytes.Add(Flags);
		AppendNumber(OutBytes, Look.NameNumber);
		if (Look.MeshNumber != 0)
		{
			AppendNumber(OutBytes, Look.MeshNumber);
		}
		if (bHasMaterial)
		{
			AppendNumber(OutBytes, Look.MaterialNumber);
		}
		if (Look.bHasRelativeLocation)
		{
			AppendUint16(OutBytes, static_cast<uint16>(static_cast<int16>(Look.RelativeLocationCm.X)));
			AppendUint16(OutBytes, static_cast<uint16>(static_cast<int16>(Look.RelativeLocationCm.Y)));
			AppendUint16(OutBytes, static_cast<uint16>(static_cast<int16>(Look.RelativeLocationCm.Z)));
		}
		if (Look.bHasRelativeScale)
		{
			AppendUint16(OutBytes, static_cast<uint16>(Look.RelativeScaleMilli.X));
			AppendUint16(OutBytes, static_cast<uint16>(Look.RelativeScaleMilli.Y));
			AppendUint16(OutBytes, static_cast<uint16>(Look.RelativeScaleMilli.Z));
		}
		if (Look.bActorSpace)
		{
			AppendUint16(OutBytes, static_cast<uint16>(Look.RotationShort.X));
			AppendUint16(OutBytes, static_cast<uint16>(Look.RotationShort.Y));
			AppendUint16(OutBytes, static_cast<uint16>(Look.RotationShort.Z));
		}
	}
}

bool FRTSNetComponentLookWire::TryRead(const uint8* Bytes, const int32 NumBytes, TArray<FRTSNetComponentLook>& OutLooks)
{
	using namespace RTSNetComponentLooksPrivate;
	OutLooks.Reset();
	if (NumBytes == 0)
	{
		return true;
	}
	if (Bytes == nullptr || Bytes[0] == 0 || Bytes[0] > MaxLooks)
	{
		return false;
	}
	int32 Offset = 1;
	for (int32 Index = 0; Index < Bytes[0]; ++Index)
	{
		if (Offset >= NumBytes)
		{
			OutLooks.Reset();
			return false;
		}
		const uint8 Flags = Bytes[Offset++];
		FRTSNetComponentLook Look;
		bool bWasRead = (Flags & ~KnownFlags) == 0 && TryReadNumber(Bytes, NumBytes, Offset, Look.NameNumber);
		bWasRead = bWasRead && ((Flags & FlagHasMesh) == 0 || TryReadNumber(Bytes, NumBytes, Offset, Look.MeshNumber));
		bWasRead = bWasRead && ((Flags & FlagHasMaterial) == 0 || TryReadNumber(Bytes, NumBytes, Offset, Look.MaterialNumber));
		Look.bClearsMaterial = (Flags & FlagClearsMaterial) != 0;
		Look.bHasRelativeLocation = (Flags & FlagHasRelativeLocation) != 0;
		Look.bHasRelativeScale = (Flags & FlagHasRelativeScale) != 0;
		bWasRead = bWasRead && (not Look.bHasRelativeLocation || TryReadThree(Bytes, NumBytes, Offset, true, Look.RelativeLocationCm));
		bWasRead = bWasRead && (not Look.bHasRelativeScale || TryReadThree(Bytes, NumBytes, Offset, false, Look.RelativeScaleMilli));
		Look.bByIndex = (Flags & FlagByIndex) != 0;
		Look.bActorSpace = (Flags & FlagActorSpace) != 0;
		bWasRead = bWasRead && (not Look.bByIndex || (Look.NameNumber > 0 && Look.NameNumber <= MaxLooks))
			&& (not Look.bActorSpace || TryReadThree(Bytes, NumBytes, Offset, false, Look.RotationShort));
		if (not bWasRead)
		{
			OutLooks.Reset();
			return false;
		}
		OutLooks.Add(Look);
	}
	if (Offset != NumBytes)
	{
		OutLooks.Reset();
		return false;
	}
	return true;
}

void FRTSNetComponentLooks::ReadFrom(const AActor& Actor, const bool bReadsFirstMaterial,
                                     const FRTSNetComponentLookPaths& Paths, TArray<FRTSNetComponentLook>& OutLooks,
                                     TArray<uint32>& OutPathNumbers)
{
	using namespace RTSNetComponentLooksPrivate;
	OutLooks.Reset();
	TInlineComponentArray<UStaticMeshComponent*> Components(&Actor);
	// A detached turret has to fit even on a hull with many wheels.
	if (Components.Num() > FRTSNetComponentLookWire::MaxLooks)
	{
		const UWreckTurretTossComponent* const Toss = Actor.FindComponentByClass<UWreckTurretTossComponent>();
		const FName Turret = Toss != nullptr ? Toss->GetTossedTurretName() : NAME_None;
		Components.StableSort([Turret](const UStaticMeshComponent& Left, const UStaticMeshComponent& Right)
		{
			if ((Left.GetFName() == Turret) != (Right.GetFName() == Turret))
			{
				return Left.GetFName() == Turret;
			}
			return Left.GetAttachParent() == nullptr && Right.GetAttachParent() != nullptr;
		});
	}
	uint32 RuntimeSlot = 0;
	for (const UStaticMeshComponent* const Component : Components)
	{
		if (OutLooks.Num() >= FRTSNetComponentLookWire::MaxLooks)
		{
			break;
		}
		FRTSNetComponentLook Look;
		if (not ReadComponent(Actor, Component, bReadsFirstMaterial, Paths, Look))
		{
			continue;
		}
		if (Look.bByIndex)
		{
			Look.NameNumber = ++RuntimeSlot;
		}
		else
		{
			Look.NameNumber = Paths.GetNumber(Component->GetName());
			OutPathNumbers.Add(Look.NameNumber);
		}
		if (Look.MeshNumber != 0)
		{
			OutPathNumbers.Add(Look.MeshNumber);
		}
		if (Look.MaterialNumber != 0)
		{
			OutPathNumbers.Add(Look.MaterialNumber);
		}
		OutLooks.Add(Look);
	}
}

bool FRTSNetComponentLooks::ApplyTo(AActor& Copy, const TArray<FRTSNetComponentLook>& Looks,
                                    const FRTSNetComponentLookPaths& Paths)
{
	bool bAllApplied = true;
	TInlineComponentArray<UStaticMeshComponent*> Components(&Copy);
	// A later snapshot may have fewer runtime components (for example after landing).
	RTSNetComponentLooksPrivate::HideUnusedSlots(Components, Looks);
	for (const FRTSNetComponentLook& Look : Looks)
	{
		const FString* const Text = Look.bByIndex ? nullptr : Paths.FindText(Look.NameNumber);
		if (not Look.bByIndex && Text == nullptr)
		{
			bAllApplied = false;
			continue;
		}
		const FName Name = Look.bByIndex ? RTSNetComponentLooksPrivate::SlotName(Look.NameNumber) : FName(**Text);
		UStaticMeshComponent** const Found = Components.FindByPredicate([Name](const UStaticMeshComponent* Component)
		{
			return Component != nullptr && Component->GetFName() == Name;
		});
		UStaticMesh* const Mesh = Look.MeshNumber != 0 ? Cast<UStaticMesh>(Paths.FindLoaded(Look.MeshNumber)) : nullptr;
		UMaterialInterface* const Material =
			Look.MaterialNumber != 0 ? Cast<UMaterialInterface>(Paths.FindLoaded(Look.MaterialNumber)) : nullptr;
		if ((Look.MeshNumber != 0 && Mesh == nullptr) || (Look.MaterialNumber != 0 && Material == nullptr))
		{
			bAllApplied = false;
			continue;
		}
		UStaticMeshComponent* Component = Found != nullptr ? *Found : nullptr;
		if (Component == nullptr)
		{
			// The host made this component during play (the class has none of that name): the copy gets one
			// to look at, under its root, that nothing collides with.
			if (Mesh == nullptr || Copy.GetRootComponent() == nullptr)
			{
				continue;
			}
			Component = NewObject<UStaticMeshComponent>(&Copy, Name);
			if (Look.bByIndex)
			{
				Component->ComponentTags.Add(RTSNetComponentLooksPrivate::SlotTag);
			}
			Component->SetMobility(EComponentMobility::Movable);
			Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Component->SetCanEverAffectNavigation(false);
			Component->SetupAttachment(Copy.GetRootComponent());
			Component->RegisterComponent();
			Copy.AddInstanceComponent(Component);
			Components.Add(Component);
		}
		RTSNetComponentLooksPrivate::ShowComponent(Copy, Component, Look, Mesh, Material);
	}
	return bAllApplied;
}
