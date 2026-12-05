// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#include "HealthBarCursorPickTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Components/WidgetComponent.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Input/HittestGrid.h"
#include "Slate/SObjectWidget.h"
#include "Blueprint/UserWidget.h"
#include "Widgets/SWindow.h"
#include "RTS_Survival/GameUI/Healthbar/W_HealthBar.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Player/HealthBarCursorPick/HealthBarCursorPick.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadControllerHpComp/USquadHealthComponent.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSHealthBarPickTest, Log, All);

namespace HealthBarCursorPickTestPrivate
{
	constexpr uint8 PlayerIndex = 1;
	constexpr uint8 EnemyIndex = 2;
	constexpr float StartDelaySeconds = 3.f;
	constexpr float BarsTimeoutSeconds = 20.f;
	// After every bar is painted: a few more frames so positions settle after the units land.
	constexpr float SettleSeconds = 1.5f;
	constexpr float DamagedHealthFraction = 0.6f;
	// Side by side across the middle of the view, far enough apart that no two bars overlap.
	constexpr float TankSideOffsetCm = 1400.f;
	const FVector SquadOffsetFromCentre(-900.f, 0.f, 0.f);
	constexpr float GroundTraceHalfLengthCm = 500000.f;
	// A spot near the window's top left corner, well away from units in the middle of the view.
	const FVector2D EmptySpotOffsetFromWindowCorner(12.f, 12.f);
	// Parents listed when a pick fails; the bar sits a few layers under the viewport.
	constexpr int32 MaxParentsToDescribe = 12;

	FString DescribeWidget(const SWidget& Widget)
	{
		FString UserWidgetClass;
		if (Widget.GetType() == FName(TEXT("SObjectWidget")))
		{
			const UUserWidget* UserWidget = static_cast<const SObjectWidget&>(Widget).GetWidgetObject();
			UserWidgetClass = IsValid(UserWidget) ? TEXT(":") + UserWidget->GetClass()->GetName() : TEXT(":none");
		}
		return FString::Printf(TEXT(" %s%s(%s %s)"), *Widget.GetTypeAsString(), *UserWidgetClass,
		                       *Widget.GetVisibility().ToString(),
		                       *Widget.GetTickSpaceGeometry().GetAbsoluteSize().ToString());
	}

	/** The widgets Slate's hit test grid reports at a desktop position, root first. */
	FString DescribeSlateAt(const FVector2D& AbsolutePosition)
	{
		const TSharedPtr<SWindow> Window = IsValid(GEngine) && IsValid(GEngine->GameViewport)
			                                   ? GEngine->GameViewport->GetWindow()
			                                   : nullptr;
		if (not Window.IsValid())
		{
			return TEXT(" no game window");
		}
		FString Result = FString::Printf(TEXT(" window at %s visible=%d"), *Window->GetPositionInScreen().ToString(),
		                                 Window->IsVisible());
		for (const FWidgetAndPointer& Entry : Window->GetHittestGrid().GetBubblePath(AbsolutePosition, 0.f, false))
		{
			Result += DescribeWidget(Entry.Widget.Get());
		}
		return Result;
	}

	/** The widget and its parents, innermost first, with their visibility. */
	FString DescribeWidgetParents(const TSharedPtr<SWidget>& Widget)
	{
		FString Result;
		TSharedPtr<SWidget> Current = Widget;
		for (int32 Depth = 0; Current.IsValid() && Depth < MaxParentsToDescribe; ++Depth)
		{
			Result += DescribeWidget(*Current);
			Current = Current->GetParentWidget();
		}
		return Result;
	}
	const TCHAR* const TankPath = TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/"
		"PanzerIII/Ger_Vehicle_PanzerIII_J.Ger_Vehicle_PanzerIII_J_C");
}

bool UHealthBarCursorPickTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* OuterWorld = Cast<UWorld>(Outer);
	if (not IsValid(OuterWorld) || not OuterWorld->IsGameWorld())
	{
		return false;
	}
	return FParse::Param(FCommandLine::Get(), TEXT("HealthBarCursorPickValidate"));
}

TStatId UHealthBarCursorPickTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UHealthBarCursorPickTestSubsystem, STATGROUP_Tickables);
}

void UHealthBarCursorPickTestSubsystem::Tick(const float DeltaTime)
{
	const UWorld* World = GetWorld();
	if (not IsValid(World) || not World->HasBegunPlay())
	{
		return;
	}
	switch (M_Phase)
	{
	case EHealthBarCursorPickTestPhase::WaitingForStart:
		TickWaitingForStart();
		return;
	case EHealthBarCursorPickTestPhase::WaitingForBars:
		TickWaitingForBars();
		return;
	case EHealthBarCursorPickTestPhase::Finished:
		return;
	}
}

