// Copyright (C) Bas Blokzijl - All rights reserved.

// The landscapes to choose from in UW_WorldBuilder: a large picture each, with the ground textures it is painted with.

#include "W_WorldBuilder.h"

#include "Blueprint/WidgetTree.h"
#include "Components/ButtonSlot.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Components/UniformGridPanel.h"
#include "Components/UniformGridSlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/WrapBox.h"
#include "WorldBuilderControls.h"
#include "WorldBuilderPanelParts.h"

namespace WorldBuilderLandscapesPrivate
{
	constexpr int32 LayersPerRow = 5;
	constexpr float LayerGap = 3.f;
	constexpr float CardPadding = 8.f;
	constexpr float NameTop = 5.f;
	constexpr float NameHeight = 22.f;

	int32 CountRows(const FWorldBuilderLandscapeTheme& Landscape)
	{
		return FMath::DivideAndRoundUp(Landscape.LayerIcons.Num(), LayersPerRow);
	}
}

UWidget* UW_WorldBuilder::MakeLayerPictures(const FWorldBuilderLandscapeTheme& Landscape, const float Width, const int32 Rows)
{
	using namespace WorldBuilderLandscapesPrivate;
	const float Side = (Width - LayerGap * (LayersPerRow - 1)) / LayersPerRow;
	UUniformGridPanel* const Grid = WidgetTree->ConstructWidget<UUniformGridPanel>();
	Grid->SetSlotPadding(FMargin(LayerGap * 0.5f));
	int32 Index = 0;
	for (const TPair<FName, TSoftObjectPtr<UTexture2D>>& Layer : Landscape.LayerIcons)
	{
		UTexture2D* const Picture = LoadPicture(Layer.Value);
		UImage* const Image = Parts().Steel().MakeImage(Picture ? RTSSteel::WholeBrush(Picture) : RTSSteel::EmptyBrush());
		// Takes the mouse for its tooltip; the click still goes to the card around it.
		Image->SetVisibility(ESlateVisibility::Visible);
		const FText* const Name = Landscape.LayerDisplayNames.Find(Layer.Key);
		Parts().AddTip(*Image, Name ? *Name : FText::FromName(Layer.Key));
		Grid->AddChildToUniformGrid(Parts().MakeSized(*Image, Side, Side), Index / LayersPerRow, Index % LayersPerRow);
		++Index;
	}
	// Every card is as high as the one with the most layers.
	UVerticalBox* const Top = WidgetTree->ConstructWidget<UVerticalBox>();
	UVerticalBoxSlot* const GridSlot = Top->AddChildToVerticalBox(Grid);
	GridSlot->SetHorizontalAlignment(HAlign_Left);
	GridSlot->SetPadding(FMargin(-LayerGap * 0.5f, 0.f));
	return Parts().MakeSized(*Top, Width, Rows * (Side + LayerGap));
}

void UW_WorldBuilder::AddLandscapeCards(UPanelWidget& Body, const FName ChosenId, const float PictureSize,
                                        TFunction<void(FName)> Choose)
{
	using namespace WorldBuilderLandscapesPrivate;
	const TArray<FWorldBuilderLandscapeTheme>& Landscapes = M_Editor->GetCatalog()->Landscapes;
	int32 Rows = 0;
	for (const FWorldBuilderLandscapeTheme& Landscape : Landscapes)
	{
		Rows = FMath::Max(Rows, CountRows(Landscape));
	}
	UWrapBox* const Cards = WorldBuilderPanelParts::AddTileBox(Parts(), Body, RTSSteel::SectionGap);
	for (const FWorldBuilderLandscapeTheme& Landscape : Landscapes)
	{
		UWorldBuilderPictureButton* const Card = WidgetTree->ConstructWidget<UWorldBuilderPictureButton>();
		constexpr bool bHasFrame = true;
		constexpr bool bCanClick = true;
		Card->InitLook(bHasFrame);
		Card->ShowState(Landscape.Id == ChosenId, bCanClick);
		UVerticalBox* const Column = WidgetTree->ConstructWidget<UVerticalBox>();
		UTexture2D* const Picture = LoadPicture(Landscape.Icon);
		UImage* const Image = Parts().Steel().MakeImage(Picture ? RTSSteel::WholeBrush(Picture) : RTSSteel::EmptyBrush());
		Column->AddChildToVerticalBox(Parts().MakeSized(*Image, PictureSize, PictureSize));
		UTextBlock* const Name = Parts().Steel().MakeText(Landscape.DisplayName, RTSSteel::SmallSize, M_Skin.Bright(), true);
		Name->SetJustification(ETextJustify::Center);
		Name->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
		Name->SetClipping(EWidgetClipping::ClipToBounds);
		Column->AddChildToVerticalBox(Parts().MakeSized(*Name, PictureSize, NameHeight))->SetPadding(FMargin(0.f, NameTop));
		Column->AddChildToVerticalBox(MakeLayerPictures(Landscape, PictureSize, Rows));
		Card->SetContent(Column);
		if (UButtonSlot* const ColumnSlot = Cast<UButtonSlot>(Column->Slot))
		{
			ColumnSlot->SetPadding(FMargin(CardPadding));
		}
		Parts().AddTip(*Card, Landscape.Description);
		Card->InitAction([this, Id = Landscape.Id, Choose] { RunNextTick([Id, Choose] { Choose(Id); }); });
		Cards->AddChildToWrapBox(Card);
	}
}
