#include "FNomadicPreviewBuildingMarkers.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace NomadicPreviewMarkerLook
{
	const FName ColorParameterName(TEXT("Color"));
	const FName OpacityParameterName(TEXT("Opacity"));
	// Linear colours, unlit: kept low so the tonemapper does not wash them out to pastel on bright maps.
	const FLinearColor DropOffColor(0.25f, 0.02f, 0.6f, 1.f);
	const FLinearColor TrainingExitColor(0.f, 0.12f, 0.65f, 1.f);
	// White on the purple fill: thin purple glyphs on bare ground were lost at default zoom.
	const FColor DropOffLabelColor = FColor::White;
	// Per face: the material is two-sided, so the plate's top and bottom both blend in (~0.5 together).
	constexpr float DropOffFillOpacity = 0.3f;
	constexpr float FillThickness = 2.f;

	// Engine basic shapes are 100 units across.
	constexpr float BasicShapeSize = 100.f;

	// Above the preview pivot (the ground under the cursor), like the front arrow: a 5 degree slope rises ~40 cm over
	// the few metres to a bay, so lower markers would sink into rising ground.
	constexpr float HeightAboveGround = 45.f;

	// An area's outline: one bar per side.
	constexpr int32 EdgesPerArea = 4;
	constexpr float EdgeWidth = 30.f;
	constexpr float EdgeThickness = 8.f;

	// Just above the edges so the label never z-fights them where they cross.
	constexpr float LabelHeightAboveEdges = 6.f;
	constexpr float LabelWorldSize = 160.f;
	// The label fits inside this share of the area's shorter side.
	constexpr float LabelFitShare = 0.9f;
	// Pitch that lays the text flat facing up; the yaw then turns its top towards where the camera looks.
	constexpr float LabelFlatPitch = 90.f;
	constexpr float LabelYawToFaceCamera = 180.f;
	// The markers are translucent (opaque ones take the map's height fog and wash out): they draw after the
	// translucent building grid, the labels after their outlines.
	constexpr int32 FillSortPriority = 9;
	constexpr int32 MarkerSortPriority = 10;
	constexpr int32 LabelSortPriority = 11;

	const FVector2D TrainingSize(600.f, 400.f);
	const FText TrainingLabel = NSLOCTEXT("PlacementMarkers", "Training", "TRAINING");

	// Two lines: a bay is narrow, so one line "DROP-OFF" would be too small to read at default zoom.
	const FText DropOffLabelText = NSLOCTEXT("PlacementMarkers", "DropOff", "DROP-<br>OFF");
}

void FNomadicPreviewBuildingMarkers::SetAssets(UMaterialInterface* InColorMaterial, UMaterialInterface* InTextMaterial,
                                               UStaticMesh* InCubeMesh)
{
	M_ColorMaterial = InColorMaterial;
	M_TextMaterial = InTextMaterial;
	M_CubeMesh = InCubeMesh;
}

void FNomadicPreviewBuildingMarkers::Show(AActor& Owner, USceneComponent& AttachParent,
                                          const FNomadicPreviewAttachments& Attachments)
{
	Hide();
	if (not EnsureMaterials(Owner))
	{
		return;
	}
	const int32 AreaCount = Attachments.DropOffAreas.Num();
	bM_ShowTraining = Attachments.TrainingExit.bIsSet;
	while (M_AreaVisuals.Num() < AreaCount + (bM_ShowTraining ? 1 : 0))
	{
		AddAreaVisual(Owner, AttachParent);
	}
	for (int32 AreaIndex = 0; AreaIndex < AreaCount; ++AreaIndex)
	{
		ShowArea(M_AreaVisuals[AreaIndex], Attachments.DropOffAreas[AreaIndex]);
	}
	M_ShownAreaCount = AreaCount;
	if (bM_ShowTraining)
	{
		const FNomadicPreviewTrainingExit& Exit = Attachments.TrainingExit;
		FNomadicPreviewDropOffArea Training;
		Training.Size = NomadicPreviewMarkerLook::TrainingSize;
		Training.Center = Exit.ArrowTail + Exit.Direction * (Training.Size.X * 0.5);
		Training.Yaw = FVector(Exit.Direction, 0.f).Rotation().Yaw;
		ShowArea(M_AreaVisuals[AreaCount], Training, true);
		++M_ShownAreaCount;
	}
}

