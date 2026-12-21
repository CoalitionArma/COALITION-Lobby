modded class SCR_BaseGameMode
{
	void SetGameState(SCR_EGameModeState state)
	{
		m_eGameState = state;
		Replication.BumpMe();
		// Explicitly raise the event on the authority, mirroring SCR_BaseGameMode.StartGameMode()
		// and EndGameMode(). The [RplProp onRplName] callback only fires automatically on proxy
		// (client) nodes when they receive the replicated value, never on the authority itself.
		// Without this, OnGameModeStart() and OnGameModeEnd() are never called on the server or
		// in Workbench (where there are no proxy nodes to receive the replication), which means
		// SCR_DataCollectorComponent.StartDataCollectorSession() never runs and the EntityEvent.FRAME
		// flag is never set — breaking stat tracking and the ENABLE_DIAG debug menu.
		OnGameStateChanged();
	}
}

//------------------------------------------------------------------------------------
// COA_GamemodeClass: Base class definition for the Coalition Reforger Framework Gamemode
//------------------------------------------------------------------------------------
class COA_GamemodeClass : SCR_BaseGameModeClass {}

//------------------------------------------------------------------------------------
// COA_Gamemode: Main gamemode controller for Coalition Reforger Framework
// Handles mission flow, player management, respawn, and faction settings
//------------------------------------------------------------------------------------
class COA_Gamemode : SCR_BaseGameMode
{
	
//=============================================================================================================================================================================================================================================================================================================================================================
//	 ATTRIBUTES
//=============================================================================================================================================================================================================================================================================================================================================================
	
	// Attributes Set By Plugins
	//------------------------------------------------------------------------------------
	[Attribute("0", UIWidgets.Hidden)]
	bool m_bRespawnEnabled;

	[Attribute("0", UIWidgets.Hidden)]
	bool m_bWaveRespawn;
	
	[Attribute("0", UIWidgets.Hidden)]
	bool m_bRallyPointsEnabled;

	[Attribute("60", UIWidgets.Hidden)]
	int m_iTimeToRespawn;
	
	[Attribute("0", UIWidgets.Hidden, desc: "Minutes before mission end when respawns disable (0 = never disable)", category: "Gamemode Settings - Respawn")]
	int m_iRespawnCutoffMinutes;

	[Attribute("0", UIWidgets.Hidden, desc: "0 = Team-Based (faction ticket pool), 1 = Slot-Based (per-role/group respawn counts configured on each COA_SlottingGroup)", category: "Gamemode Settings - Respawn")]
	COA_ERespawnMode m_eRespawnMode;

	[Attribute("true", UIWidgets.CheckBox, desc: "Give platoon leaders and commanders the Tactical Camera: a distance-limited overhead camera that shows friendly units and lets them give squads orders. Untick to turn it off for this mission.", category: "Gamemode Settings - Tactical Camera")]
	bool m_bTacticalCameraEnabled;

	[Attribute("400", UIWidgets.Slider, desc: "How far (metres) the tactical camera can move from the leader's own body", params: "50 2000 10", category: "Gamemode Settings - Tactical Camera")]
	float m_fTacticalCameraRange;

	[Attribute("120", UIWidgets.Slider, desc: "How high (metres above ground) the tactical camera can climb", params: "20 500 5", category: "Gamemode Settings - Tactical Camera")]
	float m_fTacticalCameraMaxHeight;

	[Attribute("", UIWidgets.SearchComboBox, desc: "Slot roles that get the tactical camera. Leave empty for Company Commander and Platoon Leader.", enums: ParamEnumArray.FromEnum(COA_EGearRole), category: "Gamemode Settings - Tactical Camera")]
	ref array<COA_EGearRole> m_aTacticalCameraRoles;

	[Attribute("0", UIWidgets.Auto, desc: "Minutes a disconnected player's body is kept for them to reconnect into. When it runs out the body is removed and the slot is marked dead, so a late return goes to spectator. 0 = keep the body until the player returns or the slot is cleared.", category: "Gamemode Settings - Respawn")]
	int m_iDisconnectedBodyTimeoutMinutes;

	protected static const int DEAD_SLOT_RELEASE_MS = 300000; //!< How long a dead player's slot waits for them after they leave (respawn missions)
	protected static const int BODILESS_CHECK_MS = 1000; //!< Wait after a player's body is deleted before re-initializing a player left without one
	protected static const int DEATH_CHECK_MS = 2000; //!< Wait after a player's character dies before checking OnPlayerKilled handled it
	
	[Attribute("45", UIWidgets.Hidden)]
	int m_iTimeLimitMinutes;
	
	[Attribute("true", UIWidgets.Hidden)]
	bool m_bLockUnusedSlots;
	
	[Attribute("false", UIWidgets.Hidden)]
	bool m_bUseSafestartTimeLimit;
	
	[Attribute("0", UIWidgets.Hidden)]
	int m_iSafestartTimeLimit;

	[Attribute("true", UIWidgets.Hidden)]
	bool m_bUseCVON;
	
	[Attribute("", UIWidgets.Hidden)]
	ref	array<ref COA_MissionDescriptor> m_aMissionDescriptors;

	[Attribute("", UIWidgets.Auto, desc: "Default descriptors pre-populated when running the Configure Descriptions plugin", category: "Mission Settings - Descriptors")]
	ref array<ref COA_MissionDescriptor> m_aDefaultMissionDescriptors;
	
	[Attribute("", UIWidgets.Hidden)]
	int m_iFactionOneRatio;

	[Attribute("", UIWidgets.Hidden)]
	int m_iFactionTwoRatio;
	
	[Attribute("", UIWidgets.Hidden)]
	string m_sFactionOneKey;

	[Attribute("", UIWidgets.Hidden)]
	string m_sFactionTwoKey;
	
	[Attribute("", UIWidgets.Hidden)]
	protected ref array <ref COA_SlottingGroup> m_BLUFORSlots;

	[Attribute("", UIWidgets.Hidden)]
	protected ref array <ref COA_SlottingGroup> m_OPFORSlots;
	
	[Attribute("", UIWidgets.Hidden)]
	protected ref array <ref COA_SlottingGroup> m_INDFORSlots;
	
	[Attribute("", UIWidgets.Hidden)]
	protected ref array <ref COA_SlottingGroup> m_CIVSlots;
	
	[Attribute("0", UIWidgets.Hidden), RplProp()]
	int m_iBLUFORTickets;

	[Attribute("0", UIWidgets.Hidden), RplProp()]
	int m_iOPFORTickets;

	[Attribute("0", UIWidgets.Hidden), RplProp()]
	int m_iINDFORTickets;

	[Attribute("0", UIWidgets.Hidden), RplProp()]
	int m_iCIVTickets;
	
	// Advanced Gamemode Settings
	//------------------------------------------------------------------------------------
	[Attribute("false", "auto", "Only works with BLUFOR, OPFOR, INDFOR. Players will hear enemy radio chatter but may not talk on the enemies net", category: "Gamemode Settings - Advanced")]
	bool m_bMissionAllowsEspionage;
	
	[Attribute("false", "auto", "Separates spectator VON by faction - spectators can only hear their faction's voice chat", category: "Gamemode Settings - Advanced")]
	bool m_bSeperateSpectatorsByFaction;
	
	[Attribute("false", "auto", "Hides other factions in spectator menu - spectators can only see and spectate players from their own faction", category: "Gamemode Settings - Advanced")]
	bool m_bHideOtherSpectatorFactions;

	[Attribute("true", "auto", "If safestart turns on instantly after the screen.", category: "Gamemode Settings - Advanced")]
	bool m_bSafestartEnabledOnMissionStart;
	
	[Attribute("false", "auto", "Enable players being able to swap their clothes on the fly", category: "Gamemode Settings - Advanced")]
	bool m_bEnableClothesSwapping;
	
	[Attribute("0", "auto", "Disables AI Crouching", category: "Gamemode Settings - Advanced")]
	bool m_bDisableAICrouching;
	
	[Attribute("true", "auto", "Disable chat messages except tickets & messages from admins/mods", category: "Gamemode Settings - Advanced")]
	bool m_bDisableChat;

	// Spawn Point Settings
	//------------------------------------------------------------------------------------
	[Attribute("false", UIWidgets.CheckBox, desc: "If enabled, players spawn at a random point among BLUFOR's spawn points flagged 'Is Default Spawn' instead of always the same one", category: "Gamemode Settings - Spawn")]
	bool m_bBLUFORRandomizeSpawnpoints;

	[Attribute("false", UIWidgets.CheckBox, desc: "If enabled, players spawn at a random point among OPFOR's spawn points flagged 'Is Default Spawn' instead of always the same one", category: "Gamemode Settings - Spawn")]
	bool m_bOPFORRandomizeSpawnpoints;

