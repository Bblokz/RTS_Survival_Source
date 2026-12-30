#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if WITH_DEV_AUTOMATION_TESTS && RTS_WITH_MAP_TESTS

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Gifts/PDMergeGiftGeometry.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/View/PDMergeViewSubsystem.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDVehicle.h"
#include "StaticMeshResources.h"

namespace PDMergeGiftViewTests
{
	constexpr auto Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr TCHAR RamClass[] = TEXT("/Game/RTS_Survival/Units/PurpleDeath/Ram/BP_PD_Ram.BP_PD_Ram_C");
	constexpr TCHAR WalkerClass[] = TEXT("/Game/RTS_Survival/Units/PurpleDeath/QuillWalker/BP_PD_QuillWalker.BP_PD_QuillWalker_C");

	FPDMergeSettings Settings(const EPDGiftShape Shape)
	{
		FPDMergeSettings Value;
		Value.Shape = Shape;
		Value.Capacity = 12;
		Value.TrialFraction = .5f;
		Value.RipenSecondsPerPoint = .5f;
		Value.DelaySeconds = Shape == EPDGiftShape::Wire ? .6f : .4f;
		Value.WireLengthCm = 500.f;
		Value.WireWidthCm = 100.f;
		Value.WireLifeSeconds = 6.f;
		Value.BurstRadiusCm = 250.f;
		Value.RangeCm = 600.f;
		Value.FanHalfAngleDegrees = 45.f;
		return Value;
	}

	FPDMergeSnapshot Cast(const EPDGiftShape Shape, const uint32 Serial, const uint32 Revision, const double Start)
	{
		FPDMergeSnapshot Value;
		Value.Paid = 6;
		Value.Ripe = 6.f;
		Value.bTrialSpent = true;
		Value.Revision = Revision;
		Value.Cast = {Shape, FVector(0, 0, 20), FVector(555, 0, 20), Start, Serial};
		return Value;
	}

	APDVehicle* SpawnHost(UWorld& World, const TCHAR* Path)
	{
		UClass* const Class = LoadClass<APDVehicle>(nullptr, Path);
		FActorSpawnParameters SpawnParameters;
		SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		return IsValid(Class) ? World.SpawnActor<APDVehicle>(Class, SpawnParameters) : nullptr;
	}

	UBoxComponent* Ground(UWorld& World, const FVector& Origin, const FVector& Extent)
	{
		AActor* const Carrier = World.SpawnActor<AActor>();
		if (not IsValid(Carrier))
		{
			return nullptr;
		}
		UBoxComponent* const Box = NewObject<UBoxComponent>(Carrier);
		Carrier->SetRootComponent(Box);
		Box->SetBoxExtent(Extent);
		Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Box->SetCollisionResponseToAllChannels(ECR_Ignore);
		Box->SetCollisionResponseToChannel(COLLISION_TRACE_LANDSCAPE, ECR_Block);
		Box->SetWorldLocation(Origin);
		Box->RegisterComponent();
		return Box;
	}

	void TickAt(UWorld& World, UPDMergeViewSubsystem& View, const double Now)
	{
		World.TimeSeconds = Now;
		View.Tick(0.f);
	}

	bool VectorMatches(const UStaticMeshComponent& Mesh, const FName Name, const FLinearColor& Expected)
	{
		for (int32 Slot = 0; Slot < Mesh.GetNumMaterials(); ++Slot)
		{
			const UMaterialInstanceDynamic* const Material = ::Cast<UMaterialInstanceDynamic>(Mesh.GetMaterial(Slot));
			FLinearColor Value;
			if (not IsValid(Material) || not Material->GetVectorParameterValue(FMaterialParameterInfo(Name), Value) ||
				not Value.Equals(Expected, UE_KINDA_SMALL_NUMBER))
			{
				return false;
			}
		}
		return true;
	}

	bool CheckAbsent(FAutomationTestBase& Test, APDVehicle& Host, const TCHAR* Label)
	{
		PDMergeView::FGiftFrame Frame;
		Frame.Serial = 999;
		Frame.Phase = 1;
		Frame.Age = 12.f;
		Frame.EventAge = 11.f;
		return Test.TestFalse(Label, PDMergeView::ReadGiftFrame(Host, Frame)) &&
			Test.TestTrue(TEXT("failed observation resets every field"), Frame.Mesh.IsExplicitlyNull() &&
				Frame.Serial == 0 && Frame.Phase == -1 && Frame.Age == 0.f && Frame.EventAge == 0.f);
	}

