#include "CoopRecipeValidation.h"

FName CoopEnemy::Validate(const ECoopSource Kind, const FCoopDispatch& Recipe, const int32 Limit)
{
	if (Recipe.Units.IsEmpty() || Recipe.Units.Num() > MaxRecipe || Recipe.Capacity.Count <= 0
		|| Recipe.Capacity.Share <= 0)
	{
		return TEXT("InvalidCapacity");
	}
	const bool bAttack = Kind <= ECoopSource::Repeat;
	const bool bPlanes = Kind == ECoopSource::Sortie;
	TArray<FCoopCharge> Remaining;
	uint64 Ticket = 0;
	for (const auto& Unit : Recipe.Units)
	{
		if (Unit.CV <= 0 || Unit.Spawn.ContainsNaN() || (not bPlanes && Unit.Type.IsNone()))
		{
			return TEXT("InvalidUnit");
		}
		if (bAttack && Unit.Sector != 1 && Unit.Sector != 2)
		{
			return TEXT("InvalidSector");
		}
		Remaining.Add({++Ticket,Unit.CV,Unit.Sector});
	}
	if (not bAttack)
	{
		return NAME_None;
	}
	FCoopCapacity Capacity = Recipe.Capacity;
	Capacity.Count = FMath::Min(Capacity.Count,bPlanes ? MaxPlanes : MaxDeparture);
	Capacity.Share = FMath::Min(Capacity.Share,MaxShare);
	while (not Remaining.IsEmpty())
	{
		FCoopPressureLedger Empty;
		Empty.Limit = Limit;
		const auto Keys = Empty.Reserve(Remaining,Capacity);
		if (Keys.IsEmpty())
		{
			return TEXT("ImpossiblePair");
		}
		Remaining.RemoveAll([&Keys](const FCoopCharge& Unit)
		{
			return Keys.Contains(Unit.Ticket);
		});
	}
	return NAME_None;
}
