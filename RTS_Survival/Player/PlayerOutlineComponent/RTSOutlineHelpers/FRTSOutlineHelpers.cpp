#include "FRTSOutlineHelpers.h"

#include "RTS_Survival/Player/PlayerOutlineComponent/RTSOutlineTypes/RTSOutlineTypes.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"

namespace RTSOutlineEffect
{
	const TCHAR* const ActorClassPath =
		TEXT("/Game/RTS_Survival/Blueprints/OutLineSystem/BP_Outliner_World_Actor.BP_Outliner_World_Actor_C");
	TWeakObjectPtr<UWorld> ReadyWorld;

	/**
	 * The stencil only shows on maps with this post process actor, and the co-op Berlin map has none. Each machine
	 * adds its own local copy; single player keeps what its map contains.
	 */
	void EnsureInMatch(UWorld* const World)
	{
		if (not IsValid(World) || ReadyWorld == World || not FRTSNetRole::GetIsNetworkedMatch(World))
		{
			return;
		}
		ReadyWorld = World;
		UClass* const EffectClass = LoadClass<AActor>(nullptr, ActorClassPath);
		if (not IsValid(EffectClass))
		{
			RTSFunctionLibrary::ReportError(TEXT("The outline effect actor could not be loaded; nothing will be outlined."));
			return;
		}
		if (TActorIterator<AActor>(World, EffectClass))
		{
			return;
		}
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		const AActor* const Effect = World->SpawnActor<AActor>(EffectClass, FTransform::Identity, Params);
		UE_LOG(LogTemp, Display, TEXT("RTS_OUTLINE effect added=%d client=%d"), IsValid(Effect),
		       FRTSNetRole::GetIsConnectedClient(World));
	}
}

void FRTSOutlineHelpers::SetRTSOutLineOnComponent(UPrimitiveComponent* ValidComponent, const ERTSOutLineTypes OutlineType)
{
	int32 StencilValue = -1;
	switch (OutlineType) {
	case ERTSOutLineTypes::None:
		ValidComponent->SetRenderCustomDepth(false);
		return;
	case ERTSOutLineTypes::Radixite:
			StencilValue = 1;	
		break;
	case ERTSOutLineTypes::Metal:
		StencilValue = 3;
		break;
	case ERTSOutLineTypes::VehicleParts:
	case ERTSOutLineTypes::SellTarget:
		StencilValue = 5;
		break;
	}
	if(StencilValue <= 0)
	{
		const FString OwnerName = ValidComponent->GetOwner() ? ValidComponent->GetOwner()->GetName() : "NULL Owner";
		RTSFunctionLibrary::ReportError("Invalid stencil value for component: " +
			ValidComponent->GetName() +
			"\nof actor: " + OwnerName);
		ValidComponent->SetRenderCustomDepth(false);
		return;
	}
	RTSOutlineEffect::EnsureInMatch(ValidComponent->GetWorld());
	ValidComponent->SetRenderCustomDepth(true);
	ValidComponent->SetCustomDepthStencilValue(StencilValue);	
}
