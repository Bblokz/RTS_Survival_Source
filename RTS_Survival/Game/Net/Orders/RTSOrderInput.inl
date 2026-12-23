namespace PlayerUnitOrderHelpers
{
	bool Place(ACPPController& Issuer, AActor* Actor, const ERTSUnitOrderKind Kind, const bool bReplace,
		const FVector& Location, const FRotator& Rotation, const int32 Subtype)
	{
		FRTSPlayerCommand Intent;
		Intent.Type = ERTSPlayerCommandType::UnitOrder;
		Intent.UnitOrderKind = Kind;
		Intent.CustomType = Subtype;
		Intent.SetFlag(RTSPlayerCommandFlags::ResetQueue, bReplace);
		auto& Unit = Intent.Units.AddDefaulted_GetRef();
		Unit.Unit.Actor = Actor;
		Unit.Location = Location;
		Unit.Rotation = Rotation;
		return FRTSOrderSession::SubmitIntent(Issuer, Intent) != 0;
	}

	/**
	 * @brief One ICommands order of the player that reaches the units through the player command router.
	 * Set the order-wide values on Command once, then call SubmitTo for each unit at the place where that unit
	 * gets the order; solo submits each unit separately, so the issuer keeps the order of all calls.
	 */
	struct FPlayerUnitOrder
	{
		FPlayerUnitOrder(ACPPController& InIssuer, const ERTSUnitOrderKind OrderKind, const bool bResetQueue)
			: Issuer(InIssuer)
		{
			Command.Type = ERTSPlayerCommandType::UnitOrder;
			Command.UnitOrderKind = OrderKind;
			Command.SetFlag(RTSPlayerCommandFlags::ResetQueue, bResetQueue);
		}

		~FPlayerUnitOrder()
		{
			if (FRTSPlayers::HasMatchRoles() && not Command.Units.IsEmpty())
			{
				FRTSPlayerCommandRouter::Submit(Issuer, Command, Result);
			}
		}

		/**
		 * @brief Gives the order to one unit, at once.
		 * @param Unit The unit that gets the order.
		 * @param Location The unit's own location parameter, for orders that take a location.
		 * @param Rotation The unit's own rotation parameter, for orders that take a rotation.
		 * @return What the unit's order function returned.
		 */
		ECommandQueueError SubmitTo(
			AActor* Unit,
			const FVector& Location = FVector::ZeroVector,
			const FRotator& Rotation = FRotator::ZeroRotator)
		{
			if (not FRTSPlayers::HasMatchRoles())
			{
				Command.Units.Reset();
			}
			FRTSPlayerCommandUnit& CommandUnit = Command.Units.AddDefaulted_GetRef();
			CommandUnit.Unit.Actor = Unit;
			CommandUnit.Location = Location;
			CommandUnit.Rotation = Rotation;
			if (FRTSPlayers::HasMatchRoles())
			{
				return ECommandQueueError::NoError;
			}
			FRTSPlayerCommandRouter::Submit(Issuer, Command, Result);
			return Result.PerUnit.IsValidIndex(0) ? Result.PerUnit[0] : ECommandQueueError::CommandDataInvalid;
		}

		ACPPController& Issuer;
		FRTSPlayerCommand Command;
		FRTSPlayerCommandResult Result;
	};

	/**
	 * @brief One setting of the player that is applied per unit without being an ICommands order (set to idle, aggro
	 * stance, target preference, resource conversion) and reaches the units through the player command router.
	 * Set the setting's values on Command once, then call SubmitTo for each unit at the place where that unit gets
	 * the setting; solo submits each unit separately, so the issuer keeps the order of all calls.
	 */
	struct FPlayerUnitSetting
	{
		FPlayerUnitSetting(ACPPController& InIssuer, const ERTSPlayerCommandType SettingType)
			: Issuer(InIssuer)
		{
			Command.Type = SettingType;
		}

		~FPlayerUnitSetting()
		{
			if (FRTSPlayers::HasMatchRoles() && not Command.Units.IsEmpty())
			{
				FRTSPlayerCommandRouter::Submit(Issuer, Command, Result);
			}
		}

		/**
		 * @brief Applies the setting to one unit, at once.
		 * @param Unit The unit that gets the setting.
		 */
		void SubmitTo(AActor* Unit)
		{
			if (not FRTSPlayers::HasMatchRoles())
			{
				Command.Units.Reset();
			}
			FRTSPlayerCommandUnit& CommandUnit = Command.Units.AddDefaulted_GetRef();
			CommandUnit.Unit.Actor = Unit;
			if (not FRTSPlayers::HasMatchRoles())
			{
				FRTSPlayerCommandRouter::Submit(Issuer, Command, Result);
			}
		}

		ACPPController& Issuer;
		FRTSPlayerCommand Command;
		FRTSPlayerCommandResult Result;
	};
}


uint32 ACPPController::SubmitMatchMovement(const FVector& MoveLocation, const bool bAttackMove)
{
	FRTSPlayerCommand Move;
	Move.Type = GetIsSquadsOnlySelection() && USquadMovePreviewComponent::GetCanPlanForSquads(TSelectedSquadControllers)
		? ERTSPlayerCommandType::MoveSquadsPlanned : ERTSPlayerCommandType::MoveUnits;
	Move.Location = MoveLocation;
	Move.CustomType = int32(M_FormationController->GetCurrentFormation());
	Move.SetFlag(RTSPlayerCommandFlags::ResetQueue, not bIsHoldingShift);
	Move.SetFlag(RTSPlayerCommandFlags::AttackMove, bAttackMove);
	const bool bArrow = GetIsFormationArrowDragReady();
	Move.SetFlag(RTSPlayerCommandFlags::ForceFinalRotation, bArrow || M_FormationController->IsPlayerRotationOverrideActive());
	FRotator Facing = M_FormationController->GetPlayerRotationOverride();
	if (bArrow)
	{
		const auto& Drag = M_FormationMovePreview->GetArrowDrag();
		Facing = Drag.Facing;
		Move.Location = Drag.AnchorLocation;
		Move.OrderPath.Add(Move.Location + Facing.Vector() * Drag.ArrowLength);
	}
	for (auto* const Squad : TSelectedSquadControllers)
	{
		auto& Unit = Move.Units.AddDefaulted_GetRef();
		Unit.Unit.Actor = Squad;
		Unit.Rotation = Facing;
	}
	for (auto* const SelectedPawn : TSelectedPawnMasters)
	{
		auto& Unit = Move.Units.AddDefaulted_GetRef();
		Unit.Unit.Actor = SelectedPawn;
		Unit.Rotation = Facing;
	}
	if (Move.Type == ERTSPlayerCommandType::MoveUnits)
	{
		// The host hands out the slots; these are the markers on the ground for the player who gives the order.
		if (bArrow)
		{
			M_FormationController->InitiateMovementWithArrowFormation(M_FormationMovePreview->GetArrowDrag(),
				TSelectedSquadControllers, TSelectedPawnMasters, TSelectedActorsMasters);
		}
		else
		{
			M_FormationController->InitiateMovement(MoveLocation, &TSelectedSquadControllers, &TSelectedPawnMasters,
				&TSelectedActorsMasters);
		}
	}
	FRTSPlayerCommandResult Pending;
	FRTSPlayerCommandRouter::Submit(*this, Move, Pending);
	M_FormationController->OnMovementFinished();
	return Pending.PendingId ? Move.Units.Num() : 0;
}