	bool CheckFrame(FAutomationTestBase& Test, APDVehicle& Host, const uint32 Serial, const int32 Phase,
	                const double Age, const double EventAge, PDMergeView::FGiftFrame& Frame)
	{
		if (not Test.TestTrue(TEXT("read the registered Gift frame"), PDMergeView::ReadGiftFrame(Host, Frame)))
		{
			return false;
		}
		Test.TestEqual(TEXT("applied serial"), Frame.Serial, Serial);
		Test.TestEqual(TEXT("applied phase"), Frame.Phase, Phase);
		Test.TestTrue(TEXT("applied clock and event clock"), FMath::IsNearlyEqual(Frame.Age, static_cast<float>(Age)) &&
			FMath::IsNearlyEqual(Frame.EventAge, static_cast<float>(EventAge)));
		return Frame.Mesh.IsValid();
	}

	void CheckAsset(FAutomationTestBase& Test, const TCHAR* Path, const TArray<FName>& SlotNames,
	                const TArray<const TCHAR*>& MaterialPaths, const TArray<int32>& Triangles)
	{
		const UStaticMesh* const Mesh = LoadObject<UStaticMesh>(nullptr, Path, nullptr, LOAD_NoWarn);
		if (not Test.TestNotNull(Path, Mesh) || not Test.TestNotNull(TEXT("gift render data"), Mesh->GetRenderData()))
		{
			return;
		}
		const auto& Lods = Mesh->GetRenderData()->LODResources;
		const auto& Slots = Mesh->GetStaticMaterials();
		if (not Test.TestEqual(TEXT("one authored LOD"), Lods.Num(), 1) ||
			not Test.TestEqual(TEXT("matching asset slot count"), Slots.Num(), SlotNames.Num()) ||
			not Test.TestEqual(TEXT("matching drawn section count"), Lods[0].Sections.Num(), SlotNames.Num()))
		{
			return;
		}
		const FStaticMeshLODResources& Lod = Lods[0];
		Test.TestEqual(TEXT("eight packed UV channels"), Lod.VertexBuffers.StaticMeshVertexBuffer.GetNumTexCoords(), 8u);
		Test.TestTrue(TEXT("packed UVs use full precision"), Lod.VertexBuffers.StaticMeshVertexBuffer.GetUseFullPrecisionUVs());
		for (int32 Slot = 0; Slot < Slots.Num(); ++Slot)
		{
			const FStaticMeshSection& Section = Lod.Sections[Slot];
			Test.TestEqual(TEXT("expected section name"), Slots[Slot].MaterialSlotName, SlotNames[Slot]);
			Test.TestEqual(TEXT("expected section triangles"), static_cast<int32>(Section.NumTriangles), Triangles[Slot]);
			Test.TestEqual(TEXT("identity section mapping"), Section.MaterialIndex, Slot);
			Test.TestFalse(TEXT("section collision is disabled"), Section.bEnableCollision);
			const UMaterialInterface* const Material = Slots[Slot].MaterialInterface;
			Test.TestTrue(TEXT("approved material assigned"), IsValid(Material) && Material->GetPathName() == MaterialPaths[Slot]);
		}
	}

