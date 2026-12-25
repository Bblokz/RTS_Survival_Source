// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderValueLook.h"

#define LOCTEXT_NAMESPACE "WorldBuilderValueLook"

const FLinearColor& WorldBuilderValueLook::GetRim()
{
	static const FLinearColor Rim = FLinearColor::FromSRGBColor(FColor(0xd7, 0x9a, 0x2b));
	return Rim;
}

const FLinearColor& WorldBuilderValueLook::GetFill()
{
	static const FLinearColor Fill = FLinearColor::FromSRGBColor(FColor(0x46, 0x33, 0x12));
	return Fill;
}

const FLinearColor& WorldBuilderValueLook::GetColor(const bool bIsPlace)
{
	static const FLinearColor Units = FLinearColor::FromSRGBColor(FColor(0x8f, 0xd6, 0x94));
	static const FLinearColor Place = FLinearColor::FromSRGBColor(FColor(0xff, 0xc6, 0x5c));
	return bIsPlace ? Place : Units;
}

FLinearColor WorldBuilderValueLook::GetColor(const EWorldBuilderSentenceValue Kind)
{
	return GetColor(Kind == EWorldBuilderSentenceValue::Place);
}

EWorldBuilderSentenceValue WorldBuilderValueLook::GetKind(const EWorldBuilderField Field, const int32 Key)
{
	if (not WorldBuilderFields::GetIsValue(Field, Key) && not WorldBuilderFields::GetIsOfVariable(Field, Key))
	{
		return EWorldBuilderSentenceValue::None;
	}
	return WorldBuilderFields::GetIsPlace(Field) ? EWorldBuilderSentenceValue::Place : EWorldBuilderSentenceValue::Units;
}

const TCHAR* WorldBuilderValueLook::GetIcon(const int32 Key, const bool bIsPlace)
{
	if (bIsPlace)
	{
		return TEXT("Points");
	}
	return Key == WorldBuilderFields::Attacker ? TEXT("Enemy") : TEXT("TriggerUnits");
}

FText WorldBuilderValueLook::GetTypeName(const bool bIsPlace)
{
	return bIsPlace ? LOCTEXT("Place", "Place") : LOCTEXT("Units", "Unit or building");
}

FText WorldBuilderValueLook::GetText(const FWorldBuilderSentencePart& Piece)
{
	if (Piece.Field != EWorldBuilderField::Text || Piece.Value == EWorldBuilderSentenceValue::None)
	{
		return Piece.Text;
	}
	FString Name = Piece.Text.ToString();
	Name.RemoveFromStart(TEXT("["));
	Name.RemoveFromEnd(TEXT("]"));
	return FText::FromString(Name);
}

bool WorldBuilderValueLook::GetHasValue(const TArray<FWorldBuilderSentencePart>& Pieces)
{
	return Pieces.ContainsByPredicate([](const FWorldBuilderSentencePart& Piece)
	{
		return Piece.Value != EWorldBuilderSentenceValue::None && not Piece.bIsEmpty;
	});
}

#undef LOCTEXT_NAMESPACE
