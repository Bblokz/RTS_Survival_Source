#include "MissionFuelCrane.h"
#include "Net/UnrealNetwork.h"
#include "RTS_Survival/Game/Net/Events/RTSNetCues.h"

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

void AMissionFuelCrane::PostNetReceiveLocationAndRotation()
{
	if (not M_NetStandingHeight.IsSet())
	{
		M_NetStandingHeight = GetActorLocation().Z;
	}
	Super::PostNetReceiveLocationAndRotation();
	// Nothing else ever lowers a crane. The margin is far above the rounding of a sent place.
	constexpr double SinkStarted = 20.;
	if (bM_NetDeathShown || M_NetStandingHeight.GetValue() - GetActorLocation().Z < SinkStarted)
	{
		return;
	}
	bM_NetDeathShown = true;
	FMissionPropSinkDeath::ShowLook(this, DeathSettings);
	FRTSNetCues::ProofSome(this, TEXT("crane_death"));
}
