modded class EditorMenuUI
{
	
	COA_PlayerControllerManager m_PlayerControllerManager;
	SCR_ButtonComponent m_ButtonComponent;
	SCR_ButtonComponent m_CleanUpBodiesButton;
	Widget m_wCrossWidget;
	Widget m_wConfirmMenu;
	
	override void OnMenuOpen()
	{
		super.OnMenuOpen();
		m_PlayerControllerManager = COA_PlayerControllerManager.GetInstance();
		m_ButtonComponent = SCR_ButtonComponent.Cast(GetRootWidget().FindAnyWidget("ListenButton").FindHandler(SCR_ButtonComponent));
		m_wCrossWidget = GetRootWidget().FindAnyWidget("ListeningCross");
		m_ButtonComponent.m_OnClicked.Insert(ToggleListen);
		
		UpdateStaffTools();
		SCR_EditorManagerEntity editorManager = SCR_EditorManagerEntity.GetInstance();
		if (editorManager)
			editorManager.GetOnModeChange().Insert(OnEditorModeChangedStaffTools);
		
		m_CleanUpBodiesButton = SCR_ButtonComponent.Cast(GetRootWidget().FindAnyWidget("DeadBodyCleanupButton").FindHandler(SCR_ButtonComponent));
		m_CleanUpBodiesButton.m_OnClicked.Insert(ConfirmAction);
	}

	//------------------------------------------------------------------------------------------------
	//! Staff-only controls: dead body cleanup (Game Master mode only) and listening to spectators.
	//! Hidden for limited editors such as the Tactical Camera (see COA_TacticalCamera), and
	//! re-evaluated whenever the mode changes so switching Game Master <-> Tactical Camera updates them.
	protected void UpdateStaffTools()
	{
		SCR_EditorManagerEntity editorManager = SCR_EditorManagerEntity.GetInstance();
		bool staff = editorManager && !editorManager.IsLimited();
		bool gameMaster = staff && editorManager.GetCurrentMode() == EEditorMode.EDIT;

		Widget cleanupFrame = GetRootWidget().FindAnyWidget("DeadBodyCleanupFrame");
		if (cleanupFrame)
			cleanupFrame.SetVisible(gameMaster);

		Widget listeningFrame = GetRootWidget().FindAnyWidget("ListeningFrame");
		if (listeningFrame)
			listeningFrame.SetVisible(staff);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnEditorModeChangedStaffTools(SCR_EditorModeEntity currentModeEntity, SCR_EditorModeEntity prevModeEntity)
	{
		UpdateStaffTools();
	}
	
	void CleanUpBodies()
	{
		CloseConfirmAction();
		COA_PlayerRplToAuthorityManager.GetInstance().CleanUpBodies();
	}
	
	void ConfirmAction()
	{
		// Load menu content widget
		m_wConfirmMenu = GetGame().GetWorkspace().CreateWidgets("{905BF1B70A9A44AC}UI/layouts/Menus/PauseMenu/AdminMenuWidgets/ConfirmationMenu.layout");

		// Get menu buttons
		SCR_ButtonTextComponent runButton = SCR_ButtonTextComponent.Cast(m_wConfirmMenu.FindAnyWidget("ExcuteButton").FindHandler(SCR_ButtonTextComponent));
		SCR_ButtonTextComponent cancelButton = SCR_ButtonTextComponent.Cast(m_wConfirmMenu.FindAnyWidget("CancelButton").FindHandler(SCR_ButtonTextComponent));

		// Setup script invokers
		cancelButton.m_OnClicked.Insert(CloseConfirmAction);
		runButton.m_OnClicked.Insert(CleanUpBodies);
	}
	
	void CloseConfirmAction()
	{
		if (m_wConfirmMenu)
		 delete m_wConfirmMenu;
	}
	
	override void OnMenuUpdate(float tDelta)
	{
		super.OnMenuUpdate(tDelta);

		// Missing in worlds without the COALITION player controller, or when the editor opens before it exists
		if (!m_PlayerControllerManager)
			m_PlayerControllerManager = COA_PlayerControllerManager.GetInstance();

		if (!m_PlayerControllerManager || !m_wCrossWidget)
			return;

		if (!m_PlayerControllerManager.m_bIsListeningToSpec)
			m_wCrossWidget.SetVisible(true);
		else
			m_wCrossWidget.SetVisible(false);
	}
	
	override void OnMenuClose()
	{
		super.OnMenuClose();
		
		// Always remove the click handler to prevent double-registration on re-open
		if (m_ButtonComponent)
			m_ButtonComponent.m_OnClicked.Remove(ToggleListen);

		SCR_EditorManagerEntity editorManager = SCR_EditorManagerEntity.GetInstance();
		if (editorManager)
			editorManager.GetOnModeChange().Remove(OnEditorModeChangedStaffTools);
		
		if (!COA_Gamemode.GetInstance())
			return;
		
		m_PlayerControllerManager.m_bIsListeningToSpec = false;
		COA_PlayerRplToAuthorityManager.GetInstance().TogglePlayerListening(SCR_PlayerController.GetLocalPlayerId(), false);
		CloseConfirmAction();
	}
	
	void ToggleListen()
	{
		if (!COA_Gamemode.GetInstance())
			return;
		
		m_PlayerControllerManager.m_bIsListeningToSpec = !m_PlayerControllerManager.m_bIsListeningToSpec;
		COA_PlayerRplToAuthorityManager.GetInstance().TogglePlayerListening(SCR_PlayerController.GetLocalPlayerId(), m_PlayerControllerManager.m_bIsListeningToSpec);
	}
}