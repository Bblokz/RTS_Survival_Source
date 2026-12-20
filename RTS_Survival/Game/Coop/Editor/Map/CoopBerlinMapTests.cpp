#include "../../Map/CoopBerlinBindings.h"

#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "../../Players/Arrival/CoopArrivalDirector.h"
#include "../../../Net/Lobby/RTSCoopMatchSetup.h"
#include "Components/BoxComponent.h"
#include "Components/BrushComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Editor.h"
#include "Engine/BlockingVolume.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "FileHelpers.h"
#include "LandscapeProxy.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Resources/Resource.h"
#include "RTS_Survival/Resources/ResourceComponent/ResourceComponent.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"

namespace CoopSavedMap
{
	void Audit(UWorld& World, TArray<FString>& Problems);
}

namespace CoopBerlinTests
{
	void Navigation(FAutomationTestBase& Test, UWorld& World, const ACoopBerlinBindings& Root,
		const TArray<FVector>& Bases);

	static bool Ground(UWorld& World, const FVector& Position)
	{
		constexpr double GroundToleranceCm = 100;
		for (TActorIterator<ALandscapeProxy> Landscape(&World); Landscape; ++Landscape)
		{
			const auto Height = Landscape->GetHeightAtLocation(Position);
			if (Height.IsSet() && FMath::Abs(Position.Z - Height.GetValue()) <= GroundToleranceCm)
			{
				return true;
			}
		}
		FHitResult Hit;
		const FVector Offset = FVector::UpVector * GroundToleranceCm;
		return World.LineTraceSingleByChannel(Hit, Position + Offset, Position - Offset, COLLISION_TRACE_LANDSCAPE)
			&& Hit.ImpactNormal.Z > 0;
	}

	static void Clear(FAutomationTestBase& Test, UWorld& World, const FTransform& Site, const FString& Label)
	{
		// Reserve a 15 m square around the deployment pivot, above pavement and terrain seams.
		const FVector HalfSize(750, 750, 200);
		constexpr double GroundClearanceCm = 50;
		const FVector Centre = Site.GetLocation() + FVector::UpVector * (HalfSize.Z + GroundClearanceCm);
		TArray<FOverlapResult> Hits;
		World.OverlapMultiByObjectType(Hits, Centre, Site.GetRotation(),
			FCollisionObjectQueryParams(FCollisionObjectQueryParams::AllObjects), FCollisionShape::MakeBox(HalfSize));
		for (const auto& Hit : Hits)
		{
			const auto* Mesh = Cast<UStaticMeshComponent>(Hit.GetComponent());
			if (Mesh && (Mesh->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Block
				|| Mesh->GetCollisionResponseToChannel(ECC_Vehicle) == ECR_Block
				|| Mesh->GetCollisionResponseToChannel(COLLISION_OBJ_PLAYER) == ECR_Block
				|| Mesh->GetCollisionResponseToChannel(COLLISION_OBJ_ENEMY) == ECR_Block))
			{
				Test.AddError(Label + TEXT(" blocked by ") + Mesh->GetPathName());
			}
		}
	}

	static void Field(FAutomationTestBase& Test, const FCoopStartArea& Area, TSet<const AActor*>& Members,
		const FString& Label)
	{
		for (const auto& Resource : Area.Resources)
		{
			const auto* Actor = Resource.Get();
			const auto* Component = Actor ? Actor->GetResourceComponent() : nullptr;
			Test.TestTrue(Label + TEXT(" unique Radixite member"), IsValid(Component)
				&& Component->GetResourceType() == ERTSResourceType::Resource_Radixite
				&& Component->GetTotalAmount() > 0 && not Members.Contains(Actor));
			Members.Add(Actor);
		}
	}

	static void Truck(FAutomationTestBase& Test, const ACoopBerlinBindings& Root, const FString& Id,
		const FVector& Base)
	{
		const auto* Crane = Root.Source(TEXT("SupplyPoint_Crane")).Get();
		const auto Legs = Root.Route(*Id);
		constexpr double AccessRadiusCm = 2500;
		Test.TestTrue(Id + TEXT(" goes from own HQ to crane"), Crane && Legs.Num() >= 2
			&& FVector::Dist2D(Base, Legs[0]) <= AccessRadiusCm
			&& FVector::Dist2D(Crane->GetActorLocation(), Legs.Last()) <= AccessRadiusCm);
	}