void UHealthBarCursorPickTestSubsystem::Check(const bool bCondition, const FString& Description,
                                              const FString& Details)
{
	if (bCondition)
	{
		++M_PassedCheckCount;
		UE_LOG(LogRTSHealthBarPickTest, Display, TEXT("RTS_HPBARPICK_TEST CHECK PASS %s %s"), *Description, *Details);
		return;
	}
	++M_FailedCheckCount;
	UE_LOG(LogRTSHealthBarPickTest, Error, TEXT("RTS_HPBARPICK_TEST CHECK FAIL %s %s"), *Description, *Details);
}

float UHealthBarCursorPickTestSubsystem::GetNow() const
{
	const UWorld* World = GetWorld();
	return IsValid(World) ? World->GetRealTimeSeconds() : 0.f;
}

void UHealthBarCursorPickTestSubsystem::Finish()
{
	const bool bPassed = M_FailedCheckCount == 0 && M_PassedCheckCount > 0;
	UE_LOG(LogRTSHealthBarPickTest, Display, TEXT("RTS_HPBARPICK_TEST RESULT %s passed=%d failed=%d"),
	       bPassed ? TEXT("PASS") : TEXT("FAIL"), M_PassedCheckCount, M_FailedCheckCount);
	M_Phase = EHealthBarCursorPickTestPhase::Finished;
	if (APlayerController* Controller = FRTS_Statics::GetRTSController(GetWorld()))
	{
		Controller->ConsoleCommand(TEXT("quit"));
	}
}

void UHealthBarCursorPickTestSubsystem::StartGameAndUnpause() const
{
	ACPPController* Controller = FRTS_Statics::GetRTSController(GetWorld());
	UPlayerStartGameControl* StartGameControl = IsValid(Controller)
		                                            ? Controller->FindComponentByClass<UPlayerStartGameControl>()
		                                            : nullptr;
	if (IsValid(StartGameControl) && StartGameControl->GetIsWaitingForPlayerToStart())
	{
		StartGameControl->PlayerStartedGame();
	}
	if (IsValid(Controller) && Controller->GetIsGameOnPause())
	{
		Controller->PauseGame(ERTSPauseGameOptions::ForceUnpause);
		if (Controller->GetIsGameOnPause())
		{
			Controller->PauseAndLockGame(false);
		}
	}
}

void UHealthBarCursorPickTestSubsystem::TickWaitingForStart()
{
	using namespace HealthBarCursorPickTestPrivate;
	if (not IsValid(FRTS_Statics::GetRTSController(GetWorld())))
	{
		return;
	}
	StartGameAndUnpause();
	if (M_PhaseStartSeconds < 0.f)
	{
		M_PhaseStartSeconds = GetNow();
		return;
	}
	if (GetNow() - M_PhaseStartSeconds < StartDelaySeconds)
	{
		return;
	}
	FVector Centre;
	FVector ViewRight;
	if (not GetViewCentreOnGround(Centre, ViewRight))
	{
		Check(false, TEXT("view_centre_on_ground"));
		Finish();
		return;
	}
	M_OwnTank = SpawnTank(Centre - ViewRight * TankSideOffsetCm, PlayerIndex);
	M_EnemyTank = SpawnTank(Centre + ViewRight * TankSideOffsetCm, EnemyIndex);
	RequestSquad(Centre + SquadOffsetFromCentre);
	Check(M_OwnTank.IsValid() && M_EnemyTank.IsValid(), TEXT("tanks_spawned"),
	      FString::Printf(TEXT("centre %s"), *Centre.ToCompactString()));
	M_Phase = EHealthBarCursorPickTestPhase::WaitingForBars;
	M_PhaseStartSeconds = GetNow();
}

void UHealthBarCursorPickTestSubsystem::TickWaitingForBars()
{
	using namespace HealthBarCursorPickTestPrivate;
	const float Elapsed = GetNow() - M_PhaseStartSeconds;
	const UHealthComponent* OwnBar = GetBarHealthComponent(M_OwnTank.Get());
	const UHealthComponent* EnemyBar = GetBarHealthComponent(M_EnemyTank.Get());
	const UHealthComponent* SquadBar = GetBarHealthComponent(M_OwnSquad.Get());
	const bool bAllPainted = GetIsBarPainted(OwnBar) && GetIsBarPainted(EnemyBar) && GetIsBarPainted(SquadBar);
	if (not bAllPainted && Elapsed < BarsTimeoutSeconds)
	{
		return;
	}
	if (bAllPainted && Elapsed < SettleSeconds)
	{
		return;
	}
	Check(bAllPainted, TEXT("all_bars_painted"),
	      FString::Printf(TEXT("own=%d enemy=%d squad=%d after %.1f s"), GetIsBarPainted(OwnBar),
	                      GetIsBarPainted(EnemyBar), GetIsBarPainted(SquadBar), Elapsed));
	CheckBarPicksUnit(OwnBar, TEXT("own_tank"), M_OwnTank.Get(), nullptr);
	CheckBarPicksUnit(EnemyBar, TEXT("enemy_tank"), M_EnemyTank.Get(), nullptr);
	CheckBarPicksUnit(SquadBar, TEXT("own_squad"), nullptr, M_OwnSquad.Get());
	CheckSquadBarAboveSoldier(SquadBar);
	CheckSpotAwayFromBarsPicksNothing();
	Finish();
}

