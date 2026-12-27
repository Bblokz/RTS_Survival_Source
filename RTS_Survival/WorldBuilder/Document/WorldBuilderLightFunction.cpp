// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderLightFunction.h"

#include "Algo/ForEach.h"

namespace WorldBuilderLightFunctionPrivate
{
	using ESetting = EWorldBuilderCloudSetting;
	using WorldBuilderCloudLimits::MaxDriftCm;

	constexpr float FullCircle = 360.f;
	// Some sun always comes through, or the units in the shadow cannot be made out.
	constexpr float MaxStrength = 0.9f;

	// With their usual settings the light functions look as on the maps that they come from; the same numbers are in
	// Tools/WorldBuilder/wb_light_function_material.py.
	constexpr FWorldBuilderCloudRange Masks[] = {
		{ESetting::Strength, 0.f, MaxStrength, 0.6f}, {ESetting::Softness, 0.f, 1.f, 0.4f}, {ESetting::Cover, 0.f, 1.f, 0.4f}};
	// These two dim the whole map, so their full strength is still light.
	constexpr FWorldBuilderCloudRange DriftingClouds[] = {
		{ESetting::Size, 10000.f, 150000.f, 45000.f}, {ESetting::Strength, 0.f, 1.f, 1.f}, {ESetting::Softness, 0.f, 1.f, 0.78f},
		{ESetting::Cover, 0.f, 1.f, 0.5f}, {ESetting::Drift, 0.f, MaxDriftCm, 118.f}, {ESetting::DriftYaw, 0.f, FullCircle, 189.f}};
	constexpr FWorldBuilderCloudRange StormClouds[] = {
		{ESetting::Size, 10000.f, 150000.f, 45000.f}, {ESetting::Strength, 0.f, 1.f, 1.f}, {ESetting::Softness, 0.f, 1.f, 0.84f},
		{ESetting::Cover, 0.f, 1.f, 0.6f}, {ESetting::Drift, 0.f, MaxDriftCm, 270.f}, {ESetting::DriftYaw, 0.f, FullCircle, 184.f}};
	constexpr FWorldBuilderCloudRange SmokePall[] = {
		{ESetting::Size, 2000.f, 30000.f, 5200.f}, {ESetting::Strength, 0.f, MaxStrength, 0.62f}, {ESetting::Softness, 0.f, 1.f, 0.39f},
		{ESetting::Cover, 0.f, 1.f, 0.5f}, {ESetting::Detail, 0.f, 1.f, 0.25f}, {ESetting::DetailSize, 1000.f, 15000.f, 3500.f},
		{ESetting::Drift, 0.f, MaxDriftCm, 140.f}, {ESetting::DriftYaw, 0.f, FullCircle, 78.f}};
	constexpr FWorldBuilderCloudRange Sunbreaks[] = {
		{ESetting::Size, 10000.f, 100000.f, 36000.f}, {ESetting::Strength, 0.f, MaxStrength, 0.6f}, {ESetting::Softness, 0.f, 1.f, 0.5f},
		{ESetting::Cover, 0.f, 1.f, 0.5f}, {ESetting::Detail, 0.f, 1.f, 0.9f}, {ESetting::DetailSize, 1000.f, 15000.f, 3500.f},
		{ESetting::Drift, 0.f, MaxDriftCm, 52.f}, {ESetting::DriftYaw, 0.f, FullCircle, 189.f}};
	constexpr FWorldBuilderCloudRange WideSunbreaks[] = {
		{ESetting::Size, 3000.f, 40000.f, 11000.f}, {ESetting::Strength, 0.f, MaxStrength, 0.54f}, {ESetting::Softness, 0.f, 1.f, 0.39f},
		{ESetting::Cover, 0.f, 1.f, 0.5f}, {ESetting::Detail, 0.f, 1.f, 0.4f}, {ESetting::DetailSize, 1000.f, 15000.f, 4800.f},
		{ESetting::Drift, 0.f, MaxDriftCm, 32.f}, {ESetting::DriftYaw, 0.f, FullCircle, 16.f}};
	constexpr FWorldBuilderCloudRange GodRays[] = {
		{ESetting::Size, 10000.f, 100000.f, 36000.f}, {ESetting::Strength, 0.f, MaxStrength, 0.83f}, {ESetting::Softness, 0.f, 1.f, 0.25f},
		{ESetting::Cover, 0.f, 1.f, 0.31f}, {ESetting::Detail, 0.f, 1.f, 0.63f}, {ESetting::DetailSize, 1000.f, 15000.f, 3500.f},
		{ESetting::Drift, 0.f, MaxDriftCm, 4.f}, {ESetting::DriftYaw, 0.f, FullCircle, 9.f}};

	/** Damaged files can hold infinities; those become the usual value. */
	float Limit(const float Value, const FWorldBuilderCloudRange& Range)
	{
		return FMath::IsFinite(Value) ? FMath::Clamp(Value, Range.Min, Range.Max) : Range.Usual;
	}

