// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderCloudShadows.h"

#include "Components/DirectionalLightComponent.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderLightFunction.h"

namespace WorldBuilderCloudShadowsPrivate
{
	using EKind = EWorldBuilderLightFunction;
	using ESetting = EWorldBuilderCloudSetting;

	// Made by Tools/WorldBuilder/wb_light_function_material.py and wb_cloud_masks.py; this folder is always in the package.
	const TCHAR* const Folder = TEXT("/Game/RTS_Survival/WorldBuilder/Materials/Clouds/");

	// As on the maps of the game with sunbreaks: the shadows have to hold at the height of the RTS camera.
	constexpr float FadeDistanceCm = 150000.f;
	constexpr float DisabledBrightness = 1.f;

	const TCHAR* GetMaterialName(const EKind Kind)
	{
		switch (Kind)
		{
		case EKind::Masks: return TEXT("M_WB_CloudMasks");
		case EKind::DriftingClouds: return TEXT("M_WB_DriftingClouds");
		case EKind::StormClouds: return TEXT("M_WB_StormClouds");
		case EKind::SmokePall: return TEXT("M_WB_SmokePall");
		case EKind::Sunbreaks: return TEXT("M_WB_Sunbreaks");
		case EKind::WideSunbreaks: return TEXT("M_WB_WideSunbreaks");
		case EKind::GodRays: return TEXT("M_WB_GodRays");
		default: return nullptr;
		}
	}

	const TCHAR* GetMaskName(const EWorldBuilderCloudMask Mask)
	{
		switch (Mask)
		{
		case EWorldBuilderCloudMask::Puffy: return TEXT("T_WB_CloudMask_Puffy");
		case EWorldBuilderCloudMask::Patchy: return TEXT("T_WB_CloudMask_Patchy");
		case EWorldBuilderCloudMask::Smoky: return TEXT("T_WB_CloudMask_Smoky");
		case EWorldBuilderCloudMask::Wispy: return TEXT("T_WB_CloudMask_Wispy");
		case EWorldBuilderCloudMask::Veined: return TEXT("T_WB_CloudMask_Veined");
		default: return TEXT("T_WB_CloudMask_Broad");
		}
	}

	/** How many clouds lie beside each other in a picture; with it a size means the same for every mask. */
	float GetCloudsPerTile(const EWorldBuilderCloudMask Mask)
	{
		switch (Mask)
		{
		case EWorldBuilderCloudMask::Puffy: return 2.f;
		case EWorldBuilderCloudMask::Patchy: return 3.f;
		case EWorldBuilderCloudMask::Smoky: return 2.f;
		case EWorldBuilderCloudMask::Wispy: return 4.f;
		case EWorldBuilderCloudMask::Veined: return 5.f;
		default: return 1.5f;
		}
	}

	/** The name of a setting in the materials; null for those of the wind, which go in together. */
	const TCHAR* GetParameterName(const ESetting Setting)
	{
		switch (Setting)
		{
		case ESetting::Size: return TEXT("Size");
		case ESetting::Strength: return TEXT("Strength");
		case ESetting::Softness: return TEXT("Softness");
		case ESetting::Cover: return TEXT("Cover");
		case ESetting::Detail: return TEXT("Detail");
		case ESetting::DetailSize: return TEXT("DetailSize");
		default: return nullptr;
		}
	}

	template <typename AssetType>
	AssetType* Load(const FString& Name)
	{
		return LoadObject<AssetType>(nullptr, *(Folder + Name + TEXT(".") + Name));
	}

	FVector2D GetWind(const float SpeedCm, const float Yaw)
	{
		return FVector2D(1.0, 0.0).GetRotated(Yaw) * SpeedCm;
	}