	[Attribute("false", UIWidgets.CheckBox, desc: "If enabled, players spawn at a random point among INDFOR's spawn points flagged 'Is Default Spawn' instead of always the same one", category: "Gamemode Settings - Spawn")]
	bool m_bINDFORRandomizeSpawnpoints;

	[Attribute("false", UIWidgets.CheckBox, desc: "If enabled, players spawn at a random point among CIV's spawn points flagged 'Is Default Spawn' instead of always the same one", category: "Gamemode Settings - Spawn")]
	bool m_bCIVILIANRandomizeSpawnpoints;

	[Attribute("", UIWidgets.ResourceNamePicker, params: "et", desc: "Rally point prefab for BLUFOR", category: "Gamemode Settings - Spawn")]
	ResourceName m_rBLUFORRallyPrefab;

	[Attribute("", UIWidgets.ResourceNamePicker, params: "et", desc: "Rally point prefab for OPFOR", category: "Gamemode Settings - Spawn")]
	ResourceName m_rOPFORRallyPrefab;

	[Attribute("", UIWidgets.ResourceNamePicker, params: "et", desc: "Rally point prefab for INDFOR", category: "Gamemode Settings - Spawn")]
	ResourceName m_rINDFORRallyPrefab;
	
	[Attribute("", UIWidgets.ResourceNamePicker, params: "et", desc: "Rally point prefab for CIVILIAN", category: "Gamemode Settings - Spawn")]
	ResourceName m_rCIVILIANRallyPrefab;

	// Weather and Time Settings
	//------------------------------------------------------------------------------------
	[Attribute("1", UIWidgets.Slider, "Time scale applied once the mission starts (after briefing/slotting). 1 = normal speed, 2 = twice as fast, etc.", "0.1 12 0.1", category: "Mission Settings - Weather & Time")]
	float m_fMissionTimeScale;

	// Gearscript Settings
	//------------------------------------------------------------------------------------
	[Attribute("", UIWidgets.Auto, desc: "Gearscript applied to all blufor players", category: "Gearscript Settings - Advanced")]
	ref COA_GearScriptContainer m_BLUFORGearScriptSettings;
	[RplProp()] ResourceName m_rBLUFORCurrentGearScript;

	[Attribute("", UIWidgets.Auto, desc: "Gearscript applied to all opfor players", category: "Gearscript Settings - Advanced")]
	ref COA_GearScriptContainer m_OPFORGearScriptSettings;
	[RplProp()] ResourceName m_rOPFORCurrentGearScript;

	[Attribute("", UIWidgets.Auto, desc: "Gearscript applied to all indfor players", category: "Gearscript Settings - Advanced")]
	ref COA_GearScriptContainer m_INDFORGearScriptSettings;
	[RplProp()] ResourceName m_rINDFORCurrentGearScript;

	[Attribute("", UIWidgets.Auto, desc: "Gearscript applied to all civ players", category: "Gearscript Settings - Advanced")]
	ref COA_GearScriptContainer m_CIVILIANGearScriptSettings;
	[RplProp()] ResourceName m_rCIVILIANCurrentGearScript;
	
	// Debug Settings
	//------------------------------------------------------------------------------------
	
	[Attribute("true", UIWidgets.Auto, desc: "Should we enable debug methods", category: "Debug Settings - Advanced")]
	bool m_EnableDebug;
	
//=============================================================================================================================================================================================================================================================================================================================================================
//	 RUNTIME VARIABLES
//=============================================================================================================================================================================================================================================================================================================================================================
	
	// Game State Properties
	//------------------------------------------------------------------------------------
	[RplProp(onRplName: "OnGamemodeStateChanged")]
	int m_GamemodeState = COA_EGamemodeState.BRIEFING;

	[RplProp()]
	int m_SlottingState = COA_ESlottingState.NOBODY;

	// Rolling (COA_ERollMode per side)
	[RplProp()]
	int m_iRollModeBLUFOR = COA_ERollMode.CHOSEN;
	[RplProp()]
	int m_iRollModeOPFOR = COA_ERollMode.CHOSEN;
	[RplProp()]
	int m_iRollModeINDFOR = COA_ERollMode.CHOSEN;
	[RplProp()]
	int m_iRollModeCIV = COA_ERollMode.CHOSEN;
	[RplProp()]
	bool m_bRollSpecialties = true;		//!< Specialty slots can be rolled on every side
	[RplProp()]
	bool m_bRollOnPhaseOpen = true;		//!< Rolled slots roll when their phase opens

	// Settings admins changed while the mission runs, "id|value" (see COA_MissionSettings)
	[RplProp(onRplName: "OnMissionSettingChangesReplicated")]
	protected ref array<string> m_aMissionSettingChanges = {};
	protected ref COA_MissionSettings m_MissionSettings;
	
	// Manager References and System Components
	//------------------------------------------------------------------------------------
	protected ref ScriptInvoker m_OnStateChanged = new ScriptInvoker();
	protected COA_RespawnManager m_RespawnManager;
	protected COA_GamemodeManager m_GamemodeManager;
	protected COA_PermissionManager m_PermissionManager;
	protected COA_SlottingManager m_SlottingManager;
	protected COA_GearscriptManager m_GearscriptManager;
	protected COA_RplBroadcastManager m_RplBroadcastManager;
	
	protected COA_GarbageManager m_GarbageManager;
	
	[RplProp()]
	protected vector m_vGenericSpawn;
	
	bool m_bIsInEndCredits = false;
	
	// Staggered Player Initialization System
	//------------------------------------------------------------------------------------
	protected ref array<int> m_aPendingPlayerInitializations = {};
	protected ref map<int, int> m_mPlayerInitializationRetries = new map<int, int>();
	protected bool m_bProcessingInitializations = false;
	protected const int PLAYERS_PER_BATCH = 8;        // Players spawned per batch
	protected const int BATCH_INTERVAL_MS = 150;      // Milliseconds between batches
	protected const int MAX_PLAYER_INIT_RETRIES = 40; // ~6 seconds at 150ms interval
	protected float m_fBatchTimer = 0.0;              // Timer for batch processing

	// Reconnect Tracking — maps player GUID to slot ID for disconnected players.
	// Ensures a reconnecting player can reclaim their slot even if their numeric
	// player ID changes between disconnect and reconnect (possible on dedicated servers).
	//------------------------------------------------------------------------------------
	protected ref map<string, int> m_mReconnectSlotByGuid = new map<string, int>();

	// Caches each connected player's identity GUID, captured once at OnPlayerAuditSuccess
	protected ref map<int, string> m_mPlayerGuidById = new map<int, string>();

	// Players whose slot was just restored from m_mReconnectSlotByGuid, until InitilizePlayer has
	// handed their body back (see ConsumeReconnect)
	protected ref array<int> m_aReconnectingPlayers = {};
	
	//Store a list of all custom lobby characters active in the world to be used by game systems (spectator, zeus, etc)
	//------------------------------------------------------------------------------------
	protected ref array<COA_PlayerCharacter> m_aActiveCharacters = new array<COA_PlayerCharacter>;

//=============================================================================================================================================================================================================================================================================================================================================================
//	 INITIALIZATION AND SETUP
//=============================================================================================================================================================================================================================================================================================================================================================
	
	//------------------------------------------------------------------------------------------------
	//! Initialize the gamemode and all required manager instances
	//! \param[in] owner The entity that owns this component
	override void EOnInit(IEntity owner)
	{
		super.EOnInit(owner);

		// Populate RplProp gearscript resources from attribute containers now that
		// attributes are guaranteed to be loaded. The containers can be null if the
		// mission designer left a faction unassigned, so guard each one.
		if (m_BLUFORGearScriptSettings)
			m_rBLUFORCurrentGearScript = m_BLUFORGearScriptSettings.m_rGearScript;
		if (m_OPFORGearScriptSettings)
			m_rOPFORCurrentGearScript = m_OPFORGearScriptSettings.m_rGearScript;
		if (m_INDFORGearScriptSettings)
			m_rINDFORCurrentGearScript = m_INDFORGearScriptSettings.m_rGearScript;
		if (m_CIVILIANGearScriptSettings)
			m_rCIVILIANCurrentGearScript = m_CIVILIANGearScriptSettings.m_rGearScript;

		// Load configs on dedicated server
		if (RplSession.Mode() == RplMode.Dedicated)
			COA_ModeratorConfig.LoadConfig();

		// No vanilla save games: a round can't be resumed from one (slots, gear and the round state
		// aren't in it), and leaving it on means a world save every 10 minutes plus per-player saves.
		// Vanilla turns saving off the same way when a mission ends - see HandleOnGameModeEndSaveData.
		if (IsMaster())
		{
			SaveGameManager saveGameManager = GetGame().GetSaveGameManager();
			if (saveGameManager)
				saveGameManager.SetSavingAllowed(false);
		}

		// Initialize all manager references
		m_RespawnManager = COA_RespawnManager.GetInstance();
		m_GamemodeManager = COA_GamemodeManager.GetInstance();
		m_PermissionManager = COA_PermissionManager.GetInstance();
		m_SlottingManager = COA_SlottingManager.GetInstance();
		m_GearscriptManager = COA_GearscriptManager.GetInstance();
		m_RplBroadcastManager = COA_RplBroadcastManager.GetInstance();
		m_GarbageManager = COA_GarbageManager.GetInstance();

		// Client: the game world is silent until the game starts. From here, not the player controller:
		// this entity loads with the world, the controller only a few seconds after the world's sound
		// has started (COA_PlayerSettingsManager.StartHoldingAudioLock skips dedicated servers and GAME).
		COA_PlayerSettingsManager.StartHoldingAudioLock();

		// Frame events enabled on-demand when batch processing starts
	}