	void KeepLayerInLimits(FWorldBuilderCloudLayer& Layer)
	{
		using namespace WorldBuilderCloudLimits;
		const FWorldBuilderCloudLayer Usual;
		Layer.SizeCm = Limit(Layer.SizeCm, {ESetting::Size, MinSizeCm, MaxSizeCm, Usual.SizeCm});
		Layer.DriftCm = Limit(Layer.DriftCm, {ESetting::Drift, 0.f, MaxDriftCm, Usual.DriftCm});
		Layer.DriftYaw = Limit(Layer.DriftYaw, {ESetting::DriftYaw, 0.f, FullCircle, Usual.DriftYaw});
	}
}

const FWorldBuilderCloudLayer* FWorldBuilderLightFunction::FindLayer(const EWorldBuilderCloudMask Mask) const
{
	return Layers.FindByPredicate([Mask](const FWorldBuilderCloudLayer& Layer) { return Layer.Mask == Mask; });
}

TConstArrayView<FWorldBuilderCloudRange> WorldBuilderLightFunctions::GetRanges(const EWorldBuilderLightFunction Kind)
{
	using namespace WorldBuilderLightFunctionPrivate;
	switch (Kind)
	{
	case EWorldBuilderLightFunction::Masks: return Masks;
	case EWorldBuilderLightFunction::DriftingClouds: return DriftingClouds;
	case EWorldBuilderLightFunction::StormClouds: return StormClouds;
	case EWorldBuilderLightFunction::SmokePall: return SmokePall;
	case EWorldBuilderLightFunction::Sunbreaks: return Sunbreaks;
	case EWorldBuilderLightFunction::WideSunbreaks: return WideSunbreaks;
	case EWorldBuilderLightFunction::GodRays: return GodRays;
	default: return {};
	}
}

FWorldBuilderLightFunction WorldBuilderLightFunctions::Make(const EWorldBuilderLightFunction Kind)
{
	FWorldBuilderLightFunction Function;
	Function.Kind = Kind;
	for (const FWorldBuilderCloudRange& Range : GetRanges(Kind))
	{
		Function.Set(Range.Setting, Range.Usual);
	}
	if (Kind == EWorldBuilderLightFunction::Masks)
	{
		Function.Layers.AddDefaulted();
	}
	return Function;
}

void WorldBuilderLightFunctions::ToggleMask(FWorldBuilderLightFunction& Function, const EWorldBuilderCloudMask Mask)
{
	const int32 Index = Function.Layers.IndexOfByPredicate([Mask](const FWorldBuilderCloudLayer& Layer) { return Layer.Mask == Mask; });
	if (Index != INDEX_NONE && Function.Layers.Num() > 1)
	{
		Function.Layers.RemoveAt(Index);
		return;
	}
	if (Index != INDEX_NONE || Function.Layers.Num() >= WorldBuilderCloudLimits::MaxMasks)
	{
		return;
	}
	// Other clouds than those that are there already move a little differently, or they would look like one picture.
	constexpr float NextSizeShare = 0.6f;
	constexpr float NextDriftShare = 1.4f;
	FWorldBuilderCloudLayer Layer = Function.Layers.IsEmpty() ? FWorldBuilderCloudLayer() : Function.Layers.Last();
	Layer.Mask = Mask;
	if (not Function.Layers.IsEmpty())
	{
		Layer.SizeCm *= NextSizeShare;
		Layer.DriftCm *= NextDriftShare;
	}
	WorldBuilderLightFunctionPrivate::KeepLayerInLimits(Layer);
	Function.Layers.Add(Layer);
}

void WorldBuilderLightFunctions::KeepInLimits(FWorldBuilderLightFunction& Function)
{
	FWorldBuilderLightFunction Limited = Make(Function.Kind);
	for (const FWorldBuilderCloudRange& Range : GetRanges(Function.Kind))
	{
		Limited.Set(Range.Setting, WorldBuilderLightFunctionPrivate::Limit(Function.Get(Range.Setting), Range));
	}
	const bool bHasLayers = Function.Kind == EWorldBuilderLightFunction::Masks && not Function.Layers.IsEmpty();
	if (bHasLayers)
	{
		// Without the one that new clouds start with.
		Limited.Layers.Reset();
		for (const FWorldBuilderCloudLayer& Layer : Function.Layers)
		{
			// Each mask is one button, which must be able to switch it off.
			if (not Limited.FindLayer(Layer.Mask))
			{
				Limited.Layers.Add(Layer);
			}
		}
		Limited.Layers.SetNum(FMath::Min(Limited.Layers.Num(), WorldBuilderCloudLimits::MaxMasks));
		Algo::ForEach(Limited.Layers, &WorldBuilderLightFunctionPrivate::KeepLayerInLimits);
	}
	Function = MoveTemp(Limited);
}
