#include "RTS_Survival/Units/PurpleDeath/Merge/Tests/PDMergePair.h"

#if RTS_WITH_MAP_TESTS
#include "Async/Async.h"
#include "Camera/CameraTypes.h"
#include "Components/StaticMeshComponent.h"
#include "Containers/Queue.h"
#include "CoreGlobals.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "RenderGraphUtils.h"
#include "Rendering/SlateRenderer.h"
#include "RenderingThread.h"
#include "RHIGPUReadback.h"
#include "RHISurfaceDataConversion.h"
#include "SceneView.h"
#include "SceneViewExtension.h"
#include "Widgets/SWindow.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/View/PDMergeGiftFrame.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDRam.h"

DEFINE_LOG_CATEGORY_STATIC(LogPDMergeGuestFan, Log, All);

namespace PDMergeGuestFanCapture
{
	constexpr float WarningFirst = 0.180f;
	constexpr float PeakFirst = 0.043f;
	constexpr float PeakLast = 0.105f;
	constexpr float StrikeBucket = 0.020f;
	constexpr float StrikeEnd = 0.300f;
	constexpr float AftermathFirst = 0.450f;
	constexpr float AftermathLast = 1.500f;
	constexpr int32 MaxPendingReadbacks = 8;
	constexpr TCHAR FanMesh[] = TEXT("/Game/RTS_Survival/Units/PurpleDeath/Merge/Art/Gifts/SM_PDMerge_TornRidges.SM_PDMerge_TornRidges");

	struct FOptions
	{
		FString Label;
		FString Attempt;
		bool bRequested = false;
		bool bValid = false;
	};

	const FOptions& Options()
	{
		static const FOptions Result = []
		{
			FOptions Parsed;
			const TCHAR* CommandLine = FCommandLine::Get();
			Parsed.bRequested = FParse::Param(CommandLine, TEXT("PDMergeGuestFanCapture"));
			if (Parsed.bRequested)
			{
				FParse::Value(CommandLine, TEXT("PDMergeGuestFanLabel="), Parsed.Label);
				FParse::Value(CommandLine, TEXT("PDMergeGuestFanAttempt="), Parsed.Attempt);
				const auto IsDigit = [](TCHAR Character) { return Character >= TEXT('0') && Character <= TEXT('9'); };
				Parsed.bValid = (Parsed.Label == TEXT("warm") || Parsed.Label == TEXT("score"))
					&& Parsed.Attempt.Len() == 2 && IsDigit(Parsed.Attempt[0]) && IsDigit(Parsed.Attempt[1]);
			}
			return Parsed;
		}();
		return Result;
	}

	enum class EPhoto : uint8 { Warning, Strike, Aftermath };

	const TCHAR* PhotoName(const EPhoto Kind)
	{
		switch (Kind)
		{
		case EPhoto::Warning: return TEXT("warning");
		case EPhoto::Strike: return TEXT("strike");
		case EPhoto::Aftermath: return TEXT("aftermath");
		}
		return TEXT("invalid");
	}

	struct FSample
	{
		uint64 Frame = 0;
		uint32 Serial = 0;
		int32 AgeUs = 0;
		int32 EventUs = 0;
		EPhoto Kind = EPhoto::Warning;
	};

	struct FPhoto
	{
		FSample Sample;
		FIntPoint Size = FIntPoint::ZeroValue;
		TArray<FColor> Pixels;
		const TCHAR* Error = nullptr;
		EPixelFormat Format = PF_Unknown;
	};

	struct FReadback
	{
		FReadback(const FSample& InSample, const FRDGTexture& BackBuffer)
			: Sample(InSample), Size(BackBuffer.Desc.Extent), Format(BackBuffer.Desc.Format),
			  Buffer(FName(TEXT("PDMergeGuestFan")))
		{
		}

		FSample Sample;
		FIntPoint Size;
		EPixelFormat Format;
		FRHIGPUTextureReadback Buffer;

		FPhoto ReadPixels()
		{
			FPhoto Photo;
			Photo.Sample = Sample;
			Photo.Size = Size;
			Photo.Format = Format;
			int32 Stride = 0;
			int32 BufferHeight = 0;
			const FColor* Mapped = static_cast<const FColor*>(Buffer.Lock(Stride, &BufferHeight));
			if (Mapped && Stride >= Size.X && BufferHeight >= Size.Y)
			{
				Photo.Pixels.SetNumUninitialized(Size.X * Size.Y);
				for (int32 Row = 0; Row < Size.Y; ++Row)
				{
					FMemory::Memcpy(Photo.Pixels.GetData() + Row * Size.X, Mapped + Row * Stride, Size.X * sizeof(FColor));
				}
			}
			else
			{
				Photo.Error = TEXT("guest_fan_invalid_readback");
			}
			if (Mapped)
			{
				Buffer.Unlock();
			}
			return Photo;
		}
	};

