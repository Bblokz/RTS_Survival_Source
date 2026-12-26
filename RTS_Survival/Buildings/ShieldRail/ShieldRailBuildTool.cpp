// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailBuildTool.h"

#include "DrawDebugHelpers.h"
#include "Engine/Console.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "InputCoreTypes.h"
#include "Layout/WidgetPath.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "Player/ShieldRailPlacementTexts.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "RTS_Survival/Weapons/WeaponData/RTSDamageTypes/RTSDamageTypes.h"
#include "ShieldRailBuildings.h"
#include "ShieldRailSettings.h"
#include "ShieldRailSites.h"
#include "ShieldRailTrafficComponent.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SViewport.h"
#include "Widgets/Text/STextBlock.h"

DEFINE_LOG_CATEGORY_STATIC(LogShieldRailBuildTool, Log, All);

namespace ShieldRailBuildToolPrivate
{
	constexpr int32 LocalPlayer = 1;
	constexpr double SnapDistance = 700.0;
	constexpr double TurnStepDegrees = 15.0;
	constexpr double RepairReach = 900.0;
	constexpr double SmallestCornerGap = 100.0;
	constexpr float BuildSeconds = 20.f;

	FString GetRefusalText(const EShieldRailRefusal Refusal)
	{
		return StaticEnum<EShieldRailRefusal>()->GetDisplayNameTextByValue(static_cast<int64>(Refusal)).ToString();
	}

	FString GetName(const FShieldRailBuilding& Building)
	{
		return FPaths::GetBaseFilename(Building.Asset)
			.Replace(TEXT("Rus_Building_"), TEXT("")).Replace(TEXT("Rus_Bxp_"), TEXT("")).Replace(TEXT("Rus_BXP_"), TEXT(""));
	}

	/** Spawns the building of a plan and puts its region and track in place. */
	ABuildingExpansion* SpawnBuilding(AShieldRailBase& Base, const FShieldRailBuildingPlan& Plan)
	{
		const FShieldRailBuilding* Design = ShieldRailBuildings::Find(Plan.Type);
		UClass* Class = Design == nullptr ? nullptr : LoadClass<ABuildingExpansion>(nullptr, *Design->GetClassPath());
		if (not IsValid(Class) || not Plan.GetIsAllowed())
		{
			return nullptr;
		}
		ABuildingExpansion* Building = Cast<ABuildingExpansion>(FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
			*Base.GetWorld(), Class, Plan.Site, static_cast<uint8>(Base.GetOwningPlayer()),
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn, [](AActor& Actor)
			{
				if (ABuildingExpansion* Expansion = Cast<ABuildingExpansion>(&Actor))
				{
					Expansion->PrepareForStandaloneConstruction();
				}
			}));
		if (not IsValid(Building))
		{
			return nullptr;
		}
		if (not Base.CommitBuilding(Plan, *Building))
		{
			Building->Destroy();
			return nullptr;
		}
		Building->StartFieldDefenseConstruction(Plan.Site.GetLocation(), Plan.Site.Rotator());
		return Building;
	}

	void DrawRegion(const UWorld& World, const FShieldRailRegion& Region, const double Height, const FColor& Colour)
	{
		constexpr float Thickness = 14.f;
		DrawDebugBox(&World, FVector(Region.Centre, Height + 40.0), FVector(Region.HalfExtent, 30.0),
		             FRotator(0.0, Region.YawDegrees, 0.0).Quaternion(), Colour, false, -1.f, 0, Thickness);
	}
}

/** @brief Gives the tool its keys and clicks before the game gets them, only while the game itself has the focus. */
class FShieldRailBuildInput : public IInputProcessor
{
public:
	explicit FShieldRailBuildInput(AShieldRailBuildTool& Tool)
		: M_Tool(&Tool)
	{
	}

	virtual void Tick(const float DeltaTime, FSlateApplication& SlateApp, TSharedRef<ICursor> Cursor) override
	{
	}

