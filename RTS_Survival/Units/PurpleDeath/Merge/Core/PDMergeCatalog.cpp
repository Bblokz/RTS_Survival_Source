#include "RTS_Survival/Units/PurpleDeath/Merge/Core/PDMergeCatalog.h"

#include "RTS_Survival/Units/PurpleDeath/Merge/Core/PDMergeRow.h"
#include "Misc/Crc.h"
#include "UObject/UnrealType.h"

namespace
{
	bool IsPositive(const float Number)
	{
		return FMath::IsFinite(Number) && Number > 0.f;
	}

	bool IsGameDuration(const float Seconds)
	{
		constexpr float MinimumGameSeconds = 0.001f;
		constexpr float MaximumGameSeconds = static_cast<float>(MAX_int32) * MinimumGameSeconds;
		return FMath::IsFinite(Seconds) && Seconds >= MinimumGameSeconds && Seconds <= MaximumGameSeconds;
	}

	bool IsFraction(const float Number)
	{
		return IsPositive(Number) && Number <= 1.f;
	}

	bool IsValidPolicy(const FPDMergeRow& Row)
	{
		return Row.Kind == EPDMergeRowKind::Policy && Row.MaxSources > 0
			&& IsFraction(Row.MinHealthFraction) && IsFraction(Row.TrialFraction) && Row.TrialFraction < 1.f
			&& IsPositive(Row.GapCm) && IsPositive(Row.SettleSpeedCms) && IsGameDuration(Row.SettleSeconds)
			&& IsGameDuration(Row.StepSeconds) && Row.StepSeconds <= Row.SettleSeconds
			&& IsGameDuration(Row.RepathSeconds) && IsGameDuration(Row.TimeoutSeconds) && Row.RepathSeconds <= Row.TimeoutSeconds
			&& IsGameDuration(Row.FeedSeconds) && IsGameDuration(Row.GrowthFeedSeconds)
			&& Row.GrowthFeedSeconds <= Row.FeedSeconds && Row.StepSeconds <= Row.GrowthFeedSeconds
			&& IsGameDuration(Row.QuietSeconds) && IsGameDuration(Row.InterruptSeconds) && Row.QuietSeconds <= Row.InterruptSeconds
			&& IsGameDuration(Row.RipenSecondsPerPoint)
			&& IsGameDuration(Row.AIStartSeconds) && IsGameDuration(Row.AIPlanSeconds) && IsGameDuration(Row.AIQuietSeconds)
			&& IsPositive(Row.AIRadiusCm) && IsFraction(Row.AIHostHealthFraction) && IsGameDuration(Row.AIBackoffSeconds)
			&& IsPositive(Row.AIThreatRangeCm) && IsGameDuration(Row.AIMemorySeconds) && Row.AIKeepPacks >= 0
			&& Row.AIMinFanTargets > 0;
	}

	bool IsValidDonor(const FPDMergeRow& Row)
	{
		return Row.Kind == EPDMergeRowKind::Unit && Row.Tier > 0 && Row.Seats == 0 && Row.Weight > 0
			&& Row.Effect == EPDMergeEffect::Sting && Row.Target == EPDMergeTarget::HostileGroundInfantry
			&& IsGameDuration(Row.CooldownSeconds) && IsPositive(Row.DamageMultiplier);
	}

	const TCHAR* DeliveryProblem(const FPDMergeRow* Row, const EPDMergeDelivery Expected)
	{
		if (Row == nullptr)
		{
			return TEXT("missing signature delivery row; add the pair key from PDMerge.csv");
		}
		if (Row->Kind != EPDMergeRowKind::Delivery || Row->Shape != Expected)
		{
			return Expected == EPDMergeDelivery::Fan
				? TEXT("set Kind to Delivery and Shape to Fan")
				: TEXT("set Kind to Delivery and Shape to Wire");
		}
		if (not IsPositive(Row->RangeCm) || Row->MaxVictims <= 0)
		{
			return TEXT("RangeCm and MaxVictims must be positive");
		}
		if (not IsGameDuration(Row->DelaySeconds))
		{
			return TEXT("DelaySeconds must be finite and at least one millisecond within the game-clock range");
		}
		if (Row->Shape == EPDMergeDelivery::Fan)
		{
			constexpr float MaxHalfAngle = 90.f;
			const bool bValidFan = Row->MinRangeCm == 0.f && IsPositive(Row->AimHalfAngleDegrees)
				&& Row->AimHalfAngleDegrees <= MaxHalfAngle && IsPositive(Row->FanHalfAngleDegrees)
				&& Row->FanHalfAngleDegrees <= MaxHalfAngle;
			return bValidFan ? nullptr : TEXT("set MinRangeCm to zero and both Fan half angles within (0, 90]");
		}
		const bool bValidWire = IsPositive(Row->MinRangeCm) && Row->MinRangeCm < Row->RangeCm
			&& IsPositive(Row->WireLengthCm) && IsPositive(Row->WireWidthCm)
			&& IsGameDuration(Row->WireLifeSeconds) && IsPositive(Row->BurstRadiusCm);
		return bValidWire ? nullptr : TEXT("set MinRangeCm below RangeCm and positive WireLengthCm, WireWidthCm, WireLifeSeconds and BurstRadiusCm");
	}

