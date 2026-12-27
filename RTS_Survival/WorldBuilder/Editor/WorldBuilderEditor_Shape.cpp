// Copyright (C) Bas Blokzijl - All rights reserved.

// Moving, turning and sizing what is selected: with the handles of the gizmo, or with a key held.

#include "WorldBuilderEditor.h"

#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderObjectStage.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderPlacement.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"

#define LOCTEXT_NAMESPACE "WorldBuilderEditorShape"

namespace WorldBuilderEditorShapePrivate
{
	constexpr double StepDegrees = 15.0;
	// A key that is only tapped changes nothing.
	constexpr double LeastKeyPixels = 3.0;
	// This close to the middle the mouse points in no clear direction.
	constexpr double LeastArmCm = 50.0;
	// So the arrows of a start are not in the ground.
	constexpr double StartLiftCm = 150.0;

	float WrapYaw(const double Yaw)
	{
		return static_cast<float>(FRotator::ClampAxis(Yaw));
	}

	float WrapTilt(const double Degrees)
	{
		return static_cast<float>(FRotator::NormalizeAxis(Degrees));
	}

	double GetAngle(const FVector2D& Arm)
	{
		return FMath::RadiansToDegrees(FMath::Atan2(Arm.Y, Arm.X));
	}
}

// ------------------------------------------------------------------------------------------------ Where the gizmo is

TOptional<FWorldBuilderGizmoPose> UWorldBuilderEditor::FindStartPose() const
{
	if (M_Settings.Tool != EWorldBuilderTool::Starts || not M_Document->Header.Starts.IsValidIndex(M_SelectedStart))
	{
		return TOptional<FWorldBuilderGizmoPose>();
	}
	const FVector Place(M_Document->Header.Starts[M_SelectedStart].Position, 0.0);
	FWorldBuilderGizmoPose Pose;
	Pose.Origin = Place + FVector(0.0, 0.0, M_Terrain->GetGroundZ(Place) + WorldBuilderEditorShapePrivate::StartLiftCm);
	return Pose;
}

void UWorldBuilderEditor::SetPoseOfObject(const FWorldBuilderObject& Object, FWorldBuilderGizmoPose& Pose) const
{
	const FWorldBuilderCatalogEntry* const Entry = M_Catalog->FindEntry(Object.CatalogId);
	if (not Entry || not Entry->GetCanShape())
	{
		return;
	}
	Pose.bCanTilt = true;
	Pose.bCanStretch = true;
	const FQuat Turned = WorldBuilderPlacement::GetObjectTransform(*M_Terrain, *Entry, Object).GetRotation();
	// What the slope of the ground adds to the object's own rotation.
	const FQuat Slope = Turned * Object.GetRotation().Quaternion().Inverse();
	Pose.TurnAxes[static_cast<int32>(EWorldBuilderAxis::Up)] = Slope.GetUpVector();
	Pose.TurnAxes[static_cast<int32>(EWorldBuilderAxis::East)] =
		Slope.RotateVector(FRotator(0.0, Object.Yaw, 0.0).RotateVector(FVector::RightVector));
	Pose.TurnAxes[static_cast<int32>(EWorldBuilderAxis::North)] = Turned.GetForwardVector();
	Pose.Sides[static_cast<int32>(EWorldBuilderAxis::North)] = Turned.GetForwardVector();
	Pose.Sides[static_cast<int32>(EWorldBuilderAxis::East)] = Turned.GetRightVector();
	Pose.Sides[static_cast<int32>(EWorldBuilderAxis::Up)] = Turned.GetUpVector();
}

