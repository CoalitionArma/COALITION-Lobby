class COA_PlaceRallyPointActionClass : ScriptComponentClass
{

}

class COA_PlaceRallyPointAction : ScriptComponent
{
    protected ref COA_PlayerRadialMenuCategory m_Placeables;
    protected ref SCR_SelectionMenuEntryCommand m_Action;

    override void OnPostInit(IEntity owner)
    {
        super.OnPostInit(owner);

        COA_PlayerRadialMenuManager radialMenu = COA_PlayerRadialMenuManager.Cast(owner.FindComponent(COA_PlayerRadialMenuManager));
        if (!radialMenu)
            return;

        m_Action = new SCR_SelectionMenuEntryCommand();
        m_Action.SetId("placeables_rallypoint");
        m_Action.SetName("Rallypoint");
        m_Action.SetIcon("{F7E8D4834A3AFF2F}UI/Imagesets/Conflict/conflict-icons-bw.imageset", "RespawnSmall");
        m_Action.SetCommandText("Place Rallypoint");

        m_Placeables = radialMenu.RegisterCategory("Placeables", "{3262679C50EF4F01}UI/Textures/Icons/icons_wrapperUI.imageset", "building");
        radialMenu.RegisterEntry(m_Placeables, m_Action);
        radialMenu.GetOnBeforeOpen().Insert(UpdateAvailability);
        radialMenu.GetOnActionPerformed().Insert(OnPerformAction);
    }

    //------------------------------------------------------------------------------------------------
    protected void UpdateAvailability()
    {
        COA_Gamemode gamemode = COA_Gamemode.GetInstance();
        if (!gamemode || !m_Action)
            return;

        IEntity character = SCR_PlayerController.GetLocalControlledEntity();
        if (!character)
            return;

        m_Action.Enable(gamemode.m_bRallyPointsEnabled && COA_RoleHelper.IsSquadLeaderRole(character));
    }

    //------------------------------------------------------------------------------------------------
    protected void OnPerformAction(SCR_SelectionMenuEntry entry)
    {
        // Every radial entry's selection reaches every listener - only react to our own
        if (entry != m_Action)
            return;

        COA_Gamemode gamemode = COA_Gamemode.GetInstance();
        if (!gamemode || !gamemode.m_bRallyPointsEnabled)
            return;

        int playerId = SCR_PlayerController.GetLocalPlayerId();
        if (playerId == -1)
            return; 
        
       COA_PlayerRplToAuthorityManager.GetInstance().RequestPlaceRallypoint(playerId);
    }
}