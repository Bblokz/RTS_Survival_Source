#pragma once

#include "RTS_Survival/Units/PurpleDeath/Merge/View/PDMergeGiftView.h"
#include "Engine/EngineTypes.h"
#include "Subsystems/WorldSubsystem.h"
#include "PDMergeViewSubsystem.generated.h"

class APDVehicle;
class UMaterialInterface;
class UProceduralMeshComponent;
class USkeletalMeshComponent;
class USoundAttenuation;
class USoundBase;
class UStaticMesh;
class UStaticMeshComponent;

namespace PDMergeView
{
	struct FEffects;
	inline constexpr TCHAR WalkerGraftMeshPath[] =
		TEXT("/Game/RTS_Survival/Units/PurpleDeath/Merge/Art/SM_PDMerge_WalkerCrawler.SM_PDMerge_WalkerCrawler");
	inline constexpr TCHAR RamGraftMeshPath[] =
		TEXT("/Game/RTS_Survival/Units/PurpleDeath/Merge/Art/SM_PDMerge_RamCrawlerIvory.SM_PDMerge_RamCrawlerIvory");
	USkeletalMeshComponent* VisibleBody(const AActor& Host);
}

/** @brief Presents all grafts and temporary tells in one world update on the local viewer. */
UCLASS()
class UPDMergeViewSubsystem final : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual bool IsTickable() const override;
	virtual TStatId GetStatId() const override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void Deinitialize() override;

	void Present(APDVehicle& Host, const FPDMergeSnapshot& Snapshot, const FPDMergeSettings& Settings, bool bBaseline);
	void Spring(APDVehicle& Host, const FVector& Point, uint32 Serial);

private:
#if WITH_DEV_AUTOMATION_TESTS
	friend class FPDMergeViewMountTest;
	friend class FPDMergeViewDormantTest;
	friend class FPDMergeGiftFrameTest;
#endif
#if RTS_WITH_MAP_TESTS
	friend bool PDMergeView::ReadGiftFrame(AActor& Host, PDMergeView::FGiftFrame& Out);
#endif

	struct FHostView
	{
		PDMergeView::FTimeline Timeline;
		PDMergeView::FGiftView Gift;
		FPDMergeSettings Settings;
		TWeakObjectPtr<UStaticMeshComponent> Graft;
		TWeakObjectPtr<UProceduralMeshComponent> Effect;
		TWeakObjectPtr<ASquadUnit> SeenDonor;
		FVector DonorTip = FVector::ZeroVector;
		double Growth = 0.0;
		float AppliedGrowth = -1.f;
		double DeathStart = -1.0;
		double StagePulseTime = -1.0;
		double LastReady = 0.0;
		float ThreadGlow = 0.f;
		bool bShowMealStrip = false;
	};

	TMap<TWeakObjectPtr<APDVehicle>, FHostView> M_Views;
	// Retain only the last revision while a living host is dormant.
	TMap<TWeakObjectPtr<APDVehicle>, uint32> M_DormantRevisions;
	TArray<double, TInlineAllocator<4>> M_PunctureTimes;

	UPROPERTY()
	TObjectPtr<UStaticMesh> M_WalkerGraftMesh;
	UPROPERTY()
	TObjectPtr<UStaticMesh> M_RamGraftMesh;
	UPROPERTY()
	TObjectPtr<UMaterialInterface> M_EffectMaterial;
	UPROPERTY()
	TObjectPtr<USoundAttenuation> M_Attenuation;
	UPROPERTY()
	TMap<FName, TObjectPtr<USoundBase>> M_Sounds;
	bool bM_LoadedArt = false;
	bool bM_LoadedAttenuation = false;

	void LoadArt();
	static void MountGraft(APDVehicle& Host, USkeletalMeshComponent& Body, FHostView& View, UStaticMesh& Mesh);
	UFUNCTION()
	void OnHostEndPlay(AActor* Actor, EEndPlayReason::Type Reason);
	static void DestroyEffect(FHostView& View);
	static void DestroyLook(FHostView& View);
	static void HideLook(FHostView& View);
	static bool HasExpired(const FHostView& View, double Now);
	void PresentChanges(APDVehicle& Host, FHostView& View, const FPDMergeSnapshot& Previous,
	                    const PDMergeView::FChanges& Changes, double Now);
	void Update(APDVehicle& Host, FHostView& View, double Now);
	void UpdateStage(APDVehicle& Host, FHostView& View, double Now, bool bAudible);
	void UpdateGraft(APDVehicle& Host, USkeletalMeshComponent& Body, FHostView& View, double Now);
	static void UpdateGraftMaterials(UStaticMeshComponent& Graft, FHostView& View, double Now);
	bool UpdateDeath(APDVehicle& Host, FHostView& View, double Now);
	void UpdateFeederTrail(APDVehicle& Host, USkeletalMeshComponent& Body, FHostView& View, double Now, bool bFeeding);
	void DrawEffects(APDVehicle& Host, FHostView& View, const PDMergeView::FEffects& Frame);
	void PlayChanges(APDVehicle& Host, FHostView& View, const PDMergeView::FChanges& Changes, double Now, bool bDonorShown);
	bool Play(APDVehicle& Host, const TCHAR* Name, const FVector& Place, float Volume, float Pitch = 1.f);
};
