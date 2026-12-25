// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderRowWindow.h"

#include "Algo/BinarySearch.h"
#include "Blueprint/WidgetTree.h"
#include "Components/ScrollBox.h"
#include "Components/Spacer.h"

namespace WorldBuilderRowWindowPrivate
{
	// Up to here all rows are made at once.
	constexpr int32 MostWholeRows = 80;
	// Before the first frame the scroll box does not know its size.
	constexpr float UsualViewHeight = 900.f;

	void AddSpace(UScrollBox& Body, UWidgetTree& Tree, const float Height)
	{
		if (Height <= 0.f)
		{
			return;
		}
		USpacer* const Space = Tree.ConstructWidget<USpacer>();
		Space->SetSize(FVector2D(1.0, Height));
		Body.AddChild(Space);
	}
}

void FWorldBuilderRowWindow::Reset()
{
	M_Rows.Reset();
	M_Height = 0.f;
	M_Chosen = INDEX_NONE;
	M_Built = FIntPoint::ZeroValue;
}

void FWorldBuilderRowWindow::AddRow(const float Height, TFunction<void()> Add, const bool bIsChosen)
{
	M_Chosen = bIsChosen ? M_Rows.Num() : M_Chosen;
	M_Rows.Add({M_Height, MoveTemp(Add)});
	M_Height += Height;
}

float FWorldBuilderRowWindow::GetViewHeight(const UScrollBox& Body)
{
	const float Height = static_cast<float>(Body.GetCachedGeometry().GetLocalSize().Y);
	return Height > 0.f ? Height : WorldBuilderRowWindowPrivate::UsualViewHeight;
}

FIntPoint FWorldBuilderRowWindow::FindRange(const float Offset, const float ViewHeight, const float Around) const
{
	if (M_Rows.Num() <= WorldBuilderRowWindowPrivate::MostWholeRows)
	{
		return {0, M_Rows.Num()};
	}
	// The scroll box only limits the offset when it is drawn.
	const float Start = FMath::Clamp(Offset, 0.f, FMath::Max(M_Height - ViewHeight, 0.f));
	const int32 First = Algo::UpperBoundBy(M_Rows, Start - Around, &FRow::Top) - 1;
	const int32 End = Algo::UpperBoundBy(M_Rows, Start + ViewHeight + Around, &FRow::Top);
	return {FMath::Max(First, 0), End};
}

void FWorldBuilderRowWindow::Build(UScrollBox& Body, UWidgetTree& Tree)
{
	const float Offset = Body.GetScrollOffset();
	const float ViewHeight = GetViewHeight(Body);
	Body.ClearChildren();
	M_Built = FindRange(Offset, ViewHeight, ViewHeight);
	const auto GetTop = [this](const int32 Row) { return M_Rows.IsValidIndex(Row) ? M_Rows[Row].Top : M_Height; };
	WorldBuilderRowWindowPrivate::AddSpace(Body, Tree, GetTop(M_Built.X));
	for (int32 Row = M_Built.X; Row < M_Built.Y; ++Row)
	{
		M_Rows[Row].Add();
	}
	WorldBuilderRowWindowPrivate::AddSpace(Body, Tree, M_Height - GetTop(M_Built.Y));
	Body.SetScrollOffset(Offset);
}

bool FWorldBuilderRowWindow::GetNeedsBuild(const UScrollBox& Body) const
{
	constexpr float NothingAround = 0.f;
	const FIntPoint Seen = FindRange(Body.GetScrollOffset(), GetViewHeight(Body), NothingAround);
	return Seen.X < M_Built.X || Seen.Y > M_Built.Y;
}

void FWorldBuilderRowWindow::ShowChosen(UScrollBox& Body) const
{
	if (not M_Rows.IsValidIndex(M_Chosen))
	{
		return;
	}
	const float Top = M_Rows[M_Chosen].Top;
	const float Bottom = M_Rows.IsValidIndex(M_Chosen + 1) ? M_Rows[M_Chosen + 1].Top : M_Height;
	const float Offset = Body.GetScrollOffset();
	const float Lowest = FMath::Max(Bottom - GetViewHeight(Body), 0.f);
	const float Wanted = FMath::Max(FMath::Min(Offset, Top), Lowest);
	if (Wanted != Offset)
	{
		Body.SetScrollOffset(Wanted);
	}
}
