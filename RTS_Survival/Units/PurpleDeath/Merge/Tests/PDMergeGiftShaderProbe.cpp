#include "RTS_Survival/Units/PurpleDeath/Merge/View/PDMergeGiftFrame.h"

#if RTS_WITH_MAP_TESTS
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/Material.h"
#include "Materials/MaterialRenderProxy.h"
#include "MaterialShared.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RenderingThread.h"
#include "RHI.h"

void PDMergeView::AuditGiftFrame(const FGiftFrame& Frame)
{
	static const bool bCapture = FParse::Param(FCommandLine::Get(), TEXT("PDMergeGiftCapture"))
		|| FParse::Param(FCommandLine::Get(), TEXT("PDMergeGuestFanCapture"));
	UStaticMeshComponent* Mesh = Frame.Mesh.Get();
	if (not bCapture || GUsingNullRHI || not IsValid(Mesh) || not IsValid(Mesh->GetWorld()))
	{
		return;
	}

	const ERHIFeatureLevel::Type Level = Mesh->GetWorld()->GetFeatureLevel();
	const int32 Slots = Mesh->GetNumMaterials();
	const FString Label = FString::Printf(TEXT("mesh=%s serial=%u phase=%d age=%.4f event_age=%.4f frame=%llu slots=%d"),
		*GetNameSafe(Mesh->GetStaticMesh()), Frame.Serial, Frame.Phase, Frame.Age, Frame.EventAge, GFrameCounter, Slots);
	for (int32 Slot = 0; Slot < Slots; ++Slot)
	{
		UMaterialInterface* Material = Mesh->GetMaterial(Slot);
		const FMaterialRenderProxy* Proxy = IsValid(Material) ? Material->GetRenderProxy() : nullptr;
		const FString Path = IsValid(Material) ? GetPathNameSafe(Material->GetMaterial()) : TEXT("None");
		// Read in render-command order. Do not trigger compilation, wait for shaders or gate visibility.
		ENQUEUE_RENDER_COMMAND(PDMergeGiftMaterialSample)(
			[Proxy, Level, Label, Path, Slot](FRHICommandListImmediate&)
			{
				const FMaterial* Resource = Proxy ? Proxy->GetMaterialNoFallback(Level) : nullptr;
				// BasePassRendering.cpp uses the local vertex factory's shaders, even
				// when unrelated permutations in this editor shader map are incomplete.
				const FMaterialShaderMap* Map = Resource ? Resource->GetRenderingThreadShaderMap() : nullptr;
				const bool bValid = Map && Map->IsValidForRendering();
				static const FHashedName LocalFactory(TEXT("FLocalVertexFactory"));
				const FMeshMaterialShaderMap* Local = bValid ? Map->GetMeshShaderMap(LocalFactory) : nullptr;
				bool bVertex = false;
				bool bPixel = false;
				if (Local)
				{
					TMap<FHashedName, TShaderRef<FShader>> Shaders;
					Local->GetShaderList(*Map, Shaders);
					for (const auto& Entry : Shaders)
					{
						const TCHAR* TypeName = Entry.Value.GetType()->GetName();
						bVertex |= FCString::Strncmp(TypeName, TEXT("TBasePassVS"), 11) == 0;
						bPixel |= FCString::Strncmp(TypeName, TEXT("TBasePassPS"), 11) == 0;
					}
				}
				const bool bDefault = not Resource || Resource->IsDefaultMaterial();
				const bool bReady = not bDefault && bVertex && bPixel;
				UE_LOG(LogTemp, Display, TEXT("PD_MERGE_GIFT_SHADER %s slot=%d material=%s ready=%d complete=%d valid=%d default=%d local=%d vs=%d ps=%d"),
					*Label, Slot, *Path, bReady, Resource && Resource->IsRenderingThreadShaderMapComplete(),
					bValid, bDefault, Local != nullptr, bVertex, bPixel);
			});
	}
}
#endif
