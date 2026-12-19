#include "../Policy/CoopEnemyPolicy.h"
#include "RTS_Survival/Enemy/AirDrop/EnemyAirDrop.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbility.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"

bool FCoopEnemyPolicy::ReserveDrop(AEnemyAirDrop& Drop, FEnemyAirDropUnits& Units)
{
	if (not War() || bM_ScriptsWaiting || Units.BaseUnits.Num() != 1)
	{
		return false;
	}
	const auto Original = Units.BaseUnits[0];
	if (Original.UnitOptions.IsEmpty())
	{
		return false;
	}
	const uint8 Owner = Sector(Drop.GetActorLocation());
	Units.BaseUnits.Reset();
	for (int32 Index = 0; Index < Original.Count; ++Index)
	{
		const auto Pick = Original.UnitOptions[M_Random.RandHelper(Original.UnitOptions.Num())];
		FCoopClaim Row;
		Row.Type = Pick.ToTrainingOption();
		Row.Source = TEXT("FieldDrop");
		Row.bPurchased = true;
		Row.Issuer = ECoopIssuer::Army;
		Row.Charge = {0,M_Map.Value(Row.Type),Owner};
		const uint64 Ticket = M_Claims.Allocate(Row);
		M_Drops.FindOrAdd(&Drop).Add(Ticket);
		if (not M_Pressure.Admit(M_Claims.Rows.FindRef(Ticket).Charge))
		{
			EndDrop(Drop);
			return false;
		}
		auto& Entry = Units.BaseUnits.AddDefaulted_GetRef();
		Entry.UnitOptions.Add(Pick);
		Entry.Count = 1;
	}
	return true;
}

void FCoopEnemyPolicy::TrackParachute(AActor& Drop, UGlobalAbility& Ability)
{
	if (M_Drops.Contains(&Drop))
	{
		M_Parachutes.Add(&Ability,&Drop);
	}
}

void FCoopEnemyPolicy::Land(UGlobalAbility* Ability, AActor* Unit)
{
	const auto Drop = M_Parachutes.FindRef(Ability);
	auto* Pending = M_Drops.Find(Drop);
	if (not Pending || not IsValid(Unit))
	{
		return;
	}
	const auto* Component = Unit->FindComponentByClass<URTSComponent>();
	if (not IsValid(Component))
	{
		return;
	}
	const auto* Key = Pending->FindByPredicate([this,Component](const uint64 Ticket)
	{
		const auto* Claim = M_Claims.Rows.Find(Ticket);
		return Claim && Claim->Type.UnitType == Component->GetUnitType()
			&& Claim->Type.SubtypeValue == static_cast<uint8>(Component->GetUnitSubType());
	});
	if (not Key)
	{
		return;
	}
	const uint64 Ticket = *Key;
	if (M_Claims.Bind(Ticket,Unit))
	{
		Pending->RemoveSingle(Ticket);
	}
}

void FCoopEnemyPolicy::EndDrop(AActor& Drop)
{
	TArray<uint64> Cancelled;
	M_Drops.RemoveAndCopyValue(&Drop,Cancelled);
	for (const uint64 Ticket : Cancelled)
	{
		Retire(Ticket);
	}
	for (auto It = M_Parachutes.CreateIterator(); It; ++It)
	{
		if (It.Value().Get() == &Drop)
		{
			It.RemoveCurrent();
		}
	}
}
