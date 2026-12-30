#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "PDMergeScenario.generated.h"

class AController;
class USkeletalMeshComponent;
class ACPPController;
class UDamageType;
class ASquadController;
class ASquadUnit;
struct FPDMergeSnapshot;
struct FPDMergeGiftCapture;
namespace PDMerge::Core { enum class EContact : uint8; }

/** @brief Runs the opt-in Merge scenario or the standalone Gift picture fixture. */
UCLASS()
class UPDMergeScenario : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }
	virtual void Tick(float DeltaTime) override;
	virtual void Deinitialize() override;

#if RTS_WITH_MAP_TESTS
	void RecordOrderEnd(const ASquadController& Source, const TCHAR* Reason);
	void RecordGoal(ASquadUnit& Member, const FVector& Goal, bool bProjected, bool bMoving);
	void RecordContact(ASquadController& Source, ASquadUnit& Member, PDMerge::Core::EContact Verdict,
		bool bStill, bool bInReach);

private:
	static bool WantsGiftCapture();
	void TickGiftCapture();
	TSharedPtr<FPDMergeGiftCapture> M_GiftCapture;

	struct FGoalSample
	{
		FVector Point = FVector::ZeroVector;
		FString LastPath = TEXT("none");
		bool bHasGoal = false;
		bool bProjected = false;
		bool bMoving = false;
	};
	TMap<TWeakObjectPtr<ASquadUnit>, FGoalSample> M_Goals;
	TWeakObjectPtr<ASquadUnit> M_Front;
	double M_NextApproachLog = 0.0;
	const TCHAR* M_Contact = TEXT("none");
	FString M_OrderEnd;
	bool bM_Still = false;
	bool bM_InReach = false;
	void LogApproach(const AActor& Host);
	void CheckWalkerMotion(AActor& Host);
	FVector M_WalkStart = FVector::ZeroVector;
	FVector M_WalkGoal = FVector::ZeroVector;
	FVector M_WalkSample = FVector::ZeroVector;
	double M_WalkIssuedAt = -1.;
	double M_WalkSampleAt = -1.;
	double M_NextWalkLog = 0.;
	double M_PlainRemaining = -1.;
	double M_BestSpeed = 0.;
	double M_BestGroundSpeed = 0.;
	bool bM_SawWalkerPath = false;
	bool bM_Arrived = false;
	bool bM_FireIssued = false;
	bool bM_QuillLaunched = false;
	bool ProbeWalkerGoal(float Gap);
	bool CheckShove(const FPDMergeSnapshot& State);
	TWeakObjectPtr<ASquadUnit> M_ProbeDonor;
	TWeakObjectPtr<USkeletalMeshComponent> M_ProbeMesh;
	FVector M_ProbeGoal = FVector::ZeroVector;
	FVector M_ProbeRest = FVector::ZeroVector;
	double M_ProbeQuietSince = -1.;
	double M_ProbeStart = -1.;
	double M_NextProbe = 0.;
	uint64 M_FirstProbeFrame = 0;
	uint32 M_LastPose = 0;
	int32 M_LivePoses = 0;
	int32 M_ProbeSamples = 0;
	uint64 M_ShoveSerial = 0;
	bool bM_LostContact = false;
	bool bM_WalkedBack = false;
	bool bM_Recovered = false;
#endif

private:
	enum class EPhase : uint8
	{
		Start, Spawning, Feeding, Cooling, Resolving, Finished, PlainWalker
	};

	EPhase M_Phase = EPhase::Start;
	double M_PhaseStart = 0.0;
	double M_TrialReady = 0.0;
	int32 M_HostIndex = 0;
	int32 M_PackIndex = 0;
	int32 M_LastPaid = 0;
	float M_LastRipe = 0.f;
	float M_InitialHealth = 0.f;
	double M_NextClearSeconds = 0.0;
	uint32 M_HostId = 0;
	FString M_LastDamage;
	FString M_LastShell;
	bool bM_StoppedOnce = false;
	bool bM_SawSurvivorsMove = false;
	double M_ResumeAt = 0.0;
	FVector M_ExitGoal = FVector::ZeroVector;

	UPROPERTY()
	TArray<TWeakObjectPtr<ASquadUnit>> M_ExpectedSurvivors;

	UPROPERTY()
	TWeakObjectPtr<AActor> M_Host;

	UPROPERTY()
	TWeakObjectPtr<ASquadController> M_Pack;

	UPROPERTY()
	TWeakObjectPtr<ASquadController> M_StoppedPack;

	bool GetIsValidHost() const;
	bool GetIsValidPack() const;
	void Enter(EPhase Phase);
	void Finish(const TCHAR* Error = nullptr);
	void ClearEnemies();
	void LogShot(const struct FMapTestShellLaunchReport& Shot);
	void LogImpact(const struct FMapTestArmorHitReport& Hit);
	void LogApplied(const struct FMapTestDamageReport& Hit);
	void UnbindHost();
	bool CheckHostHealth();

	UFUNCTION()
	void LogHostDamage(AActor* DamagedActor, float Damage, const UDamageType* DamageType,
		AController* InstigatedBy, AActor* DamageCauser);

	void Start(ACPPController& Controller);
	void Spawn(bool bHost);
	void OnSpawned(AActor* Unit, int32 Slot);
	void AwaitSpawn(ACPPController& Controller);
	void Feed(ACPPController& Controller, AActor& Host, ASquadController& Pack);
	void CheckProgress(ACPPController& Controller, AActor& Host);
	void CheckPack(ACPPController& Controller, AActor& Host, const FPDMergeSnapshot& State);
	void CheckCast(ACPPController& Controller, AActor& Host);
	void StartNextHost();
};
