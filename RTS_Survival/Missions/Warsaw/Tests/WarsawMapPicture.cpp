// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WarsawMapPicture.h"

#include "RTS_Survival/Missions/Warsaw/WarsawEngine.h"

#include "AssetCompilingManager.h"
#include "ContentStreaming.h"
#include "Containers/Ticker.h"
#include "Engine/GameInstance.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "ImageUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Crc.h"
#include "Misc/Paths.h"
#include "PipelineStateCache.h"
#include "RTS_Survival/Game/GameState/CPPGameState.h"
#include "RTS_Survival/GameUI/MiniMap/MinimapTerrainCaptureComponent.h"
#include "RTS_Survival/Missions/Warsaw/Director/WarsawDirector.h"
#include "UObject/UObjectGlobals.h"
#if WITH_EDITOR
#include "ShaderCompiler.h"
#endif

namespace WarsawMapPicturePrivate
{
	const TCHAR* const Switch = TEXT("WarsawMapPicture=");
	constexpr float PollSeconds = 0.25f;
	constexpr double ReadEverySeconds = 1.0;
	// The capture times of the component, and three later ones.
	const double StateTimes[] = {0.0, 1.0, 4.0, 10.0, 20.0, 40.0, 60.0};
	// The second capture runs its own ten seconds; read it after them.
	constexpr double SecondCaptureAt = 65.0;
	constexpr double SecondReadAt = 80.0;
	constexpr float DarkBelow = 0.01f;

	struct FWatch
	{
		TWeakObjectPtr<UGameInstance> Instance;
		TWeakObjectPtr<UWorld> World;
		TWeakObjectPtr<UMinimapTerrainCaptureComponent> Second;
		FTSTicker::FDelegateHandle Handle;
		FString Name;
		double BeganAt = 0.0;
		double NextRead = 0.0;
		uint32 LastPicture = 0;
		int32 NextState = 0;
		int32 Load = 0;
		bool bIsDone = false;
	};

	FWatch Watch;

	/** @return What the engine still had to load or compile at this moment. Nanite does not tell. */
	FString DescribeLoading()
	{
		int32 Shaders = 0;
		int32 Assets = 0;
#if WITH_EDITOR
		Shaders = GShaderCompilingManager != nullptr ? GShaderCompilingManager->GetNumRemainingJobs() : 0;
		Assets = FAssetCompilingManager::Get().GetNumRemainingAssets();
#endif
		return FString::Printf(TEXT("textures_wanting=%d shader_jobs=%d assets_building=%d packages_loading=%d pipelines=%d"),
		                       IStreamingManager::Get().GetNumWantingResources(), Shaders, Assets, GetNumAsyncPackages(),
		                       static_cast<int32>(PipelineStateCache::NumActivePrecacheRequests()));
	}

	/** @return False when the picture is the same as at the last look, or cannot be read. */
	bool TryReadNew(const UMinimapTerrainCaptureComponent& Capture, FImage& OutImage)
	{
		UTextureRenderTarget2D* const Target = Capture.GetMinimapTerrainRenderTarget();
		if (not IsValid(Target) || not FImageUtils::GetRenderTargetImage(Target, OutImage))
		{
			return false;
		}
		const uint32 Picture = FCrc::MemCrc32(OutImage.RawData.GetData(), static_cast<int32>(OutImage.RawData.Num()));
		const bool bIsNew = Picture != Watch.LastPicture;
		Watch.LastPicture = Picture;
		return bIsNew;
	}

