// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderLampEditor.h"

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderObjectStage.h"
#include "WorldBuilderCopyPlace.h"
#include "WorldBuilderHistory.h"

#define LOCTEXT_NAMESPACE "WorldBuilderLampEditor"

namespace WorldBuilderLampEditorPrivate
{
	constexpr double DragStartCm = 60.0;
	constexpr double DuplicateOffsetCm = 500.0;
	constexpr float FullCircle = 360.f;

	constexpr double BulbCm = 55.0;
	// How far beside a bulb or a foot a click still counts; far away bulbs are small, so their share of the distance counts.
	constexpr double BulbReachCm = 90.0;
	constexpr double BulbReachShare = 0.012;
	constexpr double FootReachCm = 130.0;
	constexpr double AimReachCm = 200.0;

	constexpr float LineWidthCm = 10.f;
	constexpr float SelectedWidthCm = 22.f;
	const FLinearColor SelectedColor(1.f, 0.72f, 0.1f);

	/** A dark light still has a bulb that can be seen. */
	FLinearColor GetBulbColor(const FLinearColor& Color)
	{
		constexpr float Least = 0.25f;
		return FLinearColor(FMath::Max(Color.R, Least), FMath::Max(Color.G, Least), FMath::Max(Color.B, Least));
	}
}

void FWorldBuilderLampEditor::Begin(FWorldBuilderDocument& Document, FGetGroundZ GetGroundZ,
                                    TFunction<void(FWorldBuilderEdit&&)> AddEdit, TFunction<void()> ShowLamps)
{
	*this = FWorldBuilderLampEditor();
	M_Document = &Document;
	M_GetGroundZ = MoveTemp(GetGroundZ);
	M_AddEdit = MoveTemp(AddEdit);
	M_ShowLamps = MoveTemp(ShowLamps);
}

FVector2D FWorldBuilderLampEditor::ClampToMap(const FVector2D& Position) const
{
	const double Half = M_Document->Header.GetHalfExtentCm();
	return FVector2D(FMath::Clamp(Position.X, -Half, Half), FMath::Clamp(Position.Y, -Half, Half));
}

FVector FWorldBuilderLampEditor::GetBulb(const FWorldBuilderLamp& Lamp) const
{
	return FVector(Lamp.Position, M_GetGroundZ(Lamp.Position) + Lamp.Look.HeightCm);
}

FVector2D FWorldBuilderLampEditor::FindAim(const FWorldBuilderLamp& Lamp) const
{
	constexpr int32 Steps = 128;
	constexpr int32 Halvings = 16;
	const FVector Bulb = GetBulb(Lamp);
	const FVector Way = FRotator(-Lamp.Look.Tilt, Lamp.Yaw, 0.0).Vector() * Lamp.Look.RadiusCm;
	const auto GetIsBelow = [this, &Bulb, &Way](const double Share)
	{
		const FVector Place = Bulb + Way * Share;
		return Place.Z <= M_GetGroundZ(FVector2D(Place));
	};
	double Above = 0.0;
	double Below = 1.0;
	for (int32 Step = 1; Step <= Steps; ++Step)
	{
		Below = static_cast<double>(Step) / Steps;
		if (GetIsBelow(Below))
		{
			break;
		}
		Above = Below;
	}
	for (int32 Step = 0; Step < Halvings; ++Step)
	{
		const double Middle = (Above + Below) * 0.5;
		(GetIsBelow(Middle) ? Below : Above) = Middle;
	}
	return FVector2D(Bulb + Way * Below);
}

// ------------------------------------------------------------------------------------------------------- Selection

const FWorldBuilderLamp* FWorldBuilderLampEditor::GetSelected() const
{
	return M_Document ? WorldBuilderLamps::Find(M_Document->Lamps, M_SelectedKey) : nullptr;
}

FWorldBuilderLamp* FWorldBuilderLampEditor::FindSelected()
{
	return const_cast<FWorldBuilderLamp*>(GetSelected());
}

