#include "RTS_Survival/Units/PurpleDeath/Merge/View/PDMergeViewSubsystem.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "RTS_Survival/Game/Net/Vision/RTSVisionBindings.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Units/PurpleDeath/Legs/PDSquadLegsAnimInstance.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/View/PDMergeViewEffects.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDVehicle.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"

namespace PDMergeView
{
	const FName BodyBone(TEXT("body"));
	const FName TrackMesh(TEXT("TrackMesh"));
	const FName ThreadGlow(TEXT("ThreadGlow"));
	const FName GraftGrowth(TEXT("GraftGrowth"));
	constexpr TCHAR SoundFolder[] = TEXT("/Game/RTS_Survival/Environment/PurpleDeathGrowth/Sounds/");
	constexpr TCHAR PunctureSound[] = TEXT("S_PD_Lancet_Strike");
	constexpr TCHAR HalfSound[] = TEXT("S_PD_NestClench");
	constexpr TCHAR CompletionSound[] = TEXT("S_PD_NestClenchDeep");
	constexpr TCHAR AbortSound[] = TEXT("S_PD_VehicleFreed");
	constexpr TCHAR FanSound[] = TEXT("S_PD_Lancet_Warning");
	constexpr TCHAR SpringSound[] = TEXT("S_PD_CordSnap");
	constexpr TCHAR EffectMaterialPath[] =
		TEXT("/Game/RTS_Survival/Units/PurpleDeath/Merge/Art/M_PDMerge_Tell.M_PDMerge_Tell");
	constexpr double CordStart = 0.60;
	constexpr double MidDistance = 3000.0;
	constexpr double FarDistance = 5000.0;
	constexpr double GraftSteadyGlow = 0.85;
	constexpr double GraftSpentGlow = 0.12;
	constexpr double GraftFlashGlow = 2.4;

	USkeletalMeshComponent* VisibleBody(const AActor& Host)
	{
		for (USkeletalMeshComponent* const Mesh : TInlineComponentArray<USkeletalMeshComponent*>(&Host))
		{
			if (IsValid(Mesh) && Mesh->GetFName() == TrackMesh && Mesh->GetBoneIndex(BodyBone) != INDEX_NONE)
			{
				return Mesh;
			}
		}
		return nullptr;
	}

	bool IsShown(AActor& Actor)
	{
		if (Actor.IsHidden() || Actor.IsActorBeingDestroyed())
		{
			return false;
		}
		const FRTSVisionBindings* const Vision = FRTSVisionBindings::Find(Actor.GetWorld());
		return not Vision || Vision->IsTrackedAndShown(Actor);
	}

	bool IsGroundShown(const AActor& Host, const FVector& Point)
	{
		const FRTSVisionBindings* const Vision = FRTSVisionBindings::Find(Host.GetWorld());
		return not Vision || Vision->Visible(FVector2D(Point.X, Point.Y));
	}

	FString SoundPath(const TCHAR* Name)
	{
		return FString::Printf(TEXT("%s%s.%s"), SoundFolder, Name, Name);
	}

	double Pulse(const double Time, const double Now)
	{
		return Time < 0.0 ? 0.0 : FMath::Clamp(1.0 - (Now - Time) / PulseSeconds, 0.0, 1.0);
	}

	double CameraDistanceSquared(const UStaticMeshComponent& Graft)
	{
		const APlayerController* const Player = Graft.GetWorld()->GetFirstPlayerController();
		const APlayerCameraManager* const Camera = IsValid(Player) ? Player->PlayerCameraManager.Get() : nullptr;
		return IsValid(Camera) ? FVector::DistSquared(Camera->GetCameraLocation(), Graft.Bounds.Origin) : -1.0;
	}

	USkeletalMeshComponent* ShownDonor(const FTimeline& Timeline)
	{
		ASquadUnit* const Donor = Timeline.State.FeedingMember.Get();
		if (not IsValid(Donor) || not IsShown(*Donor))
		{
			return nullptr;
		}
		return Donor->GetMesh();
	}

