void AWallGate::BeginPlay()
{
	// A placed Soviet gate still carries the old enemy default. Runtime spawns already have an exact seat.
	if (FRTSPlayers::HasMatchRoles())
	{
		URTSComponent* GateOwnerComponent = GetRTSComponent();
		if (IsValid(GateOwnerComponent) && SupplyCapture::IsLegacyEnemyGate(
			IsNetStartupActor(), GateOwnerComponent->GetOwningPlayer(), AllowedPlayer))
		{
			AllowedPlayer = FRTSPlayers::AuthoredSupplyOwner(AllowedPlayer);
			GateOwnerComponent->SetOwningPlayerRuntime(AllowedPlayer);
		}
	}
	// Components begin play inside Super, so the leaf's hole component has written its mask (8..34) by then.
	Super::BeginPlay();
	M_Motion = FWallGateMotionState();
	WriteLeafProgress(M_Motion.Progress);
	BeginPlay_SetupFrameCollision();
	BeginPlay_SetupLeafCollision();
	// Before the navigation set-up: the closed doorway area is the allowed player's.
	BeginPlay_ResolveAllowedPlayer();
	BeginPlay_SetupNavigation();
	BeginPlay_StartDetection();
	BeginPlay_BindOwnerChange();
}
