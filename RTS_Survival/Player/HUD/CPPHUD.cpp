// Copyright (C) 2020-2023 Bas Blokzijl - All rights reserved.
#include "CPPHUD.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/FOWSystem/FowManager/RTSLocalFog.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Net/Smoke/PlayCheck/RTSSelectionPlayCheckSubsystem.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "components/BoxComponent.h"
#include "RTS_Survival/MasterObjects/SelectableBase/SelectableActorObjectsMaster.h"
#include "RTS_Survival/MasterObjects/SelectableBase/SelectablePawnMaster.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/RTSComponents/SelectionComponent.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"


FVector2D ACPPHUD::GetMousePosition2D() const
{
	APlayerController* OwningPlayerController = GetValidOwningPlayerController();
	if (not IsValid(OwningPlayerController))
	{
		return FVector2D::ZeroVector;
	}

	float PosX = 0.0f;
	float PosY = 0.0f;
	OwningPlayerController->GetMousePosition(PosX, PosY);
	return FVector2D(PosX, PosY);
}

void ACPPHUD::GetAllSelectableUnitsOnScreen(
	TArray<ASquadUnit*>& OutSquadUnits,
	TArray<ASelectableActorObjectsMaster*>& OutSelectableActors,
	TArray<ASelectablePawnMaster*>& OutSelectablePawns
)
{
	int32 ViewportWidth = 0;
	int32 ViewportHeight = 0;
	APlayerController* OwningPlayerController = GetValidOwningPlayerController();
	if (not IsValid(OwningPlayerController))
	{
		OutSquadUnits.Reset();
		OutSelectableActors.Reset();
		OutSelectablePawns.Reset();
		return;
	}

	OwningPlayerController->GetViewportSize(ViewportWidth, ViewportHeight);
	if (ViewportWidth <= 0 || ViewportHeight <= 0)
	{
		OutSquadUnits.Reset();
		OutSelectableActors.Reset();
		OutSelectablePawns.Reset();
		return;
	}

	const FVector2D ScreenBottomRight(static_cast<float>(ViewportWidth), static_cast<float>(ViewportHeight));
	const FBox2D Rectangle(FVector2D::ZeroVector, ScreenBottomRight);
	const uint8 ControlMask = GetSelectionMask();
	CollectInRectangle(Rectangle, ControlMask, OutSquadUnits);
	CollectInRectangle(Rectangle, ControlMask, OutSelectableActors);
	CollectInRectangle(Rectangle, ControlMask, OutSelectablePawns);
}

uint8 ACPPHUD::GetSelectionMask() const
{
	return FRTSPlayers::HasMatchRoles()
		? FRTSPlayerStates::SelectionMask(Cast<ACPPController>(GetOwningPlayerController()))
		: RTSPlayers::HumanPlayerBit;
}

FBox2D ACPPHUD::ProjectSelectionBounds(const FBox& Bounds) const
{
	const FVector BoundsPointMapping[] =
	{
		FVector(1.f, 1.f, 1.f),
		FVector(1.f, 1.f, -1.f),
		FVector(1.f, -1.f, 1.f),
		FVector(1.f, -1.f, -1.f),
		FVector(-1.f, 1.f, 1.f),
		FVector(-1.f, 1.f, -1.f),
		FVector(-1.f, -1.f, 1.f),
		FVector(-1.f, -1.f, -1.f)
	};

	// Build 2D bounding box of actor in screen space.
	const FVector BoxCenter = Bounds.GetCenter();
	const FVector BoxExtents = Bounds.GetExtent();
	FBox2D ActorBox2D(ForceInit);
	for (const FVector& Corner : BoundsPointMapping)
	{
		FVector2D ScreenLocation;
		if (ProjectWorldLocationToScreenSafely(BoxCenter + Corner * BoxExtents, ScreenLocation))
		{
			ActorBox2D += ScreenLocation;
		}
	}
	return ActorBox2D;
}

namespace RTSHUDSelection
{
	bool IsSelectionHidden(const ASquadUnit*)
	{
		return false;
	}

	bool IsSelectionHidden(const ASelectableActorObjectsMaster* Unit)
	{
		return Unit->bIsHidden;
	}

	bool IsSelectionHidden(const ASelectablePawnMaster* Unit)
	{
		return Unit->GetIsHidden();
	}
}