	bool CheckWireSpring(FAutomationTestBase& Test, UPDMergeViewSubsystem& View, APDVehicle& Host, const FPDMergeSettings& Wire)
	{
		using namespace PDMergeView;
		UWorld& World = *Host.GetWorld();
		FPDMergeSnapshot State = Cast(EPDGiftShape::Wire, 7, 1, 10.0);
		World.TimeSeconds = 10.2;
		View.Present(Host, State, Wire, true);
		FGiftFrame Frame;
		if (not CheckFrame(Test, Host, 7, 0, .2, 0.0, Frame))
		{
			return false;
		}
		UStaticMeshComponent* const Mesh = Frame.Mesh.Get();
		Test.TestTrue(TEXT("wire centre fitted once and remains unattached"), Mesh->GetComponentLocation().Equals(FVector(555, 0, 8)) &&
			not Mesh->GetAttachParent() && Mesh->GetComponentTransform().GetScale3D().Equals(FVector::OneVector));
		Test.TestTrue(TEXT("Gift shadows cast while shown, without collision or navigation"), Mesh->CastShadow &&
			not Mesh->bCastHiddenShadow && Mesh->GetCollisionEnabled() == ECollisionEnabled::NoCollision &&
			not Mesh->GetGenerateOverlapEvents() && not Mesh->CanEverAffectNavigation());
		Test.TestTrue(TEXT("dimensions and distinct last fit station reach both MIDs"),
			VectorMatches(*Mesh, TEXT("GiftDimensions"), FLinearColor(.6f, 6, 500, 250)) &&
			VectorMatches(*Mesh, TEXT("GiftGroundB"), FLinearColor(20, 0, 0, 0)));
		Host.SetActorLocation(FVector(0, 150, 0));
		World.TimeSeconds = 10.9;
		const FVector Point(520, 125, 32);
		View.Spring(Host, Point, 7);
		State.Cast = {};
		++State.Revision;
		View.Present(Host, State, Wire, true);
		if (not CheckFrame(Test, Host, 7, 1, .9, 0.0, Frame))
		{
			return false;
		}
		Test.TestTrue(TEXT("spring uses the same component and actual signed crossing"), Frame.Mesh.Get() == Mesh &&
			Mesh->GetComponentLocation().Equals(FVector(555, 0, 8)) &&
			VectorMatches(*Mesh, TEXT("GiftCrossing"), FLinearColor(-35, -125, 24, 0)));
		TickAt(World, View, 11.02);
		View.Spring(Host, FVector(540, 20, 12), 7);
		TickAt(World, View, 11.02);
		CheckFrame(Test, Host, 7, 1, 1.02, .12, Frame);
		Test.TestTrue(TEXT("duplicate does not retarget"), VectorMatches(*Mesh, TEXT("GiftCrossing"), FLinearColor(-35, -125, 24, 0)));
		Host.SetActorHiddenInGame(true);
		CheckAbsent(Test, Host, TEXT("concealment blocks observation immediately"));
		TickAt(World, View, 11.04);
		Test.TestFalse(TEXT("concealment unregisters the sprung mesh and shadow"), Mesh->IsRegistered());
		Host.SetActorHiddenInGame(false);
		View.Present(Host, State, Wire, true);
		CheckAbsent(Test, Host, TEXT("castless reveal does not replay spring"));
		return true;
	}

	void CheckWireExpiry(FAutomationTestBase& Test, UPDMergeViewSubsystem& View, APDVehicle& Host, const FPDMergeSettings& Wire,
	                     UBoxComponent& RaisedGround)
	{
		using namespace PDMergeView;
		UWorld& World = *Host.GetWorld();
		FPDMergeSnapshot State = Cast(EPDGiftShape::Wire, 8, 3, 20.0);
		const double Due = PDMergeGifts::Expiry(State.Cast, Wire);
		World.TimeSeconds = 20.2;
		View.Present(Host, State, Wire, true);
		FGiftFrame Frame;
		if (not CheckFrame(Test, Host, 8, 0, .2, 0.0, Frame))
		{
			return;
		}
		UStaticMeshComponent* const Mesh = Frame.Mesh.Get();
		RaisedGround.AddWorldOffset(FVector(0, 0, 50));
		TickAt(World, View, Due - .01);
		CheckFrame(Test, Host, 8, 0, Due - .01 - 20.0, 0, Frame);
		Test.TestTrue(TEXT("live window preserves cached ground through the last armed frame"),
			VectorMatches(*Mesh, TEXT("GiftGroundB"), FLinearColor(20, 0, 0, 0)));
		TickAt(World, View, Due + .02);
		State.Cast = {};
		++State.Revision;
		View.Present(Host, State, Wire, true);
		View.Spring(Host, FVector(555, 0, 8), 8);
		CheckFrame(Test, Host, 8, 2, Due + .02 - 20.0, .02, Frame);
		Test.TestTrue(TEXT("expiry retains the mesh and has no crossing"), Frame.Mesh.Get() == Mesh &&
			VectorMatches(*Mesh, TEXT("GiftCrossing"), FLinearColor(0, 0, 0, 0)));
		TickAt(World, View, Due + .53);
		CheckAbsent(Test, Host, TEXT("quiet sink has a finite lifetime"));
		Test.TestFalse(TEXT("quiet sink unregisters the mesh"), Mesh->IsRegistered());
	}

