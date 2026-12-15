modded class SCR_PlayersManagerEditorComponent
{
	//------------------------------------------------------------------------------------------------
	//! Keeps a spawned slotted player in their slot group instead of the faction's first free group.
	override protected void UpdatePlayerGroup(notnull SCR_EditableEntityComponent editableEntity, notnull IEntity controlledEntity, int playerID)
	{
		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		if (!slottingManager)
		{
			super.UpdatePlayerGroup(editableEntity, controlledEntity, playerID);
			return;
		}

		// Lobby removes spectators from groups itself
		if (COA_EntityHelper.IsSpectator(controlledEntity))
			return;

		// Unslotted players and bodies of another faction keep vanilla's placement
		SCR_AIGroup slotGroup = slottingManager.GetPlayerSlotGroup(playerID);
		if (!slotGroup || slotGroup.GetFaction() != editableEntity.GetFaction())
		{
			super.UpdatePlayerGroup(editableEntity, controlledEntity, playerID);
			return;
		}

		int slotGroupId = slotGroup.GetGroupID();
		SCR_PlayerControllerGroupComponent groupComponent = SCR_PlayerControllerGroupComponent.GetPlayerControllerComponent(playerID);
		if (!groupComponent || slotGroupId == -1 || groupComponent.GetGroupID() == slotGroupId)
			return;

		groupComponent.RPC_AskJoinGroup(slotGroupId);
	}
}