	virtual bool HandleKeyDownEvent(FSlateApplication& SlateApp, const FKeyEvent& InKeyEvent) override
	{
		const FKey Key = InKeyEvent.GetKey();
		if (InKeyEvent.IsRepeat())
		{
			return M_HeldKeys.Contains(Key);
		}
		const bool bHasModifier = InKeyEvent.IsControlDown() || InKeyEvent.IsAltDown();
		const TSharedPtr<SViewport> Widget = FindGameWidget();
		const bool bHasFocus =
			Widget.IsValid() && (Widget->HasAnyUserFocus().IsSet() || Widget->HasFocusedDescendants());
		return not bHasModifier && bHasFocus && Take(Key, M_Tool->OnKey(Key));
	}

	virtual bool HandleKeyUpEvent(FSlateApplication& SlateApp, const FKeyEvent& InKeyEvent) override
	{
		return M_HeldKeys.Remove(InKeyEvent.GetKey()) > 0;
	}

	virtual bool HandleMouseButtonDownEvent(FSlateApplication& SlateApp, const FPointerEvent& MouseEvent) override
	{
		const FKey Button = MouseEvent.GetEffectingButton();
		return GetIsOverGame(SlateApp, MouseEvent) && Take(Button, M_Tool->OnClick(Button, false));
	}

	virtual bool HandleMouseButtonDoubleClickEvent(FSlateApplication& SlateApp, const FPointerEvent& MouseEvent) override
	{
		const FKey Button = MouseEvent.GetEffectingButton();
		return GetIsOverGame(SlateApp, MouseEvent) && Take(Button, M_Tool->OnClick(Button, true));
	}

	virtual bool HandleMouseButtonUpEvent(FSlateApplication& SlateApp, const FPointerEvent& MouseEvent) override
	{
		return M_HeldKeys.Remove(MouseEvent.GetEffectingButton()) > 0;
	}

	virtual bool HandleMouseWheelOrGestureEvent(
		FSlateApplication& SlateApp, const FPointerEvent& InWheelEvent, const FPointerEvent* InGestureEvent) override
	{
		return InGestureEvent == nullptr && GetIsOverGame(SlateApp, InWheelEvent) &&
			M_Tool->OnWheel(InWheelEvent.GetWheelDelta());
	}

	virtual const TCHAR* GetDebugName() const override { return TEXT("ShieldRailBuildInput"); }

private:
	TWeakObjectPtr<AShieldRailBuildTool> M_Tool;
	// Pressed for the tool, so the game must not see them being released either.
	TSet<FKey> M_HeldKeys;

	bool Take(const FKey& Key, const bool bIsUsed)
	{
		if (bIsUsed)
		{
			M_HeldKeys.Add(Key);
		}
		return bIsUsed;
	}

	/** @return The widget of the game; null while the console is open or the tool is gone. */
	TSharedPtr<SViewport> FindGameWidget() const
	{
		const UWorld* World = M_Tool.IsValid() ? M_Tool->GetWorld() : nullptr;
		const UGameViewportClient* Viewport = IsValid(World) ? World->GetGameViewport() : nullptr;
		if (not IsValid(Viewport) || (IsValid(Viewport->ViewportConsole) && Viewport->ViewportConsole->ConsoleActive()))
		{
			return nullptr;
		}
		return Viewport->GetGameViewportWidget();
	}

	bool GetIsOverGame(FSlateApplication& SlateApp, const FPointerEvent& MouseEvent) const
	{
		const TSharedPtr<SViewport> Widget = FindGameWidget();
		if (not Widget.IsValid())
		{
			return false;
		}
		const FWidgetPath Path = SlateApp.LocateWindowUnderMouse(
			MouseEvent.GetScreenSpacePosition(), SlateApp.GetInteractiveTopLevelWindows());
		return Path.IsValid() && Path.ContainsWidget(Widget.Get());
	}
};

AShieldRailBuildTool::AShieldRailBuildTool()
{
	PrimaryActorTick.bCanEverTick = true;
}

