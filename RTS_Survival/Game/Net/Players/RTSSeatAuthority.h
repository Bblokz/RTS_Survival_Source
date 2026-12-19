#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/Game/Net/Lobby/RTSCoopMatchSetup.h"
#include "RTSSeatAuthority.generated.h"

class UPlayerResourceManager;
class UPlayerTechManager;
class UGlobalAbilitiesManager;
class UTrainingMenuManager;

/** @brief Retain the frozen deck independently of profile widgets or the admitted controller. */
UCLASS(Transient, NotBlueprintable)
class URTSSeatCards final : public UActorComponent
{
	GENERATED_BODY()
public:
	FRTSCoopChoices Choices;
};

/** @brief Keep P2's spending, research and commander alive across suspension and hand-back. */
UCLASS(Transient, NotBlueprintable)
class ARTSSeatAuthority final : public AActor
{
	GENERATED_BODY()
public:
	ARTSSeatAuthority();
	static ARTSSeatAuthority* Find(const UObject* Context);
	static bool Install(UWorld& World, bool bFixture);
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	UPROPERTY()
	TObjectPtr<UPlayerResourceManager> Resources;
	UPROPERTY()
	TObjectPtr<UPlayerTechManager> Tech;
	UPROPERTY()
	TObjectPtr<UGlobalAbilitiesManager> Abilities;
	UPROPERTY()
	TObjectPtr<URTSSeatCards> Cards;
	UPROPERTY()
	TObjectPtr<UTrainingMenuManager> Training;
};