	bool WasShownAtPayment(APDVehicle& Host, const TWeakObjectPtr<ASquadUnit>& Previous,
	                       const TWeakObjectPtr<ASquadUnit>& Seen, const FVector& Tip)
	{
		// Core retires the body before publication. A removed client puppet cannot prove contact visibility.
		const ASquadUnit* const Donor = Previous.Get(true);
		return Donor && Previous.HasSameIndexAndSerialNumber(Seen) && not Donor->IsHidden() && Donor->IsPendingKillPending()
			&& not FRTSNetRole::GetIsConnectedClient(Host) && IsGroundShown(Host, Tip);
	}

	void Lunge(FTimeline& Timeline, USkeletalMeshComponent& Donor, const FVector& Seam, const double Now)
	{
		UPDSquadLegsAnimInstance* const Legs = Cast<UPDSquadLegsAnimInstance>(Donor.GetAnimInstance());
		if (not IsValid(Legs) || not Timeline.TakeLunge(Now))
		{
			return;
		}
		const FPDMergeSnapshot& State = Timeline.State;
		const double EndOfLunge = FMath::Lerp(State.FeedStartSeconds, State.FeedEndSeconds, LungeShare);
		Legs->PlayLunge(Seam, static_cast<float>(FMath::Max(0.0, EndOfLunge - Now)));
	}
}

bool UPDMergeViewSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* const World = Cast<UWorld>(Outer);
	return IsValid(World) && World->IsGameWorld();
}

bool UPDMergeViewSubsystem::IsTickable() const
{
	return Super::IsTickable() && not M_Views.IsEmpty();
}

TStatId UPDMergeViewSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UPDMergeViewSubsystem, STATGROUP_Tickables);
}

void UPDMergeViewSubsystem::LoadArt()
{
	if (bM_LoadedArt)
	{
		return;
	}
	bM_LoadedArt = true;
	M_WalkerGraftMesh = LoadObject<UStaticMesh>(nullptr, PDMergeView::WalkerGraftMeshPath, nullptr, LOAD_NoWarn);
	M_RamGraftMesh = LoadObject<UStaticMesh>(nullptr, PDMergeView::RamGraftMeshPath, nullptr, LOAD_NoWarn);
	M_EffectMaterial = LoadObject<UMaterialInterface>(nullptr, PDMergeView::EffectMaterialPath, nullptr, LOAD_NoWarn);
}

void UPDMergeViewSubsystem::Deinitialize()
{
	for (auto& Pair : M_Views)
	{
		if (APDVehicle* const Host = Pair.Key.Get())
		{
			Host->OnEndPlay.RemoveDynamic(this, &UPDMergeViewSubsystem::OnHostEndPlay);
		}
		DestroyLook(Pair.Value);
	}
	for (const auto& Pair : M_DormantRevisions)
	{
		if (APDVehicle* const Host = Pair.Key.Get())
		{
			Host->OnEndPlay.RemoveDynamic(this, &UPDMergeViewSubsystem::OnHostEndPlay);
		}
	}
	M_Views.Reset();
	M_DormantRevisions.Reset();
	Super::Deinitialize();
}

void UPDMergeViewSubsystem::OnHostEndPlay(AActor* Actor, const EEndPlayReason::Type /*Reason*/)
{
	if (APDVehicle* const Host = Cast<APDVehicle>(Actor))
	{
		if (FHostView* const View = M_Views.Find(Host))
		{
			DestroyLook(*View);
		}
		M_Views.Remove(Host);
		M_DormantRevisions.Remove(Host);
	}
}

void UPDMergeViewSubsystem::DestroyEffect(FHostView& View)
{
	if (UProceduralMeshComponent* const Effect = View.Effect.Get())
	{
		Effect->DestroyComponent();
	}
	View.Effect.Reset();
}

void UPDMergeViewSubsystem::DestroyLook(FHostView& View)
{
	View.Gift.Reset();
	DestroyEffect(View);
	if (UStaticMeshComponent* const Graft = View.Graft.Get())
	{
		Graft->DestroyComponent();
	}
	View.Graft.Reset();
}

void UPDMergeViewSubsystem::HideLook(FHostView& View)
{
	if (UStaticMeshComponent* const Graft = View.Graft.Get(); Graft && Graft->GetVisibleFlag())
	{
		Graft->SetVisibility(false);
	}
	DestroyEffect(View);
	View.SeenDonor.Reset();
	View.bShowMealStrip = false;
}

