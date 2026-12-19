	if (M_AmmoTrackingState.bIsUsingWeaponAmmoTracker && M_WorldSpawnedIn)
	{
		const TWeakObjectPtr<ACPPTurretsMaster> WeakTurret(this);
		M_WorldSpawnedIn->GetTimerManager().SetTimer(
			M_AmmoTrackingState.VerifyBindingTimer,
			FTimerDelegate::CreateLambda([WeakTurret]()
			{
				if (not WeakTurret.IsValid())
				{
					return;
				}
				auto& Tracking = WeakTurret->M_AmmoTrackingState;
				if (WeakTurret->bM_NetCPPTurretsMasterClient && not Tracking.HasTrackingInputs())
				{
					// A copied turret can begin play before its parent or replicated weapon arrives.
					WeakTurret->GetWorldTimerManager().SetTimer(Tracking.VerifyBindingTimer,
						FTimerDelegate::CreateLambda([WeakTurret]()
						{
							if (auto* const Turret = WeakTurret.Get())
							{
								Turret->M_AmmoTrackingState.VerifyTrackingActive();
							}
						}), Tracking.VerifyBindingDelay, false);
					return;
				}
				Tracking.VerifyTrackingActive();
			}),
			M_AmmoTrackingState.VerifyBindingDelay, false);
	}