	void CheckFanReveal(FAutomationTestBase& Test, UPDMergeViewSubsystem& View, APDVehicle& Host,
	                    const FPDMergeSettings& Fan)
	{
		using namespace PDMergeView;
		UWorld& World = *Host.GetWorld();
		FPDMergeSnapshot State = Cast(EPDGiftShape::Fan, 22, 3, 40.0);
		World.TimeSeconds = 40.2;
		Host.SetActorHiddenInGame(true);
		View.Present(Host, State, Fan, false);
		CheckAbsent(Test, Host, TEXT("hidden fan does not mount"));
		const double Due = PDMergeGifts::Arms(State.Cast, Fan);
		Host.SetActorHiddenInGame(false);
		View.Present(Host, State, Fan, true);
		FGiftFrame Frame;
		CheckFrame(Test, Host, 22, 0, .2, 0.0, Frame);
		World.TimeSeconds = Due + .03;
		State.Cast = {};
		++State.Revision;
		View.Present(Host, State, Fan, true);
		CheckAbsent(Test, Host, TEXT("silent fan clear never becomes a release"));
	}

	UStaticMeshComponent* CheckWireRebind(FAutomationTestBase& Test, UPDMergeViewSubsystem& View, APDVehicle& Host,
	                                     const FPDMergeSettings& Wire)
	{
		using namespace PDMergeView;
		UWorld& World = *Host.GetWorld();
		const FPDMergeSnapshot State = Cast(EPDGiftShape::Wire, 9, 5, 50.0);
		World.TimeSeconds = 50.7;
		View.Present(Host, State, Wire, true);
		FGiftFrame Frame;
		if (not CheckFrame(Test, Host, 9, 0, .7, 0.0, Frame))
		{
			return nullptr;
		}
		UStaticMeshComponent* const Mesh = Frame.Mesh.Get();
		Mesh->SetHiddenInGame(true);
		CheckAbsent(Test, Host, TEXT("readback honours the visible component flag"));
		Mesh->SetHiddenInGame(false);
		Mesh->SetMaterial(1, Mesh->GetStaticMesh()->GetMaterial(1));
		CheckAbsent(Test, Host, TEXT("an asset material in place of its MID fails the readback"));
		Mesh->DestroyComponent();
		TickAt(World, View, 50.8);
		return CheckFrame(Test, Host, 9, 0, .8, 0.0, Frame) ? Frame.Mesh.Get() : nullptr;
	}