TOptional<FWorldBuilderGizmoPose> UWorldBuilderEditor::FindGizmoPose() const
{
	if (not GetIsObjectTool() || GetIsPlacing())
	{
		return FindStartPose();
	}
	FWorldBuilderGizmoPose Pose;
	Pose.bCanLift = true;
	int32 Count = 0;
	for (const int32 Key : M_Selection)
	{
		const FWorldBuilderObject* const Object = M_Document->FindObject(Key);
		const TOptional<FVector> Center = Object ? FindObjectCenter(*Object) : TOptional<FVector>();
		if (not Center.IsSet())
		{
			continue;
		}
		Pose.Origin += Center.GetValue();
		Pose.bCanScale |= M_Catalog->FindEntry(Object->CatalogId)->bCanScale;
		++Count;
	}
	if (Count == 0)
	{
		return TOptional<FWorldBuilderGizmoPose>();
	}
	Pose.Origin /= Count;
	if (Count == 1 && M_Selection.Num() == 1)
	{
		SetPoseOfObject(*M_Document->FindObject(*M_Selection.CreateConstIterator()), Pose);
	}
	return Pose;
}

void UWorldBuilderEditor::UpdateGizmo(const FWorldBuilderPointer& Pointer)
{
	const TOptional<FWorldBuilderGizmoPose> Pose = Pointer.Project ? FindGizmoPose() : TOptional<FWorldBuilderGizmoPose>();
	if (not Pose.IsSet())
	{
		M_Gizmo.Hide();
		return;
	}
	M_Gizmo.Place(Pose.GetValue(), Pointer.RayStart);
	if (M_Stroke == EStroke::None && Pointer.bHasRay)
	{
		M_Gizmo.Hover(Pointer.Screen, Pointer.Project);
	}
}

// --------------------------------------------------------------------------------------------------------- Strokes

void UWorldBuilderEditor::BeginShapeStroke(const EStroke Stroke, const FWorldBuilderPointer& Pointer)
{
	M_ObjectsBefore.Reset();
	RememberSelection();
	M_StartsBefore = M_Document->Header.Starts;
	bM_IsShapingStart = M_Settings.Tool == EWorldBuilderTool::Starts;
	M_StrokeStart = Pointer.Ground;
	M_KeyScreen = Pointer.Screen;
	bM_HasKeyMoved = false;
	bM_HasKeyGround = Pointer.bIsOnGround;
	M_HeldObject = INDEX_NONE;
	M_Stroke = Stroke;
}

void UWorldBuilderEditor::EndShapeStroke()
{
	bM_IsShapingStart ? EndStartStroke() : EndObjectStroke();
}

bool UWorldBuilderEditor::GrabGizmo(const FWorldBuilderPointer& Pointer)
{
	UpdateGizmo(Pointer);
	if (not M_Gizmo.GetHovered().IsSet())
	{
		return false;
	}
	M_Gizmo.Grab(M_Gizmo.GetHovered().GetValue(), Pointer.RayStart, Pointer.RayDirection);
	BeginShapeStroke(EStroke::Gizmo, Pointer);
	return true;
}

void UWorldBuilderEditor::HoldGizmo(const FWorldBuilderPointer& Pointer)
{
	using namespace WorldBuilderEditorShapePrivate;
	if (not Pointer.bHasRay)
	{
		return;
	}
	const FWorldBuilderGizmoHandle Held = M_Gizmo.GetHeld();
	switch (Held.Part)
	{
	case EWorldBuilderGizmoPart::Move:
	{
		const FVector Move = M_Gizmo.GetMove(Pointer.RayStart, Pointer.RayDirection);
		const double GridCm = Held.Axis == EWorldBuilderAxis::Up ? 0.0 : GetSnapSize(Pointer);
		const FVector2D Across = SnapMove(FVector2D(Move), GridCm, Held.Axis == EWorldBuilderAxis::North,
		                                  Held.Axis == EWorldBuilderAxis::East);
		MoveSelected(FVector(LimitSnapped(Across, GridCm), Move.Z));
		break;
	}
	case EWorldBuilderGizmoPart::Turn:
	{
		const double Degrees = M_Gizmo.GetTurnDegrees(Pointer.RayStart, Pointer.RayDirection);
		TurnSelected(Held.Axis, Pointer.bShift ? FMath::GridSnap(Degrees, StepDegrees) : Degrees);
		break;
	}
	case EWorldBuilderGizmoPart::Stretch:
		StretchSelected(Held.Axis, M_Gizmo.GetStretch(Pointer.RayStart, Pointer.RayDirection));
		break;
	default:
		ScaleSelected(FWorldBuilderGizmo::GetScaleFactor(M_KeyScreen, Pointer.Screen));
		break;
	}
}