	struct FRenderCapture
	{
		explicit FRenderCapture(const SWindow& InWindow) : Window(&InWindow) {}

		const SWindow* const Window;
		TOptional<FSample> Request;
		TArray<TUniquePtr<FReadback>> Pending;
		TQueue<FPhoto, EQueueMode::Spsc> Completed;

		void Reject(const FSample& Sample, const TCHAR* Reason)
		{
			FPhoto Failure;
			Failure.Sample = Sample;
			Failure.Error = Reason;
			Completed.Enqueue(MoveTemp(Failure));
		}

		void Draw(FRDGBuilder& Graph, SWindow& DrawWindow, FRDGTexture* BackBuffer)
		{
			if (&DrawWindow != Window)
			{
				return;
			}
			for (int32 Index = Pending.Num() - 1; Index >= 0; --Index)
			{
				if (Pending[Index]->Buffer.IsReady())
				{
					Completed.Enqueue(Pending[Index]->ReadPixels());
					Pending.RemoveAtSwap(Index, 1, EAllowShrinking::No);
				}
			}
			if (not Request.IsSet())
			{
				return;
			}
			const FSample Sample = Request.GetValue();
			Request.Reset();
			if (Sample.Frame != GFrameCounterRenderThread)
			{
				Reject(Sample, TEXT("guest_fan_no_backbuffer_for_sample_frame"));
				return;
			}
			if (not BackBuffer || BackBuffer->Desc.Extent.X <= 0 || BackBuffer->Desc.Extent.Y <= 0
				|| (BackBuffer->Desc.Format != PF_B8G8R8A8 && BackBuffer->Desc.Format != PF_R8G8B8A8
					&& BackBuffer->Desc.Format != PF_A2B10G10R10))
			{
				Reject(Sample, TEXT("guest_fan_requires_sdr_backbuffer"));
				return;
			}
			if (Pending.Num() == MaxPendingReadbacks)
			{
				Reject(Sample, TEXT("guest_fan_readback_queue_full"));
				return;
			}
			FReadback& Readback = *Pending.Add_GetRef(MakeUnique<FReadback>(Sample, *BackBuffer));
			AddEnqueueCopyPass(Graph, &Readback.Buffer, BackBuffer);
		}
	};

	class FView final : public FSceneViewExtensionBase
	{
	public:
		FView(const FAutoRegister& Auto, ACPPController& InController, FViewport& InViewport,
		      const FVector& InLocation, const FRotator& InRotation, TFunction<void(const FSceneView&)> InObserve)
			: FSceneViewExtensionBase(Auto), M_Controller(&InController), M_Viewport(&InViewport),
			  M_Location(InLocation), M_Rotation(InRotation), M_Observe(MoveTemp(InObserve))
		{
		}

		void SetupViewPoint(APlayerController* Player, FMinimalViewInfo& View) override
		{
			if (Player == M_Controller.Get())
			{
				View.Location = M_Location;
				View.Rotation = M_Rotation;
				View.FOV = 60.f;
				View.ProjectionMode = ECameraProjectionMode::Perspective;
				View.bConstrainAspectRatio = false;
			}
		}

		void SetupViewFamily(FSceneViewFamily&) override {}
		void SetupView(FSceneViewFamily&, FSceneView&) override {}

		void BeginRenderViewFamily(FSceneViewFamily& Family) override
		{
			if (Family.RenderTarget == M_Viewport && not Family.Views.IsEmpty())
			{
				M_Observe(*Family.Views[0]);
			}
		}

	protected:
		bool IsActiveThisFrame_Internal(const FSceneViewExtensionContext& Context) const override
		{
			return Context.Viewport == M_Viewport;
		}

	private:
		TWeakObjectPtr<ACPPController> M_Controller;
		FViewport* M_Viewport;
		FVector M_Location;
		FRotator M_Rotation;
		TFunction<void(const FSceneView&)> M_Observe;
	};

