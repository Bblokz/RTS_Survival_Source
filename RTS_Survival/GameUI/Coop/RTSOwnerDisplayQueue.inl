void FRTSOwnerView::PresentUnits(ARTSNetStateChannel& Stream, const uint64 Now)
{
	// Keep all rows of a newly resolved actor eligible until this pass is complete.
	TSet<uint64> Retry = MoveTemp(M_UnresolvedActors);
	M_UnresolvedActors.Reset();
	for (const auto& Key : M_UnitRows)
	{
		const bool bEquipment = Key.Field == EOwnerField::Storage || Key.Field == EOwnerField::Ammo;
		if (not bM_FullDisplay && not M_DirtyActors.Contains(Key.Address) && not Retry.Contains(Key.Address)
			&& (bEquipment || not M_TimedActors.Contains(Key.Address))
			&& (Key.Field != EOwnerField::Producer || M_DirtyActors.IsEmpty()))
		{
			continue;
		}
		M_Redraw.Enqueue(Key);
	}
	DrainRows(Stream, Now);
}

void FRTSOwnerView::ContinueDisplay(FRTSMatchStart& Start)
{
	auto* Stream = Start.Channel.Get();
	if (not Stream || M_Redraw.IsEmpty())
	{
		return;
	}
	DrainRows(*Stream, FMath::Max(Frame.Stamp, Simulation(Start)));
	DisplayUpdated.Broadcast();
}

void FRTSOwnerView::DrainRows(ARTSNetStateChannel& Stream, const uint64 Now)
{
	// An owner revision installs atomically. Coalesce redraws in first-dirty order,
	// always reading the latest installed value. Snapshot proof needs synchronous readback.
	const double Begin = FPlatformTime::Seconds();
	FOwnerKey Key;
	while (M_Redraw.Take(GFrameCounter, FPlatformTime::Seconds() - Begin, bM_Immediate, Key))
	{
		ApplyRow(Stream, Now, Key);
	}
	M_Redraw.Spent += FPlatformTime::Seconds() - Begin;
}

void FRTSOwnerView::ApplyRow(ARTSNetStateChannel& Stream, const uint64 Now, const FOwnerKey& Key)
{
	if (not Frame.Values.Contains(Key))
	{
		return;
	}
	const bool bEquipment = Key.Field == EOwnerField::Storage || Key.Field == EOwnerField::Ammo;
	auto* Actor = Resolve(Stream, Key.Address);
	if (not IsValid(Actor) || FRTSOrderResolver::Owner(*Actor) != FRTSMatchSlots::Guest)
	{
		M_UnresolvedActors.Add(Key.Address);
		return;
	}
	if (bEquipment)
	{
		PresentEquipment(*Actor, Key.Address);
		return;
	}
	if (Key.Field == EOwnerField::Choice)
	{
		auto* Commands = Cast<ICommands>(Actor);
		auto* Data = Commands ? Commands->GetIsValidCommandData() : nullptr;
		if (not IsValid(Data))
		{
			return;
		}
		PresentOrders(*Data, Stream, Key);
		PresentCard(*Data, Key.Address, Now);
		return;
	}
	const auto Trainers = FRTSOrderResolver::Trainers(*Actor);
	if (Key.Id >= uint32(Trainers.Num()) || not IsValid(Trainers[int32(Key.Id)]))
	{
		return;
	}
	auto* Trainer = Trainers[int32(Key.Id)];
	PresentRally(*Trainer, Stream, Key);
	if (not IsValid(Trainer))
	{
		return;
	}
	PresentTrainer(*Trainer, Key, Now);
}
