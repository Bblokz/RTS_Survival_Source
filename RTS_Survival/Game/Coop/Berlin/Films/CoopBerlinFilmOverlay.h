#pragma once

#include "RTS_Survival/Game/Coop/Players/Films/CoopFilmCatalogue.h"
#include "CoopBerlinFilmOverlay.generated.h"

class AHUD;
class ULocalPlayer;
class UTextBlock;

/** @brief Both viewers suspend local gameplay panels while the presenter seeks the shared film.
 * Draws only the line beside the skip prompt; the film itself is shown by the single-player widgets.
 */
UCLASS()
class UCoopBerlinFilmOverlay final : public UCoopFilmOverlay
{
	GENERATED_BODY()

public:
	UCoopBerlinFilmOverlay(const FObjectInitializer& Initializer);
	virtual void Present_Implementation(const FText& Ballot) override;
	virtual void MatchPrompt(const FSlateFontInfo& Font) override;
	virtual void TakeScreen_Implementation() override;
	virtual void ReleaseScreen_Implementation() override;

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeDestruct() override;

private:
	/** Ends the portrait on screen and mutes unit replies, as the single-player takeover does. */
	void SuspendSpeech();
	void ResumeSpeech();

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> M_Ballot;
	// Until the prompt hands over its own font; a viewer who voted before a rejoin never gets the prompt again.
	UPROPERTY(Transient)
	FSlateFontInfo M_BallotFont;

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
