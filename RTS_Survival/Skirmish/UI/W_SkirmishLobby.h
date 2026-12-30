// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "RTS_Survival/GameUI/LobbyProfile/W_ArmyScreen.h"
#include "RTS_Survival/Skirmish/SkirmishSetupTypes.h"

#include "W_SkirmishLobby.generated.h"

class USkirmishMapDefinition;

/**
 * @brief The skirmish lobby, on the same steel screen as the co-op lobby: map, starts and match settings on the left,
 * one card per player on the right. The player's army comes from the saved profile, so START goes straight to the match.
 * Doc: Source/Docs/MainMenu/SkirmishLobby.md.
 */
UCLASS()
class UW_SkirmishLobby final : public UW_ArmyScreen
{
	GENERATED_BODY()
public:
	/**
	 * @brief Opens the lobby over everything else.
	 * @param Player Local player.
	 * @param Maps What the map list offers.
	 * @param Setup First choice; a map outside the list is replaced by the first one.
	 * @param bCanOpenToLan Whether the lobby may be opened for a second player.
	 * @return The lobby, null when it could not be made.
	 */
	static UW_SkirmishLobby* Show(APlayerController* Player, const TArray<USkirmishMapDefinition*>& Maps,
		const FSkirmishMatchSetup& Setup, bool bCanOpenToLan);

	const FSkirmishMatchSetup& GetSetup() const { return M_Setup; }
	/** Says at the bottom why the player is back here, until the next press. */
	void ShowNotice(const FText& Notice);

protected:
	virtual void NativeTick(const FGeometry& Geometry, float Delta) override;
	virtual void NativeDestruct() override;
	virtual FReply NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& KeyEvent) override;
	virtual FText Title() const override;
	virtual FText Subtitle() const override;
	virtual bool FollowsLobby() const override { return false; }
	virtual void Populate(URTSLobbyService& Service) override;
	virtual void Act(ERTSCoopButton Action, int32 Value, uint8 Seat) override;
	virtual TArray<FRTSCoopOption> Options(ERTSCoopButton Kind, uint8 Seat) const override;
	virtual int32 Chosen(ERTSCoopButton Kind, uint8 Seat) const override;

private:
	const USkirmishMapDefinition* GetMap() const;
	int32 GetMapIndex() const;
	// Whether the player builds the Shield rail base instead of a German army.
	bool GetUsesRails() const;
	/** @return Whether the match can start; OutReason says why not. */
	bool GetCanStart(TArray<FSkirmishResolvedPlayer>& OutPlayers, FText& OutReason) const;

	UWidget* MakeMapPanel();
	/** The picture with a button on every start, each in the colour of the player who has it. */
	UWidget* MakeMapPicture(const USkirmishMapDefinition& Map);
	UWidget* MakePlayersPanel();
	UWidget* MakeOwnCard(uint8 SlotIndex);
	UWidget* MakeAICard(uint8 SlotIndex);
	void AddSideSettings(UHorizontalBox& Line, uint8 SlotIndex, bool bCaptions);

	void AddMatchOptions(ERTSCoopButton Kind, uint8 SlotIndex, TArray<FRTSCoopOption>& OutOptions) const;
	bool TryChangeSetup(ERTSCoopButton Kind, int32 Value, uint8 SlotIndex);
	/** Takes the start, or gives it back for a random one. */
	void PressStart(int32 Start);
	void Start();
	UWidget* MakeLanButton();
	/** Hands the match over to the lobby for two, which others on the network can join. */
	void OpenToLan();
	void Close();

	UPROPERTY()
	TArray<TObjectPtr<USkirmishMapDefinition>> M_Maps;

	UPROPERTY()
	FSkirmishMatchSetup M_Setup;

	UPROPERTY()
	FSlateBrush M_Picture;

	ERTSGameDifficulty M_Difficulty = ERTSGameDifficulty::Normal;
	ERTSVehicleBalance M_Balance = ERTSVehicleBalance::Arcade;
	FRTSHiddenMenus M_HiddenMenus;
	// The profile the screen shows; another screen may have changed it.
	uint32 M_ShownProfile = 0;
	FText M_Notice;
	bool bM_CanOpenToLan = false;
	// The world builder also plays under its lobby, so closing gives the keyboard back to it.
	bool bM_GameHadInput = false;
	bool bM_Leaving = false;
};