	struct FSeries
	{
		float LastAge = -1.f;
		float LastEvent = -1.f;
		int32 LastBucket = INDEX_NONE;
		int32 Requested = 0;
		int32 Written = 0;
		int32 SavedStrike = 0;
		bool bRequestedWarning = false;
		bool bReleased = false;
		bool bRequestedAftermath = false;
		bool bSavedWarning = false;
		bool bSavedPeak = false;
		bool bSavedAftermath = false;
	};

	struct FWrite
	{
		FSample Sample;
		FIntPoint Size;
		FString File;
		TFuture<bool> Result;
	};

	bool SavePhoto(const FString& Path, FPhoto& Photo)
	{
		if (Photo.Format == PF_A2B10G10R10)
		{
			TArray<FColor> Converted;
			Converted.SetNumUninitialized(Photo.Pixels.Num());
			ConvertRawR10G10B10A2DataToFColor(Photo.Size.X, Photo.Size.Y,
				reinterpret_cast<uint8*>(Photo.Pixels.GetData()), Photo.Size.X * sizeof(FColor), Converted.GetData());
			Photo.Pixels = MoveTemp(Converted);
		}
		for (FColor& Pixel : Photo.Pixels)
		{
			if (Photo.Format == PF_R8G8B8A8)
			{
				Swap(Pixel.R, Pixel.B);
			}
			Pixel.A = 255;
		}
		TArray64<uint8> Encoded;
		FImageUtils::PNGCompressImageArray(Photo.Size.X, Photo.Size.Y, TArrayView64<const FColor>(Photo.Pixels), Encoded);
		return not Encoded.IsEmpty() && FFileHelper::SaveArrayToFile(Encoded, *Path, &IFileManager::Get(), FILEWRITE_NoReplaceExisting);
	}
}

struct FPDMergeGuestFanCapture
{
	TSharedPtr<PDMergeGuestFanCapture::FView> View;
	TSharedPtr<PDMergeGuestFanCapture::FRenderCapture> Render;
	FDelegateHandle DrawHandle;
	PDMergeGuestFanCapture::FSeries Series[2];
	TArray<PDMergeGuestFanCapture::FWrite> Writes;
	FString Directory;
	const TCHAR* Failure = nullptr;
	uint64 LastDrawFrame = MAX_uint64;
	uint32 LastSerial = 0;

	void Collect(uint64 HostKey, uint32 Epoch);
	void Request(const PDMergeGuestFanCapture::FSample& Sample);
	void Observe(const PDMergeView::FGiftFrame& Frame, uint64 HostKey, uint32 Epoch);
	void StartWrite(PDMergeGuestFanCapture::FPhoto&& Photo);
};

void FPDMergeGuestFanCapture::StartWrite(PDMergeGuestFanCapture::FPhoto&& Photo)
{
	using namespace PDMergeGuestFanCapture;
	const FSample Sample = Photo.Sample;
	const FString File = FString::Printf(TEXT("fan_%u_%s_%llu.png"), Sample.Serial, PhotoName(Sample.Kind), Sample.Frame);
	const FString Path = Directory / File;
	const FIntPoint Size = Photo.Size;
	Writes.Add({Sample, Size, File, Async(EAsyncExecution::ThreadPool, [Path, Photo = MoveTemp(Photo)]() mutable
	{
		return SavePhoto(Path, Photo);
	})});
}

void FPDMergeGuestFanCapture::Collect(const uint64 HostKey, const uint32 Epoch)
{
	using namespace PDMergeGuestFanCapture;
	FPhoto Photo;
	while (Render->Completed.Dequeue(Photo))
	{
		if (Photo.Error)
		{
			Failure = Photo.Error;
			return;
		}
		StartWrite(MoveTemp(Photo));
	}
	for (int32 Index = Writes.Num() - 1; Index >= 0; --Index)
	{
		FWrite& Write = Writes[Index];
		if (not Write.Result.IsReady())
		{
			continue;
		}
		if (not Write.Result.Get())
		{
			Failure = TEXT("guest_fan_png_write_failed");
			return;
		}
		const FSample& Sample = Write.Sample;
		FSeries& Shot = Series[Sample.Serial - 1];
		++Shot.Written;
		Shot.bSavedWarning |= Sample.Kind == EPhoto::Warning;
		Shot.SavedStrike += Sample.Kind == EPhoto::Strike ? 1 : 0;
		Shot.bSavedPeak |= Sample.Kind == EPhoto::Strike && Sample.EventUs >= FMath::RoundToInt(PeakFirst * 1.e6f)
			&& Sample.EventUs <= FMath::RoundToInt(PeakLast * 1.e6f);
		Shot.bSavedAftermath |= Sample.Kind == EPhoto::Aftermath;
		UE_LOG(LogPDMergeGuestFan, Display, TEXT("PD_MERGE_GUEST_FAN image label=%s attempt=%s epoch=%u host_key=%llu serial=%u phase=%d kind=%s frame=%llu age_us=%d event_us=%d width=%d height=%d file=%s"),
			*Options().Label, *Options().Attempt, Epoch, HostKey, Sample.Serial, Sample.Kind == EPhoto::Warning ? 0 : 1,
			PhotoName(Sample.Kind), Sample.Frame, Sample.AgeUs, Sample.EventUs, Write.Size.X, Write.Size.Y, *Write.File);
		Writes.RemoveAtSwap(Index, 1, EAllowShrinking::No);
	}
}