void AShieldRailBuildTool::BeginPlay()
{
	Super::BeginPlay();
	M_Base = AShieldRailBase::FindOrSpawnForPlayer(*GetWorld(), ShieldRailBuildToolPrivate::LocalPlayer);
	if (not IsValid(M_Base) || not FSlateApplication::IsInitialized())
	{
		bM_IsLeaving = true;
		return;
	}
	M_Mode = M_Base->GetHasHeadquarters() ? EShieldRailBuildMode::Idle : EShieldRailBuildMode::PlacingHQ;
	AddOverlay();
	M_Input = MakeShared<FShieldRailBuildInput>(*this);
	FSlateApplication::Get().RegisterInputPreProcessor(M_Input);
}

void AShieldRailBuildTool::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (M_Input.IsValid() && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().UnregisterInputPreProcessor(M_Input);
	}
	M_Input.Reset();
	RemoveOverlay();
	if (IsValid(M_Base))
	{
		M_Base->HidePlan();
	}
	Super::EndPlay(EndPlayReason);
}

bool AShieldRailBuildTool::GetIsValidBase() const
{
	if (IsValid(M_Base))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, TEXT("M_Base"), TEXT("GetIsValidBase"), this);
	return false;
}

void AShieldRailBuildTool::AddOverlay()
{
	constexpr int32 LayerOnTop = 1000;
	constexpr int32 FontSize = 15;
	constexpr float WrapWidth = 560.f;
	UGameViewportClient* Viewport = GetWorld()->GetGameViewport();
	if (not IsValid(Viewport))
	{
		return;
	}
	M_Overlay = SNew(SBox)
		.HAlign(HAlign_Left)
		.VAlign(VAlign_Top)
		.Padding(FMargin(24.f, 120.f))
		.Visibility(EVisibility::HitTestInvisible)
		[
			SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor(FLinearColor(0.f, 0.f, 0.f, 0.72f))
			.Padding(FMargin(16.f, 12.f))
			[
				SAssignNew(M_Text, STextBlock)
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", FontSize))
				.WrapTextAt(WrapWidth)
			]
		];
	Viewport->AddViewportWidgetContent(M_Overlay.ToSharedRef(), LayerOnTop);
}

void AShieldRailBuildTool::RemoveOverlay()
{
	const UWorld* World = GetWorld();
	UGameViewportClient* Viewport = IsValid(World) ? World->GetGameViewport() : nullptr;
	if (M_Overlay.IsValid() && IsValid(Viewport))
	{
		Viewport->RemoveViewportWidgetContent(M_Overlay.ToSharedRef());
	}
	M_Overlay.Reset();
	M_Text.Reset();
}

void AShieldRailBuildTool::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bM_IsLeaving || not GetIsValidBase())
	{
		Destroy();
		return;
	}
	UpdateMouse();
	UpdatePreview();
	UpdateSites(DeltaSeconds);
	UpdateText();
	DrawMarks();
}

void AShieldRailBuildTool::UpdateMouse()
{
	const APlayerController* Controller = GetWorld()->GetFirstPlayerController();
	FHitResult Hit;
	bM_HasMouse = IsValid(Controller) && Controller->GetHitResultUnderCursor(COLLISION_TRACE_LANDSCAPE, false, Hit);
	if (bM_HasMouse)
	{
		M_Mouse = Hit.ImpactPoint;
	}
}

void AShieldRailBuildTool::UpdatePreview()
{
	constexpr double SmallestMove = 50.0;
	// After a slow preview the game gets this many times as long before the next one.
	constexpr double RestFactor = 4.0;
	const bool bHasPreview =
		M_Mode == EShieldRailBuildMode::PlacingBuilding || M_Mode == EShieldRailBuildMode::DrawingTrack;
	const bool bHasMoved = FVector::DistSquared2D(M_Mouse, M_ShownMouse) > FMath::Square(SmallestMove);
	const double StartSeconds = FPlatformTime::Seconds();
	if (not bHasPreview || not bM_HasMouse || (not bHasMoved && not bM_IsPreviewOld) ||
		StartSeconds < M_NextPreviewSeconds)
	{
		return;
	}
	MakePlan();
	const double EndSeconds = FPlatformTime::Seconds();
	M_NextPreviewSeconds = EndSeconds + (EndSeconds - StartSeconds) * RestFactor;
}

