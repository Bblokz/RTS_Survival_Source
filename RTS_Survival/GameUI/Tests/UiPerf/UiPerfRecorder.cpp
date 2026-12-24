// Copyright (C) Bas Blokzijl - All rights reserved.

#include "UiPerfRecorder.h"

#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Layout/Children.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "ProfilingDebugging/CsvProfiler.h"
#include "RenderTimer.h"
#include "RHI.h"
#include "RTS_Survival/GameUI/MainGameUI.h"
#include "Slate/SObjectWidget.h"
#include "UnrealClient.h"
#include "UObject/UObjectIterator.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/SWindow.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSUiPerf, Log, All);
CSV_DEFINE_CATEGORY(UiPerf, true);

namespace UiPerfRecorderPrivate
{
	constexpr int32 StepIdPerState = 100;
	const FName CanvasType(TEXT("SConstraintCanvas"));
	const FName WorldScreenLayerType(TEXT("SWorldWidgetScreenLayer"));

	float Median(TArray<float> Values)
	{
		if (Values.Num() == 0)
		{
			return 0.f;
		}
		Values.Sort();
		return Values[Values.Num() / 2];
	}

	// The panel's real children, also while an invalidation panel hides them from its parent.
	FChildren* GetRealChildren(SWidget& Widget)
	{
#if WITH_SLATE_DEBUGGING
		return Widget.Debug_GetChildrenForReflector();
#else
		return Widget.GetChildren();
#endif
	}

	void FindByType(SWidget& Widget, const FName Type, TArray<TSharedRef<SWidget>>& OutWidgets)
	{
		if (Widget.GetType() == Type)
		{
			OutWidgets.Add(Widget.AsShared());
			return;
		}
		FChildren* const Children = GetRealChildren(Widget);
		for (int32 Index = 0; Children && Index < Children->Num(); ++Index)
		{
			FindByType(Children->GetChildAt(Index).Get(), Type, OutWidgets);
		}
	}

	void CollapseHiddenBelow(SWidget& Widget, const bool bEverywhere, TArray<TWeakPtr<SWidget>>& OutCollapsed)
	{
		FChildren* const Children = GetRealChildren(Widget);
		const bool bIsCanvas = Widget.GetType() == CanvasType;
		for (int32 Index = 0; Children && Index < Children->Num(); ++Index)
		{
			const TSharedRef<SWidget> Child = Children->GetChildAt(Index);
			if (Child == SNullWidget::NullWidget)
			{
				continue;
			}
			if (Child->GetVisibility() == EVisibility::Hidden && (bEverywhere || bIsCanvas))
			{
				Child->SetVisibility(EVisibility::Collapsed);
				OutCollapsed.Add(Child);
				continue;
			}
			CollapseHiddenBelow(Child.Get(), bEverywhere, OutCollapsed);
		}
	}

#if !UE_BUILD_SHIPPING
	// Baseline switches: what the frame costs without the main HUD, and without the widgets over units in the world.
	void HideHud(const TArray<FString>& Args, UWorld* World)
	{
		static TMap<TWeakObjectPtr<UMainGameUI>, ESlateVisibility> Hidden;
		const bool bHide = Args.Num() > 0 && Args[0] == TEXT("1");
		for (TObjectIterator<UMainGameUI> It; It; ++It)
		{
			if (It->GetWorld() != World || It->IsTemplate())
			{
				continue;
			}
			if (bHide && not Hidden.Contains(*It))
			{
				Hidden.Add(*It, It->GetVisibility());
				It->SetVisibility(ESlateVisibility::Collapsed);
			}
			else if (const ESlateVisibility* const Previous = bHide ? nullptr : Hidden.Find(*It))
			{
				It->SetVisibility(*Previous);
				Hidden.Remove(*It);
			}
		}
	}

	void HideWorldWidgets(const TArray<FString>& Args, UWorld* World)
	{
		static TArray<TPair<TWeakPtr<SWidget>, EVisibility>> Hidden;
		for (const TPair<TWeakPtr<SWidget>, EVisibility>& Entry : Hidden)
		{
			if (const TSharedPtr<SWidget> Widget = Entry.Key.Pin())
			{
				Widget->SetVisibility(Entry.Value);
			}
		}
		Hidden.Reset();
		UGameViewportClient* const Viewport = IsValid(World) ? World->GetGameViewport() : nullptr;
		if (Args.Num() == 0 || Args[0] != TEXT("1") || not Viewport || not Viewport->GetWindow().IsValid())
		{
			return;
		}
		TArray<TSharedRef<SWidget>> Layers;
		FindByType(*Viewport->GetWindow(), WorldScreenLayerType, Layers);
		for (const TSharedRef<SWidget>& Layer : Layers)
		{
			Hidden.Emplace(Layer, Layer->GetVisibility());
			Layer->SetVisibility(EVisibility::Collapsed);
		}
	}

