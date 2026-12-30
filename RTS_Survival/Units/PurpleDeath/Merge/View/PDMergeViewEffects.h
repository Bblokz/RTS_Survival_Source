#pragma once

#include "CoreMinimal.h"

class UProceduralMeshComponent;

namespace PDMergeView
{
	/** @brief Batches the feeder trail into one collisionless section per host. */
	struct FEffects
	{
		void Cord(const FVector& From, const FVector& To, double Tightness);
		void Draw(UProceduralMeshComponent& Component) const;
		int32 NumTriangles() const { return M_Indices.Num() / 3; }

	private:
		TArray<FVector> M_Vertices;
		TArray<int32> M_Indices;
		TArray<FLinearColor> M_Colors;

		void Ribbon(const FVector& A, const FVector& B, double Width, const FLinearColor& Color);
	};
}
