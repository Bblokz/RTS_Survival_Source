#pragma once

#include "W_ArmyScreen.h"
#include "W_LobbyProfile.generated.h"

class UScrollBox;
class USizeBox;

/**
 * @brief The player profile on top of a lobby or menu: faction, commander, colour and starting infantry on the left,
 * every unit with more than one version on the right. Each press is saved at once.
 */
UCLASS()
class UW_LobbyProfile final : public UW_ArmyScreen
{
	GENERATED_BODY()
public:
	/**
	 * @brief Open the profile over everything else.
	 * @param Player Local player.
	 * @param Opener Gets the keyboard back on closing; null when no code-built screen opened it.
	 */
	static void Show(APlayerController* Player, UUserWidget* Opener);

protected:
	virtual void NativeTick(const FGeometry& Geometry, float Delta) override;
	virtual void NativeDestruct() override;
	virtual FReply NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& KeyEvent) override;
	virtual void Hover(ERTSCoopButton Action, int32 Value) override;
	virtual void Unhover(ERTSCoopButton Action, int32 Value) override;
	virtual FText Title() const override;
	virtual FText Subtitle() const override;
	virtual bool FollowsLobby() const override { return false; }
	virtual bool IsSolid() const override;
	virtual void Populate(URTSLobbyService& Service) override;
	virtual void Act(ERTSCoopButton Action, int32 Value, uint8 Seat) override;
	virtual TArray<FRTSCoopOption> Options(ERTSCoopButton Kind, uint8 Seat) const override;
	virtual int32 Chosen(ERTSCoopButton Kind, uint8 Seat) const override;

private:
	UWidget* MakePlayerPanel();
	void AddFactions(UVerticalBox& Body);
	void AddCommanders(UVerticalBox& Body);
	UWidget* MakeUnitsPanel();
	UScrollBox* MakeScroll();
	// One unit: its name and chosen version on the left, a picture per version beside it.
	UWidget* MakeUnitCard(int32 Index);
	UWidget* MakeVersion(int32 Index, EUnitVariant Variant, const FVector2D& Size, bool bChosen);
	UWidget* MakeCheck();
	void Equip(int32 Index, EUnitVariant Variant);

	FRTSHiddenMenus M_HiddenMenus;
	TWeakObjectPtr<UUserWidget> M_Opener;

	// Pictures keep their faction's flag alive; the Italian faction has none.
	UPROPERTY()
	TMap<ERTSFaction, TObjectPtr<UTexture2D>> M_Flags;

	// The part of each flag that takes the team colour.
	UPROPERTY()
	TMap<ERTSFaction, TObjectPtr<UTexture2D>> M_FlagPaints;

	UPROPERTY()
	TObjectPtr<UScrollBox> M_Scroll;

	// Units of the chosen faction and the box of each card, so one press replaces one card and the list stays put.
	TArray<FTrainingOption> M_Units;

	UPROPERTY()
	TArray<TObjectPtr<USizeBox>> M_Cards;

	// Replaced a tick later, never inside the pressed picture's own event.
	TSet<int32> M_StaleCards;
	float M_Offset = 0.f;
	bool bM_FromLobby = false;
	bool bM_Closing = false;
};