bool UHealthBarCursorPickTestSubsystem::GetViewCentreOnGround(FVector& OutLocation, FVector& OutViewRight) const
{
	using namespace HealthBarCursorPickTestPrivate;
	ACPPController* Controller = FRTS_Statics::GetRTSController(GetWorld());
	UWorld* World = GetWorld();
	if (not IsValid(Controller) || not IsValid(World))
	{
		return false;
	}
	int32 SizeX = 0;
	int32 SizeY = 0;
	Controller->GetViewportSize(SizeX, SizeY);
	FVector Origin;
	FVector Direction;
	if (SizeX <= 0 || not Controller->DeprojectScreenPositionToWorld(SizeX * 0.5f, SizeY * 0.5f, Origin, Direction))
	{
		return false;
	}
	FHitResult Hit;
	if (not World->LineTraceSingleByChannel(Hit, Origin, Origin + Direction * GroundTraceHalfLengthCm, ECC_Visibility))
	{
		return false;
	}
	OutLocation = Hit.Location;
	OutViewRight = FVector::CrossProduct(FVector::UpVector, Direction.GetSafeNormal2D());
	OutViewRight.Normalize();
	return true;
}

AActor* UHealthBarCursorPickTestSubsystem::SpawnTank(const FVector& Location, const uint8 Player) const
{
	using namespace HealthBarCursorPickTestPrivate;
	UWorld* World = GetWorld();
	UClass* TankClass = LoadClass<AActor>(nullptr, TankPath);
	if (not IsValid(World) || not IsValid(TankClass))
	{
		return nullptr;
	}
	AActor* Tank = FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
		*World, TankClass, FTransform(Location), Player,
		ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
	if (UHealthComponent* Health = GetBarHealthComponent(Tank))
	{
		// Damaged and forced visible, so the bar shows whatever the bar visibility setting is.
		Health->SetCurrentHealth(Health->GetMaxHealth() * DamagedHealthFraction);
		Health->SetHealthBarForcedVisible(true);
	}
	return Tank;
}

void UHealthBarCursorPickTestSubsystem::RequestSquad(const FVector& Location)
{
	using namespace HealthBarCursorPickTestPrivate;
	ARTSAsyncSpawner* Spawner = FRTS_Statics::GetAsyncSpawner(this);
	if (not IsValid(Spawner))
	{
		Check(false, TEXT("async_spawner_found"));
		return;
	}
	TWeakObjectPtr<UHealthBarCursorPickTestSubsystem> WeakThis(this);
	const bool bRequested = Spawner->AsyncSpawnOptionAtLocation(
		FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_Ger_Scavengers)), Location,
		this, 0,
		[WeakThis](const FTrainingOption&, AActor* SpawnedActor, const int32)
		{
			if (not WeakThis.IsValid())
			{
				return;
			}
			WeakThis->M_OwnSquad = Cast<ASquadController>(SpawnedActor);
			if (UHealthComponent* Health = GetBarHealthComponent(SpawnedActor))
			{
				Health->SetHealthBarForcedVisible(true);
			}
		},
		FRotator::ZeroRotator, PlayerIndex);
	Check(bRequested, TEXT("spawner_accepted_squad"));
}

UHealthComponent* UHealthBarCursorPickTestSubsystem::GetBarHealthComponent(const AActor* Unit)
{
	if (not IsValid(Unit))
	{
		return nullptr;
	}
	// A squad's bar belongs to its squad controller's health component, not to the soldiers.
	if (USquadHealthComponent* SquadHealth = Unit->FindComponentByClass<USquadHealthComponent>())
	{
		return SquadHealth;
	}
	return Unit->FindComponentByClass<UHealthComponent>();
}

bool UHealthBarCursorPickTestSubsystem::GetIsBarPainted(const UHealthComponent* HealthComponent)
{
	const UW_HealthBar* Bar = IsValid(HealthComponent) ? HealthComponent->GetHealthBarWidget() : nullptr;
	return IsValid(Bar) && Bar->IsVisible() && Bar->GetCachedGeometry().GetLocalSize().GetMin() > 1.f;
}

