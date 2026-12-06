// Copyright (C) Bas Blokzijl - All rights reserved.

#include "MiniMapAssetTools.h"

#include "Materials/Material.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

#if WITH_EDITOR
bool UMiniMapAssetTools::ClearOpacityConstant(UMaterial* Material)
{
	if (not IsValid(Material))
	{
		RTSFunctionLibrary::ReportError(TEXT("ClearOpacityConstant got no material.\n See UMiniMapAssetTools"));
		return false;
	}
	UMaterialEditorOnlyData* const EditorOnlyData = Material->GetEditorOnlyData();
	if (EditorOnlyData == nullptr)
	{
		return false;
	}
	Material->PreEditChange(nullptr);
	EditorOnlyData->Opacity.UseConstant = false;
	Material->PostEditChange();
	Material->MarkPackageDirty();
	return EditorOnlyData->Opacity.IsConnected() && not EditorOnlyData->Opacity.UseConstant;
}
#endif
