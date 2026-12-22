// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "WorldBuilderMenuTestSubsystem.generated.h"

class UButton;

/**
 * @brief Goes from the start menu into the builder and back as a player does, started with -RTSWorldBuilderMenuTest on
 * the start menu's level. Logs RTS_WORLDBUILDER_MENU_TEST RESULT PASS or FAIL.
 */
UCLASS()
class UWorldBuilderMenuTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	/** @return The WORLD BUILDER button, when the start menu shows it. */
	UButton* FindMenuButton() const;
	bool GetIsBuilderOnScreen() const;
	void CheckLevel();
	void LeaveLevel();
	void Check(bool bCondition, const FString& Name);
	void Finish();

	bool bM_IsChecked = false;
	bool bM_IsLeft = false;
	double M_FirstTickSeconds = 0.0;
	double M_CheckedSeconds = 0.0;
};
