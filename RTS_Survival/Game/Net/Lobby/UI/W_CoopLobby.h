#pragma once

#include "Blueprint/UserWidget.h"
#include "Styling/SlateBrush.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "../RTSLobbyService.h"
#include "W_CoopLobby.generated.h"

class SVerticalBox;
class SHorizontalBox;

enum class ERTSCoopButton : uint8
{
	Refresh, Host, Join, Cancel, Back, Leave, Ready, Start, Map, Difficulty, Personality,
	Enemy, Colour, Faction, Commander, Cards, Variant, Recover
};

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
};

/** @brief Display LAN results by opaque handle and disable competing operations during discovery. */
UCLASS()
class UW_CoopBrowser : public UUserWidget
{
	GENERATED_BODY()
public:
	static void Show(UWorld& World);
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;
protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeTick(const FGeometry& Geometry, float Delta) override;
	virtual void Populate(URTSLobbyService& Service);
	virtual FReply Press(ERTSCoopButton Action, FGuid Handle);
	TSharedRef<SHorizontalBox> Line();
	/**
	 * @brief Keep each join button bound to the displayed search result across refreshes.
	 * @param Row Destination control strip.
	 * @param Label Visible action or current selection.
	 * @param Action Command passed to the owning screen.
	 * @param bEnabled Current role and busy gate.
	 * @param Handle Opaque search key for Join only.
	 */
	void Button(SHorizontalBox& Row, const FString& Label, ERTSCoopButton Action, bool bEnabled, FGuid Handle = FGuid());
	void Text(SHorizontalBox& Row, const FString& Label, bool bTitle = false);
	TSharedPtr<SVerticalBox> M_Body;
	FRTSLobbyView M_View;
	uint8 M_Seat = 0;
	UPROPERTY()
	FSlateBrush M_Energy;

	UPROPERTY()
	FSlateBrush M_Preview;
private:
	UPROPERTY()
	FSlateBrush M_Glass;

	FString M_LastStatus;
	TOptional<ERTSLobbyState> M_LastState;
};

/** @brief Draw both seats from a single revision and submit only the local seat's choices. */
UCLASS()
class UW_CoopLobby final : public UW_CoopBrowser
{
	GENERATED_BODY()
public:
	static void Show(APlayerController& Player);
protected:
	virtual void Populate(URTSLobbyService& Service) override;
	virtual FReply Press(ERTSCoopButton Action, FGuid Handle) override;
private:
	void SeatRow(uint8 Seat, bool bEditing);
	void SharedRow(bool bEditing);
	bool bM_Content = false;
};