	void CollapseHidden(const TArray<FString>& Args, UWorld* World)
	{
		static TArray<TWeakPtr<SWidget>> Collapsed;
		for (const TWeakPtr<SWidget>& Entry : Collapsed)
		{
			const TSharedPtr<SWidget> Widget = Entry.Pin();
			if (Widget.IsValid() && Widget->GetVisibility() == EVisibility::Collapsed)
			{
				Widget->SetVisibility(EVisibility::Hidden);
			}
		}
		Collapsed.Reset();
		const int32 Mode = Args.Num() > 0 ? FCString::Atoi(*Args[0]) : 0;
		UGameViewportClient* const Viewport = IsValid(World) ? World->GetGameViewport() : nullptr;
		if (Mode == 0 || not Viewport || not Viewport->GetWindow().IsValid())
		{
			return;
		}
		CollapseHiddenBelow(*Viewport->GetWindow(), Mode == 2, Collapsed);
	}

	FAutoConsoleCommandWithWorldAndArgs CollapseHiddenCommand(
		TEXT("RTS.UiPerf.CollapseHidden"),
		TEXT("1 collapses hidden widgets in canvas slots, 2 every hidden widget, 0 restores them (UI cost measurements)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CollapseHidden));
	FAutoConsoleCommandWithWorldAndArgs HideHudCommand(
		TEXT("RTS.UiPerf.HideHud"), TEXT("1 collapses the main game UI, 0 restores it (UI cost measurements)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&HideHud));
	FAutoConsoleCommandWithWorldAndArgs HideWorldWidgetsCommand(
		TEXT("RTS.UiPerf.HideWorldWidgets"),
		TEXT("1 collapses the screen-space widgets over units (health bars), 0 restores them (UI cost measurements)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&HideWorldWidgets));
#endif
}

FUiPerfRecorder::FUiPerfRecorder()
{
	FString RunName = TEXT("run");
	FParse::Value(FCommandLine::Get(), TEXT("-UiPerfName="), RunName);
	FParse::Value(FCommandLine::Get(), TEXT("-UiPerfFrames="), M_MeasureFrames);
	FParse::Value(FCommandLine::Get(), TEXT("-UiPerfWarmup="), M_WarmupFrames);
	FParse::Value(FCommandLine::Get(), TEXT("-UiPerfRepeats="), M_Repeats);
	FParse::Value(FCommandLine::Get(), TEXT("-UiPerfShots="), M_ShotsPerVariant);
	FParse::Value(FCommandLine::Get(), TEXT("-UiPerfShotFrames="), M_FramesBetweenShots);
	bM_HoverSweep = FParse::Param(FCommandLine::Get(), TEXT("UiPerfHoverSweep"));
	M_OutputDirectory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("UiPerf") / RunName);
	ParseVariants();
	M_PreTickHandle = FSlateApplication::Get().OnPreTick().AddLambda([this](float)
	{
		M_SlateStartCycles = FPlatformTime::Cycles64();
	});
	M_PostTickHandle = FSlateApplication::Get().OnPostTick().AddLambda([this](float)
	{
		M_LastSlateMs = FPlatformTime::ToMilliseconds64(FPlatformTime::Cycles64() - M_SlateStartCycles);
	});
}

FUiPerfRecorder::~FUiPerfRecorder()
{
	if (FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().OnPreTick().Remove(M_PreTickHandle);
		FSlateApplication::Get().OnPostTick().Remove(M_PostTickHandle);
	}
}

bool FUiPerfRecorder::GetIsRequested()
{
	return FParse::Param(FCommandLine::Get(), TEXT("UiPerf"));
}

void FUiPerfRecorder::ParseVariants()
{
	FString VariantText;
	FParse::Value(FCommandLine::Get(), TEXT("-UiPerfVariants="), VariantText, false);
	TArray<FString> Entries;
	VariantText.ParseIntoArray(Entries, TEXT("|"));
	for (const FString& Entry : Entries)
	{
		FUiPerfVariant& Variant = M_Variants.AddDefaulted_GetRef();
		FString Commands;
		if (not Entry.Split(TEXT(":"), &Variant.Name, &Commands))
		{
			Variant.Name = Entry;
		}
		Commands.ParseIntoArray(Variant.Commands, TEXT("&"));
	}
	if (M_Variants.Num() == 0)
	{
		M_Variants.AddDefaulted_GetRef().Name = TEXT("current");
	}
}

void FUiPerfRecorder::BeginState(const FString& StateName, const int32 StateIndex, UWorld* const World)
{
#if CSV_PROFILER
	if (not bM_IsCapturingCsv)
	{
		bM_IsCapturingCsv = true;
		FCsvProfiler::Get()->BeginCapture(-1, M_OutputDirectory, TEXT("profile.csv"));
	}
#endif
	M_StateName = StateName;
	M_StateIndex = StateIndex;
	M_StepIndex = 0;
	M_FramesInStep = 0;
	// Screenshots come first: the first variant then still shows what it made of the change to this HUD state itself.
	M_Phase = M_ShotsPerVariant > 0 ? EUiPerfPhase::Shots : EUiPerfPhase::Measuring;
	M_ShotIndex = 0;
	M_Samples.Reset();
	M_Samples.SetNum(M_Variants.Num());
	// Every state starts in the first variant already. Setting it again would redraw the whole HUD and hide a widget that
	// was not redrawn when the state changed.
	WriteWidgetTree();
}

void FUiPerfRecorder::ApplyFirstVariant(UWorld* const World) const
{
	ensure(M_StepIndex == 0);
	ApplyVariant(World);
}

void FUiPerfRecorder::ApplyVariant(UWorld* const World) const
{
	for (const FString& Command : M_Variants[GetVariantIndex()].Commands)
	{
		GEngine->Exec(World, *Command);
	}
}

bool FUiPerfRecorder::TickState(UWorld* const World)
{
	++M_FramesInStep;
	const bool bIsMeasuring = M_Phase == EUiPerfPhase::Measuring && M_FramesInStep > M_WarmupFrames;
	// Steps start at one state's worth of ids, so frames before the first state (0) are not mistaken for a step.
	CSV_CUSTOM_STAT(UiPerf, Step, bIsMeasuring ? GetStepId(GetVariantIndex()) : -1, ECsvCustomStatOp::Set);
	switch (M_Phase)
	{
	case EUiPerfPhase::Shots:
		TickShots();
		break;
	case EUiPerfPhase::Hover:
		if (not M_InteractionCheck.TickVariant())
		{
			AdvanceStep();
		}
		break;
	case EUiPerfPhase::Measuring:
		if (bIsMeasuring)
		{
			SampleFrame();
		}
		if (M_FramesInStep >= M_WarmupFrames + M_MeasureFrames)
		{
			AdvanceStep();
		}
		break;
	default:
		break;
	}
	if (M_FramesInStep == 0)
	{
		BeginStep(World);
	}
	return M_Phase != EUiPerfPhase::Done;
}

void FUiPerfRecorder::AdvanceStep()
{
	M_FramesInStep = 0;
	M_ShotIndex = 0;
	++M_StepIndex;
	const int32 Repeats = M_Phase == EUiPerfPhase::Measuring ? M_Repeats : 1;
	if (M_StepIndex < Repeats * M_Variants.Num())
	{
		return;
	}
	// Back to the first variant: the next phase, or the next HUD state, starts in it.
	M_StepIndex = 0;
	if (M_Phase == EUiPerfPhase::Shots && bM_HoverSweep)
	{
		M_Phase = EUiPerfPhase::Hover;
		bM_MustBeginHover = true;
		return;
	}
	if (M_Phase != EUiPerfPhase::Measuring && M_MeasureFrames > 0)
	{
		M_Phase = EUiPerfPhase::Measuring;
		return;
	}
	if (M_MeasureFrames > 0)
	{
		LogState();
	}
	M_Phase = EUiPerfPhase::Done;
}

void FUiPerfRecorder::BeginStep(UWorld* const World)
{
	ApplyVariant(World);
	if (M_Phase != EUiPerfPhase::Hover)
	{
		return;
	}
	if (bM_MustBeginHover)
	{
		bM_MustBeginHover = false;
		M_InteractionCheck.BeginState(M_StateName, M_OutputDirectory, World);
	}
	M_InteractionCheck.BeginVariant(M_Variants[GetVariantIndex()].Name);
}

void FUiPerfRecorder::TickShots()
{
	const int32 FramesInShot = M_FramesInStep - M_WarmupFrames - M_ShotIndex * M_FramesBetweenShots;
	if (FramesInShot == M_FramesBetweenShots / 2)
	{
		FScreenshotRequest::RequestScreenshot(
			M_OutputDirectory / FString::Printf(TEXT("%s_%s_%d.png"), *M_StateName, *M_Variants[GetVariantIndex()].Name,
			                                    M_ShotIndex), true, false);
#if WITH_SLATE_DEBUGGING
		// Lists in the log which widgets the invalidation panel still redraws in a normal frame.
		GEngine->Exec(nullptr, TEXT("Slate.InvalidationRoot.DumpUpdateListOnce 1"));
#endif
	}
	if (FramesInShot < M_FramesBetweenShots)
	{
		return;
	}
	++M_ShotIndex;
	if (M_ShotIndex >= M_ShotsPerVariant)
	{
		AdvanceStep();
	}
}

int32 FUiPerfRecorder::GetStepId(const int32 VariantIndex) const
{
	return (M_StateIndex + 1) * UiPerfRecorderPrivate::StepIdPerState + VariantIndex;
}

void FUiPerfRecorder::SampleFrame()
{
	FUiPerfSamples& Samples = M_Samples[GetVariantIndex()];
	Samples.SlateMs.Add(static_cast<float>(M_LastSlateMs));
	Samples.GameThreadMs.Add(static_cast<float>(FPlatformTime::ToMilliseconds(GGameThreadTime)));
	Samples.RenderThreadMs.Add(static_cast<float>(FPlatformTime::ToMilliseconds(GRenderThreadTime)));
	Samples.GpuMs.Add(static_cast<float>(FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles(0))));
}

void FUiPerfRecorder::LogState() const
{
	using UiPerfRecorderPrivate::Median;
	for (int32 VariantIndex = 0; VariantIndex < M_Variants.Num(); ++VariantIndex)
	{
		const FUiPerfSamples& Samples = M_Samples[VariantIndex];
		UE_LOG(LogRTSUiPerf, Display,
		       TEXT("UIPERF state=%s step=%d variant=%s slate=%.4f game=%.3f render=%.3f gpu=%.3f frames=%d"),
		       *M_StateName, GetStepId(VariantIndex), *M_Variants[VariantIndex].Name,
		       Median(Samples.SlateMs), Median(Samples.GameThreadMs), Median(Samples.RenderThreadMs),
		       Median(Samples.GpuMs), Samples.SlateMs.Num());
	}
}

void FUiPerfRecorder::WriteWidgetTree() const
{
	FString Csv = TEXT("Depth,Type,Name,Owner,Visibility,LaidOut,Painted,Ticks,Volatile,Width,Height\n");
	int32 LaidOut = 0;
	int32 Painted = 0;
	for (const TSharedRef<SWindow>& Window : FSlateApplication::Get().GetTopLevelWindows())
	{
		AppendWidget(Window.Get(), 0, true, true, TEXT("Window"), Csv, LaidOut, Painted);
	}
	FFileHelper::SaveStringToFile(Csv, *(M_OutputDirectory / M_StateName + TEXT("_tree.csv")));
	UE_LOG(LogRTSUiPerf, Display, TEXT("UIPERF tree state=%s laid_out=%d painted=%d"), *M_StateName, LaidOut, Painted);
}

void FUiPerfRecorder::AppendWidget(SWidget& Widget, const int32 Depth, const bool bParentShown,
                                   const bool bParentLaidOut, const FString& Owner, FString& OutCsv,
                                   int32& OutLaidOut, int32& OutPainted)
{
	const EVisibility Visibility = Widget.GetVisibility();
	// Hidden widgets still go through layout every frame; only collapsed ones are skipped.
	const bool bIsLaidOut = bParentLaidOut && Visibility != EVisibility::Collapsed;
	const bool bIsShown = bParentShown && Visibility.IsVisible();
	OutLaidOut += bIsLaidOut ? 1 : 0;
	OutPainted += bIsShown ? 1 : 0;
	FString Name = Widget.GetTag().ToString();
	FString ChildOwner = Owner;
	if (Widget.GetType() == TEXT("SObjectWidget"))
	{
		const UUserWidget* const UserWidget = static_cast<SObjectWidget&>(Widget).GetWidgetObject();
		if (IsValid(UserWidget))
		{
			Name = UserWidget->GetName();
			ChildOwner = Owner + TEXT("/") + UserWidget->GetName();
		}
	}
	const FVector2D Size(Widget.GetTickSpaceGeometry().GetAbsoluteSize());
	OutCsv += FString::Printf(TEXT("%d,%s,%s,%s,%s,%d,%d,%d,%d,%.0f,%.0f\n"), Depth, *Widget.GetTypeAsString(), *Name,
	                          *Owner, *Visibility.ToString(), bIsLaidOut ? 1 : 0, bIsShown ? 1 : 0,
	                          Widget.GetCanTick() ? 1 : 0, Widget.IsVolatile() ? 1 : 0, Size.X, Size.Y);
	FChildren* const Children = UiPerfRecorderPrivate::GetRealChildren(Widget);
	for (int32 Index = 0; Children && Index < Children->Num(); ++Index)
	{
		AppendWidget(Children->GetChildAt(Index).Get(), Depth + 1, bIsShown, bIsLaidOut, ChildOwner, OutCsv, OutLaidOut,
		             OutPainted);
	}
}

void FUiPerfRecorder::Finish()
{
#if CSV_PROFILER
	if (bM_IsCapturingCsv)
	{
		bM_IsCapturingCsv = false;
		FCsvProfiler::Get()->EndCapture();
	}
#endif
}