	const FPDMergeRow* FindRow(const UDataTable& Table, const FName Key)
	{
		return Table.FindRow<FPDMergeRow>(Key, TEXT("PDMerge"), false);
	}

	void Report(const bool bReportErrors, const FName Key, const TCHAR* Reason)
	{
		if (bReportErrors)
		{
			UE_LOG(LogTemp, Warning, TEXT("%s [%s]: %s"), PDMerge::Catalog::AssetPath, *Key.ToString(), Reason);
		}
	}

	FPDMergeSettings Resolve(const FPDMergeRow& Policy, const FPDMergeRow& Donor,
		const FPDMergeRow& Host, const FPDMergeRow& Delivery)
	{
		FPDMergeSettings Settings;
		Settings.Weight = Donor.Weight;
		Settings.Capacity = Host.Capacity;
		Settings.CooldownSeconds = Donor.CooldownSeconds;
		Settings.DamageMultiplier = Donor.DamageMultiplier;
		Settings.Shape = Delivery.Shape == EPDMergeDelivery::Fan ? EPDGiftShape::Fan : EPDGiftShape::Wire;
		Settings.MaxSources = Policy.MaxSources;
		Settings.MinHealthFraction = Policy.MinHealthFraction;
		Settings.TrialFraction = Policy.TrialFraction;
		Settings.GapCm = Policy.GapCm;
		Settings.SettleSpeedCms = Policy.SettleSpeedCms;
		Settings.SettleSeconds = Policy.SettleSeconds;
		Settings.StepSeconds = Policy.StepSeconds;
		Settings.RepathSeconds = Policy.RepathSeconds;
		Settings.TimeoutSeconds = Policy.TimeoutSeconds;
		Settings.FeedSeconds = Policy.FeedSeconds;
		Settings.GrowthFeedSeconds = Policy.GrowthFeedSeconds;
		Settings.QuietSeconds = Policy.QuietSeconds;
		Settings.InterruptSeconds = Policy.InterruptSeconds;
		Settings.RipenSecondsPerPoint = Policy.RipenSecondsPerPoint;
		Settings.AIStartSeconds = Policy.AIStartSeconds;
		Settings.AIPlanSeconds = Policy.AIPlanSeconds;
		Settings.AIQuietSeconds = Policy.AIQuietSeconds;
		Settings.AIRadiusCm = Policy.AIRadiusCm;
		Settings.AIHostHealthFraction = Policy.AIHostHealthFraction;
		Settings.AIBackoffSeconds = Policy.AIBackoffSeconds;
		Settings.AIThreatRangeCm = Policy.AIThreatRangeCm;
		Settings.AIMemorySeconds = Policy.AIMemorySeconds;
		Settings.AIKeepPacks = Policy.AIKeepPacks;
		Settings.AIMinFanTargets = Policy.AIMinFanTargets;
		Settings.RangeCm = Delivery.RangeCm;
		Settings.AimHalfAngleDegrees = Delivery.AimHalfAngleDegrees;
		Settings.FanHalfAngleDegrees = Delivery.FanHalfAngleDegrees;
		Settings.DelaySeconds = Delivery.DelaySeconds;
		Settings.MaxVictims = Delivery.MaxVictims;
		Settings.MinRangeCm = Delivery.MinRangeCm;
		Settings.WireLengthCm = Delivery.WireLengthCm;
		Settings.WireWidthCm = Delivery.WireWidthCm;
		Settings.WireLifeSeconds = Delivery.WireLifeSeconds;
		Settings.BurstRadiusCm = Delivery.BurstRadiusCm;
		return Settings;
	}

	uint32 HashToken(const FString& Token, const uint32 Previous)
	{
		const FString Prefix = FString::Printf(TEXT("%d:"), Token.Len());
		return FCrc::StrCrc32(*Token, FCrc::StrCrc32(*Prefix, Previous));
	}

