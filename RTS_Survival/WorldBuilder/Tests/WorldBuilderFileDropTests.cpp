// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Components/SizeBox.h"
#include "Input/DragAndDrop.h"
#include "RTS_Survival/WorldBuilder/UI/WorldBuilderFileDrop.h"
#include "Widgets/SNullWidget.h"

namespace WorldBuilderFileDropTestsPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	const FVector2D Position(24.0, 75.0);

	FPointerEvent MakePointer()
	{
		return FPointerEvent(0, Position, Position, TSet<FKey>(), EKeys::LeftMouseButton, 0.f, FModifierKeysState());
	}

	FDragDropEvent MakeFileDrag()
	{
		return FDragDropEvent(MakePointer(), FExternalDragOperation::NewFiles({TEXT("take.wav")}));
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFileDropAcceptedTest, "RTS.WorldBuilder.FileDrop.Accepted",
	WorldBuilderFileDropTestsPrivate::Flags)

bool FWorldBuilderFileDropAcceptedTest::RunTest(const FString&)
{
	using namespace WorldBuilderFileDropTestsPrivate;
	UWorldBuilderFileDrop* const Drop = NewObject<UWorldBuilderFileDrop>();
	bool bReceived = false;
	Drop->CanDrop = [](const TArray<FString>&, const FVector2D&) { return true; };
	Drop->OnDrop = [this, &bReceived](const TArray<FString>& Paths, const FVector2D& ScreenPosition)
	{
		bReceived = true;
		TestTrue(TEXT("The chosen file arrives at the drop target"),
		         Paths.Num() == 1 && Paths[0].Equals(TEXT("take.wav"), ESearchCase::CaseSensitive));
		TestEqual(TEXT("The drop uses screen coordinates"), ScreenPosition, Position);
	};
	const TSharedRef<SWidget> Slate = Drop->TakeWidget();
	const FDragDropEvent Drag = MakeFileDrag();
	Slate->OnDragEnter(FGeometry(), Drag);
	TestTrue(TEXT("Hovering an accepting target asks Windows for a copy"), Slate->OnDragOver(FGeometry(), Drag).IsEventHandled());
	TestTrue(TEXT("The accepting target handles the drop"), Slate->OnDrop(FGeometry(), Drag).IsEventHandled());
	TestTrue(TEXT("The target is told about the drop"), bReceived);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFileDropRejectedTest, "RTS.WorldBuilder.FileDrop.Rejected",
	WorldBuilderFileDropTestsPrivate::Flags)

bool FWorldBuilderFileDropRejectedTest::RunTest(const FString&)
{
	using namespace WorldBuilderFileDropTestsPrivate;
	UWorldBuilderFileDrop* const Drop = NewObject<UWorldBuilderFileDrop>();
	bool bAccepts = true;
	Drop->CanDrop = [&bAccepts](const TArray<FString>&, const FVector2D&) { return bAccepts; };
	Drop->OnDrop = [this](const TArray<FString>&, const FVector2D&) { AddError(TEXT("A rejected file was dropped")); };
	const TSharedRef<SWidget> Slate = Drop->TakeWidget();
	const FDragDropEvent Drag = MakeFileDrag();
	Slate->OnDragEnter(FGeometry(), Drag);
	TestTrue(TEXT("The target accepts while the player hovers"), Slate->OnDragOver(FGeometry(), Drag).IsEventHandled());
	bAccepts = false;
	TestFalse(TEXT("The target checks again before accepting a drop"), Slate->OnDrop(FGeometry(), Drag).IsEventHandled());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFileDropLeaveTest, "RTS.WorldBuilder.FileDrop.Leave",
	WorldBuilderFileDropTestsPrivate::Flags)

