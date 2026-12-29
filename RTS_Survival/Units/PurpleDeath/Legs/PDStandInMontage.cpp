// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDStandInMontage.h"

#include "Animation/AnimMontage.h"
#include "Animation/Skeleton.h"
#include "UObject/UnrealType.h"

UAnimMontage* FPDStandInMontage::Make(UObject& Owner, USkeleton* Skeleton, const float Seconds)
{
	UAnimMontage* const Montage = NewObject<UAnimMontage>(&Owner, NAME_None, RF_Transient);
	Montage->SetSkeleton(Skeleton);
	// The engine's own setter works on the data of an imported clip, which this montage does not have.
	const FFloatProperty* const Length = FindFProperty<FFloatProperty>(UAnimSequenceBase::StaticClass(), TEXT("SequenceLength"));
	if (ensure(Length))
	{
		Length->SetPropertyValue_InContainer(Montage, Seconds);
	}
	FCompositeSection Section;
	Section.SectionName = TEXT("Default");
	Section.SetTime(0.f);
	Montage->CompositeSections.Add(Section);
	Montage->BlendIn.SetBlendTime(0.f);
	Montage->BlendOut.SetBlendTime(0.f);
	return Montage;
}
