#pragma once

#include "Kismet/BlueprintFunctionLibrary.h"
#include "RTS_Survival/GameUI/LobbyProfile/W_ArmyScreen.h"
#include "W_CoopLobby.generated.h"

class UEditableTextBox;
struct FRTSLobbyListing;

namespace RTSCoopLobbyUI
{
	/** @return A status code of the lobby service in words the player can act on; empty when it needs none. */
	FText Explain(const FString& Code);
}

/** @brief Open from the separate COOP button in StartGameUI.
 * @note OpenCoop: call from ButtonCoop.OnClicked with the owning player.
 */
UCLASS()
class URTSCoopLauncher final : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()
public:
	UFUNCTION(BlueprintCallable, Category="Coop")
	static void OpenCoop(APlayerController* Player);

	// For a menu button of its own; the lobbies have theirs already.
	UFUNCTION(BlueprintCallable, Category="Coop")
	static void OpenPlayerProfile(APlayerController* Player);
};

/**
 * @brief Keep the address field and join targets stable while LAN results change.
 * Asks for a player name before anything else when this PC has none yet.
 */
UCLASS()
class UW_CoopBrowser final : public UW_CoopScreen
{
	GENERATED_BODY()
public:
	static void Show(UWorld& World);
protected:
	virtual FText Subtitle() const override;
	virtual void Populate(URTSLobbyService& Service) override;
	virtual void Act(ERTSCoopButton Action, int32 Value, uint8 Seat) override;
	virtual bool FollowsLobby() const override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& Geometry, float Delta) override;
	virtual void DismissDialog() override;
private:
	void AddAddressLine(UVerticalBox& Body, bool bFree);
	void UpdateListings(const URTSLobbyService& Service);
	bool UpdateExistingRows(const TArray<FRTSLobbyListing>& Listings) const;
	bool GetIsValidListPanel() const;
	void JoinRow(URTSLobbyService& Service, int32 Row);

	UFUNCTION()
	void AddressTyped(const FText& Text);

	UFUNCTION()
	void AddressCommitted(const FText& Text, ETextCommit::Type Method);

	void AddNameLine(bool bFree);
	void AskForName();
	UWidget* MakeNameField();
	UWidget* MakeNameNotes();
	void AcceptName();
	void ShowNameRule(int32 Length);

	UFUNCTION()
	void NameTyped(const FText& Text);

	UFUNCTION()
	void NameCommitted(const FText& Text, ETextCommit::Type Method);
	void AddColumnCaptions(UVerticalBox& Body);
	void AddListing(UVerticalBox& List, const FRTSLobbyListing& Entry, int32 Row, bool bFree);
	void AddHint(UVerticalBox& List, ERTSLobbyState State);
	void AddBrowserFooter(const URTSLobbyService& Service, bool bFree);

	UPROPERTY()
	TObjectPtr<UEditableTextBox> M_NameBox;

	UPROPERTY()
	TObjectPtr<UTextBlock> M_NameHint;

	UPROPERTY()
	TObjectPtr<UTextBlock> M_NameLength;

	// The box takes the keyboard once it stands on screen.
	bool bM_FocusName = false;

	UPROPERTY()
	TObjectPtr<UVerticalBox> M_ListPanel;

	// A repeated search usually changes only ping. Keep the buttons and scroll position intact.
	UPROPERTY()
	TMap<FGuid, TObjectPtr<UTextBlock>> M_PingCells;

	TMap<FGuid, FString> M_DisplayedNames;
	FString M_Address;
	FString M_DisplayedStatus;
	bool bM_Browsing = false;
	bool bM_AutoSearch = false;
	uint32 M_SearchRevision = 0;

	// The menu under this screen, with the visibility to give back; its buttons stick out below the panel.
	FRTSHiddenMenus M_HiddenMenus;
};

/** @brief Draw both seats from a single revision and submit only the local seat's choices. */
UCLASS()
class UW_CoopLobby final : public UW_ArmyScreen
{
	GENERATED_BODY()
public:
	static void Show(APlayerController& Player);
protected:
	virtual FText Title() const override;
	virtual FText Subtitle() const override;
	virtual void Populate(URTSLobbyService& Service) override;
	virtual void Act(ERTSCoopButton Action, int32 Value, uint8 Seat) override;
	virtual TArray<FRTSCoopOption> Options(ERTSCoopButton Kind, uint8 Seat) const override;
	virtual int32 Chosen(ERTSCoopButton Kind, uint8 Seat) const override;
	virtual bool IsSolid() const override { return true; }
private:
	void AddHostAddresses();
	// Under both panels, because the choice belongs to neither player alone.
	void AddFilmVote(bool bEditing);
	UWidget* MakeTick(bool bTicked);
	FSlateColor FilmVoteColour() const;
	UWidget* MakeMapPanel(bool bContent);
	UWidget* MakePreview(bool bContent);
	// W_CoopLobbyCustomMaps.cpp: Berlin and Paris, then the maps that this PC's player made.
	void LoadCustomMaps();
	float GetPictureSize() const;
	void AddMapChoice(UVerticalBox& Body);
	/** @return Null when the chosen map has no picture on this PC. */
	UWidget* MakeCustomPreview();
	TArray<FRTSCoopOption> MapOptions() const;
	int32 ChosenMap() const;
	void ChooseMap(int32 Value, FRTSCoopShared& Shared) const;
	FText AboutMap() const;
	// W_CoopLobbySkirmish.cpp: teams, starts and AI players of a skirmish map.
	void AddSideSettings(UHorizontalBox& Line, uint8 Player, bool bEditing);
	UWidget* MakeAICard(uint8 Player, bool bEditing);
	/** Numbers the starts on the picture, each in the colour of the player who has it. */
	UWidget* MarkStarts(UWidget& Picture);
	TArray<FRTSCoopOption> SkirmishOptions(ERTSCoopButton Kind, uint8 Player) const;
	int32 SkirmishChosen(ERTSCoopButton Kind, uint8 Player) const;
	/** @return Whether the button changed something of the skirmish. */
	bool TryChangeSkirmish(ERTSCoopButton Kind, int32 Value, uint8 Player, FRTSCoopMatchSetup& Setup) const;
	UWidget* MakePlayersPanel(bool bEditing);
	UWidget* MakeSeatCard(uint8 Seat, bool bEditing);
	UWidget* MakeEnemyCard(bool bEditing);
	void AddHostMark(UHorizontalBox& Heading);
	void AddSeatHeading(UHorizontalBox& Heading, uint8 Seat);
	FText WaitingFor(bool bContent) const;

	// Colours the two other sides do not use, so a pick is never refused for its colour.
	TArray<FRTSCoopOption> FreeColours(ERTSCoopButton Kind, uint8 Seat) const;

	UPROPERTY()
	FSlateBrush M_Energy;

	UPROPERTY()
	FSlateBrush M_Preview;

	UPROPERTY()
	FSlateBrush M_ParisPreview;

	UPROPERTY()
	FSlateBrush M_CustomPreview;

	// The map that M_CustomPreview shows; the lobby redraws often and the picture is unpacked once.
	FRTSCoopCustomMap M_CustomPreviewMap;

	TArray<FString> M_HostAddresses;

	// The list that the options of the map choice count in.
	mutable TArray<FRTSCoopCustomMap> M_CustomMaps;
};