void AShieldRailBuildTool::MakePlan()
{
	M_ShownMouse = M_Mouse;
	bM_IsPreviewOld = false;
	M_PlanRevision = M_Base->GetState().GetRevision();
	if (M_Mode == EShieldRailBuildMode::PlacingBuilding)
	{
		M_Base->BeginPlanning({}, {}, {FVector2D(M_Mouse)});
		M_BuildingPlan = M_Base->PlanBuilding(
			ShieldRailBuildings::GetAll()[M_BuildingIndex], FVector2D(M_Mouse), M_YawDegrees);
		bM_HasPlan = true;
		M_Base->ShowBuildingPlan(M_BuildingPlan);
		return;
	}
	const TArray<FVector2D> Points = GetLinePoints();
	bM_HasPlan = Points.Num() >= 2;
	if (not bM_HasPlan)
	{
		M_Base->HidePlan();
		return;
	}
	M_Base->BeginPlanning({}, {}, Points);
	M_TrackPlan = M_Base->PlanTrack(Points, ShieldRailBuildToolPrivate::SnapDistance);
	M_Base->ShowTrackPlan(M_TrackPlan);
}

TArray<FVector2D> AShieldRailBuildTool::GetLinePoints() const
{
	TArray<FVector2D> Points = M_Corners;
	const FVector2D Mouse(M_Mouse);
	const bool bIsAtCorner = not Points.IsEmpty() &&
		FVector2D::Distance(Points.Last(), Mouse) < ShieldRailBuildToolPrivate::SmallestCornerGap;
	if (bM_HasMouse && not bIsAtCorner)
	{
		Points.Add(Mouse);
	}
	return Points;
}

void AShieldRailBuildTool::UpdateSites(const float DeltaSeconds)
{
	using namespace ShieldRailBuildToolPrivate;
	for (FShieldRailToolSite& Site : M_Sites)
	{
		ABuildingExpansion* Building = Site.Building.Get();
		if (not IsValid(Building))
		{
			continue;
		}
		const bool bHasCrane = M_Base->GetTraffic()->GetIsCraneAt(*Building);
		Site.Progress += DeltaSeconds *
			(bHasCrane ? GetDefault<UShieldRailSettings>()->CraneBuildSpeedFactor : 1.f);
		if (Site.Progress < BuildSeconds)
		{
			Building->SyncFieldDefenseConstructionProgress(BuildSeconds, Site.Progress, false);
			continue;
		}
		Building->FinishFieldDefenseConstruction();
		Site.Building.Reset();
	}
	M_Sites.RemoveAll([](const FShieldRailToolSite& Site) { return not Site.Building.IsValid(); });
}

void AShieldRailBuildTool::SetMode(const EShieldRailBuildMode Mode)
{
	M_Mode = Mode;
	M_Corners.Reset();
	bM_HasPlan = false;
	bM_IsPreviewOld = true;
	M_Message.Reset();
	M_Base->HidePlan();
}

void AShieldRailBuildTool::Cancel()
{
	if (M_Mode == EShieldRailBuildMode::PlacingBuilding || M_Mode == EShieldRailBuildMode::DrawingTrack)
	{
		SetMode(EShieldRailBuildMode::Idle);
		return;
	}
	bM_IsLeaving = true;
}

void AShieldRailBuildTool::Turn(const double Degrees)
{
	M_YawDegrees = FRotator::NormalizeAxis(M_YawDegrees + Degrees);
	bM_IsPreviewOld = true;
}