bool FWorldBuilderLampEditor::GetIsFull() const
{
	return M_Document && M_Document->Lamps.Num() >= WorldBuilderLampLimits::MaxLamps;
}

void FWorldBuilderLampEditor::Select(const int32 Key)
{
	FinishEdit();
	M_SelectedKey = Key;
	CheckSelection();
}

void FWorldBuilderLampEditor::CheckSelection()
{
	const FWorldBuilderLamp* const Lamp = GetSelected();
	if (not Lamp)
	{
		M_SelectedKey = INDEX_NONE;
		return;
	}
	M_Next = *Lamp;
}

void FWorldBuilderLampEditor::StartPlacing(const EWorldBuilderLampKind Kind)
{
	Select(INDEX_NONE);
	M_Next.Look = WorldBuilderLamps::MakeLook(Kind);
	// That one light is off must not reach the next one unseen.
	M_Next.bIsOffAtStart = false;
	bM_IsPlacing = not GetIsFull();
}

void FWorldBuilderLampEditor::StopPlacing()
{
	Select(INDEX_NONE);
	bM_IsPlacing = false;
}

void FWorldBuilderLampEditor::Cancel()
{
	if (bM_IsPlacing)
	{
		bM_IsPlacing = false;
		return;
	}
	Select(INDEX_NONE);
}

// ----------------------------------------------------------------------------------------------------------- Mouse

bool FWorldBuilderLampEditor::Press(const FWorldBuilderLampMouse& Mouse, const bool bPlacesMore)
{
	FinishEdit();
	bM_HasMoved = false;
	bM_IsAiming = false;
	M_PressGround = Mouse.Ground;
	if (not bM_IsPlacing)
	{
		Pick(Mouse);
	}
	else if (not Mouse.Ground.IsSet())
	{
		// A click in the sky places nothing, and does not take hold of the light before.
		bM_IsDragging = false;
		return false;
	}
	else
	{
		Place(Mouse.Ground.GetValue());
		bM_IsPlacing = bPlacesMore && not GetIsFull();
	}
	const FWorldBuilderLamp* const Lamp = GetSelected();
	bM_IsDragging = Lamp != nullptr;
	M_DragStart = Lamp ? *Lamp : FWorldBuilderLamp();
	return bM_IsDragging;
}

void FWorldBuilderLampEditor::Place(const FVector2D& Ground)
{
	if (GetIsFull())
	{
		return;
	}
	FWorldBuilderLamp Lamp = M_Next;
	Lamp.Key = M_Document->TakeKey();
	Lamp.Position = ClampToMap(Ground);
	// That the one before is off must not reach this one unseen.
	Lamp.bIsOffAtStart &= GetSelected() == nullptr;
	M_SelectedKey = Lamp.Key;
	M_Next = Lamp;
	// The release of the mouse ends this step, so a drag right after the click belongs to it.
	constexpr bool bIsFinal = false;
	Edit(LOCTEXT("PlaceLamp", "Place light"), [&] { M_Document->Lamps.Add(Lamp); }, bIsFinal);
}

void FWorldBuilderLampEditor::Pick(const FWorldBuilderLampMouse& Mouse)
{
	using namespace WorldBuilderLampEditorPrivate;
	const FWorldBuilderLamp* const Selected = GetSelected();
	const bool bCanAim = Selected && Selected->Look.Shape == EWorldBuilderLampShape::Spot && Mouse.Ground.IsSet();
	const FWorldBuilderLamp* const Found = FindUnderMouse(Mouse);
	const double ToAim = bCanAim ? FVector2D::Distance(FindAim(*Selected), Mouse.Ground.GetValue()) : 0.0;
	// Nearly straight down, or from far away, the ring lies over its own light; then the nearer middle counts.
	const bool bIsBesideFoot = bCanAim && Found == Selected && ToAim / AimReachCm < GetBulbShare(*Selected, Mouse)
		&& ToAim < FVector2D::Distance(Selected->Position, Mouse.Ground.GetValue());
	bM_IsAiming = bCanAim && (not Found || bIsBesideFoot) && ToAim <= AimReachCm;
	if (bM_IsAiming)
	{
		return;
	}
	Select(Found ? Found->Key : INDEX_NONE);
}

