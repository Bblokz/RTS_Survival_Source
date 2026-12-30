#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/Units/PurpleDeath/Merge/View/PDMergeViewEffects.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/View/PDMergeViewSubsystem.h"

#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "ProceduralMeshComponent.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDVehicle.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "StaticMeshResources.h"

namespace
{
	constexpr auto ViewFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	const TCHAR* RamPath = TEXT("/Game/RTS_Survival/Units/PurpleDeath/Ram/BP_PD_Ram.BP_PD_Ram_C");

	FPDMergeSettings ViewSettings()
	{
		FPDMergeSettings Settings;
		Settings.Shape = EPDGiftShape::Wire;
		Settings.Capacity = 12;
		Settings.TrialFraction = 0.5f;
		Settings.RipenSecondsPerPoint = 0.5f;
		Settings.DelaySeconds = 0.6f;
		Settings.WireLengthCm = 500.f;
		Settings.WireWidthCm = 100.f;
		Settings.WireLifeSeconds = 6.f;
		Settings.BurstRadiusCm = 250.f;
		Settings.RangeCm = 600.f;
		Settings.FanHalfAngleDegrees = 45.f;
		return Settings;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeViewTimelineTest, "RTS.PDMerge.View.BaselineAndContact", ViewFlags)

bool FPDMergeViewTimelineTest::RunTest(const FString& /*Parameters*/)
{
	using namespace PDMergeView;
	const FPDMergeSettings Settings = ViewSettings();
	FTimeline Timeline;
	FPDMergeSnapshot State;
	State.Paid = 6;
	State.Ripe = 5.f;
	State.Revision = 8;
	State.FeedStartSeconds = 10.0;
	State.FeedEndSeconds = 11.2;
	const FChanges Baseline = Timeline.Accept(State, 10.4, true);
	TestTrue(TEXT("baseline accepted without one-shots"), Baseline.bAccepted && not Baseline.bMeal &&
		not Baseline.bAbort && not Baseline.bCast);
	TestTrue(TEXT("catch up on contact even without a donor proxy"), Timeline.ContactFraction(10.4) > 0.3);
	TestFalse(TEXT("no fake lunge when the actual donor is absent"), Timeline.CanStartLunge(10.4));
	TestEqual(TEXT("ripening is interpolated and stops at paid"), Timeline.RipeFraction(Settings, 11.0), 0.5);

	State.Revision = 9;
	State.FeedEndSeconds = 0.0;
	State.Paid = 7;
	State.Ripe = 6.f;
	TestTrue(TEXT("live committed contact pulses once"), Timeline.Accept(State, 11.2, false).bMeal);
	TestFalse(TEXT("same projection can never replay a meal"), Timeline.Accept(State, 11.2, false).bMeal);
	TestFalse(TEXT("same-revision baseline can never replay a meal"), Timeline.Accept(State, 11.25, true).bMeal);
	State.Revision = 8;
	State.Paid = 5;
	TestFalse(TEXT("stale revision is ignored"), Timeline.Accept(State, 11.3, false).bAccepted);
	TestEqual(TEXT("stale revision leaves current credit visible"), Timeline.State.Paid, 7);
	State = Timeline.State;
	State.Revision = 10;
	State.FeedStartSeconds = 12.0;
	State.FeedEndSeconds = 13.2;
	Timeline.Accept(State, 12.0, false);
	State.Revision = 11;
	State.FeedEndSeconds = 0.0;
	const FChanges Abort = Timeline.Accept(State, 12.3, false);
	TestTrue(TEXT("release uses the cancellation cue only"), Abort.bAbort && not Abort.bMeal);
	TestTrue(TEXT("contact disappears on release"), Timeline.ContactFraction(12.4) < 0.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeViewCastTest, "RTS.PDMerge.View.CastAndSpring", ViewFlags)

bool FPDMergeViewCastTest::RunTest(const FString& /*Parameters*/)
{
	using namespace PDMergeView;
	const FPDMergeSettings Settings = ViewSettings();
	FTimeline Timeline;
	FPDMergeSnapshot State;
	State.Revision = 1;
	State.Cast = {EPDGiftShape::Wire, FVector::ZeroVector, FVector(500, 0, 0), 10.0, 7};
	TestFalse(TEXT("baseline recreates live wire without cast audio"), Timeline.Accept(State, 10.3, true).bCast);
	TestTrue(TEXT("arming wire remains visible"), Timeline.HasWire(10.3, Settings));
	TestFalse(TEXT("spring before arming is ignored"), Timeline.Spring(State.Cast.Aim, 7, Settings, 10.3));
	TestFalse(TEXT("old spring serial is ignored"), Timeline.Spring(State.Cast.Aim, 6, Settings, 11.0));
	TestTrue(TEXT("arm and spring with current serial"), Timeline.Spring(State.Cast.Aim, 7, Settings, 11.0));
	TestFalse(TEXT("spring consumes the strip"), Timeline.HasWire(11.0, Settings));
	TestFalse(TEXT("repeat cannot replay spring"), Timeline.Spring(State.Cast.Aim, 7, Settings, 11.1));

	State.Revision = 2;
	State.Cast.Serial = 8;
	TestFalse(TEXT("stale cast cannot play audio"), Timeline.Accept(State, 12.0, false).bCast);
	TestTrue(TEXT("stale but still-live wire remains visible"), Timeline.HasWire(12.0, Settings));
	TestFalse(TEXT("expired wire cannot spring"), Timeline.Spring(State.Cast.Aim, 8, Settings, 17.0));

	State.Revision = 3;
	State.Cast.Shape = EPDGiftShape::Fan;
	State.Cast.Serial = 9;
	State.Cast.StartSeconds = 18.0;
	TestTrue(TEXT("new fan has one cast cue"), Timeline.Accept(State, 18.0, false).bCast);
	TestFalse(TEXT("replay may not tick again"), Timeline.Accept(State, 18.1, false).bCast);
	TestTrue(TEXT("fan appears during the wind-up"), Timeline.HasFan(18.1, Settings));
	TestFalse(TEXT("historical fan has no warning"), Timeline.HasFan(19.0, Settings));

	FEffects Frame;
	Frame.Cord(FVector(0, 0, 50), FVector(70, 0, 40), 0.5);
	TestEqual(TEXT("the feeder trail still draws six ribbon segments"), Frame.NumTriangles(), 12);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeViewAssetTest, "RTS.PDMerge.View.ImportedMesh", ViewFlags)

bool FPDMergeViewAssetTest::RunTest(const FString& /*Parameters*/)
{
	const UStaticMesh* const Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/RTS_Survival/Units/PurpleDeath/Merge/Art/SM_PDMerge_CrawlerGraft.SM_PDMerge_CrawlerGraft"), nullptr, LOAD_NoWarn);
	if (not TestNotNull(TEXT("run the orchestrator's graft import before this audit"), Mesh))
	{
		return false;
	}
	constexpr int32 TriangleCounts[] = {1409, 594, 180};
	constexpr int32 SectionCounts[] = {2, 1, 1};
	constexpr int32 FirstMaterial[] = {0, 2, 2};
	constexpr float Screens[] = {1.f, .020f, .01165f};
	const FStaticMeshRenderData* const Render = Mesh->GetRenderData();
	if (not TestEqual(TEXT("three imported LODs from source levels 1 through 3"), Mesh->GetNumLODs(), 3) ||
		not TestEqual(TEXT("three asset slots with one baked slot shared at distance"), Mesh->GetStaticMaterials().Num(), 3) ||
		not TestNotNull(TEXT("built render data"), Render) ||
		not TestEqual(TEXT("three built render resources"), Render->LODResources.Num(), 3))
	{
		return false;
	}
	TestEqual(TEXT("one opaque skin and claw section"), Mesh->GetStaticMaterials()[0].MaterialSlotName,
	          FName(TEXT("SkinAndClaw")));
	TestEqual(TEXT("one static specimen glass section"), Mesh->GetStaticMaterials()[1].MaterialSlotName,
	          FName(TEXT("SpecimenGlass")));
	TestEqual(TEXT("baked palette and interior material"), Mesh->GetStaticMaterials()[2].MaterialSlotName,
	          FName(TEXT("BakedGraft")));
	for (int32 Lod = 0; Lod < UE_ARRAY_COUNT(TriangleCounts); ++Lod)
	{
		const FStaticMeshLODResources& Resource = Render->LODResources[Lod];
		TestEqual(TEXT("built triangle count"), static_cast<int32>(Resource.GetNumTriangles()), TriangleCounts[Lod]);
		TestTrue(TEXT("built screen size"), FMath::IsNearlyEqual(Render->ScreenSize[Lod].Default, Screens[Lod]));
		if (TestEqual(TEXT("built section count"), Resource.Sections.Num(), SectionCounts[Lod]))
		{
			for (int32 Section = 0; Section < SectionCounts[Lod]; ++Section)
			{
				TestEqual(TEXT("built material mapping"), Resource.Sections[Section].MaterialIndex, FirstMaterial[Lod] + Section);
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeViewHornTest, "RTS.PDMerge.View.RamHornGrowth", ViewFlags)

bool FPDMergeViewHornTest::RunTest(const FString& /*Parameters*/)
{
	PDMergeView::FTimeline Timeline;
	FPDMergeSnapshot State;
	State.Revision = 1;
	Timeline.Accept(State, 0.0, true);
	for (int32 Body = 1; Body <= 12; ++Body)
	{
		const double Now = Body * 2.0;
		State.Paid = Body;
		++State.Revision;
		Timeline.Accept(State, Now, false);
		TestEqual(TEXT("no jump at payment"), Timeline.HornPoints(Now), Body - 1.0);
		++State.Revision;
		Timeline.Accept(State, Now + 0.3, false);
		TestEqual(TEXT("unrelated revision does not restart push"), Timeline.HornPoints(Now + 0.5), Body - 0.5);
		TestEqual(TEXT("each push finishes in one game second"), Timeline.HornPoints(Now + 1.0), double(Body));
	}
	State.Paid = 6;
	++State.Revision;
	Timeline.Accept(State, 30.0, true);
	TestEqual(TEXT("baseline has no catch-up animation"), Timeline.HornPoints(30.0), 6.0);
	const auto CheckGraft = [this](const TCHAR* Path, const TArray<int32>& Triangles, const TArray<float>& Screens)
	{
		const UStaticMesh* const Mesh = LoadObject<UStaticMesh>(nullptr, Path, nullptr, LOAD_NoWarn);
		if (not TestNotNull(Path, Mesh) || not TestNotNull(TEXT("fitted render data"), Mesh->GetRenderData()))
		{
			return;
		}
		const auto& Lods = Mesh->GetRenderData()->LODResources;
		if (not TestEqual(TEXT("three fitted levels"), Lods.Num(), 3))
		{
			return;
		}
		for (int32 Index = 0; Index < Lods.Num(); ++Index)
		{
			const FStaticMeshLODResources& Lod = Lods[Index];
			TestEqual(TEXT("fitted graft cost"), static_cast<int32>(Lod.GetNumTriangles()), Triangles[Index]);
			TestTrue(TEXT("fitted screen size"), FMath::IsNearlyEqual(Mesh->GetRenderData()->ScreenSize[Index].Default,
				Screens[Index], 0.00001f));
			TestEqual(TEXT("frame, glass and bone"), Lod.Sections.Num(), 3);
			for (int32 Slot = 0; Slot < Lod.Sections.Num(); ++Slot)
			{
				TestEqual(TEXT("material assignment survives LOD switch"), Lod.Sections[Slot].MaterialIndex, Slot);
			}
		}
		TestTrue(TEXT("far graft below 400 triangles"), Lods[2].GetNumTriangles() < 400);
	};
	CheckGraft(PDMergeView::RamGraftMeshPath, {1548, 542, 304}, {1.f, .14f, .055f});
	CheckGraft(PDMergeView::WalkerGraftMeshPath, {1770, 674, 332}, {1.f, .2806f, .1102f});
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeViewMountTest, "RTS.PDMerge.View.MountRebindAndDeath", ViewFlags)

bool FPDMergeViewMountTest::RunTest(const FString& /*Parameters*/)
{
	const auto CheckHost = [this](const bool bRam)
	{
		const TCHAR* WalkerBlueprint = TEXT("/Game/RTS_Survival/Units/PurpleDeath/QuillWalker/BP_PD_QuillWalker.BP_PD_QuillWalker_C");
		UClass* const HostClass = LoadClass<APDVehicle>(nullptr, bRam ? RamPath : WalkerBlueprint);
		if (not TestNotNull(TEXT("real host class"), HostClass))
		{
			return false;
		}
		UWorld* const World = UWorld::CreateWorld(EWorldType::Game, false, bRam ? TEXT("PDMergeViewMount") : TEXT("PDMergeWalkerMount"));
		if (not TestNotNull(TEXT("mount fixture world"), World))
		{
			return false;
		}
		ON_SCOPE_EXIT { World->DestroyWorld(false); };
		APDVehicle* const Host = World->SpawnActor<APDVehicle>(HostClass);
		UPDMergeViewSubsystem* const Subsystem = World->GetSubsystem<UPDMergeViewSubsystem>();
		if (not TestNotNull(TEXT("spawn real host"), Host) || not TestNotNull(TEXT("world view"), Subsystem))
		{
			return false;
		}
		USkeletalMeshComponent* const Body = PDMergeView::VisibleBody(*Host);
		if (not TestNotNull(TEXT("visible TrackMesh with body bone"), Body))
		{
			return false;
		}

		FPDMergeSettings Settings = ViewSettings();
		Settings.Shape = bRam ? EPDGiftShape::Fan : EPDGiftShape::Wire;
		FPDMergeSnapshot Full;
		Full.Paid = 12;
		Full.Ripe = 12.f;
		Full.Revision = 1;
		Subsystem->Present(*Host, Full, Settings, true);
		UPDMergeViewSubsystem::FHostView& View = Subsystem->M_Views.FindChecked(Host);
		Subsystem->UpdateGraft(*Host, *Body, View, 0.0);
		UStaticMeshComponent* const Graft = View.Graft.Get();
		if (not TestNotNull(TEXT("imported graft mounted"), Graft))
		{
			return false;
		}
		TestTrue(TEXT("follows visible body bone"), Graft->GetAttachParent() == Body &&
			Graft->GetAttachSocketName() == TEXT("body"));
		TestTrue(TEXT("host uses the fitted mesh in bone space"), Graft->GetStaticMesh()->GetPathName() ==
			(bRam ? PDMergeView::RamGraftMeshPath : PDMergeView::WalkerGraftMeshPath) && Graft->GetRelativeTransform().Equals(FTransform::Identity));
		const UMaterialInstanceDynamic* const Glass = Cast<UMaterialInstanceDynamic>(Graft->GetMaterial(1));
		float SteadyGlow = 0.f;
		TestTrue(TEXT("graft keeps the brighter thread at rest"), Glass &&
			Glass->GetScalarParameterValue(FMaterialParameterInfo(TEXT("ThreadGlow")), SteadyGlow) &&
			FMath::IsNearlyEqual(SteadyGlow, 0.85f));
		TestTrue(TEXT("no collision, overlaps, shadows, or navigation"), Graft->GetCollisionEnabled() == ECollisionEnabled::NoCollision &&
			not Graft->GetGenerateOverlapEvents() && not Graft->CanEverAffectNavigation() && not Graft->CastShadow);

		const FVector Before = Graft->GetComponentLocation();
		Body->SetComponentSpaceTransformsDoubleBuffering(false);
		const int32 Bone = Body->GetBoneIndex(TEXT("body"));
		auto& Pose = Body->GetEditableComponentSpaceTransforms();
		if (TestTrue(TEXT("body has a component-space pose"), Pose.IsValidIndex(Bone)))
		{
			Pose[Bone].AddToTranslation(FVector(0, 0, 24));
			Graft->UpdateComponentToWorld();
			TestTrue(TEXT("changing the body pose moves its graft"), FVector::Dist(Before, Graft->GetComponentLocation()) > 1.0);
		}
		Subsystem->Present(*Host, Full, Settings, true);
		Subsystem->UpdateGraft(*Host, *Body, View, 0.1);
		int32 Grafts = 0;
		for (const UStaticMeshComponent* const Component : TInlineComponentArray<UStaticMeshComponent*>(Host))
		{
			Grafts += Component->GetStaticMesh() == Graft->GetStaticMesh() ? 1 : 0;
		}
		TestTrue(TEXT("rebind preserves exactly one graft"), View.Graft.Get() == Graft && Grafts == 1);
		TestTrue(TEXT("collapse starts attached"), Subsystem->UpdateDeath(*Host, View, 1.0) &&
			Graft->GetAttachParent() == Body && Graft->IsRegistered());
		Subsystem->UpdateDeath(*Host, View, 1.5);
		for (int32 Slot = 0; Slot < 3; ++Slot)
		{
			const UMaterialInstanceDynamic* const Material = Cast<UMaterialInstanceDynamic>(Graft->GetMaterial(Slot));
			float GrowthValue = 0.f;
			TestTrue(TEXT("each section receives the same halfway collapse"), Material &&
				Material->GetScalarParameterValue(FMaterialParameterInfo(TEXT("GraftGrowth")), GrowthValue) &&
				FMath::IsNearlyEqual(GrowthValue, 0.5f));
		}
		TestTrue(TEXT("collapse unregisters graft with no debris"), not Subsystem->UpdateDeath(*Host, View, 2.0) &&
			not Graft->IsRegistered() && not View.Graft.Get());
		return true;
	};
	const bool bRamMounted = CheckHost(true);
	return CheckHost(false) && bRamMounted;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeViewDormantTest, "RTS.PDMerge.View.AbortResumptionAndFog", ViewFlags)

bool FPDMergeViewDormantTest::RunTest(const FString& /*Parameters*/)
{
	const TCHAR* DonorPath = TEXT("/Game/RTS_Survival/Units/PurpleDeath/Crawler/BP_PD_Crawler.BP_PD_Crawler_C");
	UClass* const RamClass = LoadClass<APDVehicle>(nullptr, RamPath);
	UClass* const DonorClass = LoadClass<ASquadUnit>(nullptr, DonorPath);
	if (not TestNotNull(TEXT("real Ram class"), RamClass) || not TestNotNull(TEXT("real Crawler class"), DonorClass))
	{
		return false;
	}
	UWorld* const World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("PDMergeViewDormant"));
	if (not TestNotNull(TEXT("dormant fixture world"), World))
	{
		return false;
	}
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	APDVehicle* const Host = World->SpawnActor<APDVehicle>(RamClass);
	ASquadUnit* const Donor = World->SpawnActor<ASquadUnit>(DonorClass);
	UPDMergeViewSubsystem* const Subsystem = World->GetSubsystem<UPDMergeViewSubsystem>();
	if (not TestNotNull(TEXT("spawn host"), Host) || not TestNotNull(TEXT("spawn donor"), Donor) ||
		not TestNotNull(TEXT("local view"), Subsystem))
	{
		return false;
	}
	const FPDMergeSettings Settings = ViewSettings();
	FPDMergeSnapshot Contact;
	Contact.Revision = 1;
	Contact.FeedStartSeconds = 10.0;
	Contact.FeedEndSeconds = 11.2;
	Contact.FeedingMember = Donor;
	World->TimeSeconds = 10.9;
	Subsystem->Present(*Host, Contact, Settings, true);
	UPDMergeViewSubsystem::FHostView* View = Subsystem->M_Views.Find(Host);
	if (not TestNotNull(TEXT("active contact enters view"), View))
	{
		return false;
	}
	UProceduralMeshComponent* Effect = NewObject<UProceduralMeshComponent>(Host);
	Effect->RegisterComponent();
	View->Effect = Effect;
	View->SeenDonor = Donor;
	View->bShowMealStrip = true;
	Donor->SetActorHiddenInGame(true);
	Subsystem->Tick(0.f);
	TestTrue(TEXT("hidden donor clears the old strip and endpoint"), not Effect->IsRegistered() &&
		not View->Effect.Get() && View->SeenDonor.IsExplicitlyNull() && not View->bShowMealStrip);

	FPDMergeSnapshot Abort;
	Abort.Revision = 2;
	Subsystem->Present(*Host, Abort, Settings, false);
	Subsystem->Tick(0.f);
	TestTrue(TEXT("unpaid abort releases its view and stops ticking"), Subsystem->M_Views.IsEmpty() &&
		not Subsystem->IsTickable());
	TestTrue(TEXT("hidden donor did not request abort audio"), Subsystem->M_Sounds.IsEmpty());
	Subsystem->Present(*Host, Contact, Settings, false);
	TestTrue(TEXT("older contact cannot recreate the view"), Subsystem->M_Views.IsEmpty());

	Contact.Revision = 3;
	Contact.FeedStartSeconds = 12.0;
	Contact.FeedEndSeconds = 13.2;
	World->TimeSeconds = 12.9;
	Subsystem->Present(*Host, Contact, Settings, false);
	View = Subsystem->M_Views.Find(Host);
	if (not TestNotNull(TEXT("new reservation resumes after first abort"), View))
	{
		return false;
	}
	Effect = NewObject<UProceduralMeshComponent>(Host);
	Effect->RegisterComponent();
	View->Effect = Effect;
	Host->SetActorHiddenInGame(true);
	Subsystem->Tick(0.f);
	TestTrue(TEXT("hidden host unregisters a residual effect"), not Effect->IsRegistered() && not View->Effect.Get());
	FPDMergeSnapshot Paid;
	Paid.Revision = 4;
	Paid.Paid = 1;
	Subsystem->Present(*Host, Paid, Settings, false);
	TestTrue(TEXT("hidden payment requests no sound or cord"), Subsystem->M_Sounds.IsEmpty() && not View->bShowMealStrip);
	Host->SetActorHiddenInGame(false);
	Subsystem->Present(*Host, Paid, Settings, true);
	TestTrue(TEXT("revealed baseline retains tissue without replay"), View->Timeline.State.Paid == 1 &&
		Subsystem->M_Sounds.IsEmpty() && not View->bShowMealStrip);
	return true;
}

#endif