bool AShieldRailBuildTool::OnKey(const FKey& Key)
{
	static const TArray<FKey> Numbers = {EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five,
	                                     EKeys::Six, EKeys::Seven, EKeys::Eight, EKeys::Nine};
	if (bM_IsLeaving || not IsValid(M_Base))
	{
		return false;
	}
	if (Key == EKeys::Escape)
	{
		Cancel();
		return true;
	}
	if (Key == EKeys::R)
	{
		Turn(ShieldRailBuildToolPrivate::TurnStepDegrees);
		return true;
	}
	if (M_Mode == EShieldRailBuildMode::PlacingHQ)
	{
		return false;
	}
	const int32 Number = Numbers.Find(Key);
	if (ShieldRailBuildings::GetAll().IsValidIndex(Number))
	{
		SetMode(EShieldRailBuildMode::PlacingBuilding);
		M_BuildingIndex = Number;
		return true;
	}
	if (Key == EKeys::T)
	{
		SetMode(EShieldRailBuildMode::DrawingTrack);
		return true;
	}
	if (Key == EKeys::F)
	{
		RepairRouteAtMouse();
		return true;
	}
	if (Key == EKeys::Delete)
	{
		SellPlateAtMouse();
		return true;
	}
	if (Key == EKeys::X)
	{
		CutAtMouse();
		return true;
	}
	if (Key == EKeys::G)
	{
		M_Message = IsValid(M_Base->GetTraffic()->AddGunCar()) ? TEXT("Gun car built") : TEXT("No room for another gun car: lay more track");
		return true;
	}
	if (Key == EKeys::V)
	{
		SendGunToMouse();
		return true;
	}
	return false;
}

bool AShieldRailBuildTool::OnClick(const FKey& Button, const bool bIsDouble)
{
	if (bM_IsLeaving || not IsValid(M_Base))
	{
		return false;
	}
	if (Button == EKeys::RightMouseButton && M_Mode != EShieldRailBuildMode::Idle)
	{
		Cancel();
		return true;
	}
	if (Button != EKeys::LeftMouseButton || not bM_HasMouse)
	{
		return false;
	}
	const bool bIsOnCut = M_Base->GetState().FindCutNear(
		FVector2D(M_Mouse), ShieldRailBuildToolPrivate::RepairReach).IsSet();
	if (M_Mode == EShieldRailBuildMode::Idle && not bIsOnCut)
	{
		// The game keeps its own clicks, so that guns and buildings can be selected.
		return false;
	}
	Click(bIsDouble);
	return true;
}

bool AShieldRailBuildTool::OnWheel(const float Delta)
{
	if (bM_IsLeaving || M_Mode != EShieldRailBuildMode::PlacingBuilding || FMath::IsNearlyZero(Delta))
	{
		return false;
	}
	Turn(ShieldRailBuildToolPrivate::TurnStepDegrees * FMath::Sign(Delta));
	return true;
}

void AShieldRailBuildTool::Click(const bool bIsDouble)
{
	switch (M_Mode)
	{
	case EShieldRailBuildMode::PlacingHQ:
		M_Base->SetHeadquarters(M_Mouse, M_YawDegrees);
		SetMode(EShieldRailBuildMode::Idle);
		return;
	case EShieldRailBuildMode::PlacingBuilding:
		BuyBuilding();
		return;
	case EShieldRailBuildMode::DrawingTrack:
		if (bIsDouble && M_Corners.Num() >= 1)
		{
			BuyTrack();
			return;
		}
		M_Corners = GetLinePoints();
		bM_IsPreviewOld = true;
		return;
	default:
		RepairAtMouse();
	}
}

void AShieldRailBuildTool::BuyBuilding()
{
	// The preview may be a few frames behind the mouse.
	MakePlan();
	if (not M_BuildingPlan.GetIsAllowed())
	{
		return;
	}
	ABuildingExpansion* Building = ShieldRailBuildToolPrivate::SpawnBuilding(*M_Base, M_BuildingPlan);
	SetMode(EShieldRailBuildMode::Idle);
	if (IsValid(Building))
	{
		M_Sites.Add({Building, 0.f});
	}
}

void AShieldRailBuildTool::BuyTrack()
{
	MakePlan();
	if (bM_HasPlan && M_TrackPlan.GetIsAllowed() && M_Base->CommitTrack(M_TrackPlan, M_PlanRevision))
	{
		SetMode(EShieldRailBuildMode::Idle);
	}
}

void AShieldRailBuildTool::RepairAtMouse()
{
	const TOptional<FShieldRailSectionId> Cut =
		M_Base->GetState().FindCutNear(FVector2D(M_Mouse), ShieldRailBuildToolPrivate::RepairReach);
	if (Cut.IsSet())
	{
		M_Message = M_Base->StartRepair(Cut.GetValue()) ? TEXT("Repair started") : TEXT("Not while it is under fire");
	}
}