void FNomadicPreviewBuildingMarkers::AnchorToWorld(const TArray<double>& Heights)
{
	for (int32 Index = 0; Index < M_ShownAreaCount && Heights.IsValidIndex(Index); ++Index)
	{
		USceneComponent* Root = M_AreaVisuals[Index].Root;
		if (not IsValid(Root))
		{
			continue;
		}
		FVector Location = Root->GetRelativeLocation();
		Location.Z = Heights[Index] + NomadicPreviewMarkerLook::HeightAboveGround;
		Root->SetAbsolute(true, true, true);
		Root->SetWorldLocation(Location);
	}
}

void FNomadicPreviewBuildingMarkers::Hide()
{
	for (const FNomadicPreviewDropOffAreaVisual& Visual : M_AreaVisuals)
	{
		if (IsValid(Visual.Root))
		{
			Visual.Root->SetVisibility(false, /*bPropagateToChildren=*/true);
		}
	}
	M_ShownAreaCount = 0;
	bM_ShowTraining = false;
}

void FNomadicPreviewBuildingMarkers::FaceLabelsToCamera(const FRotator& CameraRotation)
{
	using namespace NomadicPreviewMarkerLook;
	const FRotator LabelRotation(LabelFlatPitch, CameraRotation.Yaw + LabelYawToFaceCamera, 0.f);
	for (int32 AreaIndex = 0; AreaIndex < M_ShownAreaCount && AreaIndex < M_AreaVisuals.Num(); ++AreaIndex)
	{
		UTextRenderComponent* Label = M_AreaVisuals[AreaIndex].Label;
		if (IsValid(Label))
		{
			Label->SetWorldRotation(LabelRotation);
		}
	}
}

void FNomadicPreviewBuildingMarkers::FollowGround(
	const TFunctionRef<bool(const FVector2D&, float, FVector&)> TraceGround)
{
	for (int32 AreaIndex = 0; AreaIndex < M_ShownAreaCount && AreaIndex < M_AreaVisuals.Num(); ++AreaIndex)
	{
		USceneComponent* Root = M_AreaVisuals[AreaIndex].Root;
		if (IsValid(Root))
		{
			PlaceRootOnGround(*Root, TraceGround);
		}
	}
}

void FNomadicPreviewBuildingMarkers::PlaceRootOnGround(USceneComponent& Root,
                                                       const TFunctionRef<bool(const FVector2D&, float, FVector&)>
                                                       TraceGround)
{
	using namespace NomadicPreviewMarkerLook;
	const FVector RootLocation = Root.GetComponentLocation();
	FVector GroundPoint;
	if (not TraceGround(FVector2D(RootLocation), RootLocation.Z - HeightAboveGround, GroundPoint))
	{
		return;
	}
	Root.SetWorldLocation(FVector(RootLocation.X, RootLocation.Y, GroundPoint.Z + HeightAboveGround));
}

void FNomadicPreviewBuildingMarkers::GetShownMarkerRoots(TArray<const USceneComponent*>& OutAreaRoots,
                                                        const USceneComponent*& OutTrainingRoot) const
{
	OutAreaRoots.Reset();
	for (int32 AreaIndex = 0; AreaIndex < M_ShownAreaCount && AreaIndex < M_AreaVisuals.Num(); ++AreaIndex)
	{
		OutAreaRoots.Add(M_AreaVisuals[AreaIndex].Root);
	}
	OutTrainingRoot = bM_ShowTraining ? OutAreaRoots.Pop() : nullptr;
}

void FNomadicPreviewBuildingMarkers::AddShownMarkerBounds(FBox& InOutBounds) const
{
	for (int32 AreaIndex = 0; AreaIndex < M_ShownAreaCount && AreaIndex < M_AreaVisuals.Num(); ++AreaIndex)
	{
		for (const TObjectPtr<UStaticMeshComponent>& Edge : M_AreaVisuals[AreaIndex].Edges)
		{
			if (IsValid(Edge))
			{
				InOutBounds += Edge->Bounds.GetBox();
			}
		}
	}
}

