// Copyright (C) Bas Blokzijl - All rights reserved.

// The buttons of UW_WorldBuilder that select everything of one kind and replace what is selected.

#include "W_WorldBuilder.h"

#include "WorldBuilderControls.h"

#define LOCTEXT_NAMESPACE "WorldBuilderAlike"

void UW_WorldBuilder::AddAlikeButtons(UPanelWidget& Body)
{
	UWorldBuilderButton* const Alike = Parts().MakeButton(LOCTEXT("Alike", "Select alike"), false,
	                                                      [this] { M_Editor->SelectAlike(); });
	Parts().AddTip(*Alike, LOCTEXT("AlikeTip", "Select everything like this on the map. Double click an object: only on the screen"));
	UWorldBuilderButton* const Replace = Parts().MakeButton(LOCTEXT("Replace", "Replace with..."), false,
	                                                        [this] { M_Editor->StartReplacing(); });
	Parts().AddTip(*Replace, LOCTEXT("ReplaceTip", "Then click a picture, also in another tab: 3, 4 or 5"));
	Parts().AddButtonRow(Body, {Alike, Replace});
}

void UW_WorldBuilder::AddReplaceChoice(UPanelWidget& Body)
{
	Parts().AddHeading(Body, FText::Format(LOCTEXT("Replacing", "Replace {0} {0}|plural(one=object,other=objects) with..."),
	                                       M_Editor->GetSelection().Num()));
	UWorldBuilderButton* const Stop = Parts().MakeButton(LOCTEXT("Stop", "Cancel"), false, [this] { M_Editor->Cancel(); });
	Parts().AddTip(*Stop, LOCTEXT("StopTip", "Keep the objects (Esc)"));
	Parts().AddButtonRow(Body, {Stop});
}

#undef LOCTEXT_NAMESPACE
