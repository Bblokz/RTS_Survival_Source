void FRTS_CollisionSetup::SetupCollisionWithBuildingPreview_ForOwningPlayer(UPrimitiveComponent* Component,
                                                                            const int32 OwningPlayer)
{
	if (not Component)
	{
		return;
	}
	const ECollisionResponse ResponseToBuildingPlacement =
		FRTSPlayers::IsHumanPlayer(OwningPlayer) ? ECR_Ignore : ECR_Overlap;
	Component->SetCollisionResponseToChannel(COLLISION_OBJ_BUILDING_PLACEMENT, ResponseToBuildingPlacement);
}
