#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "RTS_Survival/FactionSystem/FactionSelection/TeamColorPicker/FactionTeamColorPickerLayout.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/GameUI/Healthbar/MatchBarColors.h"
#include "RTS_Survival/GameUI/Healthbar/W_HealthBar.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSMatchBarCaptureTest, "RTS.UI.HealthBar.Capture",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSMatchBarCaptureTest::RunTest(const FString& Parameters)
{
	FHealthBarCustomization Settings;
	Settings.DamageBarColor = FLinearColor::Blue;
	const FLinearColor Camo = FLinearColor::Transparent;
	const FMatchBarColors Hostile(Settings, EMatchBarRelation::Enemy, Camo);
	TestFalse(TEXT("Enemy override disables gradient"), Hostile.bGradient);
	TestTrue(TEXT("Enemy fill"), Hostile.Progress.Equals(Settings.EnemyColor));
	TestTrue(TEXT("Enemy damage"), Hostile.Damage.Equals(Settings.EnemyDamageColor));

	const FMatchBarColors Captured(Settings, EMatchBarRelation::Own, FLinearColor::Yellow);
	TestTrue(TEXT("Capture restores the gradient"), Captured.bGradient);
	TestTrue(TEXT("Gradient needs an untinted material"), Captured.Progress.Equals(FLinearColor::White));
	TestTrue(TEXT("Capture restores ordinary damage"), Captured.Damage.Equals(Settings.DamageBarColor));
	TestFalse(TEXT("Capture restores the authored label"), Captured.Label.IsSet());
	const FMatchBarColors Recaptured(Settings, EMatchBarRelation::Enemy, Camo);
	TestTrue(TEXT("Recapture restores enemy label and fill"), Recaptured.Label.IsSet()
		&& Recaptured.Label.GetValue().Equals(Settings.EnemyColor) && Recaptured.Progress.Equals(Hostile.Progress));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSMatchBarCustomTest, "RTS.UI.HealthBar.CustomColors",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSMatchBarCustomTest::RunTest(const FString& Parameters)
{
	FHealthBarCustomization Settings;
	Settings.OverWriteGradientColor = FLinearColor::Blue;
	const FLinearColor Camo = FLinearColor::Transparent;
	Settings.bUseGreenRedGradient = false;
	const FMatchBarColors FixedEnemy(Settings, EMatchBarRelation::Enemy, Camo);
	TestTrue(TEXT("Enemy overrides fixed fill"), FixedEnemy.Progress.Equals(Settings.EnemyColor));
	Settings.bUseEnemyColorIfEnemy = false;
	for (const bool bGradient : {false, true})
	{
		Settings.bUseGreenRedGradient = bGradient;
		const FMatchBarColors Own(Settings, EMatchBarRelation::Own, FLinearColor::Red);
		const FMatchBarColors Neutral(Settings, EMatchBarRelation::Other, Camo);
		const FLinearColor Authored = bGradient ? FLinearColor::White : Settings.OverWriteGradientColor;
		TestTrue(TEXT("Own restores authored fill and damage"), Own.bUseAuthoredLabels && Own.bGradient == bGradient
			&& Own.Progress.Equals(Authored) && Own.Damage.Equals(Settings.DamageBarColor) && not Own.Label.IsSet());
		TestTrue(TEXT("Neutral preserves custom settings"), Neutral.bGradient == bGradient
			&& Neutral.Progress.Equals(Authored) && Neutral.Damage.Equals(Own.Damage) && not Neutral.Label.IsSet());
		const FMatchBarColors Allied(Settings, EMatchBarRelation::Ally, FLinearColor::Yellow);
		TestTrue(TEXT("Ally overrides even fixed fill"), not Allied.bGradient && Allied.Progress.Equals(FLinearColor::Yellow));
		const FMatchBarColors Enemy(Settings, EMatchBarRelation::Enemy, FLinearColor::Yellow);
		TestTrue(TEXT("Painted enemy follows paint"), not Enemy.bGradient && Enemy.Progress.Equals(Allied.Progress)
			&& Enemy.Damage.Equals(Allied.Damage) && Enemy.Label.IsSet() && Enemy.Label.GetValue().Equals(Enemy.Progress));
		const FMatchBarColors Unpainted(Settings, EMatchBarRelation::Enemy, Camo);
		TestTrue(TEXT("Unpainted enemy uses authored enemy colours"), not Unpainted.bGradient
			&& Unpainted.Progress.Equals(Settings.EnemyColor) && Unpainted.Damage.Equals(Settings.EnemyDamageColor));
		const FMatchBarColors RedAlly(Settings, EMatchBarRelation::Ally, FLinearColor::Red);
		TestTrue(TEXT("Do not substitute a different red"), RedAlly.Progress.Equals(Unpainted.Progress));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSMatchBarHealthChangeTest, "RTS.UI.HealthBar.HealthChange",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSMatchBarHealthChangeTest::RunTest(const FString& Parameters)
{
	UW_HealthBar* const Bar = NewObject<UW_HealthBar>();
	Bar->M_HealthBarImage = NewObject<UImage>(Bar);
	Bar->M_UnitNameText = NewObject<UTextBlock>(Bar);
	const FSlateColor AuthoredName(FLinearColor::Blue);
	Bar->M_FriendlyNameColor = AuthoredName;
	constexpr float Damaged = 0.25f;
	constexpr float Repaired = 0.85f;
	Bar->M_HealthBar_State.M_CurrentPercentage = Damaged;
	const FHealthBarCustomization Settings;
	const FMatchBarColors Ally(Settings, EMatchBarRelation::Ally, FLinearColor::Yellow);
	const FMatchBarColors Own(Settings, EMatchBarRelation::Own, FLinearColor::Blue);
	const FMatchBarColors Enemy(Settings, EMatchBarRelation::Enemy, FLinearColor::Transparent);
	Bar->ApplyMatchTint(Ally);
	Bar->UpdateColorForNewPercentage(Repaired);
	Bar->UpdateColorForNewPercentage(Damaged);
	TestTrue(TEXT("Healing and damage leave team paint untinted"),
		Bar->M_HealthBarImage->GetColorAndOpacity().Equals(FLinearColor::White));
	Bar->ApplyMatchTint(Own);
	const FLinearColor OwnTint = Bar->GetColorGradientForHeath(Damaged);
	TestTrue(TEXT("Own restores current gradient and name"), Bar->M_HealthBarImage->GetColorAndOpacity().Equals(OwnTint)
		&& Bar->M_UnitNameText->GetColorAndOpacity() == AuthoredName);
	Bar->ApplyMatchTint(Enemy);
	TestTrue(TEXT("Enemy clears gradient and recolours name"), Bar->M_HealthBarImage->GetColorAndOpacity().Equals(FLinearColor::White)
		&& Bar->M_UnitNameText->GetColorAndOpacity() == FSlateColor(Settings.EnemyColor));
	Bar->ApplyMatchTint(Own);
	TestTrue(TEXT("Back to own at same HP"), Bar->GetCurrentPercentage() == Damaged
		&& Bar->M_HealthBarImage->GetColorAndOpacity().Equals(OwnTint) && Bar->M_UnitNameText->GetColorAndOpacity() == AuthoredName);
	Bar->ApplyMatchTint(Ally);
	Bar->UpdateColorForNewPercentage(Repaired);
	TestTrue(TEXT("Back to ally restores team label and clears gradient"),
		Bar->M_UnitNameText->GetColorAndOpacity() == FSlateColor(FLinearColor::Yellow)
		&& Bar->M_HealthBarImage->GetColorAndOpacity().Equals(FLinearColor::White));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSMatchBarViewerTest, "RTS.UI.HealthBar.Viewer",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSMatchBarViewerTest::RunTest(const FString& Parameters)
{
	constexpr uint8 Host = FRTSMatchSlots::Host;
	constexpr uint8 Guest = FRTSMatchSlots::Guest;
	constexpr uint8 Yellow = 4;
	constexpr uint8 Blue = 2;
	constexpr uint8 Camo = 0;
	constexpr uint32 Revision = 1;
	const FRTSSeatChoice First = {Host, ERTSFaction::GerBreakthroughDoctrine, Yellow, Host};
	const FRTSSeatChoice Second = {Guest, ERTSFaction::GerStrikeDivision, Blue, Guest};
	for (const uint8 Viewer : {Host, Guest})
	{
		FRTSMatchSlots Slots;
		if (not TestTrue(TEXT("Valid co-op setup"), Slots.ConfigureRows(Revision, First, Second, Camo, Viewer)))
		{
			return false;
		}
		const uint8 Ally = Viewer == Host ? Guest : Host;
		TestTrue(TEXT("Viewer owns their bar"), FMatchBarColors::Relation(Slots, Viewer) == EMatchBarRelation::Own);
		TestTrue(TEXT("Other seat is allied"), FMatchBarColors::Relation(Slots, Ally) == EMatchBarRelation::Ally);
		TestTrue(TEXT("Soviet is enemy"), FMatchBarColors::Relation(Slots, FRTSMatchSlots::Soviet) == EMatchBarRelation::Enemy);
		TestTrue(TEXT("Neutral"), FMatchBarColors::Relation(Slots, RTSPlayers::NeutralOwner) == EMatchBarRelation::Other);
		TestTrue(TEXT("Unknown"), FMatchBarColors::Relation(Slots, INDEX_NONE) == EMatchBarRelation::Other);
		const FHealthBarCustomization Settings;
		const FMatchBarColors Colors(Settings, FMatchBarColors::Relation(Slots, Ally), Slots.Paint(Ally));
		TestTrue(TEXT("Other seat uses actual picker colour"), Colors.Progress.Equals(Slots.Paint(Ally))
			&& not Colors.bUseAuthoredLabels && not Colors.bGradient);
		const FMatchBarColors Enemy(Settings, EMatchBarRelation::Enemy, Slots.Paint(FRTSMatchSlots::Soviet));
		TestTrue(TEXT("Camo does not use grey icon tint"), Enemy.Progress.Equals(Settings.EnemyColor)
			&& not Enemy.Progress.Equals(Slots.Icon(FRTSMatchSlots::Soviet)));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSMatchBarPaletteTest, "RTS.UI.HealthBar.Palette",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSMatchBarPaletteTest::RunTest(const FString& Parameters)
{
	constexpr float ContrastOffset = 0.05f;
	constexpr float MinimumContrast = 3.f;
	constexpr float MinimumLabelLight = 0.4f;
	const FHealthBarCustomization Settings;
	const auto Options = FactionTeamColorPickerLayout::GetTeamColorOptions();
	for (const auto& Option : Options)
	{
		const FLinearColor Paint = Option.Color;
		const FLinearColor Label = FMatchBarColors::ReadableLabel(Paint);
		if (Paint.A <= 0.f)
		{
			TestTrue(TEXT("Camo stays transparent"), Label.Equals(Paint));
			continue;
		}
		const FMatchBarColors Colors(Settings, EMatchBarRelation::Ally, Paint);
		const float Fill = FMatchBarColors::Luminance(Colors.Progress);
		const float Damage = FMatchBarColors::Luminance(Colors.Damage);
		const FString Name = Option.Name.ToString();
		TestTrue(Name + TEXT(" unchanged fill"), Colors.Progress.Equals(Paint) && not Colors.bGradient);
		TestTrue(Name + TEXT(" fill contrasts with black"), (Fill + ContrastOffset) / ContrastOffset >= MinimumContrast);
		TestTrue(Name + TEXT(" visible damage segment"), (FMath::Max(Fill, Damage) + ContrastOffset)
			/ (FMath::Min(Fill, Damage) + ContrastOffset) >= MinimumContrast);
		TestTrue(Name + TEXT(" readable label"), FMatchBarColors::Luminance(Label) + UE_KINDA_SMALL_NUMBER >= MinimumLabelLight);
		TestTrue(Name + TEXT(" bright label unchanged"), Fill < MinimumLabelLight || Label.Equals(Paint));
	}
	return true;
}

#endif