bool UPDMergeViewSubsystem::HasExpired(const FHostView& View, const double Now)
{
	const FPDMergeSnapshot& State = View.Timeline.State;
	return State.Paid == 0 && State.FeedEndSeconds <= Now && not View.Gift.HasPending();
}

void UPDMergeViewSubsystem::Present(APDVehicle& Host, const FPDMergeSnapshot& Snapshot,
                                   const FPDMergeSettings& Settings, const bool bBaseline)
{
	if (Host.GetIsLyingDead() || not Host.IsUnitAlive() || Host.IsActorBeingDestroyed())
	{
		return;
	}
	const double Now = Host.GetWorld()->GetTimeSeconds();
	uint32* const Dormant = M_DormantRevisions.Find(&Host);
	if (Dormant && not PDMergeView::IsNewerRevision(Snapshot.Revision, *Dormant))
	{
		return;
	}
	const bool bActive = M_Views.Contains(&Host);
	if (not bActive && Snapshot.Paid == 0 && Snapshot.FeedEndSeconds <= Now &&
		Snapshot.Cast.Shape == EPDGiftShape::None)
	{
		if (Dormant)
		{
			*Dormant = Snapshot.Revision;
		}
		return;
	}
	if (not bActive && not Dormant)
	{
		Host.OnEndPlay.AddUniqueDynamic(this, &UPDMergeViewSubsystem::OnHostEndPlay);
	}
	M_DormantRevisions.Remove(&Host);
	FHostView& View = M_Views.FindOrAdd(&Host);
	const FPDMergeSnapshot Previous = View.Timeline.State;
	const PDMergeView::FChanges Changes = View.Timeline.Accept(Snapshot, Now, bBaseline);
	if (not Changes.bAccepted)
	{
		return;
	}
	View.Settings = Settings;
	if (bBaseline)
	{
		View.Growth = View.Timeline.RipeFraction(Settings, Now);
		View.StagePulseTime = -1.0;
		View.LastReady = Snapshot.ReadySeconds <= Now ? Snapshot.ReadySeconds : View.LastReady;
		View.SeenDonor.Reset();
		View.bShowMealStrip = false;
		if (Previous.FeedEndSeconds > 0.0 || Previous.Cast.Serial != Snapshot.Cast.Serial)
		{
			DestroyEffect(View);
		}
	}
	const bool bShown = PDMergeView::IsShown(Host);
	View.Gift.Present(Host, View.Timeline, Settings, Now, bBaseline, bShown);
	if (not bShown)
	{
		View.Growth = View.Timeline.RipeFraction(Settings, Now);
		HideLook(View);
		return;
	}
	PresentChanges(Host, View, Previous, Changes, Now);
}

void UPDMergeViewSubsystem::PresentChanges(APDVehicle& Host, FHostView& View, const FPDMergeSnapshot& Previous,
                                          const PDMergeView::FChanges& Changes, const double Now)
{
	const TWeakObjectPtr<ASquadUnit> PreviousDonor = Previous.FeedingMember;
	ASquadUnit* const Donor = PreviousDonor.Get();
	const bool bDonorShown = (IsValid(Donor) && PDMergeView::IsShown(*Donor)) ||
		(Changes.bMeal && PDMergeView::WasShownAtPayment(Host, PreviousDonor, View.SeenDonor, View.DonorTip));
	if (Changes.bMeal)
	{
		View.bShowMealStrip = bDonorShown && PreviousDonor.HasSameIndexAndSerialNumber(View.SeenDonor)
			&& not View.SeenDonor.IsExplicitlyNull();
	}
	if (Changes.bAbort || (Changes.bMeal && not View.bShowMealStrip))
	{
		View.bShowMealStrip = false;
		View.SeenDonor.Reset();
		DestroyEffect(View);
	}
	PlayChanges(Host, View, Changes, Now, bDonorShown);
}