	//------------------------------------------------------------------------------------------------
	override void OnGameEnd()
	{
		super.OnGameEnd();
	}

	//------------------------------------------------------------------------------------------------
	//! Vanilla treats POSTGAME as the end of the session: on a dedicated server it turns saving off and
	//! purges the session save (persistence storage and the active save game) right there, inside the
	//! AAR transition - which runs in the admin's /aar or End mission RPC. Here the AAR is just the end
	//! of a round (the Lobby goes back to slotting in the same load), saving is already off from
	//! EOnInit, and that native purge mid-RPC is the prime suspect for the 1.9 server crash on /aar
	//! (6 Nov: crashed ~1 ms after "OnGameStateChanged = POSTGAME", before the outro went out).
	override protected void HandleOnGameModeEndSaveData()
	{
	}

//=============================================================================================================================================================================================================================================================================================================================================================
//	 FRAME UPDATES
//=============================================================================================================================================================================================================================================================================================================================================================

	//------------------------------------------------------------------------------------------------
	//! Frame update for batch processing player initializations
	//! More reliable than CallLater for time-critical operations
	override void EOnFrame(IEntity owner, float timeSlice)
	{
		// Only process if we have pending initializations
		if (!m_bProcessingInitializations || m_aPendingPlayerInitializations.IsEmpty())
			return;

		// Accumulate time
		m_fBatchTimer += timeSlice * 1000; // Convert to milliseconds

		// Check if enough time has passed for next batch
		if (m_fBatchTimer >= BATCH_INTERVAL_MS)
		{
			ProcessPlayerBatch();
			m_fBatchTimer = 0.0; // Reset timer
		}
	}
	
//=============================================================================================================================================================================================================================================================================================================================================================
//	 STATE MANAGEMENT
//=============================================================================================================================================================================================================================================================================================================================================================
	
	//------------------------------------------------------------------------------------------------
	int GetRollMode(FactionKey factionKey)
	{
		if (factionKey == "BLUFOR")
			return m_iRollModeBLUFOR;
		if (factionKey == "OPFOR")
			return m_iRollModeOPFOR;
		if (factionKey == "INDFOR")
			return m_iRollModeINDFOR;
		if (factionKey == "CIV")
			return m_iRollModeCIV;

		return COA_ERollMode.OFF;
	}

	//------------------------------------------------------------------------------------------------
	//! Server: sets a side's COA_ERollMode
	//! \param[in] factionKey
	//! \param[in] mode
	void SetRollMode(FactionKey factionKey, int mode)
	{
		if (factionKey == "BLUFOR")
			m_iRollModeBLUFOR = mode;
		else if (factionKey == "OPFOR")
			m_iRollModeOPFOR = mode;
		else if (factionKey == "INDFOR")
			m_iRollModeINDFOR = mode;
		else if (factionKey == "CIV")
			m_iRollModeCIV = mode;

		Replication.BumpMe();
	}

	//------------------------------------------------------------------------------------------------
	//! Server: sets the roll options that apply to every side
	//! \param[in] rollSpecialties
	//! \param[in] rollOnPhaseOpen
	void SetRollOptions(bool rollSpecialties, bool rollOnPhaseOpen)
	{
		m_bRollSpecialties = rollSpecialties;
		m_bRollOnPhaseOpen = rollOnPhaseOpen;
		Replication.BumpMe();
	}

	//------------------------------------------------------------------------------------------------
	//! Server: draws the rolled slots open in a phase, then makes all of them first come
	//! \param[in] phase COA_ESlottingState
	//! \param[in] factionKey only this side; empty = every side
	void DrawPhase(int phase, FactionKey factionKey = "")
	{
		if (!m_SlottingManager)
			return;

		for (int faction = COA_EFactions.BLUFOR; faction <= COA_EFactions.CIV; faction++)
		{
			FactionKey sideKey = typename.EnumToString(COA_EFactions, faction);
			if (factionKey.IsEmpty() || sideKey == factionKey)
				m_SlottingManager.RunRoll(sideKey, phase);
		}

		// Every slot the phase opens is first come from now on, drawn or not
		m_SlottingManager.MarkRollsDone(phase, factionKey);
	}

	//------------------------------------------------------------------------------------------------
	//! Progress to the next slotting state
	//! Updates all slotting UI and synchronizes across network
	void AdvanceSlottingState()
	{
		if (m_SlottingState >= COA_ESlottingState.EVERYONE)
			return;

		// Rolled slots the new phase opens are drawn before anyone can take them
		int newPhase = m_SlottingState + 1;
		if (m_bRollOnPhaseOpen)
			DrawPhase(newPhase);

		m_SlottingState = newPhase;
		Replication.BumpMe();  // m_SlottingState is [RplProp()] - auto-synced to clients

		// Notify all clients to refresh their slotting UI
		COA_RplBroadcastManager broadcastManager = COA_RplBroadcastManager.GetInstance();
		if (broadcastManager)
			broadcastManager.NotifySlottingPhaseChanged();
	}

	//------------------------------------------------------------------------------------------------
	//! Progress to the next gamemode state
	//! \param[in] overriden Set to true to allow advancing from AAR or GAME states
	void AdvanceGamemodeState(bool overriden = false)
	{
		// Prevent advancing from AAR or GAME unless explicitly overridden
		if ((m_GamemodeState == COA_EGamemodeState.AAR || m_GamemodeState == COA_EGamemodeState.GAME) && !overriden)
			return;

		m_GamemodeState += 1;
		Replication.BumpMe();
		OnGamemodeStateChanged();
	}
	
	//------------------------------------------------------------------------------------------------
	//! Handle gamemode state changes
	//! Triggers UI updates and state-specific logic
	protected void OnGamemodeStateChanged()
	{
		// Server-side state change handling
		if (Replication.IsServer())
		{
			// Invoke state changed (invoker already initialized in constructor)
			m_OnStateChanged.Invoke();
			
			// Set basic game mode states for basegamemode
			// useful for default components that reference it like datacollector
			switch (m_GamemodeState) {
				case COA_EGamemodeState.SLOTTING: {
					// Clear reconnect tracking — a new game cycle means all previous
					// disconnect records are no longer valid (slots may be reassigned).
					m_mReconnectSlotByGuid.Clear();
					break;
				}
				
				case COA_EGamemodeState.GAME: {
					SetGameState(SCR_EGameModeState.GAME);
					ApplyMissionTimeScale();
					break;
				}
				
				case COA_EGamemodeState.AAR: {
					// Flush all player stats BEFORE SetGameState
					SetGameState(SCR_EGameModeState.POSTGAME);

					// Open the outro screen on all clients, passing winning faction so clients can display it
					COA_RplBroadcastManager rplBroadcastManager = COA_RplBroadcastManager.GetInstance();
					if (rplBroadcastManager)
					{
						rplBroadcastManager.BroadcastOutro("");
					}
					break;
				}
			}	
		}
		
		// Client: out of GAME (the AAR, the next round's briefing and slotting), the game world goes quiet again
		if (m_GamemodeState != COA_EGamemodeState.GAME)
			COA_PlayerSettingsManager.StartHoldingAudioLock();

		COA_PlayerMenuManager playerMenuManager = COA_PlayerMenuManager.GetInstance();
		if (playerMenuManager)
			playerMenuManager.OpenCurrentStateMenu();
	}

	//------------------------------------------------------------------------------------------------
	//! Applies the mission header's time scale once gameplay begins. Does not affect Preview/Slotting/AAR,
	//! since those run before this is called (see OnGamemodeStateChanged, COA_EGamemodeState.GAME).
	protected void ApplyMissionTimeScale()
	{
		if (m_fMissionTimeScale <= 0)
			return;

		ChimeraWorld world = ChimeraWorld.CastFrom(GetGame().GetWorld());
		if (!world)
			return;

		TimeAndWeatherManagerEntity manager = world.GetTimeAndWeatherManager();
		if (!manager)
			return;

		manager.SetDayDuration(86400 / m_fMissionTimeScale);
	}

//=============================================================================================================================================================================================================================================================================================================================================================
//	 PLAYER MANAGEMENT
//=============================================================================================================================================================================================================================================================================================================================================================
	