double FWorldBuilderLampEditor::GetBulbShare(const FWorldBuilderLamp& Lamp, const FWorldBuilderLampMouse& Mouse) const
{
	using namespace WorldBuilderLampEditorPrivate;
	const FVector Bulb = GetBulb(Lamp);
	const FVector OnRay = Mouse.RayStart + Mouse.RayDirection * FMath::Max((Bulb - Mouse.RayStart).Dot(Mouse.RayDirection), 0.0);
	const double Reach = FMath::Max(BulbReachCm, FVector::Distance(Bulb, Mouse.RayStart) * BulbReachShare);
	return FVector::Distance(Bulb, OnRay) / Reach;
}

const FWorldBuilderLamp* FWorldBuilderLampEditor::FindUnderMouse(const FWorldBuilderLampMouse& Mouse) const
{
	using namespace WorldBuilderLampEditorPrivate;
	const FWorldBuilderLamp* Nearest = nullptr;
	// As a share of what still counts as a hit.
	double NearestShare = 1.0;
	for (const FWorldBuilderLamp& Lamp : M_Document->Lamps)
	{
		double Share = GetBulbShare(Lamp, Mouse);
		if (Mouse.Ground.IsSet())
		{
			Share = FMath::Min(Share, FVector2D::Distance(Lamp.Position, Mouse.Ground.GetValue()) / FootReachCm);
		}
		if (Share <= NearestShare)
		{
			Nearest = &Lamp;
			NearestShare = Share;
		}
	}
	return Nearest;
}

void FWorldBuilderLampEditor::Hold(const FVector2D& Ground)
{
	if (not M_PressGround.IsSet())
	{
		// The bulb was grabbed with only sky behind it.
		M_PressGround = Ground;
	}
	bM_HasMoved |= FVector2D::Distance(Ground, M_PressGround.GetValue()) > WorldBuilderLampEditorPrivate::DragStartCm;
	FWorldBuilderLamp* const Lamp = FindSelected();
	if (not bM_IsDragging || not bM_HasMoved || not Lamp)
	{
		return;
	}
	const FVector2D Pull = Ground - M_PressGround.GetValue();
	constexpr bool bIsFinal = false;
	Edit(bM_IsAiming ? LOCTEXT("AimLamp", "Aim light") : LOCTEXT("MoveLamp", "Move light"), [&]
	{
		*Lamp = M_DragStart;
		if (bM_IsAiming)
		{
			const FVector2D Aim = FindAim(M_DragStart) + Pull;
			WorldBuilderLamps::AimAt(*Lamp, Aim, GetBulb(*Lamp).Z - M_GetGroundZ(Aim));
			return;
		}
		Lamp->Position = ClampToMap(M_DragStart.Position + Pull);
	}, bIsFinal);
	M_Next = *Lamp;
}

void FWorldBuilderLampEditor::Release()
{
	bM_IsDragging = false;
	bM_IsAiming = false;
	FinishEdit();
}

// --------------------------------------------------------------------------------------------------------- Actions

void FWorldBuilderLampEditor::Edit(const FText& Label, const TFunctionRef<void()> Change, const bool bIsFinal)
{
	if (not M_PendingBefore.IsSet())
	{
		M_PendingBefore = M_Document->Lamps;
		M_PendingLabel = Label;
	}
	Change();
	M_ShowLamps();
	if (bIsFinal)
	{
		FinishEdit();
	}
}

void FWorldBuilderLampEditor::FinishEdit()
{
	if (not M_PendingBefore.IsSet())
	{
		return;
	}
	FWorldBuilderEdit Finished;
	Finished.Label = M_PendingLabel;
	if (M_PendingBefore.GetValue() != M_Document->Lamps)
	{
		Finished.LampsBefore = MoveTemp(M_PendingBefore);
		Finished.LampsAfter = M_Document->Lamps;
	}
	M_PendingBefore.Reset();
	M_AddEdit(MoveTemp(Finished));
}