bool UWorldBuilderEditor::PressKey(const EWorldBuilderGizmoMode Mode, const FWorldBuilderPointer& Pointer)
{
	if (not GetIsReady() || not Pointer.bHasRay || M_Stroke != EStroke::None)
	{
		return false;
	}
	UpdateGizmo(Pointer);
	if (not M_Gizmo.GetHasMode(Mode))
	{
		return false;
	}
	M_Gizmo.SetMode(Mode);
	BeginShapeStroke(EStroke::Key, Pointer);
	return true;
}

void UWorldBuilderEditor::HoldKey(const FWorldBuilderPointer& Pointer)
{
	using namespace WorldBuilderEditorShapePrivate;
	if (not GetIsHoldingKey() || not Pointer.bHasRay)
	{
		return;
	}
	if (Pointer.bIsOnGround && not bM_HasKeyGround)
	{
		M_StrokeStart = Pointer.Ground;
		bM_HasKeyGround = true;
	}
	bM_HasKeyMoved |= FVector2D::Distance(M_KeyScreen, Pointer.Screen) > LeastKeyPixels;
	if (not bM_HasKeyMoved)
	{
		return;
	}
	if (M_Gizmo.GetMode() == EWorldBuilderGizmoMode::Scale)
	{
		ScaleSelected(FWorldBuilderGizmo::GetScaleFactor(M_KeyScreen, Pointer.Screen));
		return;
	}
	if (not Pointer.bIsOnGround)
	{
		return;
	}
	const FVector2D Ground(Pointer.Ground);
	if (M_Gizmo.GetMode() == EWorldBuilderGizmoMode::Turn)
	{
		TurnToMouse(Ground, Pointer.bShift);
		return;
	}
	const double GridCm = GetSnapSize(Pointer);
	MoveSelected(FVector(LimitSnapped(SnapMove(Ground - GetMiddleBefore(), GridCm), GridCm), 0.0));
}

void UWorldBuilderEditor::ReleaseKey()
{
	if (not GetIsHoldingKey())
	{
		return;
	}
	M_Gizmo.SetMode(EWorldBuilderGizmoMode::All);
	M_Stroke = EStroke::None;
	EndShapeStroke();
}

bool UWorldBuilderEditor::CancelStroke()
{
	const bool bCanCancel = M_Stroke == EStroke::Gizmo || M_Stroke == EStroke::Key || M_Stroke == EStroke::Row;
	if (not bCanCancel)
	{
		return false;
	}
	M_Stroke = EStroke::None;
	M_Gizmo.SetMode(EWorldBuilderGizmoMode::All);
	for (const TPair<int32, TOptional<FWorldBuilderObject>>& Before : M_ObjectsBefore)
	{
		FWorldBuilderObject* const Object = M_Document->FindObject(Before.Key);
		if (Object && Before.Value.IsSet())
		{
			*Object = Before.Value.GetValue();
			M_Stage->SyncObject(Before.Key, Object);
			continue;
		}
		M_Document->RemoveObject(Before.Key);
		M_Stage->SyncObject(Before.Key, nullptr);
	}
	M_ObjectsBefore.Reset();
	M_RowKeys.Reset();
	if (bM_IsShapingStart)
	{
		M_Document->Header.Starts = M_StartsBefore;
	}
	OnChanged.Broadcast();
	return true;
}

// ------------------------------------------------------------------------------------------- What handles and keys do

