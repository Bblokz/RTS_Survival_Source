#if WITH_DEV_AUTOMATION_TESTS

#include "RTSVisionBindings.h"
#include "CollisionQueryParams.h"
#include "Components/BoxComponent.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"

namespace RTSVisionHideTests
{
	constexpr auto Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	using FIds = TSet<FPrimitiveComponentId>;

	struct FTestWorld
	{
		UWorld* World = UWorld::CreateWorld(EWorldType::EditorPreview, false);
		~FTestWorld()
		{
			if (World)
			{
				World->DestroyWorld(false);
			}
		}
	};

	UBoxComponent* AddBox(AActor& Actor, const FName Name = NAME_None)
	{
		auto* Box = NewObject<UBoxComponent>(&Actor, Name);
		if (auto* Root = Actor.GetRootComponent())
		{
			Box->SetupAttachment(Root);
		}
		else
		{
			Actor.SetRootComponent(Box);
		}
		Box->RegisterComponent();
		return Box;
	}

	AActor* AddActor(UWorld& World)
	{
		auto* Actor = World.SpawnActor<AActor>();
		if (Actor)
		{
			AddBox(*Actor);
		}
		return Actor;
	}

	void Attach(AActor& Child, USceneComponent& Parent)
	{
		Child.AttachToComponent(&Parent, FAttachmentTransformRules::KeepRelativeTransform);
	}

