#pragma once

#include "Blueprint/UserWidget.h"
#include "Components/Button.h"
#include "Styling/SlateBrush.h"
#include "../RTSLobbyService.h"
#include "RTS_Survival/GameUI/SteelSkin/RTSSteelSkin.h"
#include "W_CoopScreen.generated.h"

class UCanvasPanel;
class UHorizontalBox;
class UImage;
class UTextBlock;
class UTexture2D;
class UVerticalBox;
class UW_CoopScreen;

// The Set actions are also the dropdown kinds; pressing one of their options carries the picked value.
enum class ERTSCoopButton : uint8
{
	Refresh, Host, Join, JoinAddress, Cancel, Back, Leave, Ready, Start, Recover,
	ChangeName, AcceptName, CancelName,
	OpenDropdown, CloseDropdown,
	SetDifficulty, SetPersonality, SetEnemyColour, SetColour, SetFaction, SetCommander, SetSupport, SetVariant,
	OpenProfile, ResetVariants, SkipFilms, SetMap,
	// Skirmish maps only. The seat of these is the player number, 1 to 4.
	SetAI, SetAIPersonality, SetAIColour, SetTeam, SetStart,
	// The solo skirmish lobby only.
	SetFocus, SetBalance, PressStart, OpenToLan
};

/** @brief A pictured entry under an option's description, such as one ability of a commander. */
struct FRTSCoopDetail
{
	FText Name;
	FText Description;
	TWeakObjectPtr<UTexture2D> Icon;
};

/** @brief One line of a dropdown; a description adds a text panel beside the list. */
struct FRTSCoopOption
{
	int32 Value = 0;
	FText Name;
	FText Description;
	// Drawn as a chip before the name when set; a transparent one means the units keep their camo.
	TOptional<FLinearColor> Swatch;
	// Small portrait before the name; the screen that fills the option keeps all textures alive.
	TWeakObjectPtr<UTexture2D> Icon;
	TArray<FRTSCoopDetail> Details;
};

/** @brief Tells its screen what it stands for, so the code-built screens need no Blueprint bindings. */
UCLASS()
class URTSCoopButton final : public UButton
{
	GENERATED_BODY()
public:
	URTSCoopButton(const FObjectInitializer& ObjectInitializer);

	/**
	 * @brief Bind one press.
	 * @param Screen Receives the action; held weakly.
	 * @param Action What is pressed.
	 * @param Value Listing row, dropdown kind or option value, depending on the action.
	 * @param Seat Seat the setting belongs to, zero for shared settings.
	 */
	void Setup(UW_CoopScreen* Screen, ERTSCoopButton Action, int32 Value, uint8 Seat);

private:
	UFUNCTION()
	void Clicked();

	UFUNCTION()
	void Hovered();

	UFUNCTION()
	void Unhovered();

	TWeakObjectPtr<UW_CoopScreen> M_Screen;
	ERTSCoopButton M_Action = ERTSCoopButton::Back;
	int32 M_Value = 0;
	uint8 M_Seat = 0;
};

/**
 * @brief Shared frame of the LAN browser and the lobby: title plate, content, footer and one dropdown layer.
 * The content is rebuilt a tick after the service or the replicated view changes, never inside a click.
 */
