#include "FowManager.h"
#include "RTS_Survival/FOWSystem/FowComponent/FowComp.h"
#include "RTS_Survival/Game/Players/Visibility/RTSVisibilityGrid.h"
#include "RTS_Survival/Game/Net/Vision/RTSVisionBindings.h"

namespace FowManagerVisionSources
{
	void AppendVisionSourcesOf(const TArray<TWeakObjectPtr<UFowComp>>& FowComponents,
	                           TArray<FRTSVisionSource>& OutVisionSources)
	{
		for (const TWeakObjectPtr<UFowComp>& EachComp : FowComponents)
		{
			const UFowComp* const FowComponent = EachComp.Get();
			if (not IsValid(FowComponent) || not FowComponent->GetIsVisionSource())
			{
				continue;
			}
			const AActor* const OwnerActor = FowComponent->GetOwner();
			if (not IsValid(OwnerActor))
			{
				continue;
			}
			const FVector OwnerWorldLocation = OwnerActor->GetActorLocation();
			FRTSVisionSource VisionSource;
			VisionSource.Location = FVector2D(OwnerWorldLocation.X, OwnerWorldLocation.Y);
			VisionSource.Radius = FowComponent->GetVisionRadius();
			VisionSource.Owner = FowComponent->GetVisionOwner();
			OutVisionSources.Add(VisionSource);
		}
	}
}

void AFowManager::AppendVisionSources(TArray<FRTSVisionSource>& OutVisionSources) const
{
	if (FRTSVisionBindings::Matches)
	{
		if (const auto* Vision = FRTSVisionBindings::Find(GetWorld()))
		{
			Vision->AppendHost(OutVisionSources);
			return;
		}
	}
	FowManagerVisionSources::AppendVisionSourcesOf(M_ActiveFowComponents, OutVisionSources);
	FowManagerVisionSources::AppendVisionSourcesOf(M_PassiveFowComponents, OutVisionSources);
}
