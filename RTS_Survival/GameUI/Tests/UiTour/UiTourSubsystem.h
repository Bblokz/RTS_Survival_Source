// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "UiTourSubsystem.generated.h"

class SWindow;
namespace RTSUiTourPrivate
{
	struct FUiTourFrame;
}

/** @brief Run the packaged UI smoke test across level travel with -RTSUiTour=<absolute directory>. */
UCLASS()
class UUiTourSubsystem final : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

private:
	struct FProgress
	{
		int32 Index = 0;
		double Started = 0;
		double VisibleSince = 0;
		bool bIssued = false;
	};

	FTSTicker::FDelegateHandle M_Ticker;
	FString M_Output;
	FProgress M_Step;
	int32 M_Shots = 0;
	int32 M_Missing = 0;
	int32 M_Skipped = 0;
	int32 M_Failures = 0;
	bool bM_TemporaryName = false;

	bool Poll(float DeltaSeconds);
	/**
	 * @brief Keep the audit and synchronous readback on the same settled screen.
	 * @param Window Game window including Slate overlays.
	 * @param Frame Visible UMG elements for this poll.
	 * @return Whether to keep the core ticker running.
	 */
	bool Capture(const TSharedRef<SWindow>& Window, const RTSUiTourPrivate::FUiTourFrame& Frame);
	void Advance();
	void Fail(const TCHAR* Reason);
};
