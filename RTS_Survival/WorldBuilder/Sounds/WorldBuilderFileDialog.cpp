// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderFileDialog.h"

#if PLATFORM_WINDOWS

#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "GenericPlatform/GenericApplication.h"
#include "Misc/ScopeExit.h"
#include "Widgets/SViewport.h"
#include "WorldBuilderSoundReaderParts.h"

namespace WorldBuilderFileDialogPrivate
{
	void FlushGameKeys()
	{
		const UGameViewportClient* Viewport = GEngine == nullptr ? nullptr : GEngine->GameViewport.Get();
		if (not IsValid(Viewport))
		{
			return;
		}
		const UWorld* World = Viewport->GetWorld();
		if (not IsValid(World) || World->bIsTearingDown)
		{
			return;
		}
		for (FConstPlayerControllerIterator Iterator = World->GetPlayerControllerIterator(); Iterator; ++Iterator)
		{
			APlayerController* Controller = Iterator->Get();
			if (IsValid(Controller))
			{
				Controller->FlushPressedKeys();
			}
		}
	}

	void ReleaseDialogInput(FSlateApplication& Slate)
	{
		Slate.CancelDragDrop();
		Slate.ResetToDefaultPointerInputSettings();
		Slate.ReleaseAllPointerCapture();
		const TSharedPtr<GenericApplication> Platform = Slate.GetPlatformApplication();
		if (Platform.IsValid())
		{
			Platform->SetCapture(nullptr);
			Platform->SetHighPrecisionMouseMode(false, nullptr);
		}
		FlushGameKeys();
	}
}

#endif

TArray<FString> WorldBuilderFileDialog::ChooseSounds()
{
#if PLATFORM_WINDOWS
	if (not IsInGameThread() || not FSlateApplication::IsInitialized())
	{
		return {};
	}
	FSlateApplication& Slate = FSlateApplication::Get();
	const void* Owner = Slate.FindBestParentWindowHandleForDialogs(Slate.GetGameViewport());
	if (Owner == nullptr)
	{
		return {};
	}
	WorldBuilderFileDialogPrivate::ReleaseDialogInput(Slate);
	Slate.ExternalModalStart();
	ON_SCOPE_EXIT
	{
		Slate.ExternalModalStop();
		WorldBuilderFileDialogPrivate::FlushGameKeys();
	};
	return WorldBuilderSoundReaderParts::ChooseWindowsSounds(Owner);
#else
	return {};
#endif
}
