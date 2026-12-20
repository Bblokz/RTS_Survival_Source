#include "Components/AudioComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/StaticMeshSocket.h"
#include "EngineUtils.h"
#include "GameFramework/DamageType.h"
#include "Sound/SoundAttenuation.h"
#include "TimerManager.h"
#include "BerlinRun.h"

#if RTS_WITH_MAP_TESTS
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Missions/EnemyMissionPlayers.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

void FBerlinRun::Variants(const FBerlinFrame& Frame)
{
	// The Pz 38(t) starts with both players and is proven by the lobby fixture; take a unit that had to travel along.
	const auto* const Wanted = Frame.Setup.Guest.Choices.Variants.FindByPredicate([](const FUnitVariantSelection& Entry)
	{
		return Entry.Unit.UnitType == EAllUnitType::UNType_Tank
			&& Entry.Unit.SubtypeValue != uint8(ETankSubtype::Tank_Pz38t);
	});
	if (not Wanted)
	{
		return;
	}
	auto* const Spawner = FRTS_Statics::GetAsyncSpawner(&Frame.World);
	if (bHost && not bVariantsAsked && IsValid(Spawner))
	{
		bVariantsAsked = true;
		for (const uint8 Owner : {BerlinCheck::Host, BerlinCheck::Guest})
		{
			const auto* const Home = EnemyMissionPlayers::LivingHQ(&Frame.World, Owner);
			const FVector Offset(1500, 1500, 100);
			const bool bAsked = IsValid(Home) && Spawner->AsyncSpawnOptionForPlayer(Owner, Wanted->Unit,
				Home->GetActorLocation() + Offset, TWeakObjectPtr<UObject>(&Frame.World), Owner,
				[](const FTrainingOption&, AActor*, int32) {}, FRotator::ZeroRotator, Owner);
			UE_LOG(LogTemp, Display, TEXT("RTS_VARIANT_PROOF side=%s owner=%d asked=%d"), *Side, int32(Owner), int32(bAsked));
		}
	}
	for (TActorIterator<ATankMaster> Tank(&Frame.World); Tank; ++Tank)
	{
		const auto* const Unit = Tank->FindComponentByClass<URTSComponent>();
		const int32 Owner = FRTSPlayers::GetOwningPlayerOfActor(*Tank);
		const FObjectKey Identity(*Tank);
		if (IsValid(Unit) && Owner > 0 && Unit->GetUnitType() == Wanted->Unit.UnitType
			&& Unit->GetUnitSubType() == Wanted->Unit.SubtypeValue && VariantsSeen.FindRef(Identity) != Owner)
		{
			VariantsSeen.Add(Identity, Owner);
			UE_LOG(LogTemp, Display, TEXT("RTS_VARIANT_PROOF side=%s owner=%d class=%s"), *Side, Owner,
				*Tank->GetClass()->GetName());
		}
	}
}
#endif