void UPDMergeViewSubsystem::Spring(APDVehicle& Host, const FVector& Point, const uint32 Serial)
{
	FHostView* const View = M_Views.Find(&Host);
	if (not View || not Host.IsUnitAlive() || Host.GetIsLyingDead())
	{
		return;
	}
	const double Now = Host.GetWorld()->GetTimeSeconds();
	if (not View->Timeline.Spring(Point, Serial, View->Settings, Now))
	{
		return;
	}
	const bool bShown = PDMergeView::IsShown(Host) && PDMergeView::IsGroundShown(Host, Point);
	View->Gift.Spring(Host, View->Timeline, View->Settings, bShown);
	if (bShown)
	{
		Play(Host, PDMergeView::SpringSound, Point, 0.85f);
		return;
	}
	View->Timeline.SpringTime = -1.0;
}

void UPDMergeViewSubsystem::Tick(const float /*DeltaSeconds*/)
{
	const double Now = GetWorld()->GetTimeSeconds();
	for (auto It = M_Views.CreateIterator(); It; ++It)
	{
		APDVehicle* const Host = It.Key().Get();
		if (not IsValid(Host) || Host->IsActorBeingDestroyed())
		{
			It.Value().Gift.Reset();
			It.RemoveCurrent();
			continue;
		}
		FHostView& View = It.Value();
		if (Host->GetIsLyingDead() || not Host->IsUnitAlive())
		{
			if (not UpdateDeath(*Host, View, Now))
			{
				Host->OnEndPlay.RemoveDynamic(this, &UPDMergeViewSubsystem::OnHostEndPlay);
				It.RemoveCurrent();
			}
			continue;
		}
		Update(*Host, View, Now);
		if (HasExpired(View, Now))
		{
			M_DormantRevisions.Add(Host, View.Timeline.State.Revision);
			DestroyLook(View);
			It.RemoveCurrent();
		}
	}
}

void UPDMergeViewSubsystem::Update(APDVehicle& Host, FHostView& View, const double Now)
{
	const bool bShown = PDMergeView::IsShown(Host);
	UpdateStage(Host, View, Now, bShown);
	View.Gift.Update(Host, View.Timeline, View.Settings, Now, bShown);
	USkeletalMeshComponent* const Body = bShown ? PDMergeView::VisibleBody(Host) : nullptr;
	if (not IsValid(Body))
	{
		HideLook(View);
		return;
	}
	const bool bInContact = View.Timeline.ContactFraction(Now) >= 0.0;
	USkeletalMeshComponent* const Donor = bInContact ? PDMergeView::ShownDonor(View.Timeline) : nullptr;
	if (IsValid(Donor))
	{
		View.bShowMealStrip = false;
		View.SeenDonor = View.Timeline.State.FeedingMember;
		View.DonorTip = Donor->GetSocketLocation(TEXT("head"));
		if (View.Timeline.CanStartLunge(Now))
		{
			const FVector Seam = Body->GetSocketTransform(PDMergeView::BodyBone)
				.TransformPosition(PDMergeView::SeamPoint(View.Settings.Shape));
			PDMergeView::Lunge(View.Timeline, *Donor, Seam, Now);
		}
	}
	else if (bInContact)
	{
		View.SeenDonor.Reset();
		View.bShowMealStrip = false;
	}
	UpdateGraft(Host, *Body, View, Now);
	UpdateFeederTrail(Host, *Body, View, Now, IsValid(Donor));
}

void UPDMergeViewSubsystem::UpdateStage(APDVehicle& Host, FHostView& View, const double Now, const bool bAudible)
{
	const double Previous = View.Growth;
	const double Growth = View.Timeline.RipeFraction(View.Settings, Now);
	View.Growth = Growth;
	const bool bFull = Previous < 1.0 && Growth >= 1.0;
	const double Trial = View.Settings.TrialFraction;
	const bool bHalf = Trial > 0.0 && Previous < Trial && Growth >= Trial;
	const double Ready = View.Timeline.State.ReadySeconds;
	const bool bRecovery = Growth >= 1.0 && Ready > View.LastReady && Now >= Ready && Now - Ready <= PDMergeView::LateSeconds;
	if (Ready <= Now)
	{
		View.LastReady = FMath::Max(View.LastReady, Ready);
	}
	if (not bFull && not bHalf && not bRecovery)
	{
		return;
	}
	View.StagePulseTime = Now;
	if (bAudible && (bFull || (bHalf && not View.Timeline.State.bTrialSpent)))
	{
		Play(Host, bFull ? PDMergeView::CompletionSound : PDMergeView::HalfSound, Host.GetActorLocation(), 0.65f);
	}
}

