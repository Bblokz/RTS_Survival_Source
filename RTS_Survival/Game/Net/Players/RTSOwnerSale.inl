bool RTSSellRules::ExecuteSale(AActor* Target, FRTSSellQuote& OutQuote)
{
	using namespace RTSSellRulesPrivate;
	if (FRTSControllerBinding::ReadOnly(Target))
	{
		return false;
	}
	const int32 Owner = FRTSOrderSale::Seller(Target);
	OutQuote = MakeQuote(Target);
	if (not OutQuote.GetIsSellable())
	{
		return false;
	}
	UWorld* const World = Target->GetWorld();
	const FBox EffectBounds = GetEffectBounds(*Target);
	// While the structure still stands: the sink copies its meshes, the smoke ring rises around its footprint.
	TArray<AActor*> SoldActors;
	GatherActorsSoldWithTarget(*Target, SoldActors);
	RTSSellTeardownFx::Play(*Target, SoldActors);
	if (not TearDownTarget(*Target, OutQuote.Kind))
	{
		RTSFunctionLibrary::ReportError("A sellable structure could not be torn down; nothing was refunded."
			"\n Target: " + Target->GetName() + "\n At function RTSSellRules::ExecuteSale");
		return false;
	}
	// After the teardown: the sold storage is gone, so the refund cannot land in it. The training refund was paid
	// by the teardown (UTrainerComponent::CancelQueueForOwnerSale).
	if (UPlayerResourceManager* const ResourceManager = FRTSOrderSale::RefundManager(World, Owner))
	{
		ResourceManager->RefundCosts(OutQuote.Refund);
	}
	SpawnSaleDust(World, EffectBounds);
	ShowRefundText(World, EffectBounds, GetGrantedResources(OutQuote));
	return true;
}

bool RTSSellRules::ExecuteSale(AActor* Target, UPrimitiveComponent* HitComponent, FRTSSellQuote& OutQuote)
{
	using namespace RTSSellRulesPrivate;
	ARTSFieldTrench* const Trench = Cast<ARTSFieldTrench>(Target);
	if (not IsValid(Trench))
	{
		return ExecuteSale(Target, OutQuote);
	}
	if (FRTSControllerBinding::ReadOnly(Target))
	{
		return false;
	}
	const int32 Owner = FRTSOrderSale::Seller(Target);
	OutQuote = MakeQuote(Target, HitComponent);
	if (not OutQuote.GetIsSellable())
	{
		return false;
	}
	const int32 PieceIndex = Trench->FindPieceIndexOfComponent(HitComponent);
	FFieldTrenchPieceSale Sale;
	Trench->PlanPieceSale(PieceIndex, Sale);
	// While the pieces still stand. The sinking copy of a whole structure is not played: only part of the trench goes.
	const FBox EffectBounds = GetComponentsBounds(GetTrenchSaleComponents(*Trench, Sale));
	UWorld* const World = Trench->GetWorld();
	if (Trench->GetModificationOfPiece(Sale.SoldPieceIndex))
	{
		Trench->RemoveModification(Sale.SoldPieceIndex);
	}
	else if (not Trench->SellPiece(PieceIndex))
	{
		RTSFunctionLibrary::ReportError("A sellable trench piece could not be sold; nothing was refunded."
			"\n Trench: " + Trench->GetName() + "\n At function RTSSellRules::ExecuteSale");
		return false;
	}
	if (UPlayerResourceManager* const ResourceManager = FRTSOrderSale::RefundManager(World, Owner))
	{
		ResourceManager->RefundCosts(OutQuote.Refund);
	}
	SpawnSaleDust(World, EffectBounds);
	ShowRefundText(World, EffectBounds, GetGrantedResources(OutQuote));
	return true;
}