FVector2D UWorldBuilderEditor::FindStepInside(const FBox2D& Box) const
{
	const double Half = M_Document->Header.GetHalfExtentCm();
	const auto FindStep = [Half](const double Low, const double High)
	{
		const bool bFits = High - Low <= Half * 2.0;
		return bFits ? FMath::Clamp(0.0, -Half - Low, Half - High) : -(Low + High) * 0.5;
	};
	return FVector2D(FindStep(Box.Min.X, Box.Max.X), FindStep(Box.Min.Y, Box.Max.Y));
}

void UWorldBuilderEditor::ShapeObjects(
	const TFunctionRef<void(const FWorldBuilderObject& Before, FWorldBuilderObject& Object)> Change)
{
	for (const TPair<int32, TOptional<FWorldBuilderObject>>& Before : M_ObjectsBefore)
	{
		FWorldBuilderObject* const Object = M_Document->FindObject(Before.Key);
		if (Object && Before.Value.IsSet())
		{
			*Object = Before.Value.GetValue();
			Change(Before.Value.GetValue(), *Object);
			Object->Position = ClampToMap(Object->Position);
			Object->LimitSize();
			M_Stage->SyncObject(Before.Key, Object);
		}
	}
}

FVector2D UWorldBuilderEditor::GetMiddleBefore() const
{
	if (bM_IsShapingStart)
	{
		return M_StartsBefore.IsValidIndex(M_SelectedStart) ? M_StartsBefore[M_SelectedStart].Position : FVector2D::ZeroVector;
	}
	FVector2D Sum = FVector2D::ZeroVector;
	int32 Count = 0;
	for (const TPair<int32, TOptional<FWorldBuilderObject>>& Before : M_ObjectsBefore)
	{
		if (Before.Value.IsSet())
		{
			Sum += WorldBuilderMirror::GetFootMiddle(Before.Value.GetValue(), [this](const FName Id) { return GetObjectMiddle(Id); });
			++Count;
		}
	}
	return Count > 0 ? Sum / Count : FVector2D::ZeroVector;
}

void UWorldBuilderEditor::MoveSelected(const FVector& Move)
{
	TArray<FWorldBuilderStart>& Starts = M_Document->Header.Starts;
	if (bM_IsShapingStart)
	{
		if (M_StartsBefore.IsValidIndex(M_SelectedStart) && Starts.IsValidIndex(M_SelectedStart))
		{
			Starts[M_SelectedStart].Position = M_Document->Header.ClampStart(M_StartsBefore[M_SelectedStart].Position + FVector2D(Move));
		}
		return;
	}
	// LimitMove stops it at the edges; this only keeps out moves without end. From corner to corner is longer than a side.
	const FVector Limited = Move.GetClampedToMaxSize(M_Document->Header.GetHalfExtentCm() * 2.0 * UE_DOUBLE_SQRT_3);
	const FVector2D Across = LimitMove(FVector2D(Limited));
	ShapeObjects([&](const FWorldBuilderObject& Before, FWorldBuilderObject& Object)
	{
		constexpr float MaxLift = WorldBuilderLimits::MaxObjectLiftCm;
		Object.Position = Before.Position + Across;
		Object.LiftCm = FMath::Clamp(Before.LiftCm + static_cast<float>(Limited.Z), -MaxLift, MaxLift);
	});
}

