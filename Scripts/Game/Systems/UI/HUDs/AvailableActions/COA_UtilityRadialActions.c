class COA_UtilityRadialActionsClass : ScriptComponentClass
{

}

//! Player radial menu entries for everyday questions: call a medic, which frequencies am I on,
//! am I missing any of my kit. Added next to COA_PlaceRallyPointAction under COA_PlayerRadialMenuManager.
class COA_UtilityRadialActions : ScriptComponent
{
	protected ref COA_PlayerRadialMenuCategory m_Support;
	protected ref COA_PlayerRadialMenuCategory m_Info;
	protected ref SCR_SelectionMenuEntryCommand m_RequestMedic;
	protected ref SCR_SelectionMenuEntryCommand m_ShowFrequencies;
	protected ref SCR_SelectionMenuEntryCommand m_CheckGear;

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);

		COA_PlayerRadialMenuManager radialMenu = COA_PlayerRadialMenuManager.Cast(owner.FindComponent(COA_PlayerRadialMenuManager));
		if (!radialMenu)
			return;

		m_RequestMedic = new SCR_SelectionMenuEntryCommand();
		m_RequestMedic.SetId("support_request_medic");
		m_RequestMedic.SetName("Request medic");
		m_RequestMedic.SetIcon("{3262679C50EF4F01}UI/Textures/Icons/icons_wrapperUI.imageset", "medical");
		m_RequestMedic.SetCommandText("Request medic");

		m_ShowFrequencies = new SCR_SelectionMenuEntryCommand();
		m_ShowFrequencies.SetId("info_frequencies");
		m_ShowFrequencies.SetName("My frequencies");
		m_ShowFrequencies.SetIcon("{FDD5423E69D007F8}UI/Textures/Icons/icons_wrapperUI-128.imageset", "VON_radio");
		m_ShowFrequencies.SetCommandText("My frequencies");

		m_CheckGear = new SCR_SelectionMenuEntryCommand();
		m_CheckGear.SetId("info_check_gear");
		m_CheckGear.SetName("Check my gear");
		m_CheckGear.SetIcon("{3262679C50EF4F01}UI/Textures/Icons/icons_wrapperUI.imageset", "rifle-us");
		m_CheckGear.SetCommandText("Check my gear");

		m_Support = radialMenu.RegisterCategory("Support", "{3262679C50EF4F01}UI/Textures/Icons/icons_wrapperUI.imageset", "VON_radio");
		m_Info = radialMenu.RegisterCategory("Info", "{3262679C50EF4F01}UI/Textures/Icons/icons_wrapperUI.imageset", "detailsCircle");
		radialMenu.RegisterEntry(m_Support, m_RequestMedic);
		radialMenu.RegisterEntry(m_Info, m_ShowFrequencies);
		radialMenu.RegisterEntry(m_Info, m_CheckGear);
		radialMenu.GetOnBeforeOpen().Insert(UpdateAvailability);
		radialMenu.GetOnActionPerformed().Insert(OnPerformAction);
	}

	//------------------------------------------------------------------------------------------------
	protected void UpdateAvailability()
	{
		IEntity character = SCR_PlayerController.GetLocalControlledEntity();
		COA_Gamemode gamemode = COA_Gamemode.GetInstance();
		bool playing = character && gamemode && gamemode.m_GamemodeState == COA_EGamemodeState.GAME
			&& !COA_EntityHelper.IsSpectator(character) && COA_DamageHelper.CheckIfEntityAlive(character);

		m_RequestMedic.Enable(playing);
		m_ShowFrequencies.Enable(playing && CVON_VONGameModeComponent.GetInstance() != null);
		m_CheckGear.Enable(playing);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnPerformAction(SCR_SelectionMenuEntry entry)
	{
		if (entry == m_RequestMedic)
		{
			COA_PlayerRplToAuthorityManager.GetInstance().RequestMedic();
			return;
		}

		if (entry == m_ShowFrequencies)
		{
			COA_PlayerChatCommandManager chatCommands = COA_PlayerChatCommandManager.GetInstance();
			if (chatCommands)
				chatCommands.ShowFrequencies(null, string.Empty);
			return;
		}

		if (entry == m_CheckGear)
			CheckGear();
	}

	//------------------------------------------------------------------------------------------------
	//! Popup with the result, and the list of missing items in chat
	protected void CheckGear()
	{
		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		IEntity character = SCR_PlayerController.GetLocalControlledEntity();
		SCR_PopUpNotification popup = SCR_PopUpNotification.GetInstance();
		if (!slottingManager || !character || !popup)
			return;

		COA_SlotData slotData = slottingManager.GetPlayerSlotData(SCR_PlayerController.GetLocalPlayerId());
		array<string> missing = {};
		if (!slotData || !COA_GearCheckHelper.FindMissing(character, slotData.GetSlotFactionKey(), slotData.GetSlotRole(), missing))
		{
			popup.PopupMsg("Gear check unavailable", 4);
			return;
		}

		if (missing.IsEmpty())
		{
			popup.PopupMsg("Gear check: nothing missing", 4);
			return;
		}

		if (missing.Count() == 1)
			popup.PopupMsg("Gear check: missing 1 item", 5, missing[0]);
		else
			popup.PopupMsg(string.Format("Gear check: missing %1 items", missing.Count()), 5, "See chat for the list");

		PlayerController pc = GetGame().GetPlayerController();
		SCR_ChatComponent chatComponent;
		if (pc)
			chatComponent = SCR_ChatComponent.Cast(pc.FindComponent(SCR_ChatComponent));

		if (!chatComponent)
			return;

		chatComponent.ShowMessage(string.Format("Missing from your %1 loadout:", slotData.GetSlotName()));
		foreach (string item : missing)
			chatComponent.ShowMessage("  " + item);
	}
}