	FString DigestValue(const FProperty& Property, const FPDMergeRow& Row)
	{
		const void* Address = Property.ContainerPtrToValuePtr<void>(&Row);
		if (const FFloatProperty* FloatField = CastField<FFloatProperty>(&Property))
		{
			// Decimal export can round two distinct gameplay values to the same text.
			const float Value = FloatField->GetPropertyValue(Address);
			uint32 Bits = 0;
			static_assert(sizeof(Bits) == sizeof(Value));
			FMemory::Memcpy(&Bits, &Value, sizeof(Bits));
			return FString::Printf(TEXT("%08x"), Bits);
		}
		FString Value;
		Property.ExportTextItem_Direct(Value, Address, nullptr, nullptr, PPF_None);
		return Value;
	}

	uint32 Digest(const UDataTable& Table)
	{
		TArray<FName> Names = Table.GetRowNames();
		Names.Sort(FNameLexicalLess());
		uint32 Result = 0;
		for (const FName Key : Names)
		{
			const FPDMergeRow* Row = FindRow(Table, Key);
			if (Row == nullptr)
			{
				continue;
			}
			Result = HashToken(Key.ToString().ToLower(), Result);
			for (TFieldIterator<FProperty> Property(FPDMergeRow::StaticStruct()); Property; ++Property)
			{
				Result = HashToken(Property->GetName(), Result);
				Result = HashToken(DigestValue(**Property, *Row), Result);
			}
		}
		return Result;
	}
}

bool PDMerge::Catalog::FResolved::Get(const uint8 Host, FPDMergeSettings& OutSettings) const
{
	const FPDMergeSettings* Settings = M_Pairs.Find(Host);
	OutSettings = Settings ? *Settings : FPDMergeSettings{};
	return Settings != nullptr;
}

void PDMerge::Catalog::FResolved::Load(const UDataTable* Table, const bool bReportErrors)
{
	M_Pairs.Reset();
	M_Digest = 0;
	if (not IsValid(Table) || Table->GetRowStruct() != FPDMergeRow::StaticStruct())
	{
		Report(bReportErrors, NAME_None, TEXT("create DT_PDMerge from PDMerge.csv with row struct FPDMergeRow"));
		return;
	}
	M_Digest = Digest(*Table);
	const FName PolicyKey(TEXT("Policy"));
	const FName DonorKey(TEXT("4"));
	const FPDMergeRow* Policy = FindRow(*Table, PolicyKey);
	const FPDMergeRow* Donor = FindRow(*Table, DonorKey);
	const bool bPolicyValid = Policy && IsValidPolicy(*Policy);
	const bool bDonorValid = Donor && IsValidDonor(*Donor);
	if (not bPolicyValid)
	{
		Report(bReportErrors, PolicyKey, Policy
			? TEXT("check Kind, positive intake/AI distances and durations, health/trial fractions and policy timing order against PDMerge.csv")
			: TEXT("missing Policy row; add it from PDMerge.csv"));
	}
	if (not bDonorValid)
	{
		Report(bReportErrors, DonorKey, Donor
			? TEXT("set Kind to Unit, positive Tier and Weight, zero Seats, Sting against HostileGroundInfantry and positive cooldown and damage")
			: TEXT("missing Crawler payload row; add key 4 from PDMerge.csv"));
	}
	for (const uint8 Host : {Ram, QuillWalker})
	{
		const FName HostKey(*FString::FromInt(Host));
		const FName PairKey(*FString::Printf(TEXT("%u_%u"), static_cast<uint32>(Crawler), static_cast<uint32>(Host)));
		const FPDMergeRow* Unit = FindRow(*Table, HostKey);
		const FPDMergeRow* Delivery = FindRow(*Table, PairKey);
		const bool bUnitValid = Unit && Unit->Kind == EPDMergeRowKind::Unit && Unit->Capacity > 0
			&& Unit->Tier > 0 && Unit->Seats > 0 && (not bDonorValid || Unit->Tier > Donor->Tier);
		const TCHAR* DeliveryError = DeliveryProblem(Delivery, Host == Ram ? EPDMergeDelivery::Fan : EPDMergeDelivery::Wire);
		if (not bUnitValid)
		{
			Report(bReportErrors, HostKey, Unit
				? TEXT("set Kind to Unit, positive Capacity and Seats, and a Tier above Crawler")
				: TEXT("missing host unit row; add it from PDMerge.csv"));
		}
		if (DeliveryError)
		{
			Report(bReportErrors, PairKey, DeliveryError);
		}
		if (bPolicyValid && bDonorValid && bUnitValid && DeliveryError == nullptr)
		{
			M_Pairs.Add(Host, Resolve(*Policy, *Donor, *Unit, *Delivery));
		}
	}
	if (bReportErrors)
	{
		UE_LOG(LogTemp, Log, TEXT("PDMerge catalog %08x, %d enabled M1 pairs"), M_Digest, M_Pairs.Num());
	}
}