template<class TUnit>
void ACPPHUD::CollectInRectangle(const FBox2D& Rectangle, const uint8 ControlMask, TArray<TUnit*>& OutActors) const
{
	// Clear previous content.
	OutActors.Reset();
	const bool bMatch = FRTSPlayers::HasMatchRoles();
	for (TActorIterator<TUnit> Iterator(GetWorld()); Iterator; ++Iterator)
	{
		TUnit* const Unit = *Iterator;
		if (not Unit || not Unit->GetRTSComponent() || not Unit->GetSelectionComponent()
			|| not Unit->GetSelectionComponent()->GetSelectionArea() || not Unit->GetSelectionComponent()->GetCanBeSelected())
		{
			continue;
		}

		// Check for selection conditions before projecting the eight corners.
		const int32 UnitOwnerId = Unit->GetRTSComponent()->GetOwningPlayer();
		if (bMatch ? (not FRTSPlayers::IsPlayerInMask(UnitOwnerId, ControlMask) || FRTSNetRole::GetIsLingeringDeadPawn(Unit)
			|| not FRTSLocalFog::Allows(Unit)) : UnitOwnerId != RTSPlayers::HumanPlayer)
		{
			continue;
		}
		if (RTSHUDSelection::IsSelectionHidden(Unit))
		{
			continue;
		}

		// Get the actor's bounding box and check if it is in the view frustum.
		const FBox Bounds = Unit->GetSelectionComponent()->GetSelectionArea()->Bounds.GetBox();
		if (IsInViewFrustum(Bounds.GetCenter()) && Rectangle.Intersect(ProjectSelectionBounds(Bounds)))
		{
			OutActors.Add(Unit);
		}
	}
}

bool ACPPHUD::IsInViewFrustum(const FVector& ObjectLocation) const
{
	const APlayerController* OwningPlayerController = GetValidOwningPlayerController();
	if (not IsValid(OwningPlayerController) || not IsValid(OwningPlayerController->PlayerCameraManager))
	{
		return false;
	}

	const FVector CameraLocation = OwningPlayerController->PlayerCameraManager->GetCameraLocation();
	const FVector CameraForward = OwningPlayerController->PlayerCameraManager->GetActorForwardVector();
	const FVector DirectionToObject = (ObjectLocation - CameraLocation).GetSafeNormal();

	// Check if the dot product is above a certain threshold (e.g., 0.0)
	return FVector::DotProduct(CameraForward, DirectionToObject) > 0.0f;
}

bool ACPPHUD::ProjectWorldLocationToScreenSafely(const FVector& WorldLocation, FVector2D& OutScreenLocation) const
{
	APlayerController* OwningPlayerController = GetValidOwningPlayerController();
	if (not IsValid(OwningPlayerController))
	{
		return false;
	}

	return OwningPlayerController->ProjectWorldLocationToScreen(WorldLocation, OutScreenLocation);
}

APlayerController* ACPPHUD::GetValidOwningPlayerController() const
{
	APlayerController* OwningPlayerController = GetOwningPlayerController();
	if (IsValid(OwningPlayerController))
	{
		return OwningPlayerController;
	}

	RTSFunctionLibrary::ReportError(
		"ACPPHUD::GetValidOwningPlayerController - owning player controller is null.");
	return nullptr;
}

bool ACPPHUD::GetIsValidPlayerController() const
{
	if (IsValid(PLayerController))
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this,
		"PLayerController",
		"GetIsValidPlayerController",
		this);
	return false;
}

void ACPPHUD::ConnectMatchController()
{
	// A guest's HUD can arrive after the controller Blueprint has looked for it; that Blueprint does not look again.
	if (IsValid(PLayerController) || not FRTSPlayers::HasMatchRoles())
	{
		return;
	}
	auto* const MatchController = Cast<ACPPController>(GetOwningPlayerController());
	if (not IsValid(MatchController))
	{
		return;
	}
	PLayerController = MatchController;
	MatchController->HUDRef = this;
}

void ACPPHUD::DrawHUD()
{
	ConnectMatchController();
	if (not GetIsValidPlayerController())
	{
		return;
	}
	if (bM_StartSelecting)
	{
		// Calculate Current Mouse Position on Screen
		const FVector2D CurrentPoint = GetMousePosition2D();

		if (bM_EndSelection)
		{
			OnSelectionEnded(CurrentPoint);
		}
		else
		{
			FLinearColor BlueColor = FLinearColor::Blue;
			BlueColor.A = 0.4f;
			DrawRect(BlueColor, M_InitialPoint.X, M_InitialPoint.Y,
			         CurrentPoint.X - M_InitialPoint.X, CurrentPoint.Y - M_InitialPoint.Y);
		}
	}
}