void UWorldBuilderEditor::TurnSelected(const EWorldBuilderAxis Axis, const double Degrees)
{
	using namespace WorldBuilderEditorShapePrivate;
	TArray<FWorldBuilderStart>& Starts = M_Document->Header.Starts;
	if (bM_IsShapingStart)
	{
		if (M_StartsBefore.IsValidIndex(M_SelectedStart) && Starts.IsValidIndex(M_SelectedStart))
		{
			Starts[M_SelectedStart].Yaw = WrapYaw(M_StartsBefore[M_SelectedStart].Yaw + Degrees);
		}
		return;
	}
	const FVector2D Middle = GetMiddleBefore();
	FBox2D Turned(ForceInit);
	for (const TPair<int32, TOptional<FWorldBuilderObject>>& Before : M_ObjectsBefore)
	{
		Turned += Before.Value.IsSet() ? Middle + (Before.Value->Position - Middle).GetRotated(Degrees) : Middle;
	}
	// A group that turns over the edge of the map moves back as a whole, so it keeps its shape.
	const FVector2D Step = FindStepInside(Turned);
	ShapeObjects([&](const FWorldBuilderObject& Before, FWorldBuilderObject& Object)
	{
		// The engine counts pitch and roll against the way in which an arc turns.
		switch (Axis)
		{
		case EWorldBuilderAxis::North:
			Object.Roll = WrapTilt(Before.Roll - Degrees);
			break;
		case EWorldBuilderAxis::East:
			Object.Pitch = WrapTilt(Before.Pitch - Degrees);
			break;
		default:
			Object.Yaw = WrapYaw(Before.Yaw + Degrees);
			Object.Position = Middle + (Before.Position - Middle).GetRotated(Degrees) + Step;
			break;
		}
	});
}

void UWorldBuilderEditor::StretchSelected(const EWorldBuilderAxis Axis, const double Factor)
{
	ShapeObjects([&](const FWorldBuilderObject& Before, FWorldBuilderObject& Object)
	{
		const int32 Side = static_cast<int32>(Axis);
		Object.Stretch[Side] = Before.Stretch[Side] * Factor;
	});
}

void UWorldBuilderEditor::ScaleSelected(const double Factor)
{
	ShapeObjects([&](const FWorldBuilderObject& Before, FWorldBuilderObject& Object)
	{
		const FWorldBuilderCatalogEntry* const Entry = M_Catalog->FindEntry(Before.CatalogId);
		Object.Scale = Entry && Entry->bCanScale ? Before.Scale * static_cast<float>(Factor) : Before.Scale;
	});
}

void UWorldBuilderEditor::TurnToMouse(const FVector2D& Ground, const bool bInSteps)
{
	using namespace WorldBuilderEditorShapePrivate;
	const FVector2D Middle = GetMiddleBefore();
	const FVector2D Arm = Ground - Middle;
	if (Arm.Size() < LeastArmCm)
	{
		return;
	}
	const double Angle = bInSteps ? FMath::GridSnap(GetAngle(Arm), StepDegrees) : GetAngle(Arm);
	double From = GetAngle(FVector2D(M_StrokeStart) - Middle);
	if (bM_IsShapingStart && M_StartsBefore.IsValidIndex(M_SelectedStart))
	{
		From = M_StartsBefore[M_SelectedStart].Yaw;
	}
	else if (M_ObjectsBefore.Num() == 1)
	{
		// One object looks at the mouse; a group only turns along with it.
		From = M_ObjectsBefore.CreateConstIterator()->Value->Yaw;
	}
	TurnSelected(EWorldBuilderAxis::Up, Angle - From);
}

bool UWorldBuilderEditor::GetHasSelectionShape() const
{
	for (const int32 Key : M_Selection)
	{
		const FWorldBuilderObject* const Object = M_Document->FindObject(Key);
		const bool bHasShape = Object && (Object->Pitch != 0.f || Object->Roll != 0.f || Object->LiftCm != 0.f
			|| Object->Stretch != FVector::OneVector);
		if (bHasShape)
		{
			return true;
		}
	}
	return false;
}

void UWorldBuilderEditor::ResetSelectionShape()
{
	EditSelection(LOCTEXT("ResetShape", "Reset shape"), [](FWorldBuilderObject& Object)
	{
		Object.Pitch = 0.f;
		Object.Roll = 0.f;
		Object.LiftCm = 0.f;
		Object.Stretch = FVector::OneVector;
	});
}

#undef LOCTEXT_NAMESPACE