void FPDMergeGuestFanCapture::Request(const PDMergeGuestFanCapture::FSample& Sample)
{
	using namespace PDMergeGuestFanCapture;
	++Series[Sample.Serial - 1].Requested;
	ENQUEUE_RENDER_COMMAND(PDMergeGuestFanRequest)([Device = Render, Sample](FRHICommandListImmediate&)
	{
		if (Device->Request.IsSet())
		{
			Device->Reject(Device->Request.GetValue(), TEXT("guest_fan_sample_frame_not_presented"));
		}
		Device->Request = Sample;
	});
}

void FPDMergeGuestFanCapture::Observe(const PDMergeView::FGiftFrame& Frame, const uint64 HostKey, const uint32 Epoch)
{
	using namespace PDMergeGuestFanCapture;
	if (Frame.Serial < 1 || Frame.Serial > 2 || Frame.Serial < LastSerial || Frame.Serial > LastSerial + 1
		|| (Frame.Phase != 0 && Frame.Phase != 1) || not FMath::IsFinite(Frame.Age) || not FMath::IsFinite(Frame.EventAge)
		|| Frame.Age < 0.f || Frame.EventAge < 0.f)
	{
		Failure = TEXT("guest_fan_unexpected_serial_phase_or_age");
		return;
	}
	LastSerial = Frame.Serial;
	FSeries& Shot = Series[Frame.Serial - 1];
	if (Frame.Age < Shot.LastAge || Frame.EventAge < Shot.LastEvent || (Frame.Phase == 0 && Shot.bReleased))
	{
		Failure = TEXT("guest_fan_release_restarted_or_timer_rewound");
		return;
	}
	Shot.LastAge = Frame.Age;
	Shot.LastEvent = Frame.EventAge;
	FSample Sample{GFrameCounter, Frame.Serial, FMath::RoundToInt(Frame.Age * 1.e6f), FMath::RoundToInt(Frame.EventAge * 1.e6f)};
	if (Frame.Phase == 0)
	{
		if (not Shot.bRequestedWarning && Frame.Age >= WarningFirst)
		{
			Shot.bRequestedWarning = true;
			Request(Sample);
		}
		return;
	}
	if (not Shot.bReleased)
	{
		Shot.bReleased = true;
		UE_LOG(LogPDMergeGuestFan, Display, TEXT("PD_MERGE_GUEST_FAN release label=%s attempt=%s epoch=%u host_key=%llu serial=%u frame=%llu event_us=%d mesh=%s"),
			*Options().Label, *Options().Attempt, Epoch, HostKey, Frame.Serial, Sample.Frame, Sample.EventUs, FanMesh);
	}
	if (Frame.EventAge < StrikeEnd)
	{
		const int32 Bucket = FMath::FloorToInt(Frame.EventAge / StrikeBucket);
		if (Bucket > Shot.LastBucket)
		{
			Shot.LastBucket = Bucket;
			Sample.Kind = EPhoto::Strike;
			Request(Sample);
		}
	}
	else if (not Shot.bRequestedAftermath && Frame.EventAge >= AftermathFirst && Frame.EventAge <= AftermathLast)
	{
		Shot.bRequestedAftermath = true;
		Sample.Kind = EPhoto::Aftermath;
		Request(Sample);
	}
}