void FWorldBuilderLampEditor::DeleteSelected()
{
	FinishEdit();
	const int32 Removed = M_SelectedKey;
	if (not GetSelected())
	{
		return;
	}
	M_SelectedKey = INDEX_NONE;
	// The next one must not get this unseen.
	M_Next.bIsOffAtStart = false;
	constexpr bool bIsFinal = true;
	Edit(LOCTEXT("DeleteLamp", "Delete light"), [&]
	{
		M_Document->Lamps.RemoveAll([Removed](const FWorldBuilderLamp& Lamp) { return Lamp.Key == Removed; });
	}, bIsFinal);
}

void FWorldBuilderLampEditor::DuplicateSelected()
{
	FinishEdit();
	const FWorldBuilderLamp* const Lamp = GetSelected();
	if (not Lamp || GetIsFull())
	{
		return;
	}
	const auto GetIsTaken = [this, Place = Lamp->Position](const FVector2D& Offset)
	{
		return M_Document->Lamps.ContainsByPredicate([There = Place + Offset](const FWorldBuilderLamp& Each)
		{
			return FVector2D::Distance(Each.Position, There) <= WorldBuilderCopyPlace::SeenApartCm;
		});
	};
	AddCopy(LOCTEXT("DuplicateLamp", "Copy light"), *Lamp,
	        Lamp->Position + WorldBuilderCopyPlace::FindFreeBeside(
		        FBox2D(Lamp->Position, Lamp->Position), WorldBuilderLampEditorPrivate::DuplicateOffsetCm,
		        M_Document->Header.GetHalfExtentCm(), GetIsTaken));
}

bool FWorldBuilderLampEditor::Paste(const FWorldBuilderLamp& Copied, const FVector2D& Position)
{
	FinishEdit();
	if (not M_Document || GetIsFull())
	{
		return false;
	}
	bM_IsPlacing = false;
	AddCopy(LOCTEXT("PasteLamp", "Paste light"), Copied, Position);
	return true;
}

void FWorldBuilderLampEditor::AddCopy(const FText& Label, const FWorldBuilderLamp& Lamp, const FVector2D& Position)
{
	FWorldBuilderLamp Copy = Lamp;
	Copy.Key = M_Document->TakeKey();
	Copy.Position = ClampToMap(Position);
	M_SelectedKey = Copy.Key;
	M_Next = Copy;
	constexpr bool bIsFinal = true;
	Edit(Label, [&] { M_Document->Lamps.Add(Copy); }, bIsFinal);
}

void FWorldBuilderLampEditor::RotateSelected(const float DeltaYaw)
{
	using namespace WorldBuilderLampEditorPrivate;
	if (M_Next.Look.Shape != EWorldBuilderLampShape::Spot)
	{
		return;
	}
	const auto Turn = [DeltaYaw](FWorldBuilderLamp& Lamp)
	{
		Lamp.Yaw = FMath::Fmod(Lamp.Yaw + DeltaYaw + FullCircle * 2.f, FullCircle);
	};
	if (bM_IsPlacing)
	{
		Turn(M_Next);
		return;
	}
	constexpr bool bIsFinal = true;
	ChangeShown(Turn, bIsFinal);
}

void FWorldBuilderLampEditor::ChangeShown(const TFunctionRef<void(FWorldBuilderLamp&)> Change, const bool bIsFinal)
{
	FWorldBuilderLamp* const Lamp = FindSelected();
	if (not Lamp)
	{
		Change(M_Next);
		WorldBuilderLamps::KeepInLimits(M_Next);
		return;
	}
	Edit(LOCTEXT("ChangeLamp", "Change light"), [&]
	{
		Change(*Lamp);
		WorldBuilderLamps::KeepInLimits(*Lamp);
		// Finishing the edit can mirror it, which may move the lights in memory.
		M_Next = *Lamp;
	}, bIsFinal);
}

// ---------------------------------------------------------------------------------------------------------- Guides

