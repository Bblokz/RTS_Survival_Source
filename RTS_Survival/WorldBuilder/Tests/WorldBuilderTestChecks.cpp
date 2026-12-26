// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderTestChecks.h"

#if RTS_WITH_MAP_TESTS

#include "ActiveSound.h"
#include "AudioDevice.h"
#include "AudioThread.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/AudioComponent.h"
#include "Components/DecalComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/TextBlock.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/DamageType.h"
#include "ImageUtils.h"
#include "LandscapeProxy.h"
#include "Materials/Material.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/WorldBuilder/Sounds/WorldBuilderOwnSoundWave.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "RTS_Survival/GameUI/Portrait/PortraitWidget/W_Portrait.h"
#include "RTS_Survival/Player/Camera/CameraPawn.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/Camera/CameraController/PlayerCameraController.h"
#include "RTS_Survival/Player/PortraitManager/PortraitManager.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderMapLibrary.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderLight.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"
#include "UObject/UObjectIterator.h"
#include "UnrealClient.h"

namespace WorldBuilderTestChecksPrivate
{
	const TCHAR* const ShotsArgument = TEXT("RTSWorldBuilderShots=");
	constexpr double TraceHalfHeightCm = 30000.0;
	constexpr double SampleStepCm = 1700.0;
	constexpr float GroundToleranceCm = 2.f;
	constexpr float DeadlyDamage = 1.0e7f;

	void SaveCapturedPicture(const int32 Width, const int32 Height, const TArray<FColor>& Pixels)
	{
		FImageUtils::SaveImageByExtension(*FScreenshotRequest::GetFilename(), FImageView(Pixels.GetData(), Width, Height));
	}
}

bool WorldBuilderTestChecks::FGroundResult::GetIsGood() const
{
	return Samples > 0 && Misses == 0 && LargestErrorCm < WorldBuilderTestChecksPrivate::GroundToleranceCm;
}

FString WorldBuilderTestChecks::FGroundResult::ToString() const
{
	return FString::Printf(TEXT("%d samples, %d missed, largest error %.2f cm"), Samples, Misses, LargestErrorCm);
}

WorldBuilderTestChecks::FGroundResult WorldBuilderTestChecks::MeasureGround(const UWorld& World,
                                                                            const UWorldBuilderTerrain& Terrain)
{
	using namespace WorldBuilderTestChecksPrivate;
	const FBox Bounds = Terrain.GetWorldBounds();
	FGroundResult Result;
	// A headquarters has a deck that stands in the way of this trace; only the ground counts here.
	FCollisionQueryParams Params;
	const auto FindGround = [&World, &Params](FHitResult& Hit, const double X, const double Y)
	{
		while (World.LineTraceSingleByChannel(Hit, FVector(X, Y, TraceHalfHeightCm), FVector(X, Y, -TraceHalfHeightCm),
		                                      COLLISION_TRACE_LANDSCAPE, Params))
		{
			const AActor* const Actor = Hit.GetActor();
			if (not IsValid(Actor) || Actor->IsA<ALandscapeProxy>())
			{
				return true;
			}
			Params.AddIgnoredActor(Actor);
		}
		return false;
	};
	for (double X = Bounds.Min.X + SampleStepCm * 0.5; X < Bounds.Max.X; X += SampleStepCm)
	{
		for (double Y = Bounds.Min.Y + SampleStepCm * 0.5; Y < Bounds.Max.Y; Y += SampleStepCm)
		{
			FHitResult Hit;
			++Result.Samples;
			if (not FindGround(Hit, X, Y))
			{
				++Result.Misses;
				continue;
			}
			const float Error = static_cast<float>(Hit.ImpactPoint.Z) - Terrain.GetGroundZ(FVector(X, Y, 0.0));
			Result.LargestErrorCm = FMath::Max(Result.LargestErrorCm, FMath::Abs(Error));
		}
	}
	return Result;
}