void AShieldRailBuildTool::RepairRouteAtMouse()
{
	const TArray<FShieldRailSectionId> Repairs =
		M_Base->GetRepairsOfRoute(M_Base->GetState().FindRegionAt(FVector2D(M_Mouse)));
	for (const FShieldRailSectionId& Section : Repairs)
	{
		M_Base->StartRepair(Section);
	}
	M_Message = FString::Printf(TEXT("Repairs started: %d, metal: %d"), Repairs.Num(),
	                            Repairs.Num() * GetDefault<UShieldRailSettings>()->RepairMetal);
}

void AShieldRailBuildTool::SellPlateAtMouse()
{
	const int32 RegionId = M_Base->GetState().FindRegionAt(FVector2D(M_Mouse));
	M_Message = M_Base->RemoveEmptyRegion(RegionId)
		            ? TEXT("Plate removed")
		            : TEXT("Only an empty plate that no other plate needs can go");
}

void AShieldRailBuildTool::CutAtMouse()
{
	constexpr float Radius = 500.f;
	const float Damage = GetDefault<UShieldRailSettings>()->SectionHealth * 1.5f;
	AShieldRailBase::NotifyExplosion(*this, M_Mouse, Radius, Damage, ERTSDamageType::Kinetic, INDEX_NONE);
}

void AShieldRailBuildTool::SendGunToMouse()
{
	AShieldRailCar* Nearest = nullptr;
	for (const FShieldRailDriver& Driver : M_Base->GetTraffic()->GetDrivers())
	{
		const bool bIsGun = IsValid(Driver.Car) && Driver.Car->GetKind() == EShieldRailCarKind::Gun;
		const bool bIsNearer = bIsGun && (Nearest == nullptr ||
			FVector::DistSquared2D(Driver.Car->GetActorLocation(), M_Mouse) <
			FVector::DistSquared2D(Nearest->GetActorLocation(), M_Mouse));
		Nearest = bIsNearer ? Driver.Car.Get() : Nearest;
	}
	if (Nearest != nullptr)
	{
		M_Base->GetTraffic()->OrderCar(*Nearest, M_Mouse);
	}
}

void AShieldRailBuildTool::UpdateText() const
{
	if (not M_Text.IsValid())
	{
		return;
	}
	const bool bIsRefused = bM_HasPlan && not(M_Mode == EShieldRailBuildMode::PlacingBuilding
		                                          ? M_BuildingPlan.GetIsAllowed()
		                                          : M_TrackPlan.GetIsAllowed());
	M_Text->SetText(FText::FromString(GetHelpText() + GetPlanText() + (M_Message.IsEmpty() ? FString() : TEXT("\n\n") + M_Message)));
	M_Text->SetColorAndOpacity(bIsRefused ? FLinearColor(1.f, 0.35f, 0.3f) : FLinearColor::White);
}

FString AShieldRailBuildTool::GetHelpText() const
{
	switch (M_Mode)
	{
	case EShieldRailBuildMode::PlacingHQ:
		return TEXT("RAIL BASE\nClick: place the HQ plate\nR: turn it\nEsc: leave");
	case EShieldRailBuildMode::PlacingBuilding:
		return TEXT("RAIL BASE\nClick: build\nWheel or R: turn\nRight click: cancel");
	case EShieldRailBuildMode::DrawingTrack:
		return TEXT("RAIL BASE\nClick: start or add a corner\nDouble click: lay the track\nRight click: cancel");
	default:
		break;
	}
	FString Text = TEXT("RAIL BASE");
	const TArray<FShieldRailBuilding>& Buildings = ShieldRailBuildings::GetAll();
	for (int32 Index = 0; Index < Buildings.Num(); ++Index)
	{
		Text += FString::Printf(TEXT("\n%d: %s"), Index + 1, *ShieldRailBuildToolPrivate::GetName(Buildings[Index]));
	}
	const UShieldRailTrafficComponent& Traffic = *M_Base->GetTraffic();
	return Text + FString::Printf(
		TEXT("\nT: lay track\nG: gun car (%d of %d)\nV: send the nearest gun to the mouse\nX: blow up track\n")
		TEXT("Click on red track: repair\nF: repair the whole route of the plate under the mouse\nDelete: remove an empty plate\nEsc: leave"), Traffic.GetGunCarCount(), Traffic.GetGunCarLimit());
}

