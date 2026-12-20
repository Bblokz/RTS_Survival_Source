#pragma once

#include "RTS_Survival/Game/Coop/Players/Films/CoopFilmCatalogue.h"
#include "Engine/TimerHandle.h"
#include "CoopBerlinFilmOverlay.generated.h"

class AHUD;
class UAudioComponent;
class ULocalPlayer;

/** @brief Both viewers suspend local gameplay panels while the presenter seeks the shared film. */
UCLASS()
class UCoopBerlinFilmOverlay final : public UCoopFilmOverlay
{
	GENERATED_BODY()

public:
	virtual void Present_Implementation(int32 Votes, const FText& Subtitle) override;
	virtual void TakeScreen_Implementation() override;
	virtual void ReleaseScreen_Implementation() override;

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeDestruct() override;

private:
	void SuspendSpeech();
	void ResumeSpeech();

	// Only release playback and timer handles paused by this overlay.
	UPROPERTY(Transient)
	TWeakObjectPtr<UAudioComponent> M_PausedVoice;
	FTimerHandle M_PausedPortrait;

	void SuspendPanel(UWidget* Widget, ULocalPlayer* LocalPlayer);

	// Keep menus mounted so their selection, input mode and pause state survive a cut.
	UPROPERTY(Transient)
	TMap<TWeakObjectPtr<UUserWidget>, ESlateVisibility> M_SavedPanels;

	// Differs from Collapsed, which panels choose for themselves, so a change made during the film can be told apart.
	static constexpr ESlateVisibility SuspendedLook = ESlateVisibility::Hidden;
	bool bM_ScreenTaken = false;
	bool bM_ShowCursor = false;
	bool bM_ShowHud = false;

	// Only restore the HUD we actually hid, even if the player changed HUD during the film.
	UPROPERTY(Transient)
	TWeakObjectPtr<AHUD> M_SavedHud;
};