void UPDMergePair::TickGuestFanCapture(ACPPController& Controller)
{
	using namespace PDMergeGuestFanCapture;
	if (bM_Host || not Options().bRequested)
	{
		return;
	}
	if (M_Case != TEXT("Cast") || UsesSpring() || not Options().bValid || not FApp::CanEverRender())
	{
		Finish(TEXT("guest_fan_requires_rendered_cast_with_valid_label_and_no_spring"));
		return;
	}
	if (M_GuestFanCapture)
	{
		M_GuestFanCapture->Collect(M_Lanes[0].Keys[0], M_Epoch);
		if (M_GuestFanCapture->Failure)
		{
			Finish(M_GuestFanCapture->Failure);
		}
		return;
	}
	const APDRam* Ram = Cast<APDRam>(M_Lanes[0].Actors[0].Get());
	UGameViewportClient* ViewportClient = GetWorld()->GetGameViewport();
	FViewport* Viewport = ViewportClient ? ViewportClient->Viewport : nullptr;
	const TSharedPtr<SWindow> Window = ViewportClient ? ViewportClient->GetWindow() : nullptr;
	FSlateRenderer* Renderer = FSlateApplication::IsInitialized() ? FSlateApplication::Get().GetRenderer() : nullptr;
	if (not IsValid(Ram) || not Viewport || not Window || not Renderer)
	{
		return;
	}
	const FString Directory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()
		/ FString::Printf(TEXT("PurpleFaction/merge/lead/evidence_25/guest_fan_%s_%s"), *Options().Label, *Options().Attempt));
	IFileManager& Files = IFileManager::Get();
	if (Files.DirectoryExists(*Directory) || not Files.MakeDirectory(*Directory, true))
	{
		Finish(TEXT("guest_fan_output_directory_exists_or_unwritable"));
		return;
	}
	constexpr double CameraDistanceCm = 3500.0;
	const FRotator Rotation(-45.0, 0.0, 0.0);
	const FVector Focus = Ram->GetActorLocation() + FVector(-360., 810., -140.);
	const FVector Location = Focus - Rotation.Vector() * CameraDistanceCm;
	M_GuestFanCapture = MakeShared<FPDMergeGuestFanCapture>();
	FPDMergeGuestFanCapture& Capture = *M_GuestFanCapture;
	Capture.Directory = Directory;
	Capture.Render = MakeShared<FRenderCapture>(*Window);
	Capture.DrawHandle = Renderer->OnAddBackBufferReadyToPresentPass().AddLambda(
		[Device = Capture.Render](FRDGBuilder& Graph, SWindow& DrawWindow, FRDGTexture* BackBuffer)
		{
			Device->Draw(Graph, DrawWindow, BackBuffer);
		});
	const TWeakObjectPtr<UPDMergePair> Pair(this);
	Capture.View = FSceneViewExtensions::NewExtension<FView>(Controller, *Viewport, Location, Rotation, [Pair](const FSceneView& DrawView)
	{
		if (UPDMergePair* Live = Pair.Get())
		{
			Live->SampleGuestFanBeforeDraw(DrawView);
		}
	});
	UE_LOG(LogPDMergeGuestFan, Display, TEXT("PD_MERGE_GUEST_FAN camera label=%s attempt=%s epoch=%u host_key=%llu frame=%llu distance_cm=3500 pitch=-45 yaw=0 fov=60 x=%.3f y=%.3f z=%.3f"),
		*Options().Label, *Options().Attempt, M_Epoch, M_Lanes[0].Keys[0], GFrameCounter, Location.X, Location.Y, Location.Z);
}