	void CheckFanClear(FAutomationTestBase& Test, UPDMergeViewSubsystem& View, APDVehicle& Host, const FPDMergeSettings& Fan)
	{
		using namespace PDMergeView;
		UWorld& World = *Host.GetWorld();
		FPDMergeSnapshot State = Cast(EPDGiftShape::Fan, 21, 1, 30.0);
		State.Cast.Origin = FVector(130, 110, 30);
		State.Cast.Aim = FVector(130, 550, 20);
		const double Due = PDMergeGifts::Arms(State.Cast, Fan);
		World.TimeSeconds = 30.2;
		View.Present(Host, State, Fan, true);
		FGiftFrame Frame;
		if (not CheckFrame(Test, Host, 21, 0, .2, 0.0, Frame))
		{
			return;
		}
		UStaticMeshComponent* const Mesh = Frame.Mesh.Get();
		Test.TestTrue(TEXT("fan has one MID and is fixed at the bow and aim heading"), Mesh->GetNumMaterials() == 1 &&
			Mesh->GetComponentLocation().Equals(FVector(130, 110, 8)) &&
			Mesh->GetForwardVector().Equals(FVector(0, 1, 0)) &&
			VectorMatches(*Mesh, TEXT("GiftDimensions"), FLinearColor(.4f, UE_PI / 4.f, 600, 0)));
		TickAt(World, View, Due + .03);
		CheckAbsent(Test, Host, TEXT("fan cannot release from time alone"));
		State.Cast = {};
		++State.Revision;
		View.Present(Host, State, Fan, false);
		CheckFrame(Test, Host, 21, 1, Due + .03 - 30.0, .03, Frame);
		Test.TestTrue(TEXT("fresh clear uses the original warning component, as on the guest"), Frame.Mesh.Get() == Mesh);
		TickAt(World, View, Due + .11);
		View.Present(Host, State, Fan, true);
		CheckFrame(Test, Host, 21, 1, Due + .11 - 30.0, .11, Frame);
		TickAt(World, View, Due + 6.01);
		CheckAbsent(Test, Host, TEXT("fan residue expires"));
		Test.TestFalse(TEXT("fan mesh unregisters"), Mesh->IsRegistered());
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeGiftAssetTest, "RTS.PDMerge.View.ImportedGiftMeshes", PDMergeGiftViewTests::Flags)

bool FPDMergeGiftAssetTest::RunTest(const FString& /*Parameters*/)
{
	using namespace PDMergeView;
	using namespace PDMergeGiftViewTests;
	CheckAsset(*this, ForkedStakesPath, {FName(TEXT("TendonAndBone")), FName(TEXT("RedThread"))},
	           {TendonMaterialPath, RedThreadMaterialPath}, {1962, 396});
	CheckAsset(*this, TornRidgesPath, {FName(TEXT("EarthFleshAndBone"))}, {RidgesMaterialPath}, {2312});
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeGiftFrameTest, "RTS.PDMerge.View.GiftFrameLifecycle", PDMergeGiftViewTests::Flags)

bool FPDMergeGiftFrameTest::RunTest(const FString& /*Parameters*/)
{
	using namespace PDMergeView;
	using namespace PDMergeGiftViewTests;
	UWorld* const World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("PDMergeGiftFrame"));
	if (not TestNotNull(TEXT("Gift view test world"), World))
	{
		return false;
	}
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	UPDMergeViewSubsystem* const View = World->GetSubsystem<UPDMergeViewSubsystem>();
	APDVehicle* const Walker = SpawnHost(*World, WalkerClass);
	APDVehicle* const Ram = SpawnHost(*World, RamClass);
	UBoxComponent* const Flat = Ground(*World, FVector(0, 0, 0), FVector(4000, 4000, 8));
	UBoxComponent* const Raised = Ground(*World, FVector(555, -250, 18), FVector(55, 55, 10));
	if (not TestNotNull(TEXT("view subsystem"), View) || not TestNotNull(TEXT("real Walker"), Walker) ||
		not TestNotNull(TEXT("real Ram"), Ram) || not TestNotNull(TEXT("flat ground"), Flat) ||
		not TestNotNull(TEXT("raised fit station"), Raised))
	{
		return false;
	}
	const FPDMergeSettings Wire = Settings(EPDGiftShape::Wire);
	const FPDMergeSettings Fan = Settings(EPDGiftShape::Fan);
	CheckWireSpring(*this, *View, *Walker, Wire);
	CheckWireExpiry(*this, *View, *Walker, Wire, *Raised);
	CheckFanClear(*this, *View, *Ram, Fan);
	View->M_Sounds.Reset();

	CheckFanReveal(*this, *View, *Ram, Fan);
	TestTrue(TEXT("revealed live fan keeps its age without playing the tell again"), View->M_Sounds.IsEmpty());
	UStaticMeshComponent* const Rebound = CheckWireRebind(*this, *View, *Walker, Wire);
	if (not IsValid(Rebound))
	{
		return false;
	}
	FPDMergeSnapshot Withdrawal;
	Withdrawal.Revision = 6;
	View->Present(*Walker, Withdrawal, Wire, true);
	CheckAbsent(*this, *Walker, TEXT("withdrawal clears the visible mesh immediately"));
	TestFalse(TEXT("withdrawal unregisters the rebound mesh"), Rebound->IsRegistered());

	World->TimeSeconds = 60.7;
	View->Present(*Walker, Cast(EPDGiftShape::Wire, 10, 7, 60.0), Wire, true);
	FGiftFrame Frame;
	if (not CheckFrame(*this, *Walker, 10, 0, .7, 0.0, Frame))
	{
		return false;
	}
	UStaticMeshComponent* const AtDeath = Frame.Mesh.Get();
	View->UpdateDeath(*Walker, View->M_Views.FindChecked(Walker), World->TimeSeconds);
	TestFalse(TEXT("death unregisters the Gift before graft collapse"), AtDeath->IsRegistered());
	CheckAbsent(*this, *Walker, TEXT("death leaves no Gift frame"));
	return true;
}

#endif
