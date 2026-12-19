bool ANomadicVehicle::GetIsValidBuildingMesh() const
{
	if (IsValid(M_BuildingMesh))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_BuildingMesh", "GetIsValidBuildingMesh", this);
	return false;
}

TArray<UStaticMeshSocket*> ANomadicVehicle::GetFreeSocketList(const int32 ExpansionSlotToIgnore) const
{
	using DeveloperSettings::GamePlay::Construction::BxpSocketTrigger;
	if (not GetIsValidBuildingMesh())
	{
		return TArray<UStaticMeshSocket*>();
	}

	TArray<UStaticMeshSocket*> SocketList;

	TArray<UStaticMeshSocket*> MeshSockets = M_BuildingMesh->Sockets;
	for (UStaticMeshSocket* MeshSocket : MeshSockets)
	{
		if (not IsValid(MeshSocket))
		{
			continue;
		}

		// Convert socket name to string and check if it contains the trigger
		if (MeshSocket->SocketName.ToString().Contains(BxpSocketTrigger))
		{
			SocketList.Add(MeshSocket);
		}
	}
	if (SocketList.Num() == 0)
	{
		return TArray<UStaticMeshSocket*>();
	}
	TArray<UStaticMeshSocket*> NonOccupiedSockets;
	TArray<FName> OccupiedSocketNames = FRTSPlayers::HasMatchRoles()
		? FRTSOwnerView::OccupiedSockets(*this, ExpansionSlotToIgnore) : GetOccupiedSocketNames(ExpansionSlotToIgnore);
	DebugSocketsPreCheck(SocketList, OccupiedSocketNames);
	for (auto EachSocket : SocketList)
	{
		if (not EachSocket)
		{
			continue;
		}
		const bool bIsOccupied = OccupiedSocketNames.Contains(EachSocket->SocketName);
		if (bIsOccupied)
		{
			OccupiedSocketNames.Remove(EachSocket->SocketName);
		}
		else
		{
			NonOccupiedSockets.Add(EachSocket);
		}
	}
	DebugFreeSockets(NonOccupiedSockets);
	return NonOccupiedSockets;
}
