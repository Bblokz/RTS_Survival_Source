#pragma once

#include "RTSVisionBindings.h"

/** @brief Resolve S4 identities after roster and movement draw. Neither endpoint assumes cross-actor delivery order. */
struct FRTSVisionOrders
{
	/** @brief Snapshot weak changes before component registration can call back into the resolver.
	 * @param Vision Current generation's fog.
	 * @param Resolver Current connection's FRTSOrderResolver.
	 * @param Channel Admitted state channel supplying OrderActor.
	 * @return False on a conflicting live identity.
	 */
	template<class OrderResolver, class StateChannel>
	static bool Sync(FRTSVisionBindings& Vision, const OrderResolver& Resolver, StateChannel& Channel)
	{
		if (not Vision.bM_NeedsSync && Vision.M_BindingSerial == Resolver.Serial
			&& Vision.M_BindingCount == Resolver.Bindings.Num() && Vision.M_LayoutRevision == Vision.M_Remote.LayoutRevision)
		{
			return true;
		}
		Vision.bM_NeedsSync = false;
		Vision.M_BindingSerial = Resolver.Serial;
		Vision.M_BindingCount = Resolver.Bindings.Num();
		Vision.M_LayoutRevision = Vision.M_Remote.LayoutRevision;
		TArray<FRTSVisionKey> Old;
		for (const auto& Pair : Vision.M_Actors)
		{
			const auto* Binding = Resolver.Bindings.Find(Pair.Key.Address);
			if (not Binding || Binding->Key.Incarnation != Pair.Key.Incarnation || not Pair.Value.Get())
			{
				Old.Add(Pair.Key);
			}
		}
		for (const auto& Key : Old)
		{
			Vision.Unbind(Key);
		}
		TArray<FNewBinding> Changes;
		for (const auto& Pair : Resolver.Bindings)
		{
			const auto& Binding = Pair.Value;
			const FRTSVisionKey Key{Pair.Key, Binding.Key.Incarnation};
			if (Vision.M_Actors.Contains(Key) || (not Vision.Host() && not Vision.M_Remote.Current.Contains(Key)))
			{
				continue;
			}
			AActor* Actor = Vision.Host() ? Binding.Actor.Get() : Channel.OrderActor(Binding.Key.Address);
			if (not IsValid(Actor))
			{
				Vision.bM_NeedsSync |= not Vision.Host();
				continue;
			}
			if (Participates(Vision, *Actor))
			{
				Changes.Add(FNewBinding{Actor, Binding.Key.Address, Key.Incarnation});
			}
		}
		for (const auto& Change : Changes)
		{
			AActor* Actor = Change.Actor.Get();
			if (Actor && not Vision.Bind(*Actor, Change.Address, Change.Life, StaticSample(*Actor)))
			{
				return false;
			}
		}
		return true;
	}

private:
	struct FNewBinding
	{
		TWeakObjectPtr<AActor> Actor;
		FRTSNetAddress Address;
		uint32 Life;
	};
	static bool Participates(const FRTSVisionBindings& Vision, AActor& Actor);
	static bool StaticSample(const AActor& Actor);
};