bool FWorldBuilderFileDropLeaveTest::RunTest(const FString&)
{
	using namespace WorldBuilderFileDropTestsPrivate;
	UWorldBuilderFileDrop* const Drop = NewObject<UWorldBuilderFileDrop>();
	bool bShowsHover = false;
	int32 Leaves = 0;
	Drop->OnHover = [&bShowsHover](const TArray<FString>&, const FVector2D&) { bShowsHover = true; };
	Drop->OnLeave = [&bShowsHover, &Leaves]()
	{
		bShowsHover = false;
		++Leaves;
	};
	const TSharedRef<SWidget> Slate = Drop->TakeWidget();
	const FDragDropEvent Drag = MakeFileDrag();
	Slate->OnDragEnter(FGeometry(), Drag);
	TestTrue(TEXT("The target shows a hover as soon as the files enter"), bShowsHover);
	Slate->OnDragLeave(Drag);
	TestFalse(TEXT("Leaving without a drop clears the hover"), bShowsHover);
	Slate->OnDragLeave(Drag);
	TestEqual(TEXT("The target leaves the same hover only once"), Leaves, 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFileDropTextTest, "RTS.WorldBuilder.FileDrop.Text",
	WorldBuilderFileDropTestsPrivate::Flags)

bool FWorldBuilderFileDropTextTest::RunTest(const FString&)
{
	using namespace WorldBuilderFileDropTestsPrivate;
	UWorldBuilderFileDrop* const Drop = NewObject<UWorldBuilderFileDrop>();
	Drop->CanDrop = [this](const TArray<FString>&, const FVector2D&)
	{
		AddError(TEXT("The file target was asked to accept text"));
		return true;
	};
	Drop->OnHover = [this](const TArray<FString>&, const FVector2D&) { AddError(TEXT("Text hovered like a file")); };
	Drop->OnLeave = [this]() { AddError(TEXT("Text left like a file")); };
	const TSharedRef<SWidget> Slate = Drop->TakeWidget();
	const FDragDropEvent Drag(MakePointer(), FExternalDragOperation::NewText(TEXT("take.wav")));
	Slate->OnDragEnter(FGeometry(), Drag);
	TestFalse(TEXT("Dragging text is unhandled"), Slate->OnDragOver(FGeometry(), Drag).IsEventHandled());
	TestFalse(TEXT("Dropping text is unhandled"), Slate->OnDrop(FGeometry(), Drag).IsEventHandled());
	Slate->OnDragLeave(Drag);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFileDropMouseTest, "RTS.WorldBuilder.FileDrop.Mouse",
	WorldBuilderFileDropTestsPrivate::Flags)

bool FWorldBuilderFileDropMouseTest::RunTest(const FString&)
{
	using namespace WorldBuilderFileDropTestsPrivate;
	UWorldBuilderFileDrop* const Drop = NewObject<UWorldBuilderFileDrop>();
	const TSharedRef<SWidget> Slate = Drop->TakeWidget();
	const FPointerEvent Mouse = MakePointer();
	TestFalse(TEXT("An empty drop target leaves clicks to the surrounding widgets"), Slate->OnMouseButtonDown(FGeometry(), Mouse).IsEventHandled());
	TestFalse(TEXT("An empty drop target leaves mouse motion unhandled"), Slate->OnMouseMove(FGeometry(), Mouse).IsEventHandled());
	TestFalse(TEXT("An empty drop target leaves the wheel unhandled"), Slate->OnMouseWheel(FGeometry(), Mouse).IsEventHandled());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFileDropContentTest, "RTS.WorldBuilder.FileDrop.Content",
	WorldBuilderFileDropTestsPrivate::Flags)

bool FWorldBuilderFileDropContentTest::RunTest(const FString&)
{
	UWorldBuilderFileDrop* const Drop = NewObject<UWorldBuilderFileDrop>();
	USizeBox* const Child = NewObject<USizeBox>(Drop);
	const TSharedRef<SWidget> Slate = Drop->TakeWidget();
	Drop->SetContent(Child);
	if (not TestEqual(TEXT("There is one Slate content slot"), Slate->GetChildren()->Num(), 1))
	{
		return false;
	}
	TestTrue(TEXT("Content added after rebuild is in the Slate slot"), Slate->GetChildren()->GetChildAt(0) == Child->TakeWidget());
	Drop->RemoveChild(Child);
	const FChildren* Children = Slate->GetChildren();
	TestTrue(TEXT("Removing the child clears the Slate slot"),
	         Children->Num() == 0 || (Children->Num() == 1 && Children->GetChildAt(0) == SNullWidget::NullWidget));
	return true;
}

#endif