	static TArray<FVector> Starts(FAutomationTestBase& Test, UWorld& World, const ACoopBerlinBindings& Root)
	{
		TArray<FVector> Bases;
		TSet<const AActor*> Members;
		constexpr int32 HumanCount = 2;
		for (int32 Id = 1; Id <= HumanCount; ++Id)
		{
			const FString Seat = FString::FromInt(Id);
			auto* Start = Root.Start(Id).Get();
			auto* Crater = Root.Source(*FString(TEXT("Coop.Field.") + Seat)).Get();
			FCoopStartArea Area;
			if (not Start || not Crater || not Area.Read(*Start, *Crater))
			{
				Test.AddError(TEXT("Missing markers or harvest members at start ") + Seat);
				continue;
			}
			Field(Test, Area, Members, Seat);
			Bases.Add(Area.Headquarters.GetLocation());
			Clear(Test, World, Area.Headquarters, TEXT("HQ ") + Seat);
			Clear(Test, World, Area.Alternate, TEXT("Alternate ") + Seat);
			Truck(Test, Root, TEXT("Truck") + Seat, Bases.Last());
			for (int32 Index = 0; Index < UE_ARRAY_COUNT(Area.Entry); ++Index)
			{
				const FString Lane = Seat + TEXT(" lane ") + FString::FromInt(Index);
				Test.TestTrue(Lane + TEXT(" entry on ground"), Ground(World, Area.Entry[Index].GetLocation()));
				Test.TestTrue(Lane + TEXT(" line on ground"), Ground(World, Area.Line[Index].GetLocation()));
			}
		}
		constexpr double SeparationCm = 8000;
		Test.TestTrue(TEXT("Independent starts at least 80 m apart"), Bases.Num() == HumanCount
			&& FVector::Dist2D(Bases[0], Bases[1]) >= SeparationCm);
		return Bases;
	}

	static void SovietHome(FAutomationTestBase& Test, UWorld& World, const ACoopBerlinBindings& Root)
	{
		auto* Home = Root.Home().Get();
		if (not Test.TestNotNull(TEXT("Soviet home"), Home))
		{
			return;
		}
		const auto Volumes = Home->GetComponentsByTag(UBoxComponent::StaticClass(), TEXT("Volume"));
		const auto Sites = Home->GetComponentsByTag(USceneComponent::StaticClass(), TEXT("HQ"));
		const auto* Volume = Volumes.Num() == 1 ? Cast<UBoxComponent>(Volumes[0]) : nullptr;
		const auto* Site = Sites.Num() == 1 ? Cast<USceneComponent>(Sites[0]) : nullptr;
		if (not Volume || not Site)
		{
			Test.AddError(TEXT("Soviet home requires one box and HQ marker"));
			return;
		}
		const FBox Bounds = Volume->Bounds.GetBox();
		Test.TestTrue(TEXT("Soviet home box level and axis-aligned"), Volume->GetComponentQuat().IsIdentity());
		Test.TestTrue(TEXT("Soviet HQ inside home"), Bounds.IsInside(Site->GetComponentLocation()));
		Clear(Test, World, Site->GetComponentTransform(), TEXT("Soviet HQ"));
		TSet<ERTSResourceType> Fields;
		for (const auto& Link : Root.Links)
		{
			if (not Link.Key.ToString().StartsWith(TEXT("Coop.SovietField.")))
			{
				continue;
			}
			const auto* Field = Cast<ACPPResourceMaster>(Link.Target.Get());
			const auto* Resource = Field ? Field->GetResourceComponent() : nullptr;
			if (not IsValid(Resource) || Resource->GetTotalAmount() <= 0)
			{
				Test.AddError(TEXT("Missing or empty field ") + Link.Key.ToString());
				continue;
			}
			Test.TestTrue(Link.Key.ToString(), Bounds.IsInsideOrOn(Field->GetActorLocation()));
			Fields.Add(Resource->GetResourceType());
		}
		Test.TestTrue(TEXT("Soviet metal field"), Fields.Contains(ERTSResourceType::Resource_Metal));
		Test.TestTrue(TEXT("Soviet Radixite field"), Fields.Contains(ERTSResourceType::Resource_Radixite));
	}

