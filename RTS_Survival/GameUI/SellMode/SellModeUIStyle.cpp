// Copyright (C) Bas Blokzijl - All rights reserved.

#include "SellModeUIStyle.h"

#include "Blueprint/WidgetTree.h"
#include "Components/RichTextBlock.h"
#include "Components/RichTextBlockDecorator.h"
#include "Engine/DataTable.h"
#include "Components/TextBlock.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInterface.h"
#include "Styling/CoreStyle.h"
#include "RTS_Survival/Player/SellMode/RTSSellRules.h"
#include "RTS_Survival/Player/SellMode/RTSSellTypes.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTSRichTextConverters/FRTSRichTextConverter.h"

namespace SellModeUIStylePrivate
{
	// The wear only decorates: a tiny desired size so it never makes a panel bigger than its content.
	const FVector2D WearBrushDesiredSize(1.f, 1.f);
	// Dark steel stand-in when the plate material is missing, so the text stays readable.
	const FLinearColor MissingPlateFallbackTint(0.02f, 0.022f, 0.025f, 0.92f);
	// Spaces between the resources of one amounts line.
	const TCHAR* const ResourceGap = TEXT("   ");
	// The cost display's rich text setup (W_CostDisplay in the action UI uses the same two assets).
	const TCHAR* const ResourceTextStylesPath = TEXT("/Game/RTS_Survival/Blueprints/GameUI/ResourceUI/"
		"DT_Resources_RichText.DT_Resources_RichText");
	const TCHAR* const ResourceImageDecoratorPath = TEXT("/Game/RTS_Survival/Blueprints/GameUI/ResourceUI/"
		"ResourceImage_Decorator.ResourceImage_Decorator_C");
}

void SellModeUIStyle::ConfigureResourceRichText(URichTextBlock& RichText)
{
	using namespace SellModeUIStylePrivate;
	UDataTable* const TextStyles = LoadObject<UDataTable>(nullptr, ResourceTextStylesPath);
	UClass* const ImageDecorator = LoadClass<URichTextBlockDecorator>(nullptr, ResourceImageDecoratorPath);
	if (not IsValid(TextStyles) || not IsValid(ImageDecorator))
	{
		RTSFunctionLibrary::ReportError("The sell mode UI could not load the resource rich text assets."
			"\nAt function: SellModeUIStyle::ConfigureResourceRichText");
		return;
	}
	RichText.SetTextStyleSet(TextStyles);
	RichText.SetDecorators({ImageDecorator});
}

FSlateBrush SellModeUIStyle::MakePlateBrush(const TCHAR* const MaterialPath)
{
	FSlateBrush Brush;
	UMaterialInterface* const PlateMaterial = LoadObject<UMaterialInterface>(nullptr, MaterialPath);
	if (not IsValid(PlateMaterial))
	{
		RTSFunctionLibrary::ReportError(FString::Printf(
			TEXT("The sell mode UI could not load its plate %s.\nAt function: SellModeUIStyle::MakePlateBrush"),
			MaterialPath));
		Brush.TintColor = FSlateColor(SellModeUIStylePrivate::MissingPlateFallbackTint);
		return Brush;
	}
	Brush.SetResourceObject(PlateMaterial);
	Brush.ImageSize = PlateBrushSize;
	Brush.DrawAs = ESlateBrushDrawType::Image;
	Brush.Tiling = ESlateBrushTileType::Both;
	Brush.Margin = FMargin(0.f);
	return Brush;
}

FSlateBrush SellModeUIStyle::MakeWearBrush()
{
	FSlateBrush Brush;
	Brush.ImageSize = SellModeUIStylePrivate::WearBrushDesiredSize;
	Brush.DrawAs = ESlateBrushDrawType::Box;
	Brush.Margin = FMargin(WearSlicePixels / WearTexturePixels.X, WearSlicePixels / WearTexturePixels.Y);
	UTexture2D* const WearTexture = LoadObject<UTexture2D>(nullptr, WearTexturePath);
	if (not IsValid(WearTexture))
	{
		Brush.DrawAs = ESlateBrushDrawType::NoDrawType;
		return Brush;
	}
	Brush.SetResourceObject(WearTexture);
	return Brush;
}

FSlateBrush SellModeUIStyle::MakeSolidBrush(const FVector2D& Size)
{
	FSlateBrush Brush;
	Brush.DrawAs = ESlateBrushDrawType::Image;
	Brush.ImageSize = Size;
	return Brush;
}

