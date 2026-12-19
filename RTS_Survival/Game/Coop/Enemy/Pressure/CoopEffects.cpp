#include "../Policy/CoopEnemyPolicy.h"
#include "RTS_Survival/Enemy/FreezeStrike/FreezeStrikeSettings.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbility.h"

void FCoopEnemyPolicy::TrackEffect(const uint64 Ticket, UGlobalAbility* Ability)
{
	if (not Ability)
	{
		// Match the native impact offset and minimum ground lifetime in FreezeStrikeSubsystem.
		constexpr double ImpactOffset = 0.05;
		constexpr double MinimumGround = 3.;
		constexpr double Milliseconds = 1000.;
		const auto* Settings = GetDefault<UFreezeStrikeSettings>();
		const double LastThaw = ImpactOffset + FMath::Max(Settings->VehicleFreezeSeconds,Settings->DefenseFreezeSeconds);
		const double Duration = Settings->WarningSeconds +
			FMath::Max(LastThaw,FMath::Max<double>(MinimumGround,Settings->IcedGroundSeconds));
		M_ColdEnds.Add(Ticket,M_Now + FMath::CeilToInt64(Duration * Milliseconds));
		return;
	}
	const TWeakPtr<FCoopEnemyPolicy> Weak = AsShared();
	const FDelegateHandle Handle = Ability->OnGlobalAbilityEnded.AddLambda([Weak,Ticket](UGlobalAbility*)
	{
		if (const auto Policy = Weak.Pin())
		{
			Policy->EffectEnded(Ticket);
		}
	});
	M_Effects.Add(Ticket,{TWeakObjectPtr<UGlobalAbility>(Ability),Handle});
}

void FCoopEnemyPolicy::ReviewEffects()
{
	TArray<uint64> Ended;
	for (const auto& Effect : M_Effects)
	{
		if (not Effect.Value.Key.IsValid())
		{
			Ended.Add(Effect.Key);
		}
	}
	for (const auto& Effect : M_ColdEnds)
	{
		if (M_Now >= Effect.Value)
		{
			Ended.Add(Effect.Key);
		}
	}
	for (const uint64 Ticket : Ended)
	{
		EffectEnded(Ticket);
	}
}

void FCoopEnemyPolicy::EffectEnded(const uint64 Ticket)
{
	TPair<TWeakObjectPtr<UGlobalAbility>,FDelegateHandle> Listener;
	const bool bAbility = M_Effects.RemoveAndCopyValue(Ticket,Listener);
	if (bAbility && Listener.Key.IsValid())
	{
		Listener.Key->OnGlobalAbilityEnded.Remove(Listener.Value);
	}
	if (bAbility || M_ColdEnds.Remove(Ticket))
	{
		M_Pressure.Release(Ticket);
	}
}
