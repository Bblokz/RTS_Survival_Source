#include "CoopArrivalDirector.h"

#include "Components/ChildActorComponent.h"
#include "RTS_Survival/Resources/Resource.h"

namespace CoopArea
{
	const USceneComponent* Marker(AActor& Root, const FName Tag)
	{
		const auto Matches = Root.GetComponentsByTag(USceneComponent::StaticClass(), Tag);
		return Matches.Num() == 1 ? Cast<USceneComponent>(Matches[0]) : nullptr;
	}

	bool Transform(AActor& Root, const FName Tag, FTransform& Out)
	{
		const auto* Component = Marker(Root, Tag);
		if (not IsValid(Component))
		{
			return false;
		}
		Out = Component->GetComponentTransform();
		return Out.IsValid();
	}
}

bool FCoopStartArea::Read(AActor& Start, AActor& Field)
{
	using namespace CoopArea;
	const FName Entries[] = {TEXT("Centre"), TEXT("North"), TEXT("South")};
	const FName Lines[] = {TEXT("CentreLine"), TEXT("NorthLine"), TEXT("SouthLine")};
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Entry); ++Index)
	{
		if (not Transform(Start, Entries[Index], Entry[Index]) || not Transform(Start, Lines[Index], Line[Index]))
		{
			return false;
		}
	}
	const FName Members[] = {TEXT("Harvest1"), TEXT("Harvest2")};
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Resources); ++Index)
	{
		const auto* Child = Cast<UChildActorComponent>(Marker(Field, Members[Index]));
		Resources[Index] = Child ? Cast<ACPPResourceMaster>(Child->GetChildActor()) : nullptr;
		if (not Resources[Index].Get())
		{
			return false;
		}
	}
	return Transform(Start, TEXT("Camera"), Camera) && Transform(Start, TEXT("HQ"), Headquarters)
		&& Transform(Start, TEXT("Alternate"), Alternate) && not Headquarters.GetLocation().Equals(Alternate.GetLocation());
}