bool FNomadicPreviewBuildingMarkers::GetHasValidAssets() const
{
	if (IsValid(M_ColorMaterial) && IsValid(M_TextMaterial) && IsValid(M_CubeMesh))
	{
		return true;
	}
	RTSFunctionLibrary::ReportError(TEXT("FNomadicPreviewBuildingMarkers: marker materials or shape meshes missing;"
		" the building preview shows no drop-off or training markers."));
	return false;
}

bool FNomadicPreviewBuildingMarkers::EnsureMaterials(AActor& Owner)
{
	using namespace NomadicPreviewMarkerLook;
	if (IsValid(M_DropOffMaterial) && IsValid(M_DropOffFillMaterial) && IsValid(M_TrainingExitMaterial) && IsValid(M_TrainingFillMaterial))
	{
		return true;
	}
	if (not GetHasValidAssets())
	{
		return false;
	}
	M_DropOffMaterial = UMaterialInstanceDynamic::Create(M_ColorMaterial, &Owner);
	M_DropOffFillMaterial = UMaterialInstanceDynamic::Create(M_ColorMaterial, &Owner);
	M_TrainingFillMaterial = UMaterialInstanceDynamic::Create(M_ColorMaterial, &Owner);
	M_TrainingExitMaterial = UMaterialInstanceDynamic::Create(M_ColorMaterial, &Owner);
	if (not IsValid(M_DropOffMaterial) || not IsValid(M_DropOffFillMaterial) || not IsValid(M_TrainingExitMaterial) || not IsValid(M_TrainingFillMaterial))
	{
		return false;
	}
	M_DropOffMaterial->SetVectorParameterValue(ColorParameterName, DropOffColor);
	M_DropOffFillMaterial->SetVectorParameterValue(ColorParameterName, DropOffColor);
	M_DropOffFillMaterial->SetScalarParameterValue(OpacityParameterName, DropOffFillOpacity);
	M_TrainingFillMaterial->SetVectorParameterValue(ColorParameterName, TrainingExitColor);
	M_TrainingFillMaterial->SetScalarParameterValue(OpacityParameterName, DropOffFillOpacity);
	M_TrainingExitMaterial->SetVectorParameterValue(ColorParameterName, TrainingExitColor);
	return true;
}

USceneComponent* FNomadicPreviewBuildingMarkers::CreateRootComponent(AActor& Owner,
                                                                     USceneComponent& AttachParent) const
{
	USceneComponent* Root = NewObject<USceneComponent>(&Owner);
	Root->SetupAttachment(&AttachParent);
	Root->RegisterComponent();
	Root->SetVisibility(false, /*bPropagateToChildren=*/true);
	return Root;
}

UStaticMeshComponent* FNomadicPreviewBuildingMarkers::CreateShapeComponent(AActor& Owner, USceneComponent& Parent,
                                                                           UStaticMesh* Mesh,
                                                                           UMaterialInterface* Material) const
{
	UStaticMeshComponent* Shape = NewObject<UStaticMeshComponent>(&Owner);
	Shape->SetupAttachment(&Parent);
	Shape->SetStaticMesh(Mesh);
	// Pure visual: never part of the placement overlap checks, navigation or shadows.
	Shape->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Shape->SetGenerateOverlapEvents(false);
	Shape->SetCanEverAffectNavigation(false);
	Shape->SetCastShadow(false);
	Shape->SetTranslucentSortPriority(NomadicPreviewMarkerLook::MarkerSortPriority);
	Shape->SetMaterial(0, Material);
	Shape->RegisterComponent();
	return Shape;
}

void FNomadicPreviewBuildingMarkers::AddAreaVisual(AActor& Owner, USceneComponent& AttachParent)
{
	using namespace NomadicPreviewMarkerLook;
	FNomadicPreviewDropOffAreaVisual Visual;
	Visual.Root = CreateRootComponent(Owner, AttachParent);
	for (int32 EdgeIndex = 0; EdgeIndex < EdgesPerArea; ++EdgeIndex)
	{
		Visual.Edges.Add(CreateShapeComponent(Owner, *Visual.Root, M_CubeMesh, M_DropOffMaterial));
	}
	Visual.Fill = CreateShapeComponent(Owner, *Visual.Root, M_CubeMesh, M_DropOffFillMaterial);
	Visual.Fill->SetTranslucentSortPriority(FillSortPriority);
	UTextRenderComponent* Label = NewObject<UTextRenderComponent>(&Owner);
	Label->SetupAttachment(Visual.Root);
	Label->SetHorizontalAlignment(EHTA_Center);
	Label->SetVerticalAlignment(EVRTA_TextCenter);
	Label->SetText(DropOffLabelText);
	Label->SetTextRenderColor(DropOffLabelColor);
	Label->SetTextMaterial(M_TextMaterial);
	Label->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Label->SetGenerateOverlapEvents(false);
	Label->SetCanEverAffectNavigation(false);
	Label->SetCastShadow(false);
	Label->SetTranslucentSortPriority(LabelSortPriority);
	// Turned to the camera each tick (FaceLabelsToCamera), not with the preview.
	Label->SetUsingAbsoluteRotation(true);
	Label->RegisterComponent();
	Visual.Label = Label;
	Visual.Root->SetVisibility(false, /*bPropagateToChildren=*/true);
	M_AreaVisuals.Add(Visual);
}

