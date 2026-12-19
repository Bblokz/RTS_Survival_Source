void AMissionFuelCrane::ApplyPose(const FMissionFuelCranePose& Pose)
{
	M_CurrentPose = Pose;
	if (FRTSPlayerStates::NetworkWorlds && GetIsReplicated() && HasAuthority())
	{
		M_CranePose = FVector3f(Pose.YawDegrees, Pose.TrolleyRadius, Pose.HookDepth);
	}
	M_SlewPivot->SetRelativeRotation(FRotator(0.f, Pose.YawDegrees, 0.f));
	M_TrolleyMesh->SetRelativeLocation(FVector(Pose.TrolleyRadius, 0.f, TrolleyRailHeight));
	const float CableScale = FMath::Max(Pose.HookDepth / MissionFuelCraneConstants::CableMeshUnitLength,
	                                    MissionFuelCraneConstants::MinCableScale);
	M_CableMesh->SetRelativeScale3D(FVector(1.f, 1.f, CableScale));
	M_HookMesh->SetRelativeLocation(FVector(0.f, 0.f, -Pose.HookDepth));
}