	static void Leg(FAutomationTestBase& Test, UWorld& World, const FCoopRoute& Route, const int32 Index)
	{
		const FVector From = Route.Legs[Index - 1];
		const FVector To = Route.Legs[Index];
		if (From.ContainsNaN() || To.ContainsNaN())
		{
			return;
		}
		for (TActorIterator<ABlockingVolume> Volume(&World); Volume; ++Volume)
		{
			auto* Brush = Volume->GetBrushComponent();
			if (not Brush || not Brush->IsQueryCollisionEnabled())
			{
				continue;
			}
			FHitResult Hit;
			if (Volume->EncompassesPoint(From) || Volume->EncompassesPoint(To)
				|| Brush->LineTraceComponent(Hit, From, To, FCollisionQueryParams::DefaultQueryParam))
			{
				Test.AddError(FString::Printf(TEXT("%s leg %d crosses %s"), *Route.Id.ToString(), Index, *Volume->GetName()));
			}
		}
	}

	static void Layout(FAutomationTestBase& Test, UWorld& World)
	{
		const auto* Root = FCoopMapValidator::Bindings(World);
		const auto* Map = Root ? Root->Definition.LoadSynchronous() : nullptr;
		if (not Test.TestNotNull(TEXT("Berlin map definition"), Map))
		{
			return;
		}
		const auto Bases = Starts(Test, World, *Root);
		SovietHome(Test, World, *Root);
		for (const auto& Route : Map->Routes)
		{
			for (int32 Index = 1; Index < Route.Legs.Num(); ++Index)
			{
				Leg(Test, World, Route, Index);
			}
		}
		Navigation(Test, World, *Root, Bases);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopBerlinSavedLevel, "RTS.Coop.BerlinMap.SavedLevel",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCoopBerlinSavedLevel::RunTest(const FString&)
{
	const FString Package = TEXT("/Game/RTS_Survival/Maps/COOP/Coop_Berlin");
	FString Filename;
	if (not FPackageName::DoesPackageExist(Package, &Filename))
	{
		AddWarning(TEXT("SKIPPED RTS.Coop.BerlinMap.SavedLevel - Coop_Berlin package is missing"));
		return true;
	}
	FRTSLobbyView View;
	View.Setup.Shared.Map = ERTSCoopMap::Berlin;
	FRTSLobbyLock Lock;
	Lock.Freeze(View);
	TestTrue(TEXT("Lobby content key"), View.Setup.ContentId == FGuid::NewDeterministicGuid(RTSLobby::Content()));
	TestEqual(TEXT("Lobby Berlin package"), View.Setup.Shared.Package(), Package);
	TestTrue(TEXT("Frozen lobby content resolves"), View.Setup.HasContent());

	TArray<UPackage*> Dirty;
	FEditorFileUtils::GetDirtyWorldPackages(Dirty);
	if (not GEditor || GEditor->PlayWorld || not Dirty.IsEmpty())
	{
		AddError(TEXT("Run BerlinMap in a clean editor without PIE or unsaved levels"));
		return false;
	}
	if (not FEditorFileUtils::LoadMap(Filename, false, false))
	{
		AddError(TEXT("Failed to load saved Coop_Berlin"));
		return false;
	}
	UWorld* World = GEditor->GetEditorWorldContext().World();
	if (not World || World->GetOutermost()->GetName() != Package)
	{
		AddError(TEXT("Redirected Berlin world"));
		return false;
	}
	World->FlushLevelStreaming(EFlushLevelStreamingType::Full);
	TArray<FString> Problems;
	CoopSavedMap::Audit(*World, Problems);
	for (const FString& Problem : Problems)
	{
		AddError(Problem);
	}
	CoopBerlinTests::Layout(*this, *World);
	return not HasAnyErrors();
}
#endif