void ACPPHUD::OnSelectionEnded(const FVector2D MarqueeEndPoint)
{
	if (not bM_CancelSelection)
	{
		if (not GetIsValidPlayerController())
		{
			ResetMarqueeForNextDraw();
			return;
		}

		FLinearColor GreenColor = FLinearColor::Green;
		GreenColor.A = 0.4f;

		DrawRect(GreenColor, M_InitialPoint.X, M_InitialPoint.Y,
		         MarqueeEndPoint.X - M_InitialPoint.X, MarqueeEndPoint.Y - M_InitialPoint.Y);


		// Obtain units from marquee.
		FBox2D Rectangle(ForceInit);
		Rectangle += M_InitialPoint;
		Rectangle += MarqueeEndPoint;
		const uint8 ControlMask = GetSelectionMask();
		CollectInRectangle(Rectangle, ControlMask, M_TSquadUnitsInRectangle);
		CollectInRectangle(Rectangle, ControlMask, M_TSelectableActorsInRectangle);
		CollectInRectangle(Rectangle, ControlMask, M_TSelectablePawnsInRectangle);
		PLayerController->ApplyMarquee(M_TSquadUnitsInRectangle,
		                                         M_TSelectableActorsInRectangle, M_TSelectablePawnsInRectangle);
		M_TSquadUnitsInRectangle.Empty();
		M_TSelectableActorsInRectangle.Empty();
		M_TSelectablePawnsInRectangle.Empty();
	}
	ResetMarqueeForNextDraw();
}

void ACPPHUD::ResetMarqueeForNextDraw()
{
	bM_EndSelection = false;
	bM_StartSelecting = false;
	bM_CancelSelection = false;
}


void ACPPHUD::StartSelection()
{
	if (not bM_StartSelecting)
	{
		M_InitialPoint = GetMousePosition2D();
		bM_StartSelecting = true;
#if RTS_WITH_MAP_TESTS
		URTSSelectionPlayCheckSubsystem::TracePress(TEXT("box_start"));
#endif
	}
}

void ACPPHUD::StopSelection()
{
#if RTS_WITH_MAP_TESTS
	URTSSelectionPlayCheckSubsystem::TracePress(bM_StartSelecting ? TEXT("box_end") : TEXT("box_end_without_start"));
#endif
	const FVector2D CurrentMousePosition = GetMousePosition2D();
	// Every press starts a marquee and has already clicked; a small slip of the mouse must not become a box.
	// Do not click here as well: a second click within the double click time selects all units of the type.
	constexpr double ClickTolerancePixels = 6.;
	if (bM_StartSelecting && FRTSPlayers::HasMatchRoles()
		&& (CurrentMousePosition - M_InitialPoint).SizeSquared() <= FMath::Square(ClickTolerancePixels))
	{
		ResetMarqueeForNextDraw();
		return;
	}
	// Disregard two pixels of movement.
	constexpr float MoveTolerance = DeveloperSettings::UIUX::MouseDragThreshold;
	bM_CancelSelection = M_InitialPoint.Equals(CurrentMousePosition, MoveTolerance);
	if (bM_StartSelecting)
	{
		bM_EndSelection = true;
	}
}

TArray<ASquadUnit*> ACPPHUD::GetSquadUnitsInRectangle()
{
	TArray<ASquadUnit*> Temp = M_TSquadUnitsInRectangle;
	M_TSquadUnitsInRectangle.Empty();
	return Temp;
}

TArray<ASelectableActorObjectsMaster*> ACPPHUD::GetSelectableActors()
{
	TArray<ASelectableActorObjectsMaster*> Temp = M_TSelectableActorsInRectangle;
	M_TSelectableActorsInRectangle.Empty();
	return Temp;
}

TArray<ASelectablePawnMaster*> ACPPHUD::GetSelectablePawns()
{
	TArray<ASelectablePawnMaster*> Temp = M_TSelectablePawnsInRectangle;
	M_TSelectablePawnsInRectangle.Empty();
	return Temp;
}