bool WorldBuilderTestChecks::GetIsVisible(const AActor* const Actor)
{
	bool bHasMesh = false;
	if (not IsValid(Actor))
	{
		return bHasMesh;
	}
	constexpr bool bIncludeChildActors = true;
	Actor->ForEachComponent<UMeshComponent>(bIncludeChildActors, [&bHasMesh](const UMeshComponent* Mesh)
	{
		const UInstancedStaticMeshComponent* const Instanced = Cast<UInstancedStaticMeshComponent>(Mesh);
		const bool bHasPieces = not Instanced || Instanced->GetInstanceCount() > 0;
		// The engine measures the plants of a patch only when it can draw them.
		const bool bHasSize = Mesh->Bounds.SphereRadius > 1.0 || (Instanced && not FApp::CanEverRender());
		bHasMesh |= Mesh->IsVisible() && bHasPieces && bHasSize;
	});
	const UDecalComponent* const Decal = Actor->FindComponentByClass<UDecalComponent>();
	return bHasMesh || (IsValid(Decal) && Decal->IsVisible() && IsValid(Decal->GetDecalMaterial()));
}

FString WorldBuilderTestChecks::ListMissingObjects(const FWorldBuilderDocument& Document,
                                                   const TArray<TWeakObjectPtr<AActor>>& Actors)
{
	FString Missing;
	for (int32 Index = 0; Index < Document.Objects.Num(); ++Index)
	{
		const FName CatalogId = Document.Objects[Index].CatalogId;
		const FWorldBuilderCatalogEntry* const Entry = UWorldBuilderCatalog::Get()->FindEntry(CatalogId);
		const bool bIsExpected = not Entry || not Entry->GetHasOwner();
		const AActor* const Actor = Actors.IsValidIndex(Index) ? Actors[Index].Get() : nullptr;
		if (bIsExpected && not GetIsVisible(Actor))
		{
			Missing += CatalogId.ToString() + TEXT(" ");
		}
	}
	return Missing;
}

TSharedPtr<FWorldBuilderDocument> WorldBuilderTestChecks::LoadMapNamed(const FString& Name)
{
	const TArray<FWorldBuilderMapFile> Files = WorldBuilderMapLibrary::ListMaps();
	const FWorldBuilderMapFile* const File = Files.FindByPredicate([&Name](const FWorldBuilderMapFile& Each)
	{
		return Each.Header.Name == Name;
	});
	FText Error;
	return File ? WorldBuilderMapLibrary::Load(File->FilePath, Error) : nullptr;
}

int32 WorldBuilderTestChecks::CountLampsAtStart(const FWorldBuilderDocument& Document)
{
	const bool bShowsAll = Document.Header.Type == EWorldBuilderMapType::Skirmish;
	return Document.Lamps.FilterByPredicate([bShowsAll](const FWorldBuilderLamp& Lamp) { return bShowsAll || not Lamp.bIsOffAtStart; }).Num();
}

int32 WorldBuilderTestChecks::CountFogAtStart(const FWorldBuilderDocument& Document)
{
	const bool bShowsAll = Document.Header.Type == EWorldBuilderMapType::Skirmish;
	return Document.Fog.FilterByPredicate([bShowsAll](const FWorldBuilderFog& Square) { return bShowsAll || not Square.bIsHiddenAtStart; }).Num();
}

int32 WorldBuilderTestChecks::CountActorsOfPlayer(const UWorld& World, const int32 Player)
{
	int32 Count = 0;
	for (TActorIterator<AActor> It(&World); It; ++It)
	{
		const URTSComponent* const Component = It->FindComponentByClass<URTSComponent>();
		Count += IsValid(Component) && Component->GetOwningPlayer() == Player ? 1 : 0;
	}
	return Count;
}

int32 WorldBuilderTestChecks::CountUnitsNear(const UWorld& World, const int32 Player, const FVector2D& Place, const double RadiusCm)
{
	int32 Count = 0;
	for (TActorIterator<AActor> It(&World); It; ++It)
	{
		ASquadController* const Squad = Cast<ASquadController>(*It);
		const bool bIsUnit = IsValid(Squad) || It->IsA<ATankMaster>();
		if (not bIsUnit || FRTSPlayers::GetOwningPlayerOfActor(*It) != Player)
		{
			continue;
		}
		const FVector Location = IsValid(Squad) ? Squad->GetSquadLocation() : It->GetActorLocation();
		Count += FVector2D::Distance(FVector2D(Location), Place) <= RadiusCm ? 1 : 0;
	}
	return Count;
}

void WorldBuilderTestChecks::DestroyUnit(AActor& Unit)
{
	if (ASquadController* const Squad = Cast<ASquadController>(&Unit))
	{
		for (ASquadUnit* const Soldier : Squad->GetSquadUnitsChecked())
		{
			Soldier->TakeDamage(WorldBuilderTestChecksPrivate::DeadlyDamage, FDamageEvent(), nullptr, nullptr);
		}
		return;
	}
	Unit.TakeDamage(WorldBuilderTestChecksPrivate::DeadlyDamage, FDamageEvent(), nullptr, nullptr);
}