FSlateFontInfo SellModeUIStyle::MakeFont(const int32 FontSize, const FName Typeface, const int32 LetterSpacing)
{
	FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle(Typeface, FontSize);
	Font.LetterSpacing = LetterSpacing;
	return Font;
}

UTextBlock* SellModeUIStyle::MakeText(UWidgetTree& WidgetTree, const int32 FontSize, const FName Typeface,
                                      const FLinearColor& Color, const int32 LetterSpacing)
{
	UTextBlock* const Text = WidgetTree.ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	Text->SetFont(MakeFont(FontSize, Typeface, LetterSpacing));
	Text->SetColorAndOpacity(FSlateColor(Color));
	Text->SetShadowOffset(TextShadowOffset);
	Text->SetShadowColorAndOpacity(TextShadowColor);
	return Text;
}

FString SellModeUIStyle::MakeResourceAmountsRichText(const TMap<ERTSResourceType, int32>& Amounts, const bool bAsLoss)
{
	FString Text;
	for (const TPair<ERTSResourceType, int32>& Pair : Amounts)
	{
		if (Pair.Value <= 0)
		{
			continue;
		}
		const FString Amount = (bAsLoss ? TEXT("-") : TEXT("+")) + FString::FromInt(Pair.Value);
		const ERTSResourceRichText Style = bAsLoss ? ERTSResourceRichText::Red : ERTSResourceRichText::Yellow;
		if (not Text.IsEmpty())
		{
			Text += SellModeUIStylePrivate::ResourceGap;
		}
		Text += FRTSRichTextConverter::GetResourceRichImage(Pair.Key) + TEXT(" ") +
			FRTSRichTextConverter::MakeStringRTSResource(Amount, Style);
	}
	return Text;
}

FString SellModeUIStyle::MakeResourceAmountsPlainText(const TMap<ERTSResourceType, int32>& Amounts)
{
	TArray<FString> Parts;
	for (const TPair<ERTSResourceType, int32>& Pair : Amounts)
	{
		if (Pair.Value > 0)
		{
			Parts.Add(FString::FromInt(Pair.Value) + TEXT(" ") + Global_GetResourceTypeDisplayString(Pair.Key));
		}
	}
	return FString::Join(Parts, TEXT(", "));
}

TArray<FText> SellModeUIStyle::MakeQuoteWarnings(const FRTSSellQuote& Quote)
{
	TArray<FText> Warnings;
	const FText Refusal = RTSSellRules::GetRefusalText(Quote.Refusal);
	if (not Refusal.IsEmpty())
	{
		Warnings.Add(Refusal);
		return Warnings;
	}
	const FString LostToStorage = MakeResourceAmountsPlainText(Quote.RefundLostToFullStorage);
	if (not LostToStorage.IsEmpty())
	{
		Warnings.Add(FText::Format(NSLOCTEXT("RTSSell", "WarnStorageFull", "Storage full: {0} will not fit."),
		                           FText::FromString(LostToStorage)));
	}
	const FString StoredLost = MakeResourceAmountsPlainText(Quote.StoredResourcesLost);
	if (not StoredLost.IsEmpty())
	{
		Warnings.Add(FText::Format(NSLOCTEXT("RTSSell", "WarnStoredLost", "The {0} stored in it is lost."),
		                           FText::FromString(StoredLost)));
	}
	return Warnings;
}

FText SellModeUIStyle::MakeQuoteDetail(const FRTSSellQuote& Quote)
{
	const int32 RefundPercent = FMath::RoundToInt32(RTSSellRules::RefundFraction * 100.f);
	FText Detail = FText::Format(NSLOCTEXT("RTSSell", "DetailRefund", "{0}% of its price"), RefundPercent);
	if (Quote.IncludedExpansionCount > 0)
	{
		Detail = FText::Format(NSLOCTEXT("RTSSell", "DetailExpansions",
		                                 "{0}, {1} {1}|plural(one=expansion,other=expansions) included"),
		                       Detail, Quote.IncludedExpansionCount);
	}
	if (not MakeResourceAmountsPlainText(Quote.TrainingRefund).IsEmpty())
	{
		Detail = FText::Format(NSLOCTEXT("RTSSell", "DetailTraining", "{0}, training refunded"), Detail);
	}
	return Detail;
}