void UPDMergeViewSubsystem::MountGraft(APDVehicle& Host, USkeletalMeshComponent& Body, FHostView& View, UStaticMesh& Mesh)
{
	UStaticMeshComponent* const Graft = NewObject<UStaticMeshComponent>(&Host);
	PDMergeView::ConfigurePrimitive(*Graft);
	Graft->SetVisibility(false);
	Graft->SetStaticMesh(&Mesh);
	Graft->SetupAttachment(&Body, PDMergeView::BodyBone);
	Graft->RegisterComponent();
	for (int32 Slot = 0; Slot < Graft->GetNumMaterials(); ++Slot)
	{
		Graft->CreateDynamicMaterialInstance(Slot);
	}
	View.AppliedGrowth = -1.f;
	View.ThreadGlow = -1.f;
	View.Graft = Graft;
}

void UPDMergeViewSubsystem::UpdateGraft(APDVehicle& Host, USkeletalMeshComponent& Body, FHostView& View, const double Now)
{
	using namespace PDMergeView;
	const double Death = View.DeathStart < 0.0 ? 0.0 : FMath::Clamp((Now - View.DeathStart) / DeathSeconds, 0.0, 1.0);
	const bool bRam = View.Settings.Shape == EPDGiftShape::Fan;
	const double Extent = View.DeathStart < 0.0 && View.Settings.Capacity > 0
		? FMath::Min(View.Growth, View.Timeline.HornPoints(Now) / View.Settings.Capacity) : View.Growth;
	const double Growth = Extent * (1.0 - Death);
	UStaticMeshComponent* Graft = View.Graft.Get();
	if (Growth <= 0.0)
	{
		if (IsValid(Graft))
		{
			Graft->SetVisibility(false);
		}
		return;
	}
	LoadArt();
	UStaticMesh* const Mesh = bRam ? M_RamGraftMesh.Get() : M_WalkerGraftMesh.Get();
	if (not IsValid(Graft) && IsValid(Mesh))
	{
		MountGraft(Host, Body, View, *Mesh);
		Graft = View.Graft.Get();
	}
	if (not IsValid(Graft))
	{
		return;
	}
	if (Graft->GetAttachParent() != &Body)
	{
		Graft->AttachToComponent(&Body, FAttachmentTransformRules::KeepRelativeTransform, BodyBone);
	}
	const bool bFirstShow = View.AppliedGrowth < 0.f;
	if (View.AppliedGrowth != static_cast<float>(Growth))
	{
		View.AppliedGrowth = static_cast<float>(Growth);
		Graft->SetScalarParameterValueOnMaterials(GraftGrowth, View.AppliedGrowth);
	}
	UpdateGraftMaterials(*Graft, View, Now);
	if (not Graft->GetVisibleFlag())
	{
		Graft->SetVisibility(true);
		if (bFirstShow)
		{
			UE_LOG(LogTemp, Log, TEXT("RTS.PDMerge graft shown host=%s mesh=%s growth=%.3f"),
				*Host.GetName(), *GetNameSafe(Graft->GetStaticMesh()), Growth);
		}
	}
}

void UPDMergeViewSubsystem::UpdateGraftMaterials(UStaticMeshComponent& Graft, FHostView& View, const double Now)
{
	using namespace PDMergeView;
	const double Distance = CameraDistanceSquared(Graft);
	const bool bFar = Distance >= FMath::Square(FarDistance);
	const int32 ForcedLod = bFar ? 3 : (Distance >= FMath::Square(MidDistance) ? 2 : 0);
	if (Graft.ForcedLodModel != ForcedLod)
	{
		Graft.SetForcedLodModel(ForcedLod);
	}
	const bool bSpentTrial = View.Timeline.State.bTrialSpent && View.Growth < 1.0;
	const double Flash = FMath::Max(Pulse(View.Timeline.MealTime, Now), Pulse(View.StagePulseTime, Now));
	const float Glow = static_cast<float>(FMath::Lerp(bSpentTrial ? GraftSpentGlow : GraftSteadyGlow, GraftFlashGlow, Flash));
	if (View.ThreadGlow == Glow)
	{
		return;
	}
	View.ThreadGlow = Glow;
	if (UMaterialInstanceDynamic* const Glass = Cast<UMaterialInstanceDynamic>(Graft.GetMaterial(1)))
	{
		Glass->SetScalarParameterValue(ThreadGlow, Glow);
	}
}