	void SetLayers(UMaterialInstanceDynamic& Look, const TArray<FWorldBuilderCloudLayer>& Layers)
	{
		for (int32 Index = 0; Index < WorldBuilderCloudLimits::MaxMasks; ++Index)
		{
			// A layer without a size is off.
			FLinearColor Values(0.f, 0.f, 0.f, 0.f);
			if (Layers.IsValidIndex(Index))
			{
				const FWorldBuilderCloudLayer& Layer = Layers[Index];
				const FVector2D Wind = GetWind(Layer.DriftCm, Layer.DriftYaw);
				Values = FLinearColor(Layer.SizeCm * GetCloudsPerTile(Layer.Mask), Wind.X, Wind.Y, 0.f);
				Look.SetTextureParameterValue(*FString::Printf(TEXT("Mask%d"), Index + 1), WorldBuilderCloudShadows::LoadMask(Layer.Mask));
			}
			Look.SetVectorParameterValue(*FString::Printf(TEXT("Layer%d"), Index + 1), Values);
		}
	}

	void SetLook(UMaterialInstanceDynamic& Look, const FWorldBuilderLightFunction& Function)
	{
		for (const FWorldBuilderCloudRange& Range : WorldBuilderLightFunctions::GetRanges(Function.Kind))
		{
			if (const TCHAR* const Name = GetParameterName(Range.Setting))
			{
				Look.SetScalarParameterValue(Name, Function.Get(Range.Setting));
			}
		}
		if (Function.Kind == EKind::Masks)
		{
			SetLayers(Look, Function.Layers);
			return;
		}
		Look.SetVectorParameterValue(TEXT("Drift"),
		                             FLinearColor(FVector(GetWind(Function.Get(ESetting::Drift), Function.Get(ESetting::DriftYaw)), 0.0)));
	}

	/** The look that is on the sun already when it is the same light function, so a slider only changes its numbers. */
	UMaterialInstanceDynamic* FindOrMakeLook(UDirectionalLightComponent& Sun, UMaterialInterface& Material)
	{
		UMaterialInstanceDynamic* const Shown = Cast<UMaterialInstanceDynamic>(Sun.LightFunctionMaterial);
		return IsValid(Shown) && Shown->Parent == &Material ? Shown : UMaterialInstanceDynamic::Create(&Material, &Sun);
	}

	void Show(UDirectionalLightComponent& Sun, UMaterialInterface* const Look, const float FadeCm, const float Brightness)
	{
		if (Sun.LightFunctionMaterial != Look)
		{
			Sun.SetLightFunctionMaterial(Look);
		}
		Sun.SetLightFunctionFadeDistance(FadeCm);
		Sun.SetLightFunctionDisabledBrightness(Brightness);
	}
}

FWorldBuilderDefaultClouds WorldBuilderCloudShadows::ReadDefaults(const UDirectionalLightComponent& Sun)
{
	return {TStrongObjectPtr<UMaterialInterface>(Sun.LightFunctionMaterial.Get()), Sun.LightFunctionFadeDistance, Sun.DisabledBrightness};
}

void WorldBuilderCloudShadows::Apply(UDirectionalLightComponent& Sun, const FWorldBuilderDefaultClouds& Defaults,
                                     const FWorldBuilderLightFunction& Function)
{
	using namespace WorldBuilderCloudShadowsPrivate;
	const TCHAR* const Name = GetMaterialName(Function.Kind);
	if (not Name)
	{
		const bool bIsNone = Function.Kind == EKind::None;
		Show(Sun, bIsNone ? nullptr : Defaults.Material.Get(), Defaults.FadeDistanceCm, Defaults.DisabledBrightness);
		return;
	}
	UMaterialInterface* const Material = Load<UMaterialInterface>(Name);
	if (not IsValid(Material))
	{
		RTSFunctionLibrary::ReportError(FString(TEXT("The light function of the map is missing: ")) + Name);
		Show(Sun, Defaults.Material.Get(), Defaults.FadeDistanceCm, Defaults.DisabledBrightness);
		return;
	}
	UMaterialInstanceDynamic* const Look = FindOrMakeLook(Sun, *Material);
	if (not IsValid(Look))
	{
		return;
	}
	SetLook(*Look, Function);
	Show(Sun, Look, FadeDistanceCm, DisabledBrightness);
}

UTexture2D* WorldBuilderCloudShadows::LoadMask(const EWorldBuilderCloudMask Mask)
{
	using namespace WorldBuilderCloudShadowsPrivate;
	return Load<UTexture2D>(GetMaskName(Mask));
}
