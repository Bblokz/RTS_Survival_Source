// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/World.h"
#include "ForgeMeltGround.h"
#include "ForgeMeltNetwork.h"
#include "GameFramework/Actor.h"

#include "ForgeMeltDrawTool.generated.h"

class AForgeMeltActor;
class FForgeMeltDrawInput;
struct FKey;
class STextBlock;
class SWidget;

/** The console commands tag what they put in the world, so that RTS.ForgeMelt.Clear finds it. */
namespace ForgeMeltConsole
{
	const FName ActorTag(TEXT("ForgeMeltConsole"));

	/** @return For actors that are never saved with the map. */
	FActorSpawnParameters MakeSpawnParameters();
	/** @return A new, empty melt actor with the meshes of the kit and with its blocking. */
	AForgeMeltActor* SpawnMeltActor(UWorld& World);
}

enum class EForgeMeltDrawState : uint8
{
	// The foundry's tap hangs at the mouse.
	PlacingTap,
	Idle,
	Drawing
};

/**
 * @brief Lets a player draw melt channels with the mouse, to try the system before the faction exists. Spawned by the console
 * command RTS.ForgeMelt.Draw; it works on the melt actor that is in the world, or on a new one.
 * While it lives it takes the few keys it uses before the game sees them; everything else goes on as usual.
 */
UCLASS(NotBlueprintable, NotPlaceable)
class AForgeMeltDrawTool : public AActor
{
	GENERATED_BODY()

public:
	AForgeMeltDrawTool();

	virtual void Tick(float DeltaSeconds) override;

	// ---- From the input; each gives whether the tool uses it.

	bool OnKey(const FKey& Key);
	bool OnClick(const FKey& Button, bool bIsDouble);
	bool OnWheel(float Delta);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	TWeakObjectPtr<AForgeMeltActor> M_MeltActor;
	TUniquePtr<FForgeMeltGround> M_Ground;
	TSharedPtr<FForgeMeltDrawInput> M_Input;
	TSharedPtr<SWidget> M_Overlay;
	TSharedPtr<STextBlock> M_Text;

	EForgeMeltDrawState M_State = EForgeMeltDrawState::PlacingTap;
	EForgeMeltNodeKind M_EndKind = EForgeMeltNodeKind::OpenEnd;
	double M_TapYaw = 0.0;

	bool bM_HasMouse = false;
	FVector M_Mouse = FVector::ZeroVector;

	// The corners that were clicked; the line goes on to the mouse.
	TArray<FVector2D> M_Corners;
	FForgeMeltPlan M_Plan;
	bool bM_HasPlan = false;
	bool bM_IsPumpBlocked = false;
	// Where the mouse was for the preview that is shown.
	FVector M_ShownMouse = FVector::ZeroVector;
	bool bM_IsPreviewOld = true;
	double M_NextPreviewSeconds = 0.0;

	// The actor is destroyed in its tick, not while the input is handled.
	bool bM_IsLeaving = false;

	bool GetIsValidMeltActor() const;
	bool GetIsValidGround() const;

	void FindMeltActor();
	void AddOverlay();
	void RemoveOverlay();

	void UpdateMouse();
	void UpdatePreview();
	void ShowTap();
	void ShowLine();
	FForgeMeltNetwork MakeTapNetwork() const;
	TArray<FVector2D> GetLinePoints() const;

	void PlaceTap();
	void StartLine();
	void AddCorner();
	void BuildLine();
	void CancelLine();
	void Cancel();
	void TurnTap(double Degrees);
	void SwitchEnd();
	void SwitchBroken();
	bool SwitchPump();
	void SwitchGate();
	/** @return The channel under the mouse, or none. */
	int32 FindChannelAtMouse(double& OutDistance) const;

	void UpdateText() const;
	FString GetHelpText() const;
	FString GetPlanText() const;
	void DrawMarks() const;
	void DrawClosedWay() const;
};
