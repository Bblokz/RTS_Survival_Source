#include "CoopBerlinHud.h"

#include "../../Map/CoopBerlinBindings.h"
#include "Engine/World.h"
#include "RTS_Survival/GameUI/MiniMap/MiniMapObjectiveAreaSubsystem.h"
#include "RTS_Survival/Missions/Berlin/Relay/BerlinRelayDefenceSubsystem.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

#define LOCTEXT_NAMESPACE "CoopHudSites"

const FCoopHudPlate* UCoopBerlinHud::FindOpenPlate(const EBerlinStage Stage) const
{
	for (const auto& Pair : M_Model.Plates)
	{
		if (Pair.Value.Stage == uint32(Stage) && not Pair.Value.FadeStart.IsSet())
		{
			return &Pair.Value;
		}
	}
	return nullptr;
}

void UCoopBerlinHud::PresentStationArea()
{
	auto* const Areas = GetWorld()->GetSubsystem<UMiniMapObjectiveAreaSubsystem>();
	if (not IsValid(Areas) || not GetIsValidBindings())
	{
		return;
	}
	if (not FindOpenPlate(EBerlinStage::ForgeStation))
	{
		Areas->RemoveArea(this);
		return;
	}
	if (const auto* const Shown = Areas->GetAreas().Find(this))
	{
		// Shot parts keep their place in the frame but lose their dot, on the guest as soon as the wreck replaces them.
		for (int32 Index = 0; Index < Shown->LiveTargets.Num(); ++Index)
		{
			if (not RTSFunctionLibrary::RTSIsValid(Shown->LiveTargets[Index].Get()))
			{
				Areas->RemoveTarget(this, Index);
			}
		}
		return;
	}
	FMiniMapObjectiveArea Area;
	Area.Style.Label = LOCTEXT("DestroyStation", "Destroy station");
	Area.Style.LineColor = FLinearColor::Green;
	for (const FName Part : {FName(TEXT("Coop.Forge.Drill")), FName(TEXT("Coop.Forge.Cooling")),
		FName(TEXT("Coop.Forge.Bunker"))})
	{
		AActor* const Target = M_Bindings->Source(Part).Get();
		if (IsValid(Target))
		{
			Area.InitialLocations.Add(Target->GetActorLocation());
			Area.LiveTargets.Add(Target);
		}
	}
	if (not Area.InitialLocations.IsEmpty())
	{
		Areas->AddArea(this) = MoveTemp(Area);
	}
}

void UCoopBerlinHud::PresentRelayProgress() const
{
	const FCoopHudPlate* const Plate = FindOpenPlate(EBerlinStage::HoldRelay);
	if (not Plate || Plate->Detail == CoopDetail::RelayWaiting || not Plate->Target)
	{
		UBerlinRelayDefenceSubsystem::HideRelayProgress(this);
		return;
	}
	constexpr uint32 Milliseconds = 1000;
	UBerlinRelayDefenceSubsystem::ShowRelayProgress(this, int32(Plate->Progress / Milliseconds),
		int32(Plate->Target / Milliseconds), Plate->Detail != CoopDetail::RelayEmpty,
		Plate->Detail == CoopDetail::RelayContested);
}

void UCoopBerlinHud::RemoveObjectiveSites()
{
	if (auto* const Areas = GetWorld()->GetSubsystem<UMiniMapObjectiveAreaSubsystem>())
	{
		Areas->RemoveArea(this);
	}
	UBerlinRelayDefenceSubsystem::HideRelayProgress(this);
}

#undef LOCTEXT_NAMESPACE
