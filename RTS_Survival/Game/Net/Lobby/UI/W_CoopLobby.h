#pragma once

#include "Kismet/BlueprintFunctionLibrary.h"
#include "RTS_Survival/GameUI/LobbyProfile/W_ArmyScreen.h"
#include "W_CoopLobby.generated.h"

class UEditableTextBox;
struct FRTSLobbyListing;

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
 * @brief Display LAN results by opaque handle and disable competing operations during discovery.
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
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& Geometry, float Delta) override;
	virtual void DismissDialog() override;
private:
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

	// Handles behind the drawn rows, so a press after a newer search never joins another lobby.
	TArray<FGuid> M_Rows;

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
	virtual FText Subtitle() const override;
	virtual void Populate(URTSLobbyService& Service) override;
	virtual void Act(ERTSCoopButton Action, int32 Value, uint8 Seat) override;
	virtual TArray<FRTSCoopOption> Options(ERTSCoopButton Kind, uint8 Seat) const override;
	virtual int32 Chosen(ERTSCoopButton Kind, uint8 Seat) const override;
	virtual bool IsSolid() const override { return true; }
private:
	UWidget* MakeMapPanel(bool bContent);
	UWidget* MakePreview(bool bContent);
	UWidget* MakePlayersPanel(bool bEditing);
	UWidget* MakeSeatCard(uint8 Seat, bool bEditing);
	UWidget* MakeEnemyCard(bool bEditing);
	UWidget* MakeVariants(uint8 Seat);
	void AddHostMark(UHorizontalBox& Heading);
	void AddSeatHeading(UHorizontalBox& Heading, uint8 Seat);
	FText WaitingFor(bool bContent) const;

	// Colours the two other sides do not use, so a pick is never refused for its colour.
	TArray<FRTSCoopOption> FreeColours(ERTSCoopButton Kind, uint8 Seat) const;

	UPROPERTY()
	FSlateBrush M_Energy;

	UPROPERTY()
	FSlateBrush M_Preview;
};