	//------------------------------------------------------------------------------------------------
	//! Process player connection after authentication
	//! \param[in] iPlayerID ID of the connecting player
	protected override void OnPlayerAuditSuccess(int iPlayerID)
	{
		super.OnPlayerAuditSuccess(iPlayerID);
		
		// Skip processing on client
		if (RplSession.Mode() == RplMode.Client)
			return;
		
		// Reconnect restore: if this player has a pending GUID entry, force-update their slot's
		// player ID before InitilizePlayer runs so IsPlayerInASlot() finds the correct slot.
		// This handles dedicated-server scenarios where a reconnecting player may get a new
		// numeric player ID but the GUID (BI account identity) remains the same.
		if (IsMaster() && m_SlottingManager)
		{
			string reconnectGuid = SCR_PlayerIdentityUtils.GetPlayerIdentityId(iPlayerID);
			int savedSlotId;
			if (!reconnectGuid.IsEmpty() && m_mReconnectSlotByGuid.Find(reconnectGuid, savedSlotId))
			{
				m_mReconnectSlotByGuid.Remove(reconnectGuid);
				m_SlottingManager.ForceUpdateSlotPlayerID(savedSlotId, iPlayerID);
				if (!m_aReconnectingPlayers.Contains(iPlayerID))
					m_aReconnectingPlayers.Insert(iPlayerID);
			}
		}
		
		QueuePlayerInitialization(iPlayerID);

		// Get player's BI account GUID for privilege checks
		string playerGUID = SCR_PlayerIdentityUtils.GetPlayerIdentityId(iPlayerID);

		if (IsMaster() && !playerGUID.IsEmpty())
			m_mPlayerGuidById.Set(iPlayerID, playerGUID);

		// A spectator-muted account stays muted after a reconnect
		COA_MenuManager menuManager = COA_MenuManager.GetInstance();
		if (IsMaster() && menuManager)
			menuManager.OnPlayerJoined_S(iPlayerID, playerGUID);

		// Check if player is the mission designer and grant admin chat
		SCR_MissionHeader missionHeader = SCR_MissionHeader.Cast(GetGame().GetMissionHeader());

		// Check if player is a moderator/donator and set privileges
		if (!playerGUID.IsEmpty()) {
			if (COA_ModeratorConfig.IsModerator(playerGUID))
				m_PermissionManager.SetPlayerStatus(iPlayerID, "mod");
		}
	}

	//------------------------------------------------------------------------------------------------
	//! A role change can cause another one before it has finished: giving a player an admin role makes
	//! the editor build their modes, which gives them the Game Master role on the spot. Vanilla then
	//! invokes the role-change event from inside itself, which throws ("ScriptInvoker: Recursive call
	//! of Invoke!") and aborts whatever granted the first role (the rest of OnPlayerAuditSuccess).
	//! The inner change is handled on the next frame instead, with the roles the player has by then.
	protected bool m_bRoleChangeRunning;

	protected override void OnPlayerRoleChange(int playerId, EPlayerRole roleFlags)
	{
		if (m_bRoleChangeRunning)
		{
			GetGame().GetCallqueue().CallLater(DeferredRoleChange, 0, false, playerId);
			return;
		}

		m_bRoleChangeRunning = true;
		super.OnPlayerRoleChange(playerId, roleFlags);
		m_bRoleChangeRunning = false;
	}

	//------------------------------------------------------------------------------------------------
	//! Runs from the call queue, so no role change can be in progress: clearing the flag here also
	//! recovers from a handler that threw and left it set.
	protected void DeferredRoleChange(int playerId)
	{
		m_bRoleChangeRunning = false;

		PlayerManager playerManager = GetGame().GetPlayerManager();
		if (!playerManager || !playerManager.IsPlayerConnected(playerId))
			return;

		OnPlayerRoleChange(playerId, playerManager.GetPlayerRoles(playerId));
	}

	//------------------------------------------------------------------------------------------------
	//! Called after a player is disconnected.
	protected override void OnPlayerDisconnected(int playerId, KickCauseCode cause, int timeout)
	{
		// Hand the disconnecting player's controlled entity's RplComponent back to the server
		if (IsMaster())
		{
			IEntity disconnectingEntity = GetGame().GetPlayerManager().GetPlayerControlledEntity(playerId);
			if (disconnectingEntity)
			{
				RplComponent disconnectingRpl = RplComponent.Cast(disconnectingEntity.FindComponent(RplComponent));
				if (disconnectingRpl)
					disconnectingRpl.GiveExt(RplIdentity.Local(), false);

				// A driver/pilot who drops leaves a vehicle under power with passengers in it
				StopDisconnectedVehicle(disconnectingEntity);
			}

			m_aReconnectingPlayers.RemoveItem(playerId);

			if (m_SlottingManager)
				m_SlottingManager.OnPlayerLeft(playerId);

			COA_MenuManager menuManager = COA_MenuManager.GetInstance();
			if (menuManager)
				menuManager.OnPlayerLeft_S(playerId);
		}

		m_OnPlayerDisconnected.Invoke(playerId, cause, timeout);

		// Save slot association by GUID before any cleanup so the player can reclaim their
		// slot on reconnect even if their numeric player ID changes (dedicated-server behaviour).
		//
		// Read the GUID from the cache populated at OnPlayerAuditSuccess rather than calling
		// GetPlayerIdentityId(playerId) again here
		if (IsMaster() && m_SlottingManager)
		{
			int disconnectSlotId = m_SlottingManager.GetPlayerSlotID(playerId);
			string disconnectGuid;
			if (m_mPlayerGuidById.Find(playerId, disconnectGuid) && !disconnectGuid.IsEmpty())
			{
				if (disconnectSlotId >= 0)
				{
					m_mReconnectSlotByGuid.Set(disconnectGuid, disconnectSlotId);

					// Optionally stop holding the body forever - see m_iDisconnectedBodyTimeoutMinutes
					if (m_iDisconnectedBodyTimeoutMinutes > 0)
						GetGame().GetCallqueue().CallLater(ExpireDisconnectedBody, m_iDisconnectedBodyTimeoutMinutes * 60000, false, disconnectGuid, disconnectSlotId);
				}
			}
			m_mPlayerGuidById.Remove(playerId);

			// A dead player's slot opens for others if they don't return (respawn missions)
			COA_SlotData disconnectSlotData = m_SlottingManager.GetSlotData(disconnectSlotId);
			if (disconnectSlotData && disconnectSlotData.GetIsDeadSlot())
				GetGame().GetCallqueue().CallLater(ReleaseDeadSlot, DEAD_SLOT_RELEASE_MS, false, disconnectSlotId, playerId);
		}
		
		// RespawnSystemComponent is not a SCR_BaseGameModeComponent, so for now we have to
		// propagate these events manually. 
		if (IsMaster())
			m_pRespawnSystemComponent.OnPlayerDisconnected_S(playerId, cause, timeout);

		foreach (SCR_BaseGameModeComponent comp : m_aAdditionalGamemodeComponents)
		{
			comp.OnPlayerDisconnected(playerId, cause, timeout);
		}
		
		m_OnPostCompPlayerDisconnected.Invoke(playerId, cause, timeout);
		IEntity player = GetGame().GetPlayerManager().GetPlayerControlledEntity(playerId);
		if (!player)
			return;
		
		if (COA_EntityHelper.IsSpectator(player)) // We need to delete all spectator characters on disconnect
			GetGame().GetCallqueue().Call(SCR_EntityHelper.DeleteEntityAndChildren, player); // Need to call on next frame so we dont mess up the player controller.
		
		StopMovement(player);
	}