void FWorldBuilderLampEditor::Draw(const TOptional<FVector2D>& Cursor, AWorldBuilderObjectStage& Stage) const
{
	using namespace WorldBuilderLampEditorPrivate;
	for (const FWorldBuilderLamp& Lamp : M_Document->Lamps)
	{
		const bool bIsSelected = Lamp.Key == M_SelectedKey;
		DrawBulb(Lamp, bIsSelected ? SelectedColor : GetBulbColor(Lamp.Look.Color), bIsSelected ? SelectedWidthCm : LineWidthCm,
		         Stage);
		if (bIsSelected)
		{
			DrawReach(Lamp, Stage);
		}
	}
	if (not bM_IsPlacing || bM_IsDragging || not Cursor.IsSet())
	{
		return;
	}
	FWorldBuilderLamp Next = M_Next;
	Next.Position = ClampToMap(Cursor.GetValue());
	DrawBulb(Next, SelectedColor, LineWidthCm, Stage);
	DrawReach(Next, Stage);
}

void FWorldBuilderLampEditor::DrawBulb(const FWorldBuilderLamp& Lamp, const FLinearColor& Color, const float WidthCm,
                                       AWorldBuilderObjectStage& Stage) const
{
	using namespace WorldBuilderLampEditorPrivate;
	const FVector Bulb = GetBulb(Lamp);
	const FVector Top = Bulb + FVector(0.0, 0.0, BulbCm);
	const FVector Bottom = Bulb - FVector(0.0, 0.0, BulbCm);
	const FVector Foot = Bulb - FVector(0.0, 0.0, Lamp.Look.HeightCm);
	Stage.AddLine(Foot, Bottom, Color, WidthCm);
	const FVector Sides[] = {FVector(BulbCm, 0.0, 0.0), FVector(0.0, BulbCm, 0.0), FVector(-BulbCm, 0.0, 0.0),
		FVector(0.0, -BulbCm, 0.0)};
	for (int32 Side = 0; Side < UE_ARRAY_COUNT(Sides); ++Side)
	{
		const FVector Corner = Bulb + Sides[Side];
		Stage.AddLine(Top, Corner, Color, WidthCm);
		Stage.AddLine(Corner, Bottom, Color, WidthCm);
		Stage.AddLine(Corner, Bulb + Sides[(Side + 1) % UE_ARRAY_COUNT(Sides)], Color, WidthCm);
	}
}

void FWorldBuilderLampEditor::DrawReach(const FWorldBuilderLamp& Lamp, AWorldBuilderObjectStage& Stage) const
{
	using namespace WorldBuilderLampEditorPrivate;
	const FLinearColor Color = GetBulbColor(Lamp.Look.Color);
	Stage.AddGroundRing(Lamp.Position, FootReachCm, SelectedColor, LineWidthCm);
	if (Lamp.Look.Shape != EWorldBuilderLampShape::Spot)
	{
		// Where the ball of light cuts through flat ground.
		const float OnGround = FMath::Sqrt(FMath::Max(FMath::Square(Lamp.Look.RadiusCm) - FMath::Square(Lamp.Look.HeightCm), 0.f));
		if (OnGround > FootReachCm)
		{
			Stage.AddGroundRing(Lamp.Position, OnGround, Color, LineWidthCm);
		}
		return;
	}
	const FVector2D Aim = FindAim(Lamp);
	const FVector Bulb = GetBulb(Lamp);
	const FVector End(Aim, M_GetGroundZ(Aim));
	const double Spread = FVector::Distance(Bulb, End) * FMath::Tan(FMath::DegreesToRadians(Lamp.Look.Cone * 0.5));
	const FVector Side = FRotator(0.0, Lamp.Yaw, 0.0).RotateVector(FVector::RightVector) * Spread;
	Stage.AddLine(Bulb, End, SelectedColor, LineWidthCm);
	Stage.AddLine(Bulb, End + Side, Color, LineWidthCm);
	Stage.AddLine(Bulb, End - Side, Color, LineWidthCm);
	Stage.AddGroundRing(Aim, AimReachCm, SelectedColor, SelectedWidthCm);
}

#undef LOCTEXT_NAMESPACE