UCLASS(Abstract)
class UW_CoopScreen : public UUserWidget
{
	GENERATED_BODY()
public:
	void Press(ERTSCoopButton Action, int32 Value, uint8 Seat);
	virtual void Hover(ERTSCoopButton Action, int32 Value);
	virtual void Unhover(ERTSCoopButton Action, int32 Value) {}

protected:
	// A screen opened on top of another one takes a higher layer than the standard one.
	static void Display(APlayerController* Player, UUserWidget* Widget, int32 LayersUp = 0);
	virtual void NativeOnInitialized() override;
	virtual void NativeTick(const FGeometry& Geometry, float Delta) override;
	virtual FReply NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& KeyEvent) override;

	virtual FText Title() const;
	virtual FText Subtitle() const { return FText(); }
	// False for a screen whose content does not depend on the lobby under it.
	virtual bool FollowsLobby() const { return true; }
	// Builds the content again on the next tick.
	void Rebuild() { M_LastState.Reset(); }
	virtual void Populate(URTSLobbyService& Service) {}
	virtual void Act(ERTSCoopButton Action, int32 Value, uint8 Seat) {}
	virtual TArray<FRTSCoopOption> Options(ERTSCoopButton Kind, uint8 Seat) const { return {}; }
	virtual int32 Chosen(ERTSCoopButton Kind, uint8 Seat) const { return INDEX_NONE; }
	// The lobby map is an empty level, so that screen needs an opaque backdrop; the menu battle may show through.
	virtual bool IsSolid() const { return false; }
	// Escape while a dialog is open.
	virtual void DismissDialog() {}

	URTSLobbyService* Lobby() const;
	FSlateColor Bright() const { return M_Skin.Bright(); }
	FSlateColor Muted() const { return M_Skin.Muted(); }
	FSlateColor Accent() const { return M_Skin.Accent(); }
	FSlateColor Warning() const { return M_Skin.Warning(); }
	FSlateColor Accept() const { return M_Skin.Accept(); }

	FRTSSteelParts Parts() const;
	UTextBlock* MakeText(const FText& Text, int32 Size, const FSlateColor& Colour, bool bBold = false);

	/**
	 * @brief A steel panel with a caption band.
	 * @param Caption Band text.
	 * @param Note Right side of the band.
	 * @param Size Panel size on the 1080p layout; see RTSSteel::PanelSize for the sizes its rivets and rope fit.
	 * @param OutBody Receives the column under the band.
	 * @return The panel to place.
	 */
	UWidget* MakePanel(const FText& Caption, const FText& Note, const FVector2D& Size, UVerticalBox*& OutBody);

	static FVector2D PanelSize(const int32 RivetGaps, const int32 RopeTurns)
	{
		return RTSSteel::PanelSize(RivetGaps, RopeTurns);
	}

	/**
	 * @brief A steel card with the team colour as an enamel stripe under glass on its left.
	 * @param bOwn Lights the rim of the local player's card.
	 * @param TeamColour Unset for an empty seat; a transparent colour leaves the stripe bare steel.
	 * @param OutLines Receives the column beside the stripe.
	 * @return The card to place.
	 */
	UWidget* MakeCard(bool bOwn, const TOptional<FLinearColor>& TeamColour, UVerticalBox*& OutLines);

	/**
	 * @brief A skin button named after its action, so a test can find and press it.
	 * @param Label Button text.
	 * @param Action Sent to the screen on a press.
	 * @param bEnabled Current role and busy gate.
	 * @param bConfirm The highlighted style of the main action.
	 * @param Width Drawn width.
	 * @param Value Listing row for Join.
	 * @return The box to place.
	 */
	UWidget* MakeButton(const FText& Label, ERTSCoopButton Action, bool bEnabled, bool bConfirm, float Width,
		int32 Value = 0);

	/**
	 * @brief A captioned setting: a dropdown for the one who may change it, plain text for the other player.
	 * @param Line Destination row.
	 * @param Caption Small label above the value; empty for a value that explains itself.
	 * @param Kind Set action applied by a pick.
	 * @param Seat Owning seat, zero for shared settings.
	 * @param bEditable Whether this player may change it now.
	 * @param Width Field width.
	 */
	void AddSetting(UHorizontalBox& Line, const FText& Caption, ERTSCoopButton Kind, uint8 Seat, bool bEditable,
		float Width);

	/**
	 * @brief The button row under the panels with the status line between both groups.
	 * @param Status What the player waits for or what went wrong.
	 * @param bProblem Draws the status as a warning.
	 * @param Left Buttons that leave the screen.
	 * @param Right Buttons that move the match forward.
	 * @return The status line.
	 */
	UTextBlock* AddFooter(const FText& Status, bool bProblem, const TArray<UWidget*>& Left, const TArray<UWidget*>& Right);

	// Over a shade in the middle of the screen, outside the content, so a rebuild does not touch it.
	void OpenDialog(UWidget& Dialog);

	// Takes effect a tick later, never inside the pressed button's own event; the content is then rebuilt.
	void CloseDialog() { bM_DialogClosing = M_Dialog != nullptr; }

	bool HasDialog() const { return M_Dialog != nullptr; }

	UWidget* MakeIcon(UTexture2D* Face, float Size);

	/**
	 * @brief A plain button around any content, named for the tests like the options of a dropdown.
	 * @param Action Sent to the screen on a press and on hover.
	 * @param Value Comes with the action and ends the name.
	 * @param Look The drawn states.
	 * @param Content Never takes the mouse itself.
	 * @param Inset Between the edge and the content.
	 * @return The button to place.
	 */
	UWidget* MakePick(ERTSCoopButton Action, int32 Value, const FButtonStyle& Look, UWidget& Content,
		const FMargin& Inset);

	/**
	 * @brief Show an option's text page over the content, centred in height.
	 * @param Entry Its icon, description and details.
	 * @param Left Distance from the middle of the screen to the left edge of the page.
	 */
	void ShowAside(const FRTSCoopOption& Entry, float Left);
	void HideAside();

	UPROPERTY()
	FRTSSteelSkin M_Skin;

	UPROPERTY()
	TObjectPtr<UVerticalBox> M_Content;

	FRTSLobbyView M_View;
	uint8 M_Seat = 0;