bool WorldBuilderTestChecks::FViewResult::GetIsGood() const
{
	constexpr double LowestCm = 500.0;
	constexpr double FlattestPitch = -20.0;
	return HeightCm > LowestCm && Pitch < FlattestPitch;
}

const APawn* WorldBuilderTestChecks::GetPlayerCamera(const UWorld& World)
{
	const ACPPController* const Player = Cast<ACPPController>(World.GetFirstPlayerController());
	return IsValid(Player) ? Player->GetCameraPawn() : nullptr;
}

WorldBuilderTestChecks::FViewResult WorldBuilderTestChecks::MeasureView(const UWorld& World,
                                                                        const UWorldBuilderTerrain& Terrain)
{
	FViewResult Result;
	const APlayerController* const Player = World.GetFirstPlayerController();
	if (not IsValid(Player) || not IsValid(Player->PlayerCameraManager))
	{
		Result.Details = TEXT("no player camera");
		return Result;
	}
	const FVector Location = Player->PlayerCameraManager->GetCameraLocation();
	const FRotator Rotation = Player->PlayerCameraManager->GetCameraRotation();
	Result.HeightCm = Location.Z - Terrain.GetGroundZ(Location);
	Result.Pitch = Rotation.Pitch;
	const AActor* const Target = Player->GetViewTarget();
	const APawn* const Pawn = GetPlayerCamera(World);
	const USpringArmComponent* const Arm = IsValid(Pawn) ? Pawn->FindComponentByClass<USpringArmComponent>() : nullptr;
	Result.Details = FString::Printf(TEXT("camera %s height=%.0f rotation=%s target=%s pawn=%s at %s arm=%.0f socket=%s collides=%d"),
	                                 *Location.ToCompactString(), Result.HeightCm, *Rotation.ToCompactString(),
	                                 *GetNameSafe(Target), *GetNameSafe(Pawn),
	                                 IsValid(Pawn) ? *Pawn->GetActorLocation().ToCompactString() : TEXT("-"),
	                                 IsValid(Arm) ? Arm->TargetArmLength : -1.f,
	                                 IsValid(Arm) ? *Arm->SocketOffset.ToCompactString() : TEXT("-"),
	                                 IsValid(Arm) && Arm->bDoCollisionTest);
	return Result;
}

void WorldBuilderTestChecks::RequestPicture(const FString& File, const bool bShowUI)
{
	static FDelegateHandle SaveHandle;
	if (not SaveHandle.IsValid())
	{
		SaveHandle = UGameViewportClient::OnScreenshotCaptured().AddStatic(&WorldBuilderTestChecksPrivate::SaveCapturedPicture);
	}
	constexpr bool bAddNumber = false;
	FScreenshotRequest::RequestScreenshot(File, bShowUI, bAddNumber);
}

FString WorldBuilderTestChecks::GetShownMessage(const UWorld& World)
{
	const UPlayerPortraitManager* const Portraits = FRTS_Statics::GetPlayerPortraitManager(&World);
	if (not IsValid(Portraits) || not Portraits->GetIsPortraitPlaying())
	{
		return FString();
	}
	const UW_Portrait* const Widget = Portraits->GetHudPortraitWidget();
	// During the fade-in the words are there, but the player cannot read them yet.
	constexpr float ReadableOpacity = 0.99f;
	return IsValid(Widget) && Widget->GetRenderOpacity() >= ReadableOpacity ? Widget->GetShownSubtitleText() : FString();
}

bool WorldBuilderTestChecks::GetIsEndOf(const FString& Shown, const FString& Message)
{
	const FString Words = Shown.TrimStartAndEnd();
	return not Words.IsEmpty() && Message.TrimStartAndEnd().EndsWith(Words);
}

FString WorldBuilderTestChecks::GetSunClouds(const UWorld& World)
{
	const FWorldBuilderDefaultLight Light = WorldBuilderLight::ReadDefaults(World);
	const UDirectionalLightComponent* const Sun = Light.Sun.Get();
	return IsValid(Sun) && IsValid(Sun->LightFunctionMaterial) ? GetNameSafe(Sun->LightFunctionMaterial->GetMaterial()) : FString();
}

