// Copyright (C) Bas Blokzijl - All rights reserved.

#include "FRTSCrushGate.h"

#include "RTS_Survival/Navigation/RTSNavAgents/IRTSNavAgent/IRTSNavAgent.h"
#include "RTS_Survival/Units/Tanks/FrontBlade/FrontBladeComponent.h"
#include "RTS_Survival/Units/Tanks/SpikedHull/SpikedHullComponent.h"

ERTSNavAgents FRTSCrushGate::GetCrushAgent(const AActor* const Actor)
{
	const IRTSNavAgentInterface* const NavAgent = Cast<IRTSNavAgentInterface>(Actor);
	if (not NavAgent)
	{
		return ERTSNavAgents::NONE;
	}
	const ERTSNavAgents OwnAgent = NavAgent->GetRTSNavAgentType();
	// Nothing is heavier than heavy, and soldiers carry no blade: spares them the component search.
	if (OwnAgent != ERTSNavAgents::LightTank && OwnAgent != ERTSNavAgents::MediumTank)
	{
		return OwnAgent;
	}
	return GetCrushAgentOf(OwnAgent, UFrontBladeComponent::GetHasBlade(Actor),
	                       USpikedHullComponent::GetRamBreaksHouses(Actor));
}

ERTSNavAgents FRTSCrushGate::GetCrushAgentOf(const ERTSNavAgents OwnAgent, const bool bHasBlade,
                                             const bool bRamBreaksHouses)
{
	switch (OwnAgent)
	{
	case ERTSNavAgents::LightTank:
		if (bRamBreaksHouses)
		{
			return ERTSNavAgents::HeavyTank;
		}
		return bHasBlade ? ERTSNavAgents::MediumTank : OwnAgent;
	case ERTSNavAgents::MediumTank:
		return bHasBlade || bRamBreaksHouses ? ERTSNavAgents::HeavyTank : OwnAgent;
	default:
		return OwnAgent;
	}
}

bool FRTSCrushGate::GetPassesCrushGate(const AActor* OtherActor, const ECrushDestructionType CrushDestructionType)
{
	const IRTSNavAgentInterface* NavAgent = Cast<IRTSNavAgentInterface>(OtherActor);
	if (not NavAgent)
	{
		return false;
	}
	const ERTSNavAgents AgentType = GetCrushAgent(OtherActor);
	switch (CrushDestructionType)
	{
	case ECrushDestructionType::HeavyTank:
		return AgentType == ERTSNavAgents::HeavyTank;

	case ECrushDestructionType::MediumOrHeavyTank:
		return AgentType == ERTSNavAgents::MediumTank || AgentType == ERTSNavAgents::HeavyTank;

	case ECrushDestructionType::AnyTank:
	default:
		return AgentType != ERTSNavAgents::Character;
	}
}
