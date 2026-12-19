#include "CoopEnemyPolicy.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilitiesManager/GlobalAbilitiesManager.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbility.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

bool FCoopEnemyPolicy::ConnectAbilities(UGlobalAbilitiesManager& Manager, const uint8 Seat)
{
	if ((Seat != 1 && Seat != 2) || not bM_Running || not IsValid(&Manager))
	{
		return false;
	}
	const auto Prior = M_Listeners.FindRef(Seat);
	if (Prior.Key.IsValid())
	{
		Prior.Key->OnPlayerAbilityAimed.Remove(Prior.Value);
	}
	const TWeakPtr<FCoopEnemyPolicy> Weak = AsShared();
	const FDelegateHandle Handle = Manager.OnPlayerAbilityAimed.AddLambda(
		[Weak,Seat](UGlobalAbility* Ability,const FVector& Start,const FVector& End)
		{
			const auto Host = Weak.Pin();
			if (not Host || not Host->bM_Running || Host->bM_Frozen)
			{
				return;
			}
			const auto Serial = Host->M_Map.AcceptedSequence(Seat,Ability);
			if (Serial.IsSet())
			{
				Host->Aimed(Seat,Serial.GetValue(),Ability,Start,End);
			}
		});
	M_Listeners.Add(Seat,{TWeakObjectPtr<UGlobalAbilitiesManager>(&Manager),Handle});
	return Handle.IsValid();
}

void FCoopEnemyPolicy::DisconnectAbilities()
{
	for (const auto& Listener : M_Listeners)
	{
		if (auto* Manager = Listener.Value.Key.Get())
		{
			Manager->OnPlayerAbilityAimed.Remove(Listener.Value.Value);
		}
	}
	M_Listeners.Reset();
	TArray<uint64> Tickets;
	M_Effects.GetKeys(Tickets);
	for (const uint64 Ticket : Tickets)
	{
		EffectEnded(Ticket);
	}
}

TArray<FVector> FCoopEnemyPolicy::DefenceOrigins() const
{
	TArray<FVector> Locations;
	if (not War())
	{
		return Locations;
	}
	for (uint8 Seat = 1; Seat <= 2; ++Seat)
	{
		if (M_Pressure.Alive & Seat)
		{
			Locations.Add(M_Map.HQ(Seat));
		}
	}
	return Locations;
}

bool FCoopEnemyPolicy::CanHarvest(AActor* Unit, AActor* Field) const
{
	if (War() || not IsValid(Unit) || FRTSPlayers::GetOwningPlayerOfActor(Unit) != CoopEnemy::Soviet)
	{
		return true;
	}
	return IsValid(Field) && M_Map.Fields.Contains(Field) && Local(Field->GetActorLocation())
		&& LocalPath(*Unit,Field->GetActorLocation());
}