private:
	void BuildFrame();
	UWidget* MakeSwatch(const FLinearColor& Colour);
	UWidget* MakeValue(const FRTSCoopOption* Entry, bool bEditable);
	UWidget* MakeField(UWidget& Value, ERTSCoopButton Kind, uint8 Seat);
	UWidget* MakeOptionList(const TArray<FRTSCoopOption>& Entries, float Width);
	UWidget* MakeOption(const FRTSCoopOption& Entry, bool bCurrent);
	// The text panel beside the list: one page per option, of which Describe shows one.
	UWidget* MakePages(const TArray<FRTSCoopOption>& Entries);
	UWidget* MakePage(const FRTSCoopOption& Entry);

	/**
	 * @brief A picture with wrapped texts to its right.
	 * @param Lines Destination column.
	 * @param Picture Left out when null.
	 * @param PictureSize Drawn size of the picture.
	 * @param Texts From top to bottom.
	 * @param Width Room for picture and texts together.
	 */
	void AddPictured(UVerticalBox& Lines, UTexture2D* Picture, float PictureSize, const TArray<UTextBlock*>& Texts,
		float Width);
	void Describe(int32 Value);
	void AddCatcher();
	bool TryOpenDropdown();
	void PlacePopup(UWidget& Popup, const FVector2D& FieldTop, const FVector2D& FieldBottom);
	void CloseDropdown();
	void RemoveDialog();

	UPROPERTY()
	TObjectPtr<UCanvasPanel> M_Root;

	UPROPERTY()
	TObjectPtr<UTextBlock> M_Title;

	UPROPERTY()
	TObjectPtr<UTextBlock> M_Subtitle;

	// Open fields by kind and seat; the popup is placed under the one that was pressed.
	UPROPERTY()
	TMap<int32, TObjectPtr<UWidget>> M_Fields;

	UPROPERTY()
	TObjectPtr<UWidget> M_Catcher;

	UPROPERTY()
	TObjectPtr<UWidget> M_Popup;

	UPROPERTY()
	TObjectPtr<UWidget> M_Aside;

	UPROPERTY()
	TObjectPtr<UWidget> M_DialogShade;

	UPROPERTY()
	TObjectPtr<UWidget> M_Dialog;

	bool bM_DialogClosing = false;

	// Pages of the open dropdown by option value.
	UPROPERTY()
	TMap<int32, TObjectPtr<UWidget>> M_Pages;

	struct FDropdown
	{
		ERTSCoopButton Kind = ERTSCoopButton::SetFaction;
		uint8 Seat = 0;
		bool bPendingOpen = false;
		bool bPendingClose = false;
		int32 WaitedFrames = 0;
		int32 SettleFrames = 0;
		// The page under the mouse; a rebuild by the other player's change shows it again.
		TOptional<int32> Described;
	};

	// Opened and closed a tick later, never inside the pressed button's own event.
	FDropdown M_Dropdown;
	FString M_LastStatus;
	TOptional<ERTSLobbyState> M_LastState;
};
