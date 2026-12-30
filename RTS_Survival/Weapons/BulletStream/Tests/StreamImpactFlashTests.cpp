// Copyright (c) Bas Blokzijl. All rights reserved.
// The MG 42 flash on StG 44 hits: which weapons have it, and that one shared emitter draws and clears it.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Units/Ragdoll/Tests/RagdollTestWorld.h"
#include "RTS_Survival/Weapons/BulletStream/BulletStreamComponent.h"
#include "RTS_Survival/Weapons/SmallArmsProjectileManager/SmallArmsProjectileManager.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponSystems.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStreamImpactFlashTest, "RTS.Weapons.StreamImpactFlash",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FStreamImpactFlashTest::RunTest(const FString& Parameters)
{
	TestTrue("The StG 44 has the flash", ASmallArmsProjectileManager::GetHasStreamImpactFlash(EWeaponName::STG44_7_92MM));
	TestFalse("The MG 34 keeps its own impacts", ASmallArmsProjectileManager::GetHasStreamImpactFlash(EWeaponName::MG_34));

	const RagdollTestWorld::FRagdollTestWorld TestWorld;
	ASmallArmsProjectileManager* Manager = TestWorld.World
		                                       ? TestWorld.World->SpawnActor<ASmallArmsProjectileManager>()
		                                       : nullptr;
	if (not TestNotNull("Projectile manager", Manager))
	{
		return false;
	}
	TestNull("No emitter before the first hit", Manager->FindComponentByClass<UBulletStreamComponent>());

	const FVector Muzzle(0.f, 0.f, 150.f);
	Manager->DrawStreamImpactFlash(Muzzle, FVector(1000.f, 0.f, 0.f));
	Manager->DrawStreamImpactFlash(Muzzle, FVector(1000.f, 50.f, 0.f));
	TInlineComponentArray<UBulletStreamComponent*> Emitters(Manager);
	if (not TestEqual("All hits share one emitter", Emitters.Num(), 1))
	{
		return false;
	}
	const UBulletStreamComponent* Emitter = Emitters[0];
	TestEqual("Both hits are drawn", Emitter->GetPulseCount(), 2);
	TestNotNull("The flash has its material", Emitter->GetMaterial(0));
	TestTrue("The emitter sits at the world origin", Emitter->GetComponentTransform().Equals(FTransform::Identity));
	TestWorld.TickFor(0.05f);
	TestEqual("The flash outlives a few frames without a gun attached", Emitter->GetPulseCount(), 2);
	TestWorld.TickFor(0.2f);
	TestEqual("The flash fades", Emitter->GetPulseCount(), 0);
	TestFalse("An idle emitter does not tick", Emitter->IsComponentTickEnabled());

	constexpr int32 ManyHits = 200;
	for (int32 Hit = 0; Hit < ManyHits; ++Hit)
	{
		Manager->DrawStreamImpactFlash(Muzzle, FVector(1000.f, Hit, 0.f));
	}
	TestTrue("A mass of hits stays capped", Emitter->GetPulseCount() > 8 && Emitter->GetPulseCount() < ManyHits);
	return true;
}

#endif