void FNomadicPreviewBuildingMarkers::ShowArea(FNomadicPreviewDropOffAreaVisual& Visual,
                                              const FNomadicPreviewDropOffArea& Area, const bool bTraining) const
{
	using namespace NomadicPreviewMarkerLook;
	if (not IsValid(Visual.Root) || Visual.Edges.Num() != EdgesPerArea || not IsValid(Visual.Fill)
		|| not IsValid(Visual.Label))
	{
		return;
	}
	Visual.Fill->SetMaterial(0, bTraining ? M_TrainingFillMaterial : M_DropOffFillMaterial);
	Visual.Label->SetText(bTraining ? TrainingLabel : DropOffLabelText);
	Visual.Size = Area.Size;
	Visual.Root->SetRelativeLocationAndRotation(FVector(Area.Center, HeightAboveGround),
	                                            FRotator(0.f, Area.Yaw, 0.f));
	const FVector2D Half = Area.Size * 0.5f;
	// Each bar lies on the area's border; the X bars span the full width so the corners close.
	const FVector EdgeCenters[] = {
		FVector(Half.X, 0.f, 0.f), FVector(-Half.X, 0.f, 0.f), FVector(0.f, Half.Y, 0.f), FVector(0.f, -Half.Y, 0.f)
	};
	const FVector EdgeSizes[] = {
		FVector(EdgeWidth, Area.Size.Y + EdgeWidth, EdgeThickness),
		FVector(EdgeWidth, Area.Size.Y + EdgeWidth, EdgeThickness),
		FVector(Area.Size.X, EdgeWidth, EdgeThickness), FVector(Area.Size.X, EdgeWidth, EdgeThickness)
	};
	for (int32 EdgeIndex = 0; EdgeIndex < Visual.Edges.Num(); ++EdgeIndex)
	{
		UStaticMeshComponent* Edge = Visual.Edges[EdgeIndex];
		if (not IsValid(Edge))
		{
			continue;
		}
		Edge->SetMaterial(0, bTraining ? M_TrainingExitMaterial : M_DropOffMaterial);
		Edge->SetRelativeLocation(EdgeCenters[EdgeIndex]);
		Edge->SetRelativeScale3D(EdgeSizes[EdgeIndex] / BasicShapeSize);
	}
	// The plate lies at the bottom of the bars, under the label.
	Visual.Fill->SetRelativeLocation(FVector(0.f, 0.f, (FillThickness - EdgeThickness) * 0.5f));
	Visual.Fill->SetRelativeScale3D(FVector(Area.Size.X, Area.Size.Y, FillThickness) / BasicShapeSize);
	Visual.Label->SetRelativeLocation(FVector(0.f, 0.f, EdgeThickness * 0.5f + LabelHeightAboveEdges));
	// Fit the label inside the shorter side, whichever way the camera turns it.
	Visual.Label->SetWorldSize(LabelWorldSize);
	const float LabelWidth = Visual.Label->GetTextLocalSize().Y;
	const float RoomForLabel = (FMath::Min(Area.Size.X, Area.Size.Y) - 2.f * EdgeWidth) * LabelFitShare;
	if (LabelWidth > RoomForLabel && LabelWidth > KINDA_SMALL_NUMBER)
	{
		Visual.Label->SetWorldSize(LabelWorldSize * RoomForLabel / LabelWidth);
	}
	Visual.Root->SetVisibility(true, /*bPropagateToChildren=*/true);
}
