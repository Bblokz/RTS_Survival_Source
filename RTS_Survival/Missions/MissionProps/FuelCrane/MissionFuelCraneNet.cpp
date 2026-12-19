#include "MissionFuelCrane.h"
#include "Net/UnrealNetwork.h"

void AMissionFuelCrane::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AMissionFuelCrane, M_CranePose);
}

void AMissionFuelCrane::OnRep_CranePose()
{
	FMissionFuelCranePose Pose;
	Pose.YawDegrees = M_CranePose.X;
	Pose.TrolleyRadius = M_CranePose.Y;
	Pose.HookDepth = M_CranePose.Z;
	ApplyPose(Pose);
}