FString AShieldRailBuildTool::GetPlanText() const
{
	if (not bM_HasPlan)
	{
		return FString();
	}
	const bool bIsBuilding = M_Mode == EShieldRailBuildMode::PlacingBuilding;
	const EShieldRailRefusal Refusal = bIsBuilding ? M_BuildingPlan.Purchase.Refusal : M_TrackPlan.Refusal;
	const FString Name = bIsBuilding
		                     ? ShieldRailBuildToolPrivate::GetName(ShieldRailBuildings::GetAll()[M_BuildingIndex])
		                     : FString(TEXT("Track"));
	if (Refusal != EShieldRailRefusal::None)
	{
		return TEXT("\n\n") + Name + TEXT(": ") + ShieldRailBuildToolPrivate::GetRefusalText(Refusal);
	}
	const double Length = bIsBuilding ? M_BuildingPlan.Purchase.NewTrackLength : M_TrackPlan.Curve.GetLength();
	return FString::Printf(TEXT("\n\n%s\nNew track: %.0f m\nPrice of the track: %s"), *Name, Length / 100.0,
	                       *ShieldRailPlacementTexts::GetCostText(AShieldRailBase::GetTrackCosts(Length, not bIsBuilding)).ToString());
}

void AShieldRailBuildTool::DrawMarks() const
{
	using namespace ShieldRailBuildToolPrivate;
	const UWorld& World = *GetWorld();
	if (M_Mode == EShieldRailBuildMode::PlacingHQ && bM_HasMouse)
	{
		DrawRegion(World, ShieldRailBuildings::MakeHQRegion(0, FVector2D(M_Mouse), M_YawDegrees), M_Mouse.Z, FColor::Orange);
	}
	if (M_Mode == EShieldRailBuildMode::PlacingBuilding && bM_HasPlan)
	{
		const FShieldRailBuilding& Building = ShieldRailBuildings::GetAll()[M_BuildingIndex];
		const FShieldRailRegion Region = Building.MakeRegion(0, FVector2D(M_ShownMouse), M_YawDegrees);
		const FColor Colour = M_BuildingPlan.GetIsAllowed() ? FColor::Orange : FColor::Red;
		DrawRegion(World, Region, M_ShownMouse.Z, Colour);
		const FVector Front = FRotator(0.0, M_YawDegrees, 0.0).Vector();
		DrawDebugDirectionalArrow(&World, M_ShownMouse + FVector(0.0, 0.0, 80.0),
		                          M_ShownMouse + Front * 2200.0 + FVector(0.0, 0.0, 80.0), 900.f, Colour, false, -1.f, 0, 18.f);
	}
	for (const FVector2D& Corner : M_Corners)
	{
		DrawDebugSphere(&World, FVector(Corner, M_Mouse.Z + 60.0), 70.f, 10, FColor::Orange, false, -1.f, 0, 8.f);
	}
}

