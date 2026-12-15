// Copyright Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "GrappleTestSubsystem.generated.h"

class ACPPController;
class ASquadController;
class UGrappleComponent;

/** @brief Exercises the grapple command card, preview, traversal and wall restriction in a packaged test world. */
UCLASS()
class RTS_SURVIVAL_API UGrappleTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()
public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual bool IsTickableWhenPaused() const override { return true; }
	virtual TStatId GetStatId() const override;
	virtual void Tick(float DeltaTime) override;

private:
	enum class EStep : uint8 { Setup, Spawn, Ready, Approach, Perched, Descend, Cancel, Done };
	EStep M_Step = EStep::Setup;
	double M_Started = 0.;
	double M_Deadline = 0.;
	float M_StepTime = 0.f;
	int32 M_Index = 0;
	int32 M_Failures = 0;
	bool bM_SawReel = false;
	FVector M_Ground = FVector::ZeroVector;
	FVector M_Top = FVector::ZeroVector;
	FVector M_Landed = FVector::ZeroVector;
	TWeakObjectPtr<ACPPController> M_Player;
	TWeakObjectPtr<ASquadController> M_Squad;
	void Next(EStep Step);
	void Check(bool bSuccess, const TCHAR* Label);
	void Setup();
	void Spawn();
	void Exercise(ASquadController& Squad, UGrappleComponent& Grapple);
	void CheckReel(ASquadController& Squad);
	void TestPreview(ASquadController& Squad);
	void CheckRestored(ASquadController& Squad);
	void Finish();
	TWeakObjectPtr<class ASceneCapture2D> M_DemoCamera;
	int32 M_DemoFrame = 0;
	void CaptureDemo(ASquadController& Squad, UGrappleComponent& Grapple);
};