void UPDMergePair::SampleGuestFanBeforeDraw(const FSceneView& DrawView)
{
	using namespace PDMergeGuestFanCapture;
	FPDMergeGuestFanCapture* Capture = M_GuestFanCapture.Get();
	AActor* Ram = M_Lanes[0].Actors[0].Get();
	if (not Capture || Capture->Failure || not IsValid(Ram) || Capture->LastDrawFrame == GFrameCounter)
	{
		return;
	}
	Capture->LastDrawFrame = GFrameCounter;
	PDMergeView::FGiftFrame Frame;
	if (not PDMergeView::ReadGiftFrame(*Ram, Frame))
	{
		return;
	}
	const UStaticMeshComponent* Component = Frame.Mesh.Get();
	const UStaticMesh* Mesh = IsValid(Component) ? Component->GetStaticMesh() : nullptr;
	if (not IsValid(Mesh) || Mesh->GetPathName() != FanMesh)
	{
		Capture->Failure = TEXT("guest_fan_wrong_registered_mesh");
		return;
	}
	// Project the active camera, not an assumed FOV. The mesh's culling box includes
	// buried WPO vertices, so enclose the entire visible 6 m sector and raised talons.
	const FIntRect Rect = DrawView.UnscaledViewRect;
	FBox2D Screen(ForceInit);
	const auto ProjectBox = [&](const FVector& Centre, const FVector& Extent)
	{
		for (int32 Corner = 0; Corner < 8; ++Corner)
		{
			const FVector Point = Centre + Extent * FVector(Corner & 1 ? 1 : -1,
				Corner & 2 ? 1 : -1, Corner & 4 ? 1 : -1);
			FVector2D Pixel;
			if (not FSceneView::ProjectWorldToScreen(Point, Rect, DrawView.ViewMatrices.GetViewProjectionMatrix(), Pixel))
			{
				return false;
			}
			Screen += FVector2D((Pixel.X - Rect.Min.X) / Rect.Width(), (Pixel.Y - Rect.Min.Y) / Rect.Height());
		}
		return true;
	};
	const FVector FanCentre = Component->GetComponentLocation() + Component->GetForwardVector() * 300.;
	const FVector FanExtent = Component->GetForwardVector().GetAbs() * 300.
		+ Component->GetRightVector().GetAbs() * 425. + FVector(0., 0., 125.);
	FVector Origin, Extent;
	Ram->GetActorBounds(true, Origin, Extent);
	bool bProjected = Rect.Width() == 1920 && Rect.Height() == 1080
		&& ProjectBox(FanCentre + FVector(0., 0., 65.), FanExtent) && ProjectBox(Origin, Extent);
	int32 Bodies = 0;
	for (const FBody& Body : M_Lanes[0].Originals[2])
	{
		if (const AActor* Soldier = Body.Actor.Get())
		{
			Soldier->GetActorBounds(true, Origin, Extent);
			bProjected &= not Soldier->IsHidden() && ProjectBox(Origin, Extent);
			++Bodies;
		}
	}
	const bool bClear = bProjected && Bodies == 6 && Screen.Min.X >= .10 && Screen.Max.X <= .76
		&& Screen.Min.Y >= .06 && Screen.Max.Y <= .59;
	UE_LOG(LogPDMergeGuestFan, Display, TEXT("PD_FAN_PROJECTION frame=%llu serial=%u size=%dx%d bodies=%d min=(%.4f,%.4f) max=(%.4f,%.4f) clear=%d"),
		GFrameCounter, Frame.Serial, Rect.Width(), Rect.Height(), Bodies, Screen.Min.X, Screen.Min.Y,
		Screen.Max.X, Screen.Max.Y, bClear);
	if (not bClear)
	{
		Capture->Failure = TEXT("guest_fan_projection_outside_clear_view");
		return;
	}
	Capture->Observe(Frame, M_Lanes[0].Keys[0], M_Epoch);
}

const TCHAR* UPDMergePair::GuestFanCaptureFailure() const
{
	using namespace PDMergeGuestFanCapture;
	if (bM_Host || not Options().bRequested)
	{
		return nullptr;
	}
	const FPDMergeGuestFanCapture* Capture = M_GuestFanCapture.Get();
	if (not Capture)
	{
		return TEXT("guest_fan_missing_rendered_camera");
	}
	if (Capture->Failure)
	{
		return Capture->Failure;
	}
	for (const FSeries& Series : Capture->Series)
	{
		if (not Series.bReleased || Series.SavedStrike < 2 || not Series.bSavedPeak)
		{
			return TEXT("guest_fan_missing_replicated_impact_or_near_peak_frames");
		}
		if (not Series.bSavedWarning || not Series.bSavedAftermath || Series.Requested != Series.Written)
		{
			return TEXT("guest_fan_missing_warning_aftermath_or_png_readback");
		}
	}
	return nullptr;
}

void UPDMergePair::ReleaseGuestFanCapture()
{
	if (not M_GuestFanCapture)
	{
		return;
	}
	FSlateRenderer* Renderer = FSlateApplication::IsInitialized() ? FSlateApplication::Get().GetRenderer() : nullptr;
	if (Renderer)
	{
		Renderer->OnAddBackBufferReadyToPresentPass().Remove(M_GuestFanCapture->DrawHandle);
	}
	// Any already-built RDG readback pass can still point into this state.
	ENQUEUE_RENDER_COMMAND(PDMergeGuestFanRelease)([Device = M_GuestFanCapture->Render](FRHICommandListImmediate&)
	{
		(void)Device;
	});
	M_GuestFanCapture.Reset();
}
#endif