	/** The plain engine walk, repeated on every call. HidePrimitives must never return less. */
	void AddWalk(const AActor& Root, FIds& Ids)
	{
		TArray<AActor*> Actors;
		Root.GetAttachedActors(Actors, true, true);
		Actors.Add(const_cast<AActor*>(&Root));
		for (const AActor* Actor : Actors)
		{
			Actor->ForEachComponent<UPrimitiveComponent>(false, [&Ids](const UPrimitiveComponent* Component)
			{
				Ids.Add(Component->GetPrimitiveSceneId());
			});
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSVisionHideTest, "RTS.Net.Vision.Hide", RTSVisionHideTests::Flags)
bool FRTSVisionHideTest::RunTest(const FString& Parameters)
{
	using namespace RTSVisionHideTests;
	FTestWorld Scope;
	if (not TestNotNull(TEXT("world"), Scope.World))
	{
		return false;
	}
	AActor* const Tank = AddActor(*Scope.World);
	AActor* const Other = AddActor(*Scope.World);
	AActor* const Turret = AddActor(*Scope.World);
	AActor* const Barrel = AddActor(*Scope.World);
	if (not TestTrue(TEXT("actors"), Tank && Other && Turret && Barrel))
	{
		return false;
	}
	FRTSVisionBindings Vision;
	Vision.M_Viewer = RTSVision::Host;
	Vision.bM_Picture = true;
	Vision.Track(*Tank);
	Vision.Track(*Other);
	const auto Hide = [&Vision]()
	{
		FIds Ids;
		Vision.HidePrimitives(Ids);
		return Ids;
	};
	// Every check is the very next view after a change. A single late frame fails.
	const auto Check = [&](const TCHAR* Label, const TArray<const AActor*>& Roots)
	{
		FIds Expected;
		for (const AActor* Root : Roots)
		{
			AddWalk(*Root, Expected);
		}
		const FIds Actual = Hide();
		TestTrue(Label, Actual.Includes(Expected));
		TestEqual(Label, Actual.Num(), Expected.Num());
	};
	const auto Id = [](const UPrimitiveComponent* Component)
	{
		return Component->GetPrimitiveSceneId();
	};
	Check(TEXT("first view"), {Tank, Other});

	auto* const Late = NewObject<UBoxComponent>(Tank);
	TestTrue(TEXT("unregistered component"), Hide().Contains(Id(Late)));
	Late->SetupAttachment(Tank->GetRootComponent());
	Late->RegisterComponent();
	TestTrue(TEXT("component added later"), Hide().Contains(Id(Late)));

	const FPrimitiveComponentId Before = Id(Late);
	Late->UnregisterComponent();
	TestTrue(TEXT("hidden while unregistered"), Hide().Contains(Before));
	Late->RegisterComponent();
	Late->MarkRenderStateDirty();
	TestTrue(TEXT("same id after registering again"), Id(Late) == Before);
	TestTrue(TEXT("component registered again"), Hide().Contains(Id(Late)));

	// One out and one in keeps the component count.
	const int32 Count = Tank->GetComponents().Num();
	Late->DestroyComponent();
	auto* const Swapped = AddBox(*Tank);
	TestEqual(TEXT("same count"), Tank->GetComponents().Num(), Count);
	TestTrue(TEXT("swapped component"), Hide().Contains(Id(Swapped)));
	TestFalse(TEXT("destroyed component"), Hide().Contains(Before));

	// A second object of the same name is built in the memory of the first, but gets a new id.
	const FName Name(TEXT("RTSVisionReused"));
	auto* const First = AddBox(*Tank, Name);
	const FPrimitiveComponentId FirstId = Id(First);
	TestTrue(TEXT("named component"), Hide().Contains(FirstId));
	First->DestroyComponent();
	auto* const Reused = AddBox(*Tank, Name);
	TestFalse(TEXT("new id for the reused name"), Id(Reused) == FirstId);
	TestTrue(TEXT("reused component"), Hide().Contains(Id(Reused)));

	auto* const TurretBox = Cast<UPrimitiveComponent>(Turret->GetRootComponent());
	auto* const BarrelBox = Cast<UPrimitiveComponent>(Barrel->GetRootComponent());
	TestFalse(TEXT("loose actor"), Hide().Contains(Id(TurretBox)));
	Attach(*Turret, *Swapped);
	TestTrue(TEXT("actor attached later"), Hide().Contains(Id(TurretBox)));
	Attach(*Barrel, *TurretBox);
	TestTrue(TEXT("nested actor attached later"), Hide().Contains(Id(BarrelBox)));
	auto* const TurretLate = AddBox(*Turret);
	TestTrue(TEXT("component added to an attached actor"), Hide().Contains(Id(TurretLate)));
	Check(TEXT("attached tree"), {Tank, Other});
	Turret->DetachFromActor(FDetachmentTransformRules::KeepRelativeTransform);
	TestFalse(TEXT("detached actor"), Hide().Contains(Id(TurretBox)));
	Attach(*Turret, *Swapped);

	// A towed gun has its own entry. Its shown state does not reveal it on a hidden carrier.
	Attach(*Other, *Swapped);
	Check(TEXT("hidden on hidden"), {Tank, Other});
	auto& TankEntry = Vision.M_Entries.FindChecked(Tank);
	auto& OtherEntry = Vision.M_Entries.FindChecked(Other);
	OtherEntry.bShown = true;
	Check(TEXT("shown on hidden"), {Tank, Other});
	OtherEntry.bShown = false;
	Other->DetachFromActor(FDetachmentTransformRules::KeepRelativeTransform);

	TankEntry.bShown = true;
	Check(TEXT("entered vision"), {Other});
	auto* const WhileShown = AddBox(*Turret);
	TankEntry.bShown = false;
	TestTrue(TEXT("left vision with a new component"), Hide().Contains(Id(WhileShown)));
	TankEntry.bHoldDeath = true;
	Check(TEXT("death in view"), {Other});
	Vision.bM_Picture = false;
	Check(TEXT("no picture"), {Tank, Other});
	Vision.bM_Picture = true;
	TankEntry.bHoldDeath = false;

	FIds Existing;
	const FPrimitiveComponentId Foreign = Id(AddBox(*AddActor(*Scope.World)));
	Existing.Add(Foreign);
	Vision.HidePrimitives(Existing);
	TestTrue(TEXT("existing ids stay"), Existing.Contains(Foreign));

	const FPrimitiveComponentId BarrelId = Id(BarrelBox);
	Barrel->Destroy();
	TestFalse(TEXT("destroyed attached actor"), Hide().Contains(BarrelId));
	Check(TEXT("rest of the tree"), {Tank, Other});
	Tank->Destroy();
	Check(TEXT("destroyed root"), {Other});
	Vision.Shutdown();
	TestTrue(TEXT("match end"), Hide().IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSVisionCursorTest, "RTS.Net.Vision.Cursor", RTSVisionHideTests::Flags)
bool FRTSVisionCursorTest::RunTest(const FString& Parameters)
{
	using namespace RTSVisionHideTests;
	FTestWorld Scope;
	if (not TestNotNull(TEXT("world"), Scope.World))
	{
		return false;
	}
	// More hidden actors than single retries, then the ground.
	constexpr int32 Crowd = 9;
	FRTSVisionBindings Vision;
	Vision.M_Viewer = RTSVision::Host;
	Vision.bM_Picture = true;
	TArray<AActor*> Ray;
	for (int32 Index = 0; Index <= Crowd; ++Index)
	{
		AActor* const Actor = AddActor(*Scope.World);
		if (not TestNotNull(TEXT("actor"), Actor))
		{
			return false;
		}
		Ray.Add(Actor);
		if (Index < Crowd)
		{
			Vision.Track(*Actor);
		}
	}
	AActor* const Ground = Ray.Last();
	int32 Traces = 0;
	// Stands in for the physics trace: the first actor on the ray that the query does not ignore.
	const auto Trace = [&Ray, &Traces](const FCollisionQueryParams& Query, FHitResult& Hit)
	{
		++Traces;
		for (AActor* Actor : Ray)
		{
			if (not Query.GetIgnoredSourceObjects().Contains(Actor->GetUniqueID()))
			{
				Hit = FHitResult(Actor, Cast<UPrimitiveComponent>(Actor->GetRootComponent()), FVector::ZeroVector, FVector::UpVector);
				return true;
			}
		}
		return false;
	};
	const auto Check = [&](const TCHAR* Label, const AActor* Expected)
	{
		Traces = 0;
		FCollisionQueryParams Query;
		FHitResult Hit;
		TestTrue(Label, Vision.TraceShown(Query, Hit, Trace) == (Expected != nullptr));
		TestTrue(Label, Hit.GetActor() == Expected);
		// The old way: ignore all hidden actors first.
		FCollisionQueryParams All;
		FHitResult AllHit;
		Vision.IgnoreHidden(All);
		Trace(All, AllHit);
		TestTrue(Label, AllHit.GetActor() == Expected);
	};
	Check(TEXT("hidden crowd"), Ground);
	Vision.M_Entries.FindChecked(Ray[0]).bShown = true;
	Check(TEXT("shown first"), Ray[0]);
	Vision.bM_Picture = false;
	Check(TEXT("no picture"), Ground);
	Vision.bM_Picture = true;
	Vision.M_Entries.FindChecked(Ray[0]).bShown = false;
	Vision.M_Entries.FindChecked(Ray[2]).bShown = true;
	Check(TEXT("shown behind two hidden"), Ray[2]);
	Attach(*Ray[2], *Ray[1]->GetRootComponent());
	Check(TEXT("shown on a hidden carrier"), Ground);
	Swap(Ray[0], Ray[Crowd]);
	Check(TEXT("ground first"), Ground);
	TestEqual(TEXT("one trace when nothing hidden is hit"), Traces, 2);
	Attach(*Ground, *Ray[1]->GetRootComponent());
	Check(TEXT("nothing left"), nullptr);
	return true;
}
#endif
