#include "RTS_Survival/Units/PurpleDeath/Merge/View/PDMergeViewEffects.h"

#include "ProceduralMeshComponent.h"

namespace PDMergeView
{
	namespace
	{
		const FLinearColor Plum(0.21f, 0.066f, 0.29f, 0.85f);
	}

	void FEffects::Ribbon(const FVector& A, const FVector& B, const double Width, const FLinearColor& Color)
	{
		const FVector Side = FVector::CrossProduct(B - A, FVector::UpVector).GetSafeNormal() * (Width * 0.5);
		if (Side.IsNearlyZero())
		{
			return;
		}
		const int32 N = M_Vertices.Num();
		M_Vertices.Add(A - Side);
		M_Vertices.Add(A + Side);
		M_Vertices.Add(B - Side);
		M_Vertices.Add(B + Side);
		M_Indices.Append({N, N + 1, N + 2, N + 2, N + 1, N + 3});
		M_Colors.Append({Color, Color, Color, Color});
	}

	void FEffects::Cord(const FVector& From, const FVector& To, const double Tightness)
	{
		FVector Last = From;
		const double Sag = 25.0 * (1.0 - Tightness);
		for (int32 Step = 1; Step <= 6; ++Step)
		{
			const double T = Step / 6.0;
			const FVector Next = FMath::Lerp(From, To, T) - FVector::UpVector * (Sag * 4.0 * T * (1.0 - T));
			Ribbon(Last, Next, 7.0 - 4.0 * Tightness, Plum);
			Last = Next;
		}
	}

	void FEffects::Draw(UProceduralMeshComponent& Component) const
	{
		Component.SetVisibility(not M_Indices.IsEmpty());
		if (M_Indices.IsEmpty())
		{
			return;
		}
		const FProcMeshSection* const Section = Component.GetProcMeshSection(0);
		if (Section && Section->ProcVertexBuffer.Num() == M_Vertices.Num())
		{
			Component.UpdateMeshSection_LinearColor(0, M_Vertices, {}, {}, M_Colors, {}, false);
			return;
		}
		Component.CreateMeshSection_LinearColor(0, M_Vertices, M_Indices, {}, {}, M_Colors, {}, false);
	}
}
