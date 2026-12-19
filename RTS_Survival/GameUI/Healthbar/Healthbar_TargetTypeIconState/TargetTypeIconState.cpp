#include "TargetTypeIconState.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "RTS_Survival/Game/Players/RTSPlayerStatesSubsystem.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"

#include "Components/Image.h"
#include "RTS_Survival/RTSComponents/HealthInterface/HealthBarIcons/HealthBarIcons.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
bool FTargetTypeIconState::GetImplementsTargetTypeIcon() const
{
	return GetIsValidTargetTypeIconImage();
}

void FTargetTypeIconState::SetNewTargetTypeIcon(const int8 OwningPlayer, const ETargetTypeIcon NewTargetTypeIcon, const AActor* ActorContext)
{
	if (not GetIsValidTargetTypeIconImage())
	{
		return;
	}
	const ESlateVisibility NewVisibility = NewTargetTypeIcon == ETargetTypeIcon::None
		                                       ? ESlateVisibility::Collapsed
		                                       : ESlateVisibility::Visible;
	TargetTypeIconImage->SetVisibility(NewVisibility);
	if (not IsTypeContainedAndValid(NewTargetTypeIcon, ActorContext))
	{
		return;
	}

	const auto* Slots = FRTSPlayers::HasMatchRoles() && IsValid(ActorContext)
		? URTSPlayerStatesSubsystem::Match(ActorContext->GetWorld()) : nullptr;
	if (Slots)
	{
		TargetTypeIconImage->SetColorAndOpacity(Slots->Icon(OwningPlayer));
	}
	const bool bFriendly = Slots ? not FRTSPlayers::AreHostile(Slots->Viewer(), OwningPlayer)
		: OwningPlayer == RTSPlayers::HumanPlayer;
	TargetTypeIconImage->SetBrushFromTexture(bFriendly
		                                         ? TypeToBrush[NewTargetTypeIcon].PlayerBrush
		                                         : TypeToBrush[NewTargetTypeIcon].EnemyBrush);
}

bool FTargetTypeIconState::IsTypeContainedAndValid(const ETargetTypeIcon Type, const AActor* ActorContext)
{
	if (TypeToBrush.Contains(Type) && IsValid(TypeToBrush[Type].PlayerBrush) && IsValid(TypeToBrush[Type].EnemyBrush))
	{
		return true;
	}
	FString OwnerName =  ActorContext ? ActorContext->GetName() : TEXT("Unknown Actor");
	OwnerName = "Actor context: "  + OwnerName;
	RTSFunctionLibrary::ReportError("The target type icon brushes are not set correctly"
		"\n For Type: " + UEnum::GetValueAsString(Type));
	return false;
}

bool FTargetTypeIconState::GetIsValidTargetTypeIconImage() const
{
	if (TargetTypeIconImage.IsValid())
	{
		return true;
	}

	RTSFunctionLibrary::ReportError("FTargetTypeIconState: TargetTypeIconImage is invalid.");
	return false;
}