void AShieldRailBuildTool::BuildDemo(UWorld& World, const FVector& Location)
{
	using namespace ShieldRailBuildToolPrivate;
	constexpr int32 LargestTryCount = 40;
	AShieldRailBase* Base = AShieldRailBase::FindOrSpawnForPlayer(World, LocalPlayer);
	if (not IsValid(Base))
	{
		return;
	}
	Base->SetHeadquarters(Location, 0.0);
	const TArray<FShieldRailBuilding>& Buildings = ShieldRailBuildings::GetAll();
	int32 BuiltCount = 0;
	for (int32 Index = 0; Index < Buildings.Num(); ++Index)
	{
		Base->BeginPlanning();
		FShieldRailSiteQuery Query;
		Query.RegionId = Base->GetState().GetNextRegionId();
		TArray<FShieldRailSite> Sites =
			ShieldRailSites::GetSites(Buildings[Index], Base->GetState().GetRegions(), Query);
		// Every other kind goes to an island, so that both ways to grow are seen.
		const bool bWantsIsland = Index % 2 == 1;
		Sites.StableSort([&](const FShieldRailSite& Left, const FShieldRailSite& Right)
		{
			const bool bLeftFits = (Left.Kind != EShieldRailSiteKind::Loop) == bWantsIsland;
			const bool bRightFits = (Right.Kind != EShieldRailSiteKind::Loop) == bWantsIsland;
			return bLeftFits != bRightFits
				       ? bLeftFits
				       : FVector2D::Distance(Left.Region.Centre, FVector2D(Location)) <
				       FVector2D::Distance(Right.Region.Centre, FVector2D(Location));
		});
		int32 TryCount = 0;
		for (const FShieldRailSite& Site : Sites)
		{
			if (not Base->GetIsGroundFree(Site.Region))
			{
				continue;
			}
			const FShieldRailBuildingPlan Plan =
				Base->PlanBuilding(Buildings[Index], Site.ActorLocation, Site.ActorYawDegrees);
			ABuildingExpansion* Building = SpawnBuilding(*Base, Plan);
			if (IsValid(Building))
			{
				Building->FinishFieldDefenseConstruction();
				++BuiltCount;
				break;
			}
			if (++TryCount >= LargestTryCount)
			{
				break;
			}
		}
	}
	// Lays all track at once.
	constexpr float LongTime = 10000.f;
	Base->Tick(LongTime);
	while (IsValid(Base->GetTraffic()->AddGunCar()))
	{
	}
	UE_LOG(LogShieldRailBuildTool, Display, TEXT("SHIELD_RAIL_DEMO buildings=%d of=%d track_m=%.0f guns=%d"), BuiltCount,
	       Buildings.Num(), Base->GetState().GetBuiltTrackLength() / 100.0, Base->GetTraffic()->GetGunCarCount());
}

#if !UE_BUILD_SHIPPING

namespace ShieldRailBuildToolPrivate
{
	bool GetIsGame(const UWorld* World)
	{
		const bool bIsGame = IsValid(World) && World->IsGameWorld();
		if (not bIsGame)
		{
			UE_LOG(LogShieldRailBuildTool, Warning, TEXT("The rail base commands work only while the game runs"));
		}
		return bIsGame;
	}

	void StartBuilding(const TArray<FString>& Arguments, UWorld* World)
	{
		if (GetIsGame(World) && not TActorIterator<AShieldRailBuildTool>(World))
		{
			World->SpawnActor<AShieldRailBuildTool>();
		}
	}

	/** Without arguments round what the camera looks at, otherwise at X Y. */
	void StartDemo(const TArray<FString>& Arguments, UWorld* World)
	{
		if (not GetIsGame(World))
		{
			return;
		}
		FVector Eyes = FVector::ZeroVector;
		FRotator View(-90.0, 0.0, 0.0);
		const APlayerController* Controller = World->GetFirstPlayerController();
		if (IsValid(Controller))
		{
			Controller->GetPlayerViewPoint(Eyes, View);
		}
		if (Arguments.Num() >= 2)
		{
			Eyes = FVector(FCString::Atod(*Arguments[0]), FCString::Atod(*Arguments[1]), 50000.0);
			View = FRotator(-90.0, 0.0, 0.0);
		}
		constexpr double Reach = 200000.0;
		FHitResult Hit;
		if (World->LineTraceSingleByChannel(Hit, Eyes, Eyes + View.Vector() * Reach, COLLISION_TRACE_LANDSCAPE))
		{
			AShieldRailBuildTool::BuildDemo(*World, Hit.ImpactPoint);
		}
	}

	FAutoConsoleCommandWithWorldAndArgs BuildCommand(
		TEXT("RTS.ShieldRail.Build"),
		TEXT("Build a rail base with the mouse; the keys are shown on the screen."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&StartBuilding));

	FAutoConsoleCommandWithWorldAndArgs DemoCommand(
		TEXT("RTS.ShieldRail.Demo"),
		TEXT("Build a whole rail base at once where the camera looks, or at X Y."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&StartDemo));
}

#endif