bool UPDMergeViewSubsystem::UpdateDeath(APDVehicle& Host, FHostView& View, const double Now)
{
	using namespace PDMergeView;
	if (View.DeathStart < 0.0)
	{
		View.DeathStart = Now;
		if (View.AppliedGrowth >= 0.f)
		{
			View.Growth = View.AppliedGrowth;
		}
		View.Timeline.State = {};
		View.Gift.Reset();
		DestroyEffect(View);
	}
	UStaticMeshComponent* const Graft = View.Graft.Get();
	if (Now >= View.DeathStart + DeathSeconds || not IsValid(Graft) || not PDMergeView::IsShown(Host))
	{
		DestroyLook(View);
		return false;
	}
	if (USkeletalMeshComponent* const Body = Cast<USkeletalMeshComponent>(Graft->GetAttachParent()))
	{
		UpdateGraft(Host, *Body, View, Now);
		return true;
	}
	DestroyLook(View);
	return false;
}

void UPDMergeViewSubsystem::UpdateFeederTrail(APDVehicle& Host, USkeletalMeshComponent& Body, FHostView& View,
                                             const double Now, const bool bFeeding)
{
	using namespace PDMergeView;
	const double Contact = View.Timeline.ContactFraction(Now);
	const double MealPulse = Pulse(View.Timeline.MealTime, Now);
	const bool bLiveCord = bFeeding && Contact >= CordStart;
	const bool bMealCord = View.bShowMealStrip && MealPulse > 0.0;
	if (bMealCord)
	{
		ASquadUnit* const Donor = View.SeenDonor.Get();
		View.bShowMealStrip = (IsValid(Donor) ? IsShown(*Donor) : not FRTSNetRole::GetIsConnectedClient(Host)) &&
			IsGroundShown(Host, View.DonorTip);
	}
	else
	{
		View.bShowMealStrip = false;
	}
	const bool bDrawMealCord = View.bShowMealStrip;
	if (not (bLiveCord || bDrawMealCord))
	{
		DestroyEffect(View);
		return;
	}
	FEffects Frame;
	const FVector Seam = Body.GetSocketTransform(BodyBone).TransformPosition(SeamPoint(View.Settings.Shape));
	const double Progress = bLiveCord ? (Contact - CordStart) / (1.0 - CordStart) : 1.0 - MealPulse;
	const FVector Start = bLiveCord ? View.DonorTip : FMath::Lerp(View.DonorTip, Seam, Progress);
	Frame.Cord(Start, Seam, Progress);
	DrawEffects(Host, View, Frame);
}

void UPDMergeViewSubsystem::DrawEffects(APDVehicle& Host, FHostView& View, const PDMergeView::FEffects& Frame)
{
	UProceduralMeshComponent* Effect = View.Effect.Get();
	if (not IsValid(Effect) && Frame.NumTriangles() > 0)
	{
		LoadArt();
		if (not IsValid(M_EffectMaterial))
		{
			return;
		}
		Effect = NewObject<UProceduralMeshComponent>(&Host);
		PDMergeView::ConfigurePrimitive(*Effect);
		Effect->SetAbsolute(true, true, true);
		Effect->SetMaterial(0, M_EffectMaterial);
		Effect->RegisterComponent();
		View.Effect = Effect;
	}
	if (IsValid(Effect))
	{
		Frame.Draw(*Effect);
	}
}

