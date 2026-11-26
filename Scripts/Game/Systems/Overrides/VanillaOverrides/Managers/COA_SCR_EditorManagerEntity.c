modded class SCR_EditorManagerEntity
{
	// Keeps the retry alive if the controlled entity hasn't reverted to the spectator main entity
	// yet when the editor closes - see the GAME-state branch of OpenUI below.
	protected ref COA_EditorExitSpectatorWaiter m_EditorExitSpectatorWaiter;

	// Role modes as the engine last handed them to SetEditorModes (before the tactical mode was
	// added), so COA_RefreshTacticalMode can re-run the same decision after a slot change.
	protected EEditorMode m_COA_RoleModes;

	// World time (ms) staff entered Game Master (Zeus); -1 when not in a logged Zeus session.
	// See COA_LogZeusOpened / COA_LogZeusClosed.
	protected float m_fCOA_ZeusSince = -1;

	//----------------------------------------------------------------
	// True when the local player is allowed unlimited editor access
	// (moderators, admins, and spectators who can't respawn - see
	// COA_SpectatorMayRespawn). Used both to decide the
	// limited state on open and to unlock the ArmaVision camera, see
	// COA_SCR_CameraLimitedEditorComponent.
	//----------------------------------------------------------------
	static bool COA_HasUnlimitedEditorAccess()
	{
		if (COA_PermissionManager.GetInstance() && COA_PermissionManager.GetInstance().IsModerator())
			return true;

		if (SCR_Global.IsAdmin(SCR_PlayerController.GetLocalPlayerId()))
			return true;

		return COA_EntityHelper.IsSpectator() && !COA_SpectatorMayRespawn();
	}

	//----------------------------------------------------------------
	// While respawn is on during the game, a spectator is usually a
	// dead player waiting to go back in - an unlimited ArmaVision camera
	// would let them scout the whole map first. They keep the limited
	// editor (ArmaVision locked) until respawn is turned off.
	//----------------------------------------------------------------
	static bool COA_SpectatorMayRespawn()
	{
		COA_Gamemode gamemode = COA_Gamemode.GetInstance();
		if (!gamemode || gamemode.m_GamemodeState != COA_EGamemodeState.GAME)
			return false;

		COA_RespawnManager respawnManager = COA_RespawnManager.GetInstance();
		return respawnManager && respawnManager.m_bCurrentRespawnEnabled;
	}

	//----------------------------------------------------------------
	// Determines if the editor can be opened based on current mode and permissions
	//----------------------------------------------------------------
	override bool CanOpen()
	{
		if (!COA_Gamemode.GetInstance())
		{
			return super.CanOpen();;
		}

		// Spectators and moderators always get unlimited editor access
		if (COA_HasUnlimitedEditorAccess())
		{
			SetIsLimited(false);
		}
		else
		{
			// Regular players get limited editor
			SetIsLimited(true);
		}

		// If in building mode, always limit editor capabilities
		if (GetCurrentMode() == EEditorMode.BUILDING)
		{
			SetIsLimited(true);
			return true;
		}
		
		// No modes available
		if (m_Modes.IsEmpty())
			return false;
		
		// Determine if editor can be opened based on permissions
		if (IsLimited())
			return m_CanOpen == m_CanOpenSum;
		else
			return m_CanOpen | EEditorCanOpen.ALIVE == m_CanOpenSum;
	}
	
	//----------------------------------------------------------------
	// Sets whether the editor functionality should be limited
	// @param input - true to limit functionality, false for full access
	//----------------------------------------------------------------
	void SetIsLimited(bool input)
	{
		m_bIsLimited = input;
	}

	//----------------------------------------------------------------
	// Tactical Camera (see COA_TacticalCamera): STRATEGY mode uses the
	// Lobby's own limited mode prefab, and is added to every player
	// whose slot role qualifies whenever their role modes are rebuilt
	// (connect, role change, COA_TacticalCamera.RefreshAccess).
	//----------------------------------------------------------------
	override SCR_EditorModeEntity CreateEditorMode(EEditorMode mode, bool isInit, ResourceName prefab = "")
	{
		bool tactical = mode == EEditorMode.STRATEGY && prefab.IsEmpty() && COA_Gamemode.GetInstance();
		if (tactical)
			prefab = COA_TacticalCamera.MODE_PREFAB;

		SCR_EditorModeEntity modeEntity = super.CreateEditorMode(mode, isInit, prefab);
		if (tactical)
			Print(string.Format("[Coalition Lobby] Tactical camera: created mode entity for player %1 from %2 -> %3", GetPlayerID(), prefab, modeEntity), LogLevel.NORMAL);

		return modeEntity;
	}

	//----------------------------------------------------------------
	override void SetEditorModes(EEditorModeAccess access, EEditorMode modes, bool isInit = false)
	{
		if (access == EEditorModeAccess.ROLE)
		{
			m_COA_RoleModes = modes;

			if (COA_Gamemode.GetInstance() && COA_TacticalCamera.PlayerQualifies(GetPlayerID()))
				modes |= EEditorMode.STRATEGY;

			Print(string.Format("[Coalition Lobby] Tactical camera: role modes for player %1 -> %2 (qualifies: %3)", GetPlayerID(), modes, COA_TacticalCamera.PlayerQualifies(GetPlayerID())), LogLevel.NORMAL);
		}

		super.SetEditorModes(access, modes, isInit);
	}

	//----------------------------------------------------------------
	// Server: re-apply the role modes so the tactical mode is added
	// or removed to match the player's current slot. Unlike
	// RecreateEditorModes this keeps whatever flags (Workbench,
	// admin) the engine used when it last built them.
	//----------------------------------------------------------------
	void COA_RefreshTacticalMode()
	{
		SetEditorModes(EEditorModeAccess.ROLE, m_COA_RoleModes, false);
	}

	//----------------------------------------------------------------
	// Controls server-side toggling of the editor
	//----------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	override protected void ToggleServer(bool open, bool restoreCamera)
	{
		// Use default behavior if no COA_Gamemode is active
		if (!COA_Gamemode.GetInstance())
		{
			super.ToggleServer(open, restoreCamera);
			return;
		}

		// Return if no state change or if in client mode
		if (m_bIsOpened == open || RplSession.Mode() == RplMode.Client) 
			return;
			
		// Check if editor can be closed
		if (!open && !CanClose())
		{
			SCR_NotificationsComponent.SendToPlayer(GetPlayerID(), ENotification.EDITOR_CANNOT_CLOSE);
			return;
		}
		
		// Set editor state
		m_bIsOpened = open;
		Rpc(ToggleOwner, m_bIsOpened, restoreCamera);
		
		// Handle editor being opened
		if (m_bIsOpened)
		{
			if (m_CurrentModeEntity)
				m_CurrentModeEntity.ActivateModeServer();

			Event_OnOpenedServer.Invoke();
			COA_LogZeusOpened();
		}
		// Handle editor being closed
		else
		{
			if (m_CurrentModeEntity)
				m_CurrentModeEntity.DeactivateModeServer();

			Event_OnClosedServer.Invoke();
			COA_LogZeusClosed();
		}
	}

	//----------------------------------------------------------------
	// Switching into Game Master while the editor is already open (e.g. from the
	// spectator or photo camera) counts as opening Zeus too.
	//----------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	override protected void SetCurrentModeServer(EEditorMode mode)
	{
		super.SetCurrentModeServer(mode);

		if (m_bIsOpened && COA_Gamemode.GetInstance())
			COA_LogZeusOpened();
	}

	//----------------------------------------------------------------
	// Admin log for Zeus (Game Master) use by staff. Goes to the in-game admin
	// menu log and, via COA_SessionLog, the server log the website's session
	// report reads. Spectators and the tactical camera open the editor too, so
	// only staff in a Game Master mode (EDIT / ADMIN) are logged.
	//----------------------------------------------------------------

	protected bool COA_IsStaffPlayer(int playerId)
	{
		if (playerId <= 0)
			return false;

		if (SCR_Global.IsAdmin(playerId))
			return true;

		COA_PermissionManager permissionManager = COA_PermissionManager.GetInstance();
		return permissionManager && permissionManager.IsModerator(playerId);
	}

	protected void COA_LogZeusOpened()
	{
		if (m_fCOA_ZeusSince >= 0)
			return;

		EEditorMode mode = GetCurrentMode();
		if (mode != EEditorMode.EDIT && mode != EEditorMode.ADMIN)
			return;

		int playerId = GetPlayerID();
		COA_RplBroadcastManager broadcastManager = COA_RplBroadcastManager.GetInstance();
		if (!broadcastManager || !COA_IsStaffPlayer(playerId))
			return;

		m_fCOA_ZeusSince = GetGame().GetWorld().GetWorldTime();
		string playerName = GetGame().GetPlayerManager().GetPlayerName(playerId);
		broadcastManager.LogAdminAction(string.Format("%1 opened Zeus", playerName), playerId, false, COA_EAdminLogLevel.Medium);
	}

	protected void COA_LogZeusClosed()
	{
		if (m_fCOA_ZeusSince < 0)
			return;

		int minutes = (GetGame().GetWorld().GetWorldTime() - m_fCOA_ZeusSince) / 60000;
		m_fCOA_ZeusSince = -1;

		int playerId = GetPlayerID();
		COA_RplBroadcastManager broadcastManager = COA_RplBroadcastManager.GetInstance();
		if (!broadcastManager)
			return;

		string playerName = GetGame().GetPlayerManager().GetPlayerName(playerId);
		string duration = "under a minute";
		if (minutes == 1)
			duration = "1 minute";
		else if (minutes > 1)
			duration = string.Format("%1 minutes", minutes);

		broadcastManager.LogAdminAction(string.Format("%1 closed Zeus after %2", playerName, duration), playerId, false, COA_EAdminLogLevel.Low);
	}
	
	//----------------------------------------------------------------
	// Handles events related to editor state changes
	//----------------------------------------------------------------
	override void StartEvents(EEditorEventOperation type = EEditorEventOperation.NONE)
	{
		// Call base implementation
		super.StartEvents(type);
		
		// Skip custom behavior if no COA_Gamemode is active
		if (!COA_Gamemode.GetInstance())
			return;
		
		// Handle editor opening - close all Lobby menus
		if (type == EEditorEventOperation.OPEN)
		{	
			GetGame().GetMenuManager().CloseMenuByPreset(ChimeraMenuPreset.COA_PreviewMenu);
			GetGame().GetMenuManager().CloseMenuByPreset(ChimeraMenuPreset.COA_SlottingMenu);
			GetGame().GetMenuManager().CloseMenuByPreset(ChimeraMenuPreset.COA_SpectatorMenu);
		}
		// Handle editor closing - reopen appropriate UI
		else if (type == EEditorEventOperation.CLOSE)
		{	
			if (COA_Gamemode.GetInstance())
			{
				// Schedule UI reopening after a short delay
				GetGame().GetCallqueue().Call(OpenUI);
			}
		}
	}
	
	//----------------------------------------------------------------
	// Opens the appropriate UI menu based on the current gamemode state
	//----------------------------------------------------------------
	void OpenUI()
	{	
		// Get the active gamemode instance
		COA_Gamemode gamemode = COA_Gamemode.GetInstance();
		
		// Verify gamemode exists and check player permissions
		if (gamemode)
		{
			 if (!COA_EntityHelper.IsSpectator())
				return;
		}

		// Ensure local controlled entity exists
		if (SCR_PlayerController.GetLocalControlledEntity() == null)
			return;
			
		// Open appropriate menu based on gamemode state
		switch (gamemode.m_GamemodeState)
		{
			case COA_EGamemodeState.BRIEFING: 
			{
				GetGame().GetMenuManager().OpenMenu(ChimeraMenuPreset.COA_PreviewMenu);
				break;
			}
			case COA_EGamemodeState.SLOTTING: 
			{
				GetGame().GetMenuManager().OpenMenu(ChimeraMenuPreset.COA_SlottingMenu);
				break;
			}
			case COA_EGamemodeState.GAME: 
			{
				// Verify entities exist
				if (!SCR_PlayerController.GetLocalMainEntity() || !SCR_PlayerController.GetLocalControlledEntity())
					return;
				
				// Initialize spectator camera if player is spectating
				bool isSpectator = COA_EntityHelper.IsSpectator(SCR_PlayerController.GetLocalMainEntity());
				bool isSameEntity = SCR_PlayerController.GetLocalControlledEntity() == SCR_PlayerController.GetLocalMainEntity();

				// TEMP DIAGNOSTIC
				// If isSameEntity is false here, GetLocalControlledEntity() is still some leftover
				// editor/ArmaVision camera instead of having reverted to the spectator main entity, so
				// the re-init call below never fires and the player is left on that free camera.
				Print(string.Format("[CRF_GM_EXIT_DIAG] OpenUI GAME branch: isSpectator=%1 isSameEntity=%2 controlled=%3 main=%4",
					isSpectator, isSameEntity, SCR_PlayerController.GetLocalControlledEntity(), SCR_PlayerController.GetLocalMainEntity()), LogLevel.NORMAL);

				if (isSpectator)
				{
					if (isSameEntity)
					{
						GetGame().GetCallqueue().CallLater(COA_PlayerRplToAuthorityManager.GetInstance().RequestInitilizePlayer, 500, false, SCR_PlayerController.GetLocalPlayerId(), false);
					}
					else
					{
						// Controlled entity hasn't reverted to the spectator main entity yet (still on
						// a leftover editor/ArmaVision camera) - wait briefly instead of leaving the
						// player stuck there with no further attempt to re-initialize.
						m_EditorExitSpectatorWaiter = new COA_EditorExitSpectatorWaiter();
						m_EditorExitSpectatorWaiter.Start(COA_EditorExitSpectatorWaiter.INTERVAL_MS, COA_EditorExitSpectatorWaiter.MAX_ATTEMPTS, "Editor exit -> spectator camera re-init");
					}
				}

				break;
			}
		}
	}
}

//! Waits for the local controlled entity to revert to the spectator main entity after the editor
//! closes, then re-initializes the spectator camera. See SCR_EditorManagerEntity.OpenUI.
class COA_EditorExitSpectatorWaiter : COA_RetryWaiter
{
	static const int INTERVAL_MS = 100;
	static const int MAX_ATTEMPTS = 20; // ~2 seconds

	//------------------------------------------------------------------------------------------------
	protected override bool IsConditionMet()
	{
		IEntity controlled = SCR_PlayerController.GetLocalControlledEntity();
		IEntity main = SCR_PlayerController.GetLocalMainEntity();
		return controlled && main && controlled == main;
	}

	//------------------------------------------------------------------------------------------------
	protected override void OnReady()
	{
		GetGame().GetCallqueue().CallLater(COA_PlayerRplToAuthorityManager.GetInstance().RequestInitilizePlayer, 200, false, SCR_PlayerController.GetLocalPlayerId());
	}

	//------------------------------------------------------------------------------------------------
	protected override void OnTimeout()
	{
		Print("[Coalition Lobby] WARNING: Player's controlled entity never reverted to the spectator main entity after closing the editor - spectator camera was not re-initialized.", LogLevel.WARNING);
	}
}