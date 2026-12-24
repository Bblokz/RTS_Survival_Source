// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "UiInteractionCheck.h"

class SWidget;

/** One console command set that is measured alternately with the others, e.g. an optimisation switched on and off. */
struct FUiPerfVariant
{
	FString Name;
	TArray<FString> Commands;
};

/** Frame times collected for one variant on one HUD state, in milliseconds. */
struct FUiPerfSamples
{
	TArray<float> SlateMs;
	TArray<float> GameThreadMs;
	TArray<float> RenderThreadMs;
	TArray<float> GpuMs;
};

enum class EUiPerfPhase : uint8
{
	Shots,
	Hover,
	Measuring,
	Done
};

/**
 * @brief Measures what the UI costs while the UI snapshot tool holds a HUD state (-UISnapshot -UiPerf).
 * Variants are measured alternately inside one run, so other programs on the PC disturb all of them the same way.
 * -UiPerfVariants="name:command&command|name:command", -UiPerfFrames=, -UiPerfWarmup=, -UiPerfRepeats=.
 * Before the timing, -UiPerfShots=N takes N screenshots per variant, -UiPerfShotFrames= apart: shots of one variant show
 * what is animated, shots of different variants must look the same. -UiPerfHoverSweep (needs shots) then hovers every
 * HUD button and compares what is under the cursor over the whole screen, see FUiInteractionCheck.
 * Logs UIPERF lines, writes Saved/UiPerf/<-UiPerfName=>/<state>_tree.csv (every live Slate widget) and profile.csv
 * (CSV profiler; column UiPerf/Step = (state + 1) * 100 + variant). See Source/Docs/Performance/UiOptimization.md.
 */
class FUiPerfRecorder
{
public:
	FUiPerfRecorder();
	~FUiPerfRecorder();

	static bool GetIsRequested();

	/** Call before the first HUD state is set up, so everything the HUD shows was built in the first variant. */
	void ApplyFirstVariant(UWorld* World) const;

	void BeginState(const FString& StateName, int32 StateIndex, UWorld* World);

	/** @return Whether the state still needs frames. Call once per frame. */
	bool TickState(UWorld* World);

	void Finish();

private:
	TArray<FUiPerfVariant> M_Variants;
	TArray<FUiPerfSamples> M_Samples;
	FString M_StateName;
	FString M_OutputDirectory;
	int32 M_StateIndex = 0;
	int32 M_StepIndex = 0;
	int32 M_FramesInStep = 0;
	int32 M_MeasureFrames = 200;
	int32 M_WarmupFrames = 30;
	int32 M_Repeats = 4;
	int32 M_ShotsPerVariant = 0;
	int32 M_FramesBetweenShots = 40;
	int32 M_ShotIndex = 0;
	EUiPerfPhase M_Phase = EUiPerfPhase::Measuring;
	FUiInteractionCheck M_InteractionCheck;
	bool bM_HoverSweep = false;
	bool bM_MustBeginHover = false;
	uint64 M_SlateStartCycles = 0;
	double M_LastSlateMs = 0.0;
	bool bM_IsCapturingCsv = false;
	FDelegateHandle M_PreTickHandle;
	FDelegateHandle M_PostTickHandle;

	int32 GetVariantIndex() const { return M_StepIndex % M_Variants.Num(); }
	void ParseVariants();
	void ApplyVariant(UWorld* World) const;
	void SampleFrame();
	void TickShots();
	void AdvanceStep();
	void BeginStep(UWorld* World);
	int32 GetStepId(int32 VariantIndex) const;
	void LogState() const;
	void WriteWidgetTree() const;
	static void AppendWidget(SWidget& Widget, int32 Depth, bool bParentShown, bool bParentLaidOut,
	                         const FString& Owner, FString& OutCsv, int32& OutLaidOut, int32& OutPainted);
};
