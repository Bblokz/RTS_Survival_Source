// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/WidgetTree.h"
#include "Components/TextBlock.h"
#include "RTS_Survival/WorldBuilder/UI/WorldBuilderControls.h"

/** Finds what a person would click in the automatic builder test. */
namespace WorldBuilderEditorTestButtons
{
	/** @return The buttons of the screen that stand on it with these words. */
	inline TArray<UWorldBuilderButton*> FindButtons(const UUserWidget& Screen, const FString& Words)
	{
		TArray<UWorldBuilderButton*> Found;
		Screen.WidgetTree->ForEachWidget([&Found, &Words](UWidget* const Part)
		{
			const UTextBlock* const Text = Cast<UTextBlock>(Part);
			UPanelWidget* Parent = Text && Text->GetText().ToString() == Words ? Part->GetParent() : nullptr;
			while (Parent && not Parent->IsA<UWorldBuilderButton>())
			{
				Parent = Parent->GetParent();
			}
			if (UWorldBuilderButton* const Button = Cast<UWorldBuilderButton>(Parent))
			{
				Found.Add(Button);
			}
		});
		return Found;
	}
}