TOptional<int32> WorldBuilderTestChecks::CountSoundsInMixer(const UWorld& World, const bool bOnlyOwn)
{
	FAudioDevice* const Mixer = World.GetAudioDeviceRaw();
	if (not Mixer)
	{
		return {};
	}
	int32 Heard = 0;
	const uint32 WorldId = World.GetUniqueID();
	FAudioThread::RunCommandOnAudioThread([Mixer, WorldId, bOnlyOwn, &Heard]
	{
		for (const FActiveSound* const Sound : Mixer->GetActiveSounds())
		{
			const bool bIsHere = Sound && Sound->GetWorldID() == WorldId;
			Heard += bIsHere && (not bOnlyOwn || Cast<UWorldBuilderOwnSoundWave>(Sound->GetSound())) ? 1 : 0;
		}
	});
	FAudioCommandFence Fence;
	Fence.BeginFence();
	Fence.Wait();
	return Heard;
}

bool WorldBuilderTestChecks::GetPlaysOwnSound(UWorld& World, const FWorldBuilderMission& Mission)
{
	if (World.GetAudioDeviceRaw())
	{
		for (TObjectIterator<UAudioComponent> Each; Each; ++Each)
		{
			if (Each->GetWorld() == &World && Each->IsPlaying() && Cast<UWorldBuilderOwnSoundWave>(Each->Sound))
			{
				return true;
			}
		}
		return false;
	}
	// A whole second: a voice has pauses between its words.
	constexpr int32 Blocks = 12;
	constexpr int32 Samples = 4096;
	constexpr float FromSeconds = 0.5f;
	const auto GetIsHeard = [](UWorldBuilderOwnSoundWave& Wave)
	{
		TArray<uint8> Bytes;
		for (int32 Block = 0; Block < Blocks; ++Block)
		{
			if (Wave.OnGeneratePCMAudio(Bytes, Samples) > 0 && Bytes.ContainsByPredicate([](const uint8 Byte) { return Byte != 0; }))
			{
				return true;
			}
		}
		return false;
	};
	for (const FWorldBuilderFilmClip& Clip : Mission.FilmClips)
	{
		const FWorldBuilderOwnSound* const Own = WorldBuilderOwnSounds::Find(Mission.OwnSounds, Clip.SoundId);
		UWorldBuilderOwnSoundWave* const Wave = Own ? UWorldBuilderOwnSoundWave::Make(&World, *Own, FromSeconds) : nullptr;
		if (IsValid(Wave) && GetIsHeard(*Wave))
		{
			return true;
		}
	}
	return false;
}

bool WorldBuilderTestChecks::GetIsShown(const UWorld& World, const UClass& WidgetClass, const FString& Words)
{
	bool bIsFound = false;
	for (TObjectIterator<UUserWidget> Each; Each && not bIsFound; ++Each)
	{
		const bool bIsHere = Each->IsA(&WidgetClass) && Each->GetWorld() == &World && Each->IsInViewport();
		if (not bIsHere || not IsValid(Each->WidgetTree))
		{
			continue;
		}
		Each->WidgetTree->ForEachWidget([&bIsFound, &Words](UWidget* const Part)
		{
			const UTextBlock* const Line = Cast<UTextBlock>(Part);
			bIsFound |= IsValid(Line) && Line->GetText().ToString().Contains(Words, ESearchCase::IgnoreCase);
		});
	}
	return bIsFound;
}

void WorldBuilderTestChecks::StartGame(const UWorld& World)
{
	const APlayerController* const Player = World.GetFirstPlayerController();
	if (not IsValid(Player))
	{
		return;
	}
	UPlayerStartGameControl* const StartControl = Player->FindComponentByClass<UPlayerStartGameControl>();
	if (IsValid(StartControl) && StartControl->GetIsWaitingForPlayerToStart())
	{
		StartControl->PlayerStartedGame();
	}
	// Without a mouse the camera would drift off the base.
	if (UPlayerCameraController* const Camera = Player->FindComponentByClass<UPlayerCameraController>())
	{
		Camera->SetIsEdgeScrollSuppressed(true);
	}
}

void WorldBuilderTestChecks::TakePicture(const FString& Name)
{
	FString Folder;
	if (FParse::Value(FCommandLine::Get(), WorldBuilderTestChecksPrivate::ShotsArgument, Folder))
	{
		constexpr bool bShowUI = true;
		RequestPicture(FPaths::Combine(Folder, Name + TEXT(".png")), bShowUI);
	}
}

#endif