	void Save(const FImage& Image, const double Seconds, const TCHAR* const Kind)
	{
		double Sum = 0.0;
		int32 Dark = 0;
		const int64 Pixels = Image.Format == ERawImageFormat::RGBA16F ? Image.RawData.Num() / static_cast<int64>(sizeof(FFloat16Color)) : 0;
		const FFloat16Color* const Colours = reinterpret_cast<const FFloat16Color*>(Image.RawData.GetData());
		for (int64 Index = 0; Index < Pixels; ++Index)
		{
			const float Light = Colours[Index].GetFloats().GetLuminance();
			Sum += Light;
			Dark += Light < DarkBelow ? 1 : 0;
		}
		const double Count = FMath::Max(1.0, static_cast<double>(Pixels));
		const FString File = FString::Printf(TEXT("%s_%d_%s_%03d.png"), *Watch.Name, Watch.Load, Kind, FMath::RoundToInt32(Seconds));
		const bool bIsSaved = FImageUtils::SaveImageAutoFormat(*(FPaths::ProjectSavedDir() / TEXT("Warsaw/mission/shots") / File), Image);
		UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW map_picture load=%d t=%.1f new %s light=%.4f dark=%.3f saved=%d %s | %s"),
		       Watch.Load, Seconds, Kind, Sum / Count, Dark / Count, bIsSaved, *File, *DescribeLoading());
	}

	void BeginLoad(UWorld& World)
	{
		Watch.World = &World;
		Watch.Second = nullptr;
		Watch.BeganAt = FPlatformTime::Seconds();
		Watch.NextRead = 0.0;
		Watch.LastPicture = 0;
		Watch.NextState = 0;
		Watch.bIsDone = false;
		++Watch.Load;
	}

	/** A capture component of its own: its first pictures are taken now, long after the start. */
	void TakeSecond(ACPPGameState& GameState)
	{
		UMinimapTerrainCaptureComponent* const Second = NewObject<UMinimapTerrainCaptureComponent>(&GameState);
		Second->RegisterComponent();
		Watch.Second = Second;
	}

	void Look(ACPPGameState& GameState, const double Seconds)
	{
		if (Watch.NextState < UE_ARRAY_COUNT(StateTimes) && Seconds >= StateTimes[Watch.NextState])
		{
			++Watch.NextState;
			UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW map_picture load=%d t=%.1f state | %s"), Watch.Load, Seconds, *DescribeLoading());
		}
		FImage Image;
		const UMinimapTerrainCaptureComponent* const First = GameState.GetMinimapTerrainCaptureComponent();
		if (Seconds >= Watch.NextRead && Seconds < SecondCaptureAt && IsValid(First))
		{
			Watch.NextRead = Seconds + ReadEverySeconds;
			if (TryReadNew(*First, Image))
			{
				Save(Image, Seconds, TEXT("player"));
			}
		}
		if (Seconds >= SecondCaptureAt && not Watch.Second.IsValid())
		{
			TakeSecond(GameState);
		}
		if (Seconds >= SecondReadAt && Watch.Second.IsValid())
		{
			Watch.bIsDone = true;
			(void)TryReadNew(*Watch.Second, Image);
			Save(Image, Seconds, TEXT("second"));
			Watch.Second->DestroyComponent();
		}
	}

	bool Tick(const float)
	{
		UWorld* const World = Watch.Instance.IsValid() ? Watch.Instance->GetWorld() : nullptr;
		if (not IsValid(World) || not World->HasBegunPlay() || not IsValid(AWarsawDirector::Get(World)))
		{
			return true;
		}
		if (Watch.World.Get() != World)
		{
			BeginLoad(*World);
		}
		ACPPGameState* const GameState = World->GetGameState<ACPPGameState>();
		if (IsValid(GameState) && not Watch.bIsDone)
		{
			Look(*GameState, FPlatformTime::Seconds() - Watch.BeganAt);
		}
		return true;
	}
}

void WarsawMapPicture::Start(UGameInstance& Instance)
{
	using namespace WarsawMapPicturePrivate;
	if (UE_BUILD_SHIPPING || not FParse::Value(FCommandLine::Get(), Switch, Watch.Name))
	{
		return;
	}
	Watch.Instance = &Instance;
	Watch.Handle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&Tick), PollSeconds);
}

void WarsawMapPicture::Stop()
{
	using namespace WarsawMapPicturePrivate;
	FTSTicker::GetCoreTicker().RemoveTicker(Watch.Handle);
	Watch = FWatch();
}