void UHealthBarCursorPickTestSubsystem::CheckBarPicksUnit(const UHealthComponent* HealthComponent,
                                                          const FString& Label, const AActor* ExpectedUnit,
                                                          const ASquadController* ExpectedSquad)
{
	const UW_HealthBar* Bar = IsValid(HealthComponent) ? HealthComponent->GetHealthBarWidget() : nullptr;
	if (not GetIsBarPainted(HealthComponent))
	{
		Check(false, Label + TEXT("_bar_picks_unit"), TEXT("bar not painted"));
		return;
	}
	const FGeometry& Geometry = Bar->GetCachedGeometry();
	const FVector2D BarCentre = Geometry.GetAbsolutePositionAtCoordinates(FVector2D(0.5f, 0.5f));
	AActor* Picked = FHealthBarCursorPick::GetUnitOfHealthBarAtPosition(BarCentre);
	FString Details = FString::Printf(TEXT("bar centre %s size %s picked %s"), *BarCentre.ToString(),
	                                  *Geometry.GetAbsoluteSize().ToString(),
	                                  IsValid(Picked) ? *Picked->GetName() : TEXT("none"));
	if (not IsValid(Picked))
	{
		Details += TEXT(" | slate path:") + HealthBarCursorPickTestPrivate::DescribeSlateAt(BarCentre) + TEXT(" | bar parents:")
			+ HealthBarCursorPickTestPrivate::DescribeWidgetParents(Bar->GetCachedWidget());
	}
	if (IsValid(ExpectedSquad))
	{
		const ASquadUnit* Soldier = Cast<ASquadUnit>(Picked);
		ASquadController* Squad = const_cast<ASquadController*>(ExpectedSquad);
		Check(IsValid(Soldier) && Squad->GetSquadUnitsChecked().Contains(Soldier), Label + TEXT("_bar_picks_soldier"),
		      Details);
		return;
	}
	Check(IsValid(ExpectedUnit) && Picked == ExpectedUnit, Label + TEXT("_bar_picks_unit"), Details);
}

void UHealthBarCursorPickTestSubsystem::CheckSquadBarAboveSoldier(const UHealthComponent* SquadBar)
{
	// The squad bar stands above one soldier (ASquadController::UpdateHealthBarAnchor), not over the squad centre.
	constexpr float MaxHorizontalOffsetCm = 5.f;
	const UWidgetComponent* BarComponent = IsValid(SquadBar) ? SquadBar->GetHealthBarWidgetComp() : nullptr;
	ASquadController* Squad = M_OwnSquad.Get();
	if (not IsValid(BarComponent) || not IsValid(Squad))
	{
		Check(false, TEXT("squad_bar_above_soldier"), TEXT("no squad bar component or squad"));
		return;
	}
	const FVector BarLocation = BarComponent->GetComponentLocation();
	float ClosestOffset = TNumericLimits<float>::Max();
	for (const ASquadUnit* Soldier : Squad->GetSquadUnitsChecked())
	{
		ClosestOffset = FMath::Min(ClosestOffset, FVector::Dist2D(Soldier->GetActorLocation(), BarLocation));
	}
	const float CentreOffset = FVector::Dist2D(Squad->GetActorLocation(), BarLocation);
	Check(ClosestOffset <= MaxHorizontalOffsetCm, TEXT("squad_bar_above_soldier"),
	      FString::Printf(TEXT("closest soldier %.1f cm, squad centre %.1f cm"), ClosestOffset, CentreOffset));
}

void UHealthBarCursorPickTestSubsystem::CheckSpotAwayFromBarsPicksNothing()
{
	using namespace HealthBarCursorPickTestPrivate;
	const TSharedPtr<SWindow> Window = IsValid(GEngine) && IsValid(GEngine->GameViewport)
		                                   ? GEngine->GameViewport->GetWindow()
		                                   : nullptr;
	if (not Window.IsValid())
	{
		Check(false, TEXT("empty_spot_picks_nothing"), TEXT("no game window"));
		return;
	}
	const FVector2D Spot = Window->GetPositionInScreen() + EmptySpotOffsetFromWindowCorner;
	AActor* Picked = FHealthBarCursorPick::GetUnitOfHealthBarAtPosition(Spot);
	Check(not IsValid(Picked), TEXT("empty_spot_picks_nothing"),
	      FString::Printf(TEXT("spot %s picked %s"), *Spot.ToString(), IsValid(Picked) ? *Picked->GetName() : TEXT("none")));
}

#else

bool UHealthBarCursorPickTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return false;
}

void UHealthBarCursorPickTestSubsystem::Tick(const float DeltaTime)
{
}

TStatId UHealthBarCursorPickTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UHealthBarCursorPickTestSubsystem, STATGROUP_Tickables);
}

#endif