	//------------------------------------------------------------------------------------------------
	//! True once per reconnect: the player's slot was restored from the GUID map on this join.
	//! Consumed by COA_GamemodeManager.InitilizePlayer when it hands the old body back.
	bool ConsumeReconnect(int playerId)
	{
		if (!m_aReconnectingPlayers.Contains(playerId))
			return false;

		m_aReconnectingPlayers.RemoveItem(playerId);
		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! If the disconnecting player is driving or flying, bring the vehicle to a stop as gracefully
	//! as possible (same handling as SCR_BaseGameMode.OnPlayerDisconnected, which this class does
	//! not call because it keeps the body for reconnection)
	protected void StopDisconnectedVehicle(IEntity character)
	{
		CompartmentAccessComponent compartmentAccess = CompartmentAccessComponent.Cast(character.FindComponent(CompartmentAccessComponent));
		if (!compartmentAccess)
			return;

		PilotCompartmentSlot pilotCompartment = PilotCompartmentSlot.Cast(compartmentAccess.GetCompartment());
		if (!pilotCompartment)
			return;

		IEntity vehicle = pilotCompartment.GetVehicle();
		if (!vehicle)
			return;

		CarControllerComponent carController = CarControllerComponent.Cast(vehicle.FindComponent(CarControllerComponent));
		if (carController)
		{
			carController.Shutdown();
			carController.StopEngine(false);
			carController.SetPersistentHandBrake(true);
			return;
		}

		HelicopterControllerComponent heliController = HelicopterControllerComponent.Cast(vehicle.FindComponent(HelicopterControllerComponent));
		if (heliController)
		{
			heliController.LockPilotControls(false);
			heliController.SetPersistentWheelBrake(true);
			heliController.SetAutohoverEnabled(true);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! m_iDisconnectedBodyTimeoutMinutes ran out for a disconnected player who has not returned:
	//! remove their body and mark the slot dead, so a later return goes to spectator like any
	//! other death in a one-life mission.
	protected void ExpireDisconnectedBody(string guid, int slotId)
	{
		if (!IsMaster() || !m_SlottingManager)
			return;

		// Returned (entry consumed) or the slot was given to someone else meanwhile
		int pendingSlotId;
		if (!m_mReconnectSlotByGuid.Find(guid, pendingSlotId) || pendingSlotId != slotId)
			return;

		COA_SlotData slotData = m_SlottingManager.GetSlotData(slotId);
		if (!slotData)
			return;

		string slotName = slotData.GetSlotName();
		int slotPlayerId = slotData.GetSlotCurrentPlayerId();
		m_SlottingManager.CleanupCharacterFromSlot(slotData);
		m_SlottingManager.UpdateSlotDeathState(slotId, true);
		m_mReconnectSlotByGuid.Remove(guid);

		if (m_RplBroadcastManager)
			m_RplBroadcastManager.LogAdminAction(string.Format("Disconnected %1 removed after %2 min without reconnecting", slotName, m_iDisconnectedBodyTimeoutMinutes), -1, false, COA_EAdminLogLevel.Low);

		ReleaseDeadSlot(slotId, slotPlayerId);
	}

	//------------------------------------------------------------------------------------------------
	//! Opens a dead slot whose player left and hasn't returned, so another player can take it.
	//! Only while the slot can still respawn; otherwise it stays dead and shows as KIA.
	//! \param[in] slotId
	//! \param[in] playerId the player who held the slot when it was scheduled
	protected void ReleaseDeadSlot(int slotId, int playerId)
	{
		if (!IsMaster() || !m_SlottingManager || !m_RespawnManager)
			return;

		// Respawned, reclaimed on reconnect, or emptied meanwhile
		COA_SlotData slotData = m_SlottingManager.GetSlotData(slotId);
		if (!slotData || !slotData.GetIsDeadSlot() || slotData.GetSlotCurrentPlayerId() != playerId)
			return;

		// Out of respawns: the slot stays dead and shows as KIA
		if (!m_RespawnManager.CanSlotRespawn(slotData))
			return;

		if (GetGame().GetPlayerManager().IsPlayerConnected(playerId))
			return;

		array<string> staleGuids = {};
		foreach (string guid, int reconnectSlotId : m_mReconnectSlotByGuid)
		{
			if (reconnectSlotId == slotId)
				staleGuids.Insert(guid);
		}

		foreach (string guid : staleGuids)
		{
			m_mReconnectSlotByGuid.Remove(guid);
		}

		// Drop the slot's link to the body first so clearing the player leaves the body in the world
		m_SlottingManager.UpdateSlotCharacter(slotId, RplId.Invalid());
		m_SlottingManager.UpdateSlotDeathState(slotId, false);
		m_SlottingManager.UpdateSlotPlayerID(slotId, 0);

		if (m_RplBroadcastManager)
			m_RplBroadcastManager.LogAdminAction(string.Format("%1 opened: its dead player left and did not return", slotData.GetSlotName()), -1, false, COA_EAdminLogLevel.Low);
	}

	//------------------------------------------------------------------------------------------------
	//! Sets player movement to 0 on disconnect
	void StopMovement(IEntity player)
	{
		SCR_CharacterControllerComponent charCont = SCR_CharacterControllerComponent.Cast(player.FindComponent(SCR_CharacterControllerComponent));
		if (!charCont)
			return;

		charCont.SetMovement(0, "0 0 0");
	}
	
//=============================================================================================================================================================================================================================================================================================================================================================
//	 ENTITY MANAGEMENT
//=============================================================================================================================================================================================================================================================================================================================================================
	
	//------------------------------------------------------------------------------------------------
	//! Default player kill behaviour. Called when a player is killed (and HandlePlayerKilled returns true).
	protected override void OnPlayerKilled(int playerId, IEntity playerEntity, IEntity killerEntity, notnull Instigator killer)
	{
		super.OnPlayerKilled(playerId, playerEntity, killerEntity, killer);
		
		// Skip processing on client
		if (RplSession.Mode() == RplMode.Client)
			return;

		// Cache the killer's name at death time while GetInstigatorPlayerID() is reliable server-side.
		// Clients cannot perform this lookup accurately once the killer dies/respawns/disconnects.
		HandleSlotPlayerDeath(playerId, playerEntity, GetDeathKillerName(playerEntity, killer));
	}

	//------------------------------------------------------------------------------------------------
	//! Server: the name shown to spectators as a body's killer. A character that was knocked out by a
	//! player and died without waking up was killed by that player, whoever fired the last shot
	//! (see COA_SpectatorDamageReport.c).
	protected string GetDeathKillerName(IEntity body, notnull Instigator instigator)
	{
		int killerPlayerId = instigator.GetInstigatorPlayerID();

		SCR_DamageManagerComponent damageManager;
		if (body)
			damageManager = SCR_DamageManagerComponent.GetDamageManager(body);

		if (damageManager && damageManager.COA_GetDownedByPlayerId() > 0)
			killerPlayerId = damageManager.COA_GetDownedByPlayerId();

		if (killerPlayerId <= 0)
			return string.Empty;

		return GetGame().GetPlayerManager().GetPlayerName(killerPlayerId);
	}

	//------------------------------------------------------------------------------------------------
	//! Server: a slotted player died; respawn or spectator follows
	//! \param[in] playerId
	//! \param[in] playerEntity the body that died
	//! \param[in] killerName shown to spectators
	protected void HandleSlotPlayerDeath(int playerId, IEntity playerEntity, string killerName)
	{
		// Get player faction
		Faction faction = COA_SlottingManager.GetInstance().GetPlayerSlotFaction(playerId);
		FactionKey factionKey;
		
		if (faction)
			factionKey = faction.GetFactionKey();

		// Handle respawn if enabled, tickets available, and within time window
		if (m_RespawnManager.CanPlayerRespawn(playerEntity, factionKey, playerId))
		{
			// Deduct a respawn (faction ticket or slot/group respawn, depending on m_eRespawnMode)
			m_RespawnManager.DeductPlayerRespawn(factionKey, playerId, 1);

			// Display respawn screen
			GetGame().GetCallqueue().CallLater(
				m_RplBroadcastManager.SendRespawnScreen,
				75,
				false,
				playerId
			);
		}
		
		// Update slot death state so player gets put into spec
		int slotID = m_SlottingManager.GetCharacterSlotID(playerEntity);
		if (slotID != -1)
		{
			m_SlottingManager.UpdateSlotDeathState(slotID, true);
			m_SlottingManager.UpdateSlotKillerName(slotID, killerName);
		}
		
		// Move player to spectator
		QueuePlayerInitialization(playerId);
	}

	//------------------------------------------------------------------------------------------------
	//! A living slot body deleted from outside (a Zeus delete) counts as a death; a player left without a body is re-initialized
	//! \param[in] playerId
	//! \param[in] player the body being deleted
	protected override void OnPlayerDeleted(int playerId, IEntity player)
	{
		super.OnPlayerDeleted(playerId, player);

		if (RplSession.Mode() == RplMode.Client || !m_SlottingManager || m_GamemodeState != COA_EGamemodeState.GAME)
			return;

		if (!GetGame().GetPlayerManager().IsPlayerConnected(playerId))
			return;

		// Still held by its slot's player, so deleted from outside (Zeus)
		COA_SlotData slotData = m_SlottingManager.GetSlotData(m_SlottingManager.GetCharacterSlotID(player));
		if (slotData && slotData.GetSlotCurrentPlayerId() == playerId && !slotData.GetIsDeadSlot() && !IsCharacterDead(player))
		{
			HandleSlotPlayerDeath(playerId, player, "Zeus");
			return;
		}

		GetGame().GetCallqueue().CallLater(InitializeIfBodiless, BODILESS_CHECK_MS, false, playerId);
	}

	//------------------------------------------------------------------------------------------------
	protected static bool IsCharacterDead(IEntity entity)
	{
		ChimeraCharacter character = ChimeraCharacter.Cast(entity);
		if (!character)
			return false;

		CharacterControllerComponent controller = character.GetCharacterController();
		return controller && controller.IsDead();
	}

	//------------------------------------------------------------------------------------------------
	//! Server: spectator or a new body for a player whose body was deleted, e.g. when their slot or squad was removed
	//! \param[in] playerId
	protected void InitializeIfBodiless(int playerId)
	{
		PlayerManager playerManager = GetGame().GetPlayerManager();
		if (!playerManager.IsPlayerConnected(playerId) || playerManager.GetPlayerControlledEntity(playerId))
			return;

		QueuePlayerInitialization(playerId, false);
	}

	//------------------------------------------------------------------------------------------------
	//! Process entity death/destruction for players
	//! Handles respawn and spectator logic
	//! \param[in] entity The destroyed entity
	//! \param[in] killerEntity The entity that caused the destruction
	//! \param[in] instigator The instigator context
	protected override void OnControllableDestroyed(IEntity entity, IEntity killerEntity, notnull Instigator instigator)
	{
		super.OnControllableDestroyed(entity, killerEntity, instigator);

		// Skip processing on client
		if (RplSession.Mode() == RplMode.Client)
			return;
		
		if (COA_GearscriptCharacter.Cast(entity))
			m_GarbageManager.m_aDeadBodies.Insert(entity);

		int victimPlayerId = GetGame().GetPlayerManager().GetPlayerIdFromControlledEntity(entity);

		// A player's own death goes on to OnPlayerKilled, which marks the slot dead and moves the player
		// to respawn or spectator. If that is skipped or breaks off part way, the player is left on their
		// corpse for good (#1754, deaths in aircraft), so check it happened.
		if (m_SlottingManager && victimPlayerId > 0)
		{
			RplComponent bodyRpl = RplComponent.Cast(entity.FindComponent(RplComponent));
			if (bodyRpl)
			{
				string deathKillerName = GetDeathKillerName(entity, instigator);
				GetGame().GetCallqueue().CallLater(EnsureSlotDeathHandled, DEATH_CHECK_MS, false, victimPlayerId, bodyRpl.Id(), deathKillerName);
			}
		}

		// A slotted body killed while its player is disconnected never reaches OnPlayerKilled (no
		// player controls it), so record the death here. Without this the slot stays "alive" and
		// the returning player would be handed a fresh body - a free life in a one-life mission.
		if (m_SlottingManager && victimPlayerId <= 0)
		{
			int slotID = m_SlottingManager.GetCharacterSlotID(entity);
			if (slotID != -1 && !m_SlottingManager.GetSlotData(slotID).GetIsDeadSlot())
			{
				m_SlottingManager.UpdateSlotDeathState(slotID, true);

				m_SlottingManager.UpdateSlotKillerName(slotID, GetDeathKillerName(entity, instigator));

				GetGame().GetCallqueue().CallLater(ReleaseDeadSlot, DEAD_SLOT_RELEASE_MS, false, slotID, m_SlottingManager.GetSlotData(slotID).GetSlotCurrentPlayerId());
			}
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Server: a player's slot character died DEATH_CHECK_MS ago. OnPlayerKilled should have marked the
	//! slot dead by now; if the player is still on that body with the slot alive, it never did.
	//! \param[in] playerId
	//! \param[in] bodyId the character that died
	//! \param[in] killerName shown to spectators
	protected void EnsureSlotDeathHandled(int playerId, RplId bodyId, string killerName)
	{
		if (!m_SlottingManager || m_GamemodeState != COA_EGamemodeState.GAME)
			return;

		PlayerManager playerManager = GetGame().GetPlayerManager();
		if (!playerManager.IsPlayerConnected(playerId))
			return;

		// A deleted body is OnPlayerDeleted's job
		IEntity body = COA_EntityHelper.GetEntityFromRplId(bodyId);
		if (!body || body.IsDeleted())
			return;

		// Moved on already (spectator, respawn)
		if (playerManager.GetPlayerControlledEntity(playerId) != body || m_aPendingPlayerInitializations.Contains(playerId))
			return;

		COA_SlotData slotData = m_SlottingManager.GetSlotData(m_SlottingManager.GetCharacterSlotID(body));
		if (!slotData || slotData.GetSlotCurrentPlayerId() != playerId || slotData.GetIsDeadSlot() || !IsCharacterDead(body))
			return;

		Print(string.Format("[Coalition Lobby] WARNING: death of player %1 (%2, in vehicle %3) was not handled by OnPlayerKilled - handling it now",
			playerId, body, CompartmentAccessComponent.GetVehicleIn(body)), LogLevel.WARNING);

		HandleSlotPlayerDeath(playerId, body, killerName);
	}
	
//=============================================================================================================================================================================================================================================================================================================================================================
//	 STAGGERED PLAYER INITIALIZATION SYSTEM
//=============================================================================================================================================================================================================================================================================================================================================================
	
	//------------------------------------------------------------------------------------------------
	//! Queue a player for staggered initialization
	//! Prevents server overload by batching player spawns
	//! \param[in] playerId ID of the player to initialize
	//! \param[in] isMassJoinBatch Set false for a single, standalone init request (e.g. a mid-session
	//! slotting-menu confirm) so it isn't held up by the staggered batching this queue exists to smooth
	//! out during connect/round-start bursts - it runs immediately instead, falling back to the queue
	//! only if that immediate attempt fails.
	void QueuePlayerInitialization(int playerId, bool isMassJoinBatch = true)
	{
		if (playerId <= 0)
			return;

		// Don't queue if already pending
		if (m_aPendingPlayerInitializations.Contains(playerId))
			return;

		if (!isMassJoinBatch)
		{
			if (!m_GamemodeManager)
				m_GamemodeManager = COA_GamemodeManager.GetInstance();

			if (m_GamemodeManager && m_GamemodeManager.InitilizePlayer(playerId))
				return;
		}

		m_aPendingPlayerInitializations.Insert(playerId);
		m_mPlayerInitializationRetries.Set(playerId, 0);
		
		// Start processing if not already running
		if (!m_bProcessingInitializations)
		{
			m_bProcessingInitializations = true;
			m_fBatchTimer = 0.0;
			SetEventMask(EntityEvent.FRAME);
		}
	}
	
	//------------------------------------------------------------------------------------------------
	//! Process a batch of pending player initializations
	//! Called by EOnFrame when timer interval is reached
	//! Spawns players in small groups to distribute server load
	protected void ProcessPlayerBatch()
	{
		if (m_aPendingPlayerInitializations.IsEmpty())
		{
			m_bProcessingInitializations = false;
			ClearEventMask(EntityEvent.FRAME);
			return;
		}
		
		// Process a batch of players
		int playersToProcess = Math.Min(PLAYERS_PER_BATCH, m_aPendingPlayerInitializations.Count());
		
		Print(string.Format("[Coalition Lobby] Processing batch: %1 players (%2 remaining)", 
			playersToProcess, m_aPendingPlayerInitializations.Count()), LogLevel.VERBOSE);

		if (!m_GamemodeManager)
			m_GamemodeManager = COA_GamemodeManager.GetInstance();
		if (!m_GamemodeManager)
			return;

		PlayerManager playerManager = GetGame().GetPlayerManager();

		for (int i = playersToProcess - 1; i >= 0; i--)
		{
			int playerId = m_aPendingPlayerInitializations[i];

			if (!playerManager || !playerManager.IsPlayerConnected(playerId))
			{
				m_mPlayerInitializationRetries.Remove(playerId);
				m_aPendingPlayerInitializations.Remove(i);
				continue;
			}

			bool initialized = m_GamemodeManager.InitilizePlayer(playerId);
			if (initialized)
			{
				m_mPlayerInitializationRetries.Remove(playerId);
				m_aPendingPlayerInitializations.Remove(i);
				continue;
			}

			int retryCount = 0;
			m_mPlayerInitializationRetries.Find(playerId, retryCount);
			retryCount++;
			m_mPlayerInitializationRetries.Set(playerId, retryCount);

			if (retryCount >= MAX_PLAYER_INIT_RETRIES)
			{
				Print(string.Format("[Coalition Lobby] WARNING: Dropping player %1 from initialization queue after %2 failed attempts", playerId, retryCount), LogLevel.WARNING);
				m_mPlayerInitializationRetries.Remove(playerId);
				m_aPendingPlayerInitializations.Remove(i);
			}
		}
	}
	
	//------------------------------------------------------------------------------------------------
	//! Clear all pending player initializations
	//! Used when resetting game state
	void ClearPlayerInitializationQueue()
	{
		m_aPendingPlayerInitializations.Clear();
		m_mPlayerInitializationRetries.Clear();
		m_bProcessingInitializations = false;
		ClearEventMask(EntityEvent.FRAME);
	}
	
	//------------------------------------------------------------------------------------------------
	//! Check if a player is waiting in the initialization queue
	//! \param[in] playerId Player to check
	//! \return True if player is queued for initialization
	bool IsPlayerQueuedForInitialization(int playerId)
	{
		return m_aPendingPlayerInitializations.Contains(playerId);
	}
	
//=============================================================================================================================================================================================================================================================================================================================================================
//	 GETTERS/UPDATERS
//=============================================================================================================================================================================================================================================================================================================================================================
	
	//------------------------------------------------------------------------------------------------
	// Disable the vanilla 30-second auto-restart countdown on game mode end.
	// Returning -1 makes SCR_BaseGameMode.OnGameModeEnd skip RestartSession entirely
	// (it falls through to TryShutdownServer which is a no-op without -autoshutdown).
	override float GetAutoReloadDelay()
	{
		return -1;
	}

	//------------------------------------------------------------------------------------------------
	vector GetGenericSpawn()
	{
		return m_vGenericSpawn;
	}

	//------------------------------------------------------------------------------------------------
	ScriptInvoker GetOnStateChanged()
	{
		return m_OnStateChanged;
	}
	
	//------------------------------------------------------------------------------------------------
	void UpdateGenericSpawn()
	{
		m_vGenericSpawn = COA_MissionHelper.GetAOCenter();
		Replication.BumpMe();
	}
	
	//------------------------------------------------------------------------------------------------
	void UpdateGearscriptResource(string factionKey, string resource)
	{
		switch (factionKey)
		{
			case "BLUFOR" : m_rBLUFORCurrentGearScript = resource; break;
			case "OPFOR" : m_rOPFORCurrentGearScript = resource; break;
			case "INDFOR" : m_rINDFORCurrentGearScript = resource; break;
			case "CIV" : m_rCIVILIANCurrentGearScript = resource; break;
		}
		Replication.BumpMe();
	}
	
	//------------------------------------------------------------------------------------------------
	//! Get gearscript resource for a faction
	//! \param[in] factionKey Faction identifier (BLUFOR, OPFOR, etc.)
	//! \return ResourceName for the gearscript or empty string if not found
	ResourceName GetGearScriptResource(FactionKey factionKey)
	{
		COA_GearScriptContainer container = GetGearScriptSettings(factionKey);
		if (!container)
		{
			PrintFormat("NO GEARSCRIPT ASSIGNED TO: %1", factionKey, LogLevel.WARNING);
			return "";
		}
		
		switch (factionKey)
		{
			case "BLUFOR": return m_rBLUFORCurrentGearScript;
			case "OPFOR": return m_rOPFORCurrentGearScript;
			case "INDFOR": return m_rINDFORCurrentGearScript;
			case "CIV": return m_rCIVILIANCurrentGearScript;
		}

		return m_rCIVILIANCurrentGearScript;
	}

	//------------------------------------------------------------------------------------------------
	//! Get gearscript container for a faction
	//! \param[in] factionKey Faction identifier (BLUFOR, OPFOR, etc.)
	//! \return The gearscript container or null if not found
	COA_GearScriptContainer GetGearScriptSettings(FactionKey factionKey)
	{
		switch (factionKey)
		{
			case "BLUFOR": return m_BLUFORGearScriptSettings;
			case "OPFOR": return m_OPFORGearScriptSettings;
			case "INDFOR": return m_INDFORGearScriptSettings;
			case "CIV": return m_CIVILIANGearScriptSettings;
		}
		
		return m_CIVILIANGearScriptSettings;
	}
	
	//------------------------------------------------------------------------------------------------
	//! Whether initial/automatic spawns for this faction should be picked at random from among
	//! the spawn points flagged as a default spawn, rather than always using the same one.
	//! \param[in] factionKey Faction identifier (BLUFOR, OPFOR, INDFOR, CIV)
	bool GetRandomizeInitialSpawn(FactionKey factionKey)
	{
		switch (factionKey)
		{
			case "BLUFOR": return m_bBLUFORRandomizeSpawnpoints;
			case "OPFOR": return m_bOPFORRandomizeSpawnpoints;
			case "INDFOR": return m_bINDFORRandomizeSpawnpoints;
			case "CIV": return m_bCIVILIANRandomizeSpawnpoints;
		}

		return false;
	}

	//------------------------------------------------------------------------------------------------
	//! Get Side BFT boolean value
	bool IsSideBFTEnabled(string factionKey)
	{
		switch(factionKey)
		{
			case "BLUFOR": 	return m_BLUFORGearScriptSettings.m_bEnableBFT;
			case "OPFOR": 	return m_OPFORGearScriptSettings.m_bEnableBFT;
			case "INDFOR": 	return m_INDFORGearScriptSettings.m_bEnableBFT;
			case "CIV":		return m_CIVILIANGearScriptSettings.m_bEnableBFT;
		}
		
   		return true;
	}
	
	//------------------------------------------------------------------------------------------------
	//! Get a sides slots container array
	//! \param[in] factionKey Faction identifier (BLUFOR, OPFOR, etc.)
	//! \return The slot container array or null if not found
	array <ref COA_SlottingGroup> GetSlots(FactionKey factionKey)
	{
		switch (factionKey)
		{
			case "BLUFOR": return m_BLUFORSlots;
			case "OPFOR": return m_OPFORSlots;
			case "INDFOR": return m_INDFORSlots;
			case "CIV": return m_CIVSlots;
		}
		
		return new array <ref COA_SlottingGroup>;
	}
	
//=============================================================================================================================================================================================================================================================================================================================================================
//	 MISSION SETTINGS (ADMIN MENU)
//=============================================================================================================================================================================================================================================================================================================================================================

	//------------------------------------------------------------------------------------------------
	//! Everything an admin can change while the mission runs
	COA_MissionSettings GetMissionSettings()
	{
		if (!m_MissionSettings)
		{
			m_MissionSettings = new COA_MissionSettings();
			m_MissionSettings.Build(this);
		}

		return m_MissionSettings;
	}

	//------------------------------------------------------------------------------------------------
	//! Goes up with every changed setting, 0 while nothing was changed
	int GetMissionSettingsRevision()
	{
		if (!m_MissionSettings)
			return 0;

		return m_MissionSettings.GetRevision();
	}

	//------------------------------------------------------------------------------------------------
	//! Server: change a mission setting for everyone
	//! \param[out] error why it was refused, in words for the admin
	bool ChangeMissionSetting(notnull COA_MissionSetting setting, float value, out string error)
	{
		if (!GetMissionSettings().Change(setting, value, error))
			return false;

		GetMissionSettings().GetChanges(m_aMissionSettingChanges);
		Replication.BumpMe();
		return true;
	}

	//------------------------------------------------------------------------------------------------
	protected void OnMissionSettingChangesReplicated()
	{
		GetMissionSettings().ApplyChanges(m_aMissionSettingChanges);
	}

	//------------------------------------------------------------------------------------------------
	//! The game mode's own settings. Left out: respawns, tickets, gearscripts and the mission and safestart
	//! timers, which have their own controls in the Game Mode tab, and values that no longer do anything once
	//! the mission has started.
	void COA_GetMissionSettings(notnull COA_MissionSettings settings)
	{
		settings.SetGroup("Mission");
		settings.AddInt("m_iTimeLimitMinutes", "Time limit (minutes)", m_iTimeLimitMinutes, COA_EMissionSettingLock.ROUND_LIVE, "How long the mission runs once safestart ends. 0 = no limit. Once the round is live, change the remaining time in the Game Mode tab.").SetLimits(0, 1440);
		settings.AddBool("m_bLockUnusedSlots", "Lock unused slots", m_bLockUnusedSlots, COA_EMissionSettingLock.ROUND_LIVE, "Locks every open slot when safestart ends, so nobody can join in progress.");
		settings.AddFloat("m_fMissionTimeScale", "Day and night speed", m_fMissionTimeScale, COA_EMissionSettingLock.NEVER, "How fast the time of day passes. 1 = normal, 2 = twice as fast.").SetLimits(0.1, 12);

		settings.SetGroup("Respawn");
		settings.AddInt("m_iRespawnCutoffMinutes", "Respawn cutoff (minutes)", m_iRespawnCutoffMinutes, COA_EMissionSettingLock.NEVER, "Respawns stop this many minutes before the mission ends. 0 = never.").SetLimits(0, 1440);
		settings.AddBool("m_bRallyPointsEnabled", "Rally points", m_bRallyPointsEnabled, COA_EMissionSettingLock.NEVER, "Squad leaders can place rally points. A side also needs a rally point prefab in the mission, otherwise nothing is placed.");
		settings.AddInt("m_iDisconnectedBodyTimeoutMinutes", "Keep disconnected bodies (minutes)", m_iDisconnectedBodyTimeoutMinutes, COA_EMissionSettingLock.NEVER, "How long the body of a player who left is kept for them to come back to. After that it is removed and the slot counts as dead. 0 = keep it. Applies to players who leave after the change.").SetLimits(0, 1440);

		settings.SetGroup("Players");
		settings.AddBool("m_bDisableChat", "Block player chat", m_bDisableChat, COA_EMissionSettingLock.NEVER, "Only tickets and messages from admins and moderators are shown.");
		settings.AddBool("m_bEnableClothesSwapping", "Clothes swapping", m_bEnableClothesSwapping, COA_EMissionSettingLock.NEVER, "Players can take off and swap the uniform their gearscript gave them.");
		settings.AddBool("m_bMissionAllowsEspionage", "Captured enemy radios work", m_bMissionAllowsEspionage, COA_EMissionSettingLock.NEVER, "Players can listen in on the enemy's net with a captured radio. They can't talk on it. Applies to radios picked up after the change.");
		settings.AddBool("m_bDisableAICrouching", "Stop AI from going prone", m_bDisableAICrouching, COA_EMissionSettingLock.NEVER, "AI told to lie down crouches instead.");

		settings.SetGroup("Spectators");
		settings.AddBool("m_bSeperateSpectatorsByFaction", "Separate spectator voice by side", m_bSeperateSpectatorsByFaction, COA_EMissionSettingLock.NEVER, "Spectators only hear spectators of their own side. Works while respawns are on.");
		settings.AddBool("m_bHideOtherSpectatorFactions", "Hide other sides from spectators", m_bHideOtherSpectatorFactions, COA_EMissionSettingLock.NEVER, "Spectators can only see and follow players of their own side.");

		settings.SetGroup("Tactical Camera");
		settings.AddBool("m_bTacticalCameraEnabled", "Tactical camera", m_bTacticalCameraEnabled, COA_EMissionSettingLock.NEVER, "Platoon leaders and commanders get an overhead camera that shows friendly units and lets them give squads orders.");
		settings.AddFloat("m_fTacticalCameraRange", "Range (metres)", m_fTacticalCameraRange);
		settings.AddFloat("m_fTacticalCameraMaxHeight", "Height (metres)", m_fTacticalCameraMaxHeight);

		array<string> sides = {"BLUFOR", "OPFOR", "INDFOR", "CIV"};
		foreach (string side : sides)
		{
			// Only the sides the mission uses
			array<ref COA_SlottingGroup> slots = GetSlots(side);
			if (!slots || slots.IsEmpty())
				continue;

			settings.SetGroup(side);
			GetSideMissionSettings(settings, side, GetGearScriptSettings(side));
		}
	}

	//------------------------------------------------------------------------------------------------
	//! One side's settings. Their names start with the side, "BLUFOR.m_bEnableBFT".
	//! \param[in] gear null when the mission has no gearscript for the side
	protected void GetSideMissionSettings(notnull COA_MissionSettings settings, FactionKey side, COA_GearScriptContainer gear)
	{
		settings.AddBool(side + ".RandomizeSpawnpoints", "Random spawn points", GetRandomizeInitialSpawn(side), COA_EMissionSettingLock.NEVER, "Players spawn at a random one of the side's default spawn points.");

		if (!gear)
			return;

		string gearNote = "Applies to gear handed out after the change: at the next respawn or gear reset.";
		settings.AddBool(side + ".m_bEnableBFT", "Friendly markers on the map (BFT)", gear.m_bEnableBFT, COA_EMissionSettingLock.NEVER, "Shows the side's own groups on its players' maps.");
		settings.AddBool(side + ".m_bEnableLeadershipRadios", "Radios for leaders", gear.m_bEnableLeadershipRadios, COA_EMissionSettingLock.NEVER, gearNote);
		settings.AddBool(side + ".m_bEnableGIRadios", "Radios for everyone", gear.m_bEnableGIRadios, COA_EMissionSettingLock.NEVER, gearNote);
		settings.AddBool(side + ".m_bEnableRTORadios", "Radios for radio operators", gear.m_bEnableRTORadios, COA_EMissionSettingLock.NEVER, gearNote);
	}

	//------------------------------------------------------------------------------------------------
	//! Runs on every machine, the server has already checked the value
	//! \return false when there is no such setting
	bool COA_SetMissionSetting(string name, float value)
	{
		bool enabled = value != 0;

		int separator = name.IndexOf(".");
		if (separator > 0)
		{
			string side = name.Substring(0, separator);
			string sideSetting = name.Substring(separator + 1, name.Length() - separator - 1);
			return SetSideMissionSetting(side, sideSetting, enabled, GetGearScriptSettings(side));
		}

		switch (name)
		{
			case "m_iTimeLimitMinutes": m_iTimeLimitMinutes = value; return true;
			case "m_bLockUnusedSlots": m_bLockUnusedSlots = enabled; return true;
			case "m_iRespawnCutoffMinutes": m_iRespawnCutoffMinutes = value; return true;
			case "m_bRallyPointsEnabled": m_bRallyPointsEnabled = enabled; return true;
			case "m_iDisconnectedBodyTimeoutMinutes": m_iDisconnectedBodyTimeoutMinutes = value; return true;
			case "m_bDisableChat": m_bDisableChat = enabled; return true;
			case "m_bEnableClothesSwapping": m_bEnableClothesSwapping = enabled; return true;
			case "m_bMissionAllowsEspionage": m_bMissionAllowsEspionage = enabled; return true;
			case "m_bDisableAICrouching": m_bDisableAICrouching = enabled; return true;
			case "m_bSeperateSpectatorsByFaction": m_bSeperateSpectatorsByFaction = enabled; return true;
			case "m_bHideOtherSpectatorFactions": m_bHideOtherSpectatorFactions = enabled; return true;
			case "m_bTacticalCameraEnabled": m_bTacticalCameraEnabled = enabled; return true;
			case "m_fTacticalCameraRange": m_fTacticalCameraRange = value; return true;
			case "m_fTacticalCameraMaxHeight": m_fTacticalCameraMaxHeight = value; return true;

			case "m_fMissionTimeScale":
			{
				m_fMissionTimeScale = value;

				// Before the game starts, the state change applies it
				if (Replication.IsServer() && m_GamemodeState == COA_EGamemodeState.GAME)
					ApplyMissionTimeScale();

				return true;
			}
		}

		return false;
	}

	//------------------------------------------------------------------------------------------------
	//! \param[in] name without the side
	//! \return false when there is no such setting
	protected bool SetSideMissionSetting(FactionKey side, string name, bool enabled, COA_GearScriptContainer gear)
	{
		if (name == "RandomizeSpawnpoints")
		{
			switch (side)
			{
				case "BLUFOR": m_bBLUFORRandomizeSpawnpoints = enabled; return true;
				case "OPFOR": m_bOPFORRandomizeSpawnpoints = enabled; return true;
				case "INDFOR": m_bINDFORRandomizeSpawnpoints = enabled; return true;
				case "CIV": m_bCIVILIANRandomizeSpawnpoints = enabled; return true;
			}

			return false;
		}

		if (!gear)
			return false;

		switch (name)
		{
			case "m_bEnableBFT": gear.m_bEnableBFT = enabled; return true;
			case "m_bEnableLeadershipRadios": gear.m_bEnableLeadershipRadios = enabled; return true;
			case "m_bEnableGIRadios": gear.m_bEnableGIRadios = enabled; return true;
			case "m_bEnableRTORadios": gear.m_bEnableRTORadios = enabled; return true;
		}

		return false;
	}

//=============================================================================================================================================================================================================================================================================================================================================================
//	 ACTIVE CHARACTER ACCESSORS/SETTERS
//=============================================================================================================================================================================================================================================================================================================================================================
	
	//------------------------------------------------------------------------------------
	//! The list keeps plain (non-owning) references, so a character that was deleted without
	//! RemoveActiveCharacter being called is left behind as null. Drop those before handing the
	//! list out so callers can iterate it without null checks.
	array<COA_PlayerCharacter> GetActiveCharacters()
	{
		for (int i = m_aActiveCharacters.Count() - 1; i >= 0; i--)
		{
			if (!m_aActiveCharacters[i] || m_aActiveCharacters[i].IsDeleted())
				m_aActiveCharacters.Remove(i);
		}

		return m_aActiveCharacters;
	}
	
	//------------------------------------------------------------------------------------
	void AddActiveCharacter(COA_PlayerCharacter character)
	{
		if (!m_aActiveCharacters.Contains(character))
			m_aActiveCharacters.Insert(character);
	}
	
	//------------------------------------------------------------------------------------	
	void RemoveActiveCharacter(COA_PlayerCharacter character)
	{
		if (m_aActiveCharacters.Contains(character))
			m_aActiveCharacters.RemoveItem(character);
	}
	
//=============================================================================================================================================================================================================================================================================================================================================================
//	 STATIC ACCESSORS
//=============================================================================================================================================================================================================================================================================================================================================================
	
	//------------------------------------------------------------------------------------------------
	protected static COA_Gamemode m_sInstance;
	void COA_Gamemode(IEntitySource src, IEntity parent)
	{
		m_sInstance = this;
	}

	//------------------------------------------------------------------------------------------------
	void ~COA_Gamemode()
	{
		if (m_sInstance == this)
			m_sInstance = null;
	}

	//------------------------------------------------------------------------------------------------
	static COA_Gamemode GetInstance()
	{
		return m_sInstance;
	}
}
