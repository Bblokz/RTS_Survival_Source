// Copyright (C) Bas Blokzijl - All rights reserved.
// The clock of the Horn bow, the tables and the Blueprints of the Glass Kiln; none of it needs a map or a graphics card.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Components/ChildActorComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Misc/AutomationTest.h"
#include "ReferenceSkeleton.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/Buildings/BuildingExpansion/PitDefense/PitAdditionalTurretComponent.h"
#include "RTS_Survival/Buildings/PurpleDeath/GlassKiln/PDGlassKilnComponent.h"
#include "RTS_Survival/Buildings/PurpleDeath/GlassKiln/PDHornBowAnimInstance.h"
#include "RTS_Survival/Buildings/PurpleDeath/GlassKiln/PDHornBowTurret.h"
#include "RTS_Survival/Buildings/PurpleDeath/PDBaseData.h"
#include "RTS_Survival/Game/GameState/CPPGameState.h"
#include "RTS_Survival/UnitData/BuildingExpansionData.h"
#include "RTS_Survival/Units/Ragdoll/Tests/RagdollTestWorld.h"

namespace PDGlassKilnTestsPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;
	constexpr float Frame = 1.f / 60.f;
	const TCHAR* const KilnClassPath = TEXT("/Game/RTS_Survival/Buildings/PurpleDeath/GlassKiln/BP_PD_GlassKiln.BP_PD_GlassKiln_C");
	const TCHAR* const HuskClassPath = TEXT("/Game/RTS_Survival/Buildings/PurpleDeath/GlassKiln/BP_PD_GlassKilnHusk.BP_PD_GlassKilnHusk_C");

	/** Plays it and gives the longest way that the cords go within one frame, which the eye sees as a jump. */
	float Play(FPDHornBowMotion& Motion, const float Seconds, const bool bWantsToDraw)
	{
		const FPDHornBowSettings Settings;
		float Longest = 0.f;
		for (float Time = 0.f; Time < Seconds; Time += Frame)
		{
			const float Before = Motion.GetPose().Draw;
			Motion.Advance(Frame, bWantsToDraw, Settings);
			Longest = FMath::Max(Longest, FMath::Abs(Motion.GetPose().Draw - Before));
		}
		return Longest;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDHornBowMotionTest, "RTS.PurpleDeath.GlassKiln.Motion", PDGlassKilnTestsPrivate::Flags)