void UPDMergeViewSubsystem::PlayChanges(APDVehicle& Host, FHostView& View,
                                       const PDMergeView::FChanges& Changes, const double Now, const bool bDonorShown)
{
	using namespace PDMergeView;
	if (Changes.bMeal && bDonorShown)
	{
		M_PunctureTimes.RemoveAll([Now](const double At) { return Now - At >= 1.0; });
		const float Pitch = 0.93f + 0.045f * (View.Timeline.State.Paid % 4);
		if (M_PunctureTimes.Num() < 4 && Play(Host, PunctureSound, Host.GetActorLocation(), 0.55f, Pitch))
		{
			M_PunctureTimes.Add(Now);
		}
	}
	if (Changes.bAbort && bDonorShown)
	{
		Play(Host, AbortSound, Host.GetActorLocation(), 0.40f);
	}
	if (Changes.bCast && View.Timeline.State.Cast.Shape == EPDGiftShape::Fan &&
		IsGroundShown(Host, View.Timeline.State.Cast.Aim))
	{
		Play(Host, FanSound, View.Timeline.State.Cast.Origin, 0.75f);
	}
}

bool UPDMergeViewSubsystem::Play(APDVehicle& Host, const TCHAR* Name, const FVector& Place, const float Volume, const float Pitch)
{
	if (UGameplayStatics::IsGamePaused(&Host) || not PDMergeView::IsShown(Host))
	{
		return false;
	}
	if (not bM_LoadedAttenuation)
	{
		bM_LoadedAttenuation = true;
		M_Attenuation = LoadObject<USoundAttenuation>(nullptr, *PDMergeView::SoundPath(TEXT("Att_PD_Single")), nullptr, LOAD_NoWarn);
	}
	if (not IsValid(M_Attenuation))
	{
		return false;
	}
	const FName Key(Name);
	if (not M_Sounds.Contains(Key))
	{
		M_Sounds.Add(Key, LoadObject<USoundBase>(nullptr, *PDMergeView::SoundPath(Name), nullptr, LOAD_NoWarn));
	}
	USoundBase* const Sound = M_Sounds.FindRef(Key);
	if (not IsValid(Sound))
	{
		return false;
	}
	UGameplayStatics::PlaySoundAtLocation(&Host, Sound, Place, Volume, Pitch, 0.f, M_Attenuation);
	return true;
}

void PDMerge::Show(AActor& Host, const FPDMergeSnapshot& State, const bool bBaseline)
{
	UWorld* const World = Host.GetWorld();
	APDVehicle* const Vehicle = Cast<APDVehicle>(&Host);
	if (not IsValid(World) || World->GetNetMode() == NM_DedicatedServer || not IsValid(Vehicle))
	{
		return;
	}
	UPDMergeViewSubsystem* const View = World->GetSubsystem<UPDMergeViewSubsystem>();
	FPDMergeSettings Settings;
	if (IsValid(View) && GetSettings(Host, Settings))
	{
		View->Present(*Vehicle, State, Settings, bBaseline);
	}
}

void PDMerge::ShowTrigger(AActor& Host, const FVector& Point, const uint32 Serial)
{
	UWorld* const World = Host.GetWorld();
	APDVehicle* const Vehicle = Cast<APDVehicle>(&Host);
	if (not IsValid(World) || World->GetNetMode() == NM_DedicatedServer || not IsValid(Vehicle))
	{
		return;
	}
	UPDMergeViewSubsystem* const View = World->GetSubsystem<UPDMergeViewSubsystem>();
	if (not IsValid(View))
	{
		return;
	}
	View->Spring(*Vehicle, Point, Serial);
}

#if RTS_WITH_MAP_TESTS
bool PDMergeView::ReadGiftFrame(AActor& Host, FGiftFrame& Out)
{
	Out = {};
	APDVehicle* const Vehicle = Cast<APDVehicle>(&Host);
	const UWorld* const World = Host.GetWorld();
	if (not IsValid(Vehicle) || not IsValid(World))
	{
		return false;
	}
	const UPDMergeViewSubsystem* const Subsystem = World->GetSubsystem<UPDMergeViewSubsystem>();
	if (not IsValid(Subsystem))
	{
		return false;
	}
	const auto* const View = Subsystem->M_Views.Find(Vehicle);
	if (not View || not View->Gift.ReadFrame(*Vehicle, Out))
	{
		return false;
	}
	AuditGiftFrame(Out);
	return true;
}
#endif
