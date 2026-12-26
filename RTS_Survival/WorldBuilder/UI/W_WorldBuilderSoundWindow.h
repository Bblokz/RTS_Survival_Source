// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "RTS_Survival/GameUI/SteelSkin/RTSSteelSkin.h"
#include "RTS_Survival/WorldBuilder/Sounds/WorldBuilderSoundChange.h"

#include "W_WorldBuilderSoundWindow.generated.h"

class UAudioComponent;
class UHorizontalBox;
class UImage;
class UTextBlock;
class UTexture2D;
class UVerticalBox;
class UWorldBuilderButton;
class UWorldBuilderField;
class UWorldBuilderSoundTrim;
struct FWorldBuilderParts;

/** What the window gives back when the player accepts. */
struct FWorldBuilderSoundWindowResult
{
	// Has the id of the sound that the window began with when only its name, row or volume changed.
	FWorldBuilderOwnSound Sound;
	// How much later in the old sound the new one begins; below zero when it begins earlier. For its pieces on the timeline.
	float StartMoved = 0.f;
	// Where the sound came from, with the settings of now, for the next time.
	TOptional<FWorldBuilderSoundOrigin> Origin;
};

/**
 * @brief The window in which the player trims one imported sound, fades it, and sets its name, row and loudness. It lies over the
 * cutting room, changes nothing in the map by itself, and stays open until its owner takes it away.
 */
UCLASS()
class UW_WorldBuilderSoundWindow : public UUserWidget
{
	GENERATED_BODY()

public:
	/**
	 * @brief Call right after creating the widget.
	 * @param Sound A copy; the map can change meanwhile.
	 * @param Origin Its file, when the player imported it since the game started. Without it, or when the file is gone, the window works
	 * with the sound as it is in the map.
	 */
	void InitWindow(const FRTSSteelSkin& Skin, const FWorldBuilderOwnSound& Sound, const TOptional<FWorldBuilderSoundOrigin>& Origin);
	/** Brings the widgets up to date; runs before each frame. The automatic tests call it when nothing is drawn. */
	void UpdateWidgets();
	/** Space, from the keys of the builder. */
	void TogglePlay();
	/** As the button does; the result comes through OnAccept, at once or when the sound is packed. */
	void Accept();
	/** Shows why the sound could not go into the map; the player can change it and try again. */
	void ShowError(const FText& Error);

	/** For the automatic tests. */
	FWorldBuilderSoundChange& GetChange() { return M_Change; }

	TFunction<void(const FWorldBuilderSoundWindowResult& Result)> OnAccept;
	TFunction<void()> OnCancel;

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual void NativeDestruct() override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply NativeOnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply NativeOnMouseButtonDoubleClick(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply NativeOnMouseWheel(const FGeometry& Geometry, const FPointerEvent& Event) override;

private:
	enum class ELevel : uint8
	{
		Volume,
		FadeIn,
		FadeOut
	};

	struct FListen
	{
		double StartedAt = 0.0;
		int32 First = 0;
		int32 End = 0;
		TOptional<int32> Paused;
		TOptional<int32> Requested;
		bool bActive = false;
		bool bRefresh = false;
	};

	void BuildWindow();
	void BuildName(UVerticalBox& Body, const FWorldBuilderParts& Parts);
	void BuildWave(UVerticalBox& Body, const FWorldBuilderParts& Parts);
	void BuildTransport(UVerticalBox& Body, const FWorldBuilderParts& Parts);
	void BuildRows(UVerticalBox& Body, const FWorldBuilderParts& Parts);
	void BuildFooter(UVerticalBox& Body, const FWorldBuilderParts& Parts);
	void BuildLevels(const FWorldBuilderParts& Parts);
	void AddFade(UHorizontalBox& Row, const FWorldBuilderParts& Parts, const FText& Label, ELevel Level, float Value);
	void RefreshChoices();
	void RefreshControls();
	void RefreshTransport();
	void RunNextTick(TFunction<void()> Action);
	void ChangeLevel(ELevel Level, float Value, bool bIsFinal);
	void SelectTrack(EWorldBuilderFilmTrack Track);
	void ToggleLikeGame();
	void SetRange(FWorldBuilderSampleRange Range);
	void CutOffSilence();
	void Cancel();
	void DeliverResult();
	void StartListening(int32 Frame);
	void StopListening();
	void UpdateListening();
	int32 GetListeningFrame() const;
	bool GetCanEdit() const;
	bool GetHasControls() const;
	bool GetHasPreview() const;

	UPROPERTY()
	FRTSSteelSkin M_Skin;

	UPROPERTY()
	TObjectPtr<UVerticalBox> M_EditBody;
	UPROPERTY()
	TObjectPtr<UWorldBuilderField> M_Name;
	UPROPERTY()
	TObjectPtr<UWorldBuilderSoundTrim> M_Wave;
	UPROPERTY()
	TObjectPtr<UVerticalBox> M_LevelPanel;
	UPROPERTY()
	TObjectPtr<UVerticalBox> M_CheckPanel;
	UPROPERTY()
	TArray<TObjectPtr<UWorldBuilderButton>> M_RowButtons;
	UPROPERTY()
	TObjectPtr<UWorldBuilderButton> M_Apply;
	UPROPERTY()
	TObjectPtr<UImage> M_PlayPicture;
	UPROPERTY()
	TObjectPtr<UTexture2D> M_PlayIcon;
	UPROPERTY()
	TObjectPtr<UTexture2D> M_PauseIcon;
	UPROPERTY()
	TObjectPtr<UTextBlock> M_PlayTip;
	UPROPERTY()
	TObjectPtr<UTextBlock> M_Time;
	UPROPERTY()
	TObjectPtr<UTextBlock> M_ErrorText;
	UPROPERTY()
	TObjectPtr<UAudioComponent> M_Preview;

	FWorldBuilderSoundChange M_Change;
	TArray<TFunction<void()>> M_NextTick;
	FListen M_Listen;
	FText M_MapError;
	bool bM_RebuildLevels = false;
	bool bM_RefreshChoices = false;
	bool bM_ShowPause = false;
	bool bM_Closed = false;
};