bool FPDHornBowMotionTest::RunTest(const FString& Parameters)
{
	using namespace PDGlassKilnTestsPrivate;
	constexpr float RegrowSeconds = 6.8f;
	constexpr float SlowStep = 0.05f;
	FPDHornBowMotion Bow;
	Play(Bow, 3.f, false);
	TestTrue("Without a target it waits, loaded and dark", Bow.GetHasSpine() && not Bow.GetIsDrawn() && Bow.GetPose().Charge < 0.01f);
	TestTrue("It draws without a jump", Play(Bow, 0.6f, true) < SlowStep);
	TestFalse("Half drawn it does not shoot", Bow.GetMayShoot());
	TestTrue("and its light has begun to climb", Bow.GetPose().Charge > 0.2f && Bow.GetPose().Charge < 0.8f);
	TestTrue("It lets the cords go slowly when the target is gone", Play(Bow, 1.f, false) < SlowStep);
	TestTrue("back at rest", FMath::Abs(Bow.GetPose().Draw) < 0.05f && Bow.GetHasSpine());

	Play(Bow, 1.3f, true);
	TestTrue("Drawn it may shoot", Bow.GetMayShoot() && Bow.GetPose().Draw > 0.99f);
	Bow.Shoot(RegrowSeconds);
	TestTrue("The spine is gone at once", Bow.GetPose().Spine <= 0.f && not Bow.GetMayShoot());
	TestEqual("The cords start from where they were", Bow.GetPose().Draw, 1.f, 0.02f);
	Play(Bow, 0.1f, true);
	TestTrue("They snap past their rest", Bow.GetPose().Draw < -0.05f);
	Play(Bow, 1.f, true);
	TestTrue("and settle there while the bud glows", FMath::Abs(Bow.GetPose().Draw) < 0.05f && Bow.GetPose().Bud > 0.4f);
	TestTrue("No light of the charge is left", Bow.GetPose().Charge < 0.01f);

	Play(Bow, 2.f, true);
	const float Grown = Bow.GetPose().Spine;
	TestTrue("The next one grows", Grown > 0.05f && Grown < 0.95f);
	Bow.SetAsleep(true);
	Play(Bow, 10.f, true);
	TestEqual("Asleep nothing grows", Bow.GetPose().Spine, Grown, 0.02f);
	TestTrue("and the bow hangs down", Bow.GetPose().Droop >= 1.f && not Bow.GetMayShoot() && Bow.GetPose().Bud <= 0.f);
	Bow.SetAsleep(false);
	Play(Bow, 1.3f + RegrowSeconds + 1.3f, true);
	TestTrue("Awake it grows, draws and may shoot again", Bow.GetMayShoot());

	FPDHornBowMotion New;
	New.StartEmerging();
	Play(New, 0.5f, true);
	TestTrue("A new bow comes out of the Kiln first", New.GetPose().Size < 1.2f && New.GetPose().Draw < 0.05f && not New.GetMayShoot());
	Play(New, 1.2f, true);
	TestEqual("to its full size", New.GetPose().Size, 1.f, KINDA_SMALL_NUMBER);

	Bow.StartFalling();
	TestTrue("It falls without a jump", Play(Bow, 2.f, true) < SlowStep);
	TestTrue("and lies there for good", Bow.GetHasFallen() && not Bow.GetMayShoot() && FMath::Abs(Bow.GetPose().Draw) < 0.05f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDGlassKilnTablesTest, "RTS.PurpleDeath.GlassKiln.Tables", PDGlassKilnTestsPrivate::Flags)

bool FPDGlassKilnTablesTest::RunTest(const FString& Parameters)
{
	const ACPPGameState* const Tables = GetMutableDefault<ACPPGameState>();
	const FBxpData Data = Tables->GetPlayerBxpData(EBuildingExpansionType::BTX_PD_GlassKiln, nullptr);
	TestTrue("It has health", Data.Health > 1000.f);
	TestTrue("It sees", Data.VisionRadius > 1000.f);
	TestEqual("It has a name", Global_GetBxpDisplayString(EBuildingExpansionType::BTX_PD_GlassKiln), FString("Glass Kiln"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDGlassKilnWeaponTest, "RTS.PurpleDeath.GlassKiln.Weapon", PDGlassKilnTestsPrivate::Flags)

bool FPDGlassKilnWeaponTest::RunTest(const FString& Parameters)
{
	TMap<EWeaponName, FWeaponData> Table;
	FWeaponData Pak;
	Pak.WeaponName = EWeaponName::Pak40_3_L46_75MM;
	Pak.BaseDamage = 100.f;
	Pak.Range = 4660.f;
	Table.Add(Pak.WeaponName, Pak);
	PDBaseData::AddWeapons(Table);
	const FWeaponData* const Bow = Table.Find(EWeaponName::PD_HornBow);
	if (not TestNotNull("The bow has numbers", Bow))
	{
		return false;
	}
	TestTrue("One spine hits harder than a shell of the Pak 40", Bow->BaseDamage > Pak.BaseDamage);
	TestEqual("It has one spine at a time", Bow->MagCapacity, 1);
	TestTrue("and no explosive", Bow->TNTExplosiveGrams <= 0.f && Bow->ShrapnelDamage <= 0.f);
	TestTrue("It reaches past its own dead ground", Bow->Range > PDBaseNumbers::HornBow::MinimumRangeCm * 2.f);
	TestTrue("Its name is known", Global_GetWeaponNameFromFName(TEXT("PD_HornBow")) == EWeaponName::PD_HornBow);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDGlassKilnBlueprintTest, "RTS.PurpleDeath.GlassKiln.Blueprint", PDGlassKilnTestsPrivate::Flags)

bool FPDGlassKilnBlueprintTest::RunTest(const FString& Parameters)
{
	using namespace PDGlassKilnTestsPrivate;
	UClass* const KilnClass = LoadClass<ABuildingExpansion>(nullptr, KilnClassPath);
	if (not TestNotNull("BP_PD_GlassKiln loads as a building", KilnClass))
	{
		return false;
	}
	const RagdollTestWorld::FRagdollTestWorld TestWorld;
	// Without its BeginPlay, which needs a player and a game state; the construction script makes the parts.
	ABuildingExpansion* const Building = TestWorld.World->SpawnActorDeferred<ABuildingExpansion>(KilnClass, FTransform::Identity);
	if (not TestNotNull("It spawns", Building))
	{
		return false;
	}
	Building->ExecuteConstruction(FTransform::Identity, nullptr, nullptr, true);
	UPDGlassKilnComponent* const Kiln = Building->FindComponentByClass<UPDGlassKilnComponent>();
	if (not TestNotNull("It has the kiln", Kiln))
	{
		return false;
	}
	TestTrue("Every sound is set", Kiln->GetHasEverySound());
	TestTrue("It leaves a husk", Kiln->GetHasHusk());
	TestEqual("It has one body", Kiln->FindMeshes(), 1);
	const UChildActorComponent* const Slot = Kiln->FindBowComponent();
	if (not TestNotNull("It has the slot of the bow", Slot) || not TestNotNull("with a bow", Slot->GetChildActorClass().Get()))
	{
		return false;
	}
	const APDHornBowTurret* const Bow = Cast<APDHornBowTurret>(Slot->GetChildActorClass()->GetDefaultObject());
	if (not TestNotNull("that is a Horn bow", Bow) || not TestNotNull("with a mesh", Bow->GetBowMesh()->GetSkeletalMeshAsset()))
	{
		return false;
	}
	TestNotNull("The building knows its weapon", Building->FindComponentByClass<UPitAdditionalTurretComponent>());
	TestNotNull("A spine flies", Bow->GetFlyingSpine());
	TestTrue("The bow bends", Bow->GetBowMesh()->AnimClass && Bow->GetBowMesh()->AnimClass->IsChildOf<UPDHornBowAnimInstance>());
	const USkeletalMesh* const Mesh = Bow->GetBowMesh()->GetSkeletalMeshAsset();
	TestNotNull("It has a muzzle", Mesh->FindSocket(TEXT("Muzzle")));
	for (const TCHAR* const Bone : {TEXT("Beam"), TEXT("HornA"), TEXT("HornB"), TEXT("EndA"), TEXT("EndB"), TEXT("Nock"), TEXT("MidA"),
	                                TEXT("MidB"), TEXT("MidPull"), TEXT("Spine")})
	{
		TestTrue(FString::Printf(TEXT("Bone %s"), Bone), Mesh->GetRefSkeleton().FindBoneIndex(Bone) != INDEX_NONE);
	}
	const UClass* const HuskClass = LoadClass<AActor>(nullptr, HuskClassPath);
	AActor* const Husk = HuskClass ? TestWorld.World->SpawnActor<AActor>(const_cast<UClass*>(HuskClass)) : nullptr;
	if (TestNotNull("The husk spawns", Husk))
	{
		const FRotator Fallen(0.f, 130.f, 0.f);
		UPDGlassKilnComponent::LayDownBow(*Husk, Fallen);
		const USkeletalMeshComponent* const FallenBow = Husk->FindComponentByClass<USkeletalMeshComponent>();
		TestTrue("Its bow lies the way it fell", FallenBow && FallenBow->GetComponentRotation().Equals(Fallen, 0.1f));
		TestTrue("in the fallen pose", FallenBow && FallenBow->AnimClass && FallenBow->AnimClass->IsChildOf<UPDHornBowFallenAnimInstance>());
	}
	Building->Destroy();
	return true;
}

#endif
