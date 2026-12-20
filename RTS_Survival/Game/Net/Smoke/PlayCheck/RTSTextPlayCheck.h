#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "Subsystems/WorldSubsystem.h"
#include "RTSTextPlayCheck.generated.h"

struct FRTSNetEvent;
struct FRTSNetEventPlayArgs;

/** @brief Exercise actual behaviour displays and compare admitted cues with pool submissions. */
UCLASS()
class URTSTextPlayCheck : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

#if RTS_WITH_MAP_TESTS
	/** @brief Compare actual host pool submissions with fog decisions before transmission.
	 * @param Subject Actor whose root received the widget.
	 * @param Provider Class whose defaults or component template supply the settings.
	 * @param bShown Whether the pool accepted the attachment.
	 * @param bQueued Whether this cue entered the channel.
	 */
	static bool IsRequested();
	static void HostDisplay(AActor* Subject, const UClass& Provider, bool bShown, bool bQueued);
	static void Sent(const FRTSNetEvent& Event);
	static void Received(UWorld* World, const FRTSNetEvent& Event);
	static void Shown(const FRTSNetEventPlayArgs& Args, bool bShown);
	/** @brief Settles a text whose unit died or is not in this player's view; it must not appear. */
	static void Excused(UWorld* World, const FRTSNetEvent& Event);

private:
	struct FDisplays
	{
		FName Name;
		int32 HostShown = 0;
		int32 Sent = 0;
		int32 Received = 0;
		int32 GuestShown = 0;
		int32 Excused = 0;
		int32 Blocked = 0;
		int32 Errors = 0;
	};
	struct FExpected
	{
		uint64 ClassId;
		uint64 Address;
		uint32 Stamp;
	};
	TMap<uint64, FDisplays> M_Counts;
	TArray<FExpected> M_Expected;
	TSharedPtr<struct FStreamableHandle> M_Adrenaline;
	float M_Elapsed = 0;
	int32 M_HostUses = 0;
	int32 M_GuestUses = 0;
	int32 M_HiddenUses = 0;
	int32 M_FixtureUses = 0;
	int32 M_CardErrors = 0;
	int32 M_ProbeSeat = INDEX_NONE;
	int32 M_HostSent = 0;
	int32 M_GuestSent = 0;
	int32 M_HiddenBlocked = 0;
	// Only correlate the first display during the activation. Repeats re-evaluate fog.
	TMap<TWeakObjectPtr<AActor>, uint64> M_Probes;
	void Report(bool bHost) const;
	bool Activate(int32 Seat);
	bool ActivateEquipped(int32 Seat, bool bAdrenalineOnly);
	bool ActivateFixture(int32 Seat);
	bool TryTemporaryCard(AActor& Unit, UClass& Loaded);
#endif
};
