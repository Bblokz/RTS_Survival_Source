// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertStandIn.h"
#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"

#include "RTS_Survival/Missions/Velbert/Rules/VelbertTypes.h"

namespace VelbertStandInPrivate
{
	struct FToughness
	{
		float Health = 0.f;
		int32 Destroyed = 0;
	};

	/** @return The health and the last state of the real building; no health for a thing that cannot be shot. */
	FToughness GetToughness(const TArray<FName>& Tags)
	{
		const FString Tag = Tags.IsEmpty() ? FString() : Tags[0].ToString();
		if (Tag.StartsWith(TEXT("VEL_Mill")))
		{
			constexpr float MillHealth = 9000.f;
			constexpr int32 MillDestroyed = 2;
			return {MillHealth, MillDestroyed};
		}
		if (Tag.StartsWith(TEXT("VEL_Dummy")))
		{
			constexpr float HallHealth = 2500.f;
			constexpr int32 HallBurnt = 3;
			return {HallHealth, HallBurnt};
		}
		return {};
	}
}

AVelbertStandIn::AVelbertStandIn()
{
	PrimaryActorTick.bCanEverTick = false;
	M_Block = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Block"));
	SetRootComponent(M_Block);
	M_Block->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	M_Block->SetCollisionObjectType(ECC_Destructible);
	M_Block->SetCollisionResponseToAllChannels(ECR_Ignore);
	M_Block->SetCanEverAffectNavigation(false);
}

void AVelbertStandIn::SetVelbertState_Implementation(const int32 State, const bool bInstant)
{
	M_State = State;
	M_LostHealth = 0.f;
	UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT standin tag=%s state=%d instant=%d"),
	       Tags.IsEmpty() ? TEXT("none") : *Tags[0].ToString(), State, bInstant ? 1 : 0);
}

float AVelbertStandIn::TakeDamage(const float DamageAmount, const FDamageEvent& DamageEvent, AController* const EventInstigator,
                                  AActor* const DamageCauser)
{
	const float Dealt = Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	const VelbertStandInPrivate::FToughness Toughness = VelbertStandInPrivate::GetToughness(Tags);
	if (Toughness.Health <= 0.f || M_State == Toughness.Destroyed || (Toughness.Destroyed > 2 && M_State == 0))
	{
		return Dealt;
	}
	M_LostHealth += Dealt;
	UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT standin tag=%s damage=%.0f lost=%.0f of %.0f"), *Tags[0].ToString(), Dealt,
	       M_LostHealth, Toughness.Health);
	if (M_LostHealth >= Toughness.Health)
	{
		M_State = Toughness.Destroyed;
	}
	return Dealt;
}

int32 AVelbertStandIn::GetVelbertState_Implementation() const
{
	return M_State;
}
