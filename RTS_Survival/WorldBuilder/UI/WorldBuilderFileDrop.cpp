// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderFileDrop.h"

#include "Components/PanelSlot.h"
#include "Framework/Application/SlateApplication.h"
#include "Input/DragAndDrop.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SNullWidget.h"

namespace WorldBuilderFileDropPrivate
{
	constexpr float DragCheckInterval = 0.f;

	TSharedPtr<FExternalDragOperation> GetFileDrag(const FDragDropEvent& Event)
	{
		const TSharedPtr<FExternalDragOperation> Drag = Event.GetOperationAs<FExternalDragOperation>();
		return Drag && Drag->HasFiles() && not Drag->GetFiles().IsEmpty() ? Drag : nullptr;
	}
}

/** @brief Lets the cutting room receive shell drops over its content and over empty space. */
class SWorldBuilderFileDrop : public SBox
{
public:
	void Construct(const FArguments&, UWorldBuilderFileDrop* const Owner)
	{
		M_Owner = Owner;
		SBox::Construct(SBox::FArguments());
	}

	virtual void OnDragEnter(const FGeometry&, const FDragDropEvent& Event) override
	{
		const TSharedPtr<FExternalDragOperation> Drag = WorldBuilderFileDropPrivate::GetFileDrag(Event);
		if (Drag)
		{
			Hover(Drag.ToSharedRef(), Event.GetScreenSpacePosition());
		}
	}

	virtual FReply OnDragOver(const FGeometry&, const FDragDropEvent& Event) override
	{
		const TSharedPtr<FExternalDragOperation> Drag = WorldBuilderFileDropPrivate::GetFileDrag(Event);
		if (not Drag)
		{
			return FReply::Unhandled();
		}
		const FVector2D Position = Event.GetScreenSpacePosition();
		Hover(Drag.ToSharedRef(), Position);
		// Slate gives the shell its copy effect from the handled reply.
		return CanDrop(Drag->GetFiles(), Position) ? FReply::Handled() : FReply::Unhandled();
	}

	virtual void OnDragLeave(const FDragDropEvent& Event) override
	{
		const TSharedPtr<FExternalDragOperation> Drag = WorldBuilderFileDropPrivate::GetFileDrag(Event);
		if (Drag && Drag == M_HoveredDrag)
		{
			FinishHover();
		}
	}

	virtual FReply OnDrop(const FGeometry&, const FDragDropEvent& Event) override
	{
		const TSharedPtr<FExternalDragOperation> Drag = WorldBuilderFileDropPrivate::GetFileDrag(Event);
		if (not Drag)
		{
			return FReply::Unhandled();
		}
		const FVector2D Position = Event.GetScreenSpacePosition();
		const bool bAccepts = CanDrop(Drag->GetFiles(), Position);
		if (bAccepts)
		{
			Drop(Drag->GetFiles(), Position);
		}
		if (bAccepts || Drag == M_HoveredDrag)
		{
			FinishHover();
		}
		return bAccepts ? FReply::Handled() : FReply::Unhandled();
	}

private:
	bool CanDrop(const TArray<FString>& Paths, const FVector2D& Position) const
	{
		const UWorldBuilderFileDrop* Owner = M_Owner.Get();
		if (not IsValid(Owner))
		{
			return false;
		}
		const auto CanAccept = Owner->CanDrop;
		return CanAccept && CanAccept(Paths, Position);
	}

	void Drop(const TArray<FString>& Paths, const FVector2D& Position) const
	{
		const UWorldBuilderFileDrop* Owner = M_Owner.Get();
		if (not IsValid(Owner))
		{
			return;
		}
		const auto OnDrop = Owner->OnDrop;
		if (OnDrop)
		{
			OnDrop(Paths, Position);
		}
	}

	void Hover(const TSharedRef<FExternalDragOperation>& Drag, const FVector2D& Position)
	{
		if (M_HoveredDrag && M_HoveredDrag != Drag)
		{
			FinishHover();
		}
		const UWorldBuilderFileDrop* Owner = M_Owner.Get();
		if (not IsValid(Owner))
		{
			return;
		}
		M_HoveredDrag = Drag;
		if (not bM_ChecksDrag && FSlateApplication::IsInitialized())
		{
			bM_ChecksDrag = true;
			RegisterActiveTimer(WorldBuilderFileDropPrivate::DragCheckInterval,
			                    FWidgetActiveTimerDelegate::CreateSP(this, &SWorldBuilderFileDrop::CheckDrag));
		}
		const auto OnHover = Owner->OnHover;
		if (OnHover)
		{
			OnHover(Drag->GetFiles(), Position);
		}
	}

	void FinishHover()
	{
		M_HoveredDrag.Reset();
		const UWorldBuilderFileDrop* Owner = M_Owner.Get();
		if (not IsValid(Owner))
		{
			return;
		}
		const auto OnLeave = Owner->OnLeave;
		if (OnLeave)
		{
			OnLeave();
		}
	}

	EActiveTimerReturnType CheckDrag(const double, const float)
	{
		// The shell can end a drag without sending a drop through this widget.
		if (M_HoveredDrag && FSlateApplication::IsInitialized() && FSlateApplication::Get().GetDragDroppingContent() == M_HoveredDrag)
		{
			return EActiveTimerReturnType::Continue;
		}
		bM_ChecksDrag = false;
		if (M_HoveredDrag)
		{
			FinishHover();
		}
		return EActiveTimerReturnType::Stop;
	}

	TWeakObjectPtr<UWorldBuilderFileDrop> M_Owner;
	TSharedPtr<FExternalDragOperation> M_HoveredDrag;
	bool bM_ChecksDrag = false;
};

TSharedRef<SWidget> UWorldBuilderFileDrop::RebuildWidget()
{
	// A visible Slate path receives shell drags over empty space. SBox leaves ordinary mouse events unhandled.
	const TSharedRef<SWorldBuilderFileDrop> Drop = SNew(SWorldBuilderFileDrop, this);
	M_Drop = Drop;
	UWidget* Content = GetContent();
	if (not IsValid(Content))
	{
		return Drop;
	}
	Drop->SetContent(Content->TakeWidget());
	return Drop;
}

void UWorldBuilderFileDrop::OnSlotAdded(UPanelSlot* const InSlot)
{
	if (not IsValid(InSlot) || not M_Drop)
	{
		return;
	}
	UWidget* Content = InSlot->Content;
	if (not IsValid(Content))
	{
		return;
	}
	M_Drop->SetContent(Content->TakeWidget());
}

void UWorldBuilderFileDrop::OnSlotRemoved(UPanelSlot* const)
{
	if (M_Drop)
	{
		M_Drop->SetContent(SNullWidget::NullWidget);
	}
}

void UWorldBuilderFileDrop::ReleaseSlateResources(const bool bReleaseChildren)
{
	Super::ReleaseSlateResources(bReleaseChildren);
	M_Drop.Reset();
}
