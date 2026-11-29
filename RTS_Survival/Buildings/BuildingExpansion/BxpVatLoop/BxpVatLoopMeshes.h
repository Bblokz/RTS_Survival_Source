// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "BxpVatLoopMeshes.generated.h"

class AActor;
class UStaticMeshComponent;
class UWorld;

namespace BxpVatLoopPrimitiveData
{
	// MF_RigidPieceVAT_Loop (Tools/NomadicDeploy/rigid_piece_vat_loop.hlsl) reads its clock from this custom primitive
	// data float: >= 0 is the world time (seconds) the loop started at row 0 and runs; < 0 is a frozen loop at phase
	// -1 - value (0..1). Unset (0) simply loops on world time. 35 is the last of the engine's 36 floats: 0 is the
	// faction flag, 3 the nomadic deploy progress, 4..7 the team colour, 8..34 the wall holes.
	inline constexpr int32 ClockIndex = 35;
	// Component tag that marks a static mesh component as a looping rigid-piece VAT mesh.
	inline constexpr const TCHAR* ComponentTag = TEXT("VatLoop");
	// Material scalar parameter with the loop length in seconds (to freeze at the shown phase).
	inline constexpr const TCHAR* LoopSecondsParameter = TEXT("VatLoopSeconds");
}

/**
 * @brief The looping VAT meshes of an expansion (static mesh components tagged "VatLoop", materials with
 * MF_RigidPieceVAT_Loop): hidden while the expansion is built, unpacked or packed up (the construction mesh carries the
 * moving pieces at loop row 0), shown with the loop restarted at row 0 when it is built, frozen when it dies. The loop
 * itself runs on the GPU from world time; the CPU writes one float per state change and nothing per frame.
 */
USTRUCT()
struct FBxpVatLoopMeshes
{
	GENERATED_BODY()

	/** @brief Collects the owner's tagged meshes and hides them; call once in a game world. */
	void Init(const AActor& Owner);

	/** @brief Shows the meshes and starts their loop at row 0 now. */
	void ShowAndRestart(const UWorld* World);

	void Hide();

	/** @brief Stops the loop at the phase it shows now (the meshes stay as they are). */
	void Freeze(const UWorld* World);

	bool GetHasMeshes() const { return M_Meshes.Num() > 0; }

	/** @return The tagged meshes that are still valid. */
	TArray<UStaticMeshComponent*> GetMeshes() const;

private:
	UPROPERTY()
	TArray<TWeakObjectPtr<UStaticMeshComponent>> M_Meshes;

	// Loop length per mesh, read from its own material at Init: the energy component later swaps every mesh to the
	// low-power material, which has no VatLoopSeconds.
	TArray<float> M_LoopSeconds;

	// World time the running loop started at, or a negative value while none runs.
	float M_StartTime = -1.f;

	static void SetClock(UStaticMeshComponent& Mesh, float Clock);
	static float GetLoopSeconds(const UStaticMeshComponent& Mesh);
};
