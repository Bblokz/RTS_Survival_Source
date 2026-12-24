// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderSquadModel.h"

#include "Components/CapsuleComponent.h"
#include "GameFramework/Character.h"
#include "RTS_Survival/Units/SquadController.h"
#include "UObject/UnrealType.h"

namespace WorldBuilderSquadModelPrivate
{
	// Protected settings of the squad classes, so they are read by name.
	const FName SoldiersName(TEXT("SquadUnitClasses"));
	const FName GunName(TEXT("TeamWeaponClass"));
	constexpr int32 SoldiersPerRow = 4;
	constexpr double SoldierSpacingCm = 130.0;
	// The crew stands behind its gun.
	constexpr double GunRoomCm = 300.0;

	UClass* FindGunClass(const UClass& SquadClass)
	{
		const FClassProperty* const Property = FindFProperty<FClassProperty>(&SquadClass, GunName);
		return Property ? Cast<UClass>(Property->GetObjectPropertyValue_InContainer(SquadClass.GetDefaultObject())) : nullptr;
	}

	TArray<UClass*> LoadSoldierClasses(const UClass& SquadClass)
	{
		TArray<UClass*> Classes;
		const FArrayProperty* const List = FindFProperty<FArrayProperty>(&SquadClass, SoldiersName);
		const FSoftClassProperty* const Element = List ? CastField<FSoftClassProperty>(List->Inner) : nullptr;
		if (not Element)
		{
			return Classes;
		}
		FScriptArrayHelper_InContainer Values(List, SquadClass.GetDefaultObject());
		for (int32 Index = 0; Index < Values.Num(); ++Index)
		{
			const FSoftObjectPtr Soldier = Element->GetPropertyValue(Values.GetRawPtr(Index));
			if (UClass* const SoldierClass = Cast<UClass>(Soldier.LoadSynchronous()))
			{
				Classes.Add(SoldierClass);
			}
		}
		return Classes;
	}

	/** Soldiers stand on their feet, but their place is the middle of their body. */
	double GetFeetHeightCm(const UClass& SoldierClass)
	{
		const ACharacter* const Defaults = Cast<ACharacter>(SoldierClass.GetDefaultObject());
		const UCapsuleComponent* const Capsule = Defaults ? Defaults->GetCapsuleComponent() : nullptr;
		return Capsule ? Capsule->GetScaledCapsuleHalfHeight() : 0.0;
	}
}

TArray<FWorldBuilderSquadMember> WorldBuilderSquadModel::ListMembers(const UClass& SquadClass)
{
	using namespace WorldBuilderSquadModelPrivate;
	TArray<FWorldBuilderSquadMember> Members;
	if (not SquadClass.IsChildOf<ASquadController>())
	{
		return Members;
	}
	UClass* const GunClass = FindGunClass(SquadClass);
	if (GunClass)
	{
		Members.Add({GunClass, FTransform::Identity});
	}
	const TArray<UClass*> Soldiers = LoadSoldierClasses(SquadClass);
	const int32 Columns = FMath::Min(Soldiers.Num(), SoldiersPerRow);
	for (int32 Index = 0; Index < Soldiers.Num(); ++Index)
	{
		const double Back = (Index / SoldiersPerRow) * SoldierSpacingCm + (GunClass ? GunRoomCm : 0.0);
		const double Side = (Index % SoldiersPerRow - (Columns - 1) * 0.5) * SoldierSpacingCm;
		Members.Add({Soldiers[Index], FTransform(FVector(-Back, Side, GetFeetHeightCm(*Soldiers[Index])))});
	}
	return Members;
}
