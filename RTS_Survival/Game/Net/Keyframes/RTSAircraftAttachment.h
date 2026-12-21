#pragma once

#include "CoreMinimal.h"
#include "Engine/ReplicatedState.h"

/** @brief Express cargo in the same frame the guest can reconstruct from a yaw-only aircraft keyframe. */
namespace RTSAircraftAttachment
{
	inline FRotator RenderRotation(const double YawDegrees)
	{
		return FRotator(0.0, YawDegrees, 0.0);
	}

	/**
	 * @brief Preserve the world pose despite the missing pitch and bank in movement keyframes.
	 * @param Aircraft Host carrier root transform.
	 * @param Payload Host tank root transform including sling sway.
	 * @param InOutAttachment Existing root attachment with its parent and scale already set by Unreal.
	 */
	inline void SetPayloadOffsets(const FTransform& Aircraft, const FTransform& Payload, FRepAttachment& InOutAttachment)
	{
		FTransform Rendered = Aircraft;
		Rendered.SetRotation(RenderRotation(Aircraft.Rotator().Yaw).Quaternion());
		const FTransform Relative = Payload.GetRelativeTransform(Rendered);
		InOutAttachment.LocationOffset = Relative.GetLocation();
		InOutAttachment.RotationOffset = Relative.Rotator();
	}
}
