float ACPPGameState::GetPlayerFieldDefenseCostMlt(const int32 OwningPlayer) const
{
	if (const auto* View = FRTSOwnerView::Replica(this); View && OwningPlayer == FRTSMatchSlots::Guest)
	{
		const auto* Row = View->Frame.Values.Find({EOwnerField::Modifier});
		return Row ? FMath::AsFloat(uint32(Row->Amount)) : 1.f;
	}
	float LowestCostMlt = 1.f;
	for (const FFieldDefenseCostSource& EachSource : M_PlayerFieldDefenseCostSources)
	{
		if (EachSource.Source.IsValid() && (not FRTSPlayers::HasMatchRoles() || FRTSPlayers::GetOwningPlayerOfActor(EachSource.Source.Get()) == OwningPlayer))
		{
			LowestCostMlt = FMath::Min(LowestCostMlt, EachSource.CostMlt);
		}
	}
	return LowestCostMlt;
}
