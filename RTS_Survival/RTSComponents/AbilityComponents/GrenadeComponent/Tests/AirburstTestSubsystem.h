#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "AirburstTestSubsystem.generated.h"

class ACPPController;
class ASquadController;
class ASceneCapture2D;
class UTextureRenderTarget2D;

UCLASS()
class UAirburstTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	void SpawnUnits();
	void CastVolleys();
	void Finish(bool bPass);
	TWeakObjectPtr<ACPPController> M_Controller;
	TWeakObjectPtr<ASquadController> M_Target;
	TWeakObjectPtr<ASceneCapture2D> M_Camera;
	TWeakObjectPtr<UTextureRenderTarget2D> M_Texture;
	TArray<TWeakObjectPtr<AActor>> M_Units;
	double M_Start = 0;
	float M_Cast = -1;
	float M_Spawn = -1;
	int32 M_Living = 0;
	bool bM_Ok = true;
	bool bM_Arc = false;
	bool bM_Flash = false;
	bool bM_Checked = false;
};
