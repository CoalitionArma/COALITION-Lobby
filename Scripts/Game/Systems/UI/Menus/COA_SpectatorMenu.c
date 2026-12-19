class COA_SpectatorMenu: ChimeraMenuBase
{
	// Hover/press feedback and entrance animation - see COA_UIPolish
	protected ref COA_MenuPolish m_UIPolish;

	//=================================================================================================
	// PROPERTIES
	//=================================================================================================
	
	// UI Widgets
	Widget m_wRoot;                                // Root widget of the menu
	protected FrameWidget m_wMapFrame;                       // Frame widget for the map
	protected Widget m_wPlayerSlotWidget;                    // Widget for player slots
	protected Widget m_wBluforButton;                        // Button for Blufor faction
	protected Widget m_wOpforButton;                         // Button for Opfor faction
	protected Widget m_wIndforButton;                        // Button for Indfor faction
	protected Widget m_wCivButton;                           // Button for Civilian faction
	protected Widget m_wSlotSelector;                        // Widget for selecting slots
	protected FrameWidget m_wFrameSlots;                     // Frame for displaying slots
	protected FrameWidget m_wFrameChannels;                  // Frame for displaying VON channels
	protected FrameWidget m_wFrameGameInfo;                  // Frame for displaying Game Info

	// Pop-out panels (COA_HoverDrawer): PositionX with only the tab on screen, and fully out
	protected static const float SLOTS_DRAWER_CLOSED_X = -200;
	protected static const float SLOTS_DRAWER_OPEN_X = 0;
	protected static const float CHANNELS_DRAWER_CLOSED_X = -20;
	protected static const float CHANNELS_DRAWER_OPEN_X = -220;
	protected static const float GAMEINFO_DRAWER_CLOSED_X = -150;
	protected static const float GAMEINFO_DRAWER_OPEN_X = 0;
	protected static const float DRAWER_TAB_FADE_SPEED = 6; // tab hint fades in about 1/6 s
	protected ref COA_HoverDrawer m_SlotsDrawer;
	protected ref COA_HoverDrawer m_ChannelsDrawer;
	protected ref COA_HoverDrawer m_GameInfoDrawer;

	// Controls hint bar: tucked below the screen with only its "CONTROLS" tab showing, slides up on hover
	protected static const float HINT_DRAWER_CLOSED_Y = -22;	// only the 22 px tab on screen
	protected static const float HINT_DRAWER_OPEN_Y = -64;	// tab + bar + 12 px margin
	protected ref COA_HoverDrawer m_HintDrawer;
	protected FrameWidget m_wSlotWarning;                  	 // Frame for displaying the button to open slotting
	protected COA_ListboxComponent m_wPlayerSlots;           // Listbox component for player slots
	protected COA_ListboxComponent m_wVONChannels;           // Listbox component for VON channels
	protected SCR_ButtonComponent m_wBulletPathButton;       // Button component for Toggling bullet paths
	protected SCR_ButtonComponent m_wDismissSlottingButton;       // Button component for Dismissing Slotting Warning
	
	// Game-related components
	protected COA_Gamemode m_Gamemode;                       // Reference to the gamemode instance
	protected COA_MenuManager m_MenuManager;                 // Reference to the menu manager
	protected SCR_ChatPanel m_ChatPanel;                     // Reference to the chat panel
	protected SCR_MapEntity m_MapEntity;                     // Reference to the map entity
	protected Faction m_fSelectedFaction;                    // Currently selected faction
	protected IEntity m_eSpecEntity;                         // Entity being spectated
	
	// Spectator tracking
	protected ref array<RplId> m_aEntityIcons = {};          // Array of entity IDs with icons
	protected ref array<Widget> m_aSpectatorWidgets = {};    // Array of spectator UI widgets
	protected ref array<ref COA_SpectatorLabelIconCharacter> m_aSpectatorIcons = {}; // Array of spectator icons
	
	// Group icon tracking
	protected ref array<int> m_aGroupIconIds = {};           // Array of group IDs with icons
	protected ref array<Widget> m_aGroupIconWidgets = {};    // Array of group icon UI widgets
	protected ref array<ref COA_SpectatorLabelIconGroup> m_aGroupIcons = {}; // Array of group icon handlers
	protected ref COA_SpecHoverCard m_HoverCard;          // card for the hovered player / squad / vehicle marker
	protected ref COA_SpecWorldMarkers m_WorldMarkers;    // in-world vehicle and kill markers

	// Faction flag caching for UpdateFactionUI()
	protected ref map<string, ResourceName> m_mFactionIconCache = new map<string, ResourceName>();
	protected ref map<string, ResourceName> m_mLoadedFactionFlag = new map<string, ResourceName>();

	// Row tracking for incremental UpdateSlots() (group-scoped patch instead of full Clear+rebuild)
	protected ref map<SCR_AIGroup, int> m_mGroupHeaderIndex = new map<SCR_AIGroup, int>();
	protected ref map<SCR_AIGroup, ref array<int>> m_mGroupSlotIndices = new map<SCR_AIGroup, ref array<int>>();

	// Row tracking for incremental UpdateChannel() (single-row patch instead of full Clear+rebuild)
	protected ref map<int, int> m_mChannelHeaderIndex = new map<int, int>();
	protected ref map<int, ref map<int, int>> m_mChannelPlayerRowIndex = new map<int, ref map<int, int>>();
	protected bool m_bSlotsDirty;	//!< Slot list rebuilds on the next frame
	
	// Faction counters
	protected int m_iBluforSlots = 0;                        // Total Blufor slots
	protected int m_iOpforSlots = 0;                         // Total Opfor slots
	protected int m_iIndforSlots = 0;                        // Total Indfor slots
	protected int m_iCivSlots = 0;                           // Total Civilian slots
	protected int m_iAliveBluforSlots = 0;                   // Alive Blufor slots
	protected int m_iAliveOpforSlots = 0;                    // Alive Opfor slots
	protected int m_iAliveIndforSlots = 0;                   // Alive Indfor slots
	protected int m_iAliveCivSlots = 0;                      // Alive Civilian slots
	
	// State tracking
	protected bool m_bIsMapOpened = false;                   // Flag indicating if map is open
	protected int m_iLocalChannelUpdates = 0;                // Counter for local channel updates
	protected bool m_bHideUi = false;                        // Flag indicating if UI is hidden
	ref array<Widget> m_aRequest = {};            			  // Array of request widgets
	protected bool m_bFrameEventRegistered = false;          // Flag to track if frame event is registered
	protected bool m_bTPPMode = false;                       // True = third-person camera, false = first-person (helmet cam)
	protected int m_iCamCycle = 2;                           // 0 = helmet FPP, 1 = eye-cam, 2 = TPP orbit - see ToggleCameraMode
	
	// Last kill world position, updated by OnKillfeedNotification, used by Action_TeleportToKill
	protected vector m_vLastKillPosition = vector.Zero;

	bool m_bNVGActivated = false;             				  // NVG activation state for spectator
	
	// Main timer elements
	protected TextWidget m_wTimer;
	protected ImageWidget m_wBackground;

	// Game state references
	protected COA_SafestartManager m_SafestartManager;
	protected string m_sStoredServerWorldTime;
	protected string m_sServerWorldTime;
	protected SCR_PopUpNotification m_PopUpNotification = null;
	
	// Ticket elements
	protected COA_RespawnManager m_RespawnManager;
	protected Widget m_wBLUFORTickets;
	protected TextWidget m_wBLUFORTicketsText;
	protected bool m_bBLUFORTicketsActive;
	protected Widget m_wOPFORTickets;
	protected TextWidget m_wOPFORTicketsText;
	protected bool m_bOPFORTicketsActive;
	protected Widget m_wINDFORTickets;
	protected TextWidget m_wINDFORTicketsText;
	protected bool m_bINDFORTicketsActive;
	protected Widget m_wCIVTickets;
	protected TextWidget m_wCIVTicketsText;
	protected bool m_bCIVTicketsActive;
	
	protected bool m_bWarningDismissed = false;
	
	protected COA_EntityInfoDisplay m_EntityInfoDisplay;

	// Camera mode button row (helmet / eye / orbit) - see InitCameraModeButtons
	protected Widget m_wCameraModeButtons;
	protected Widget m_wHelmetCamBG;
	protected Widget m_wEyeCamBG;
	protected Widget m_wOrbitCamBG;

	// "Listen to their radio" checkbox on the follow card - see UpdateRadioListening
	protected Widget m_wRadioListenRow;
	protected Widget m_wRadioListenCheck;
	protected SCR_ButtonTextComponent m_RadioListenButton;
	protected bool m_bListenToRadio;
	protected int m_iRadioListenFollowed;		// player followed when the box was last checked

	// Kill feed (top right): last kills, newest at the bottom; clicking a row jumps the camera there
	protected static const ResourceName KILL_FEED_ROW_LAYOUT = "{6A71140000000001}UI/layouts/Menus/Spectator/Elements/COA_SpecKillFeedRow.layout";
	protected static const int KILL_FEED_MAX = 5;
	protected static const float KILL_FEED_LIFETIME = 120;	// seconds a row stays
	protected VerticalLayoutWidget m_wKillFeedList;
	protected ref array<ref COA_SpecKillFeedEntry> m_aKillFeed = {};
	protected float m_fKillFeedRefresh;

	// Damage report overlay
	protected Widget m_wDamageReportPanel;
	protected ImageWidget m_wDamageReportBodyOutline;
	protected TextWidget m_wDamageReportSubject;
	protected TextWidget m_wDamageReportSummary;
	protected TextWidget m_wDamageReportFatalRegion;
	protected RichTextWidget m_wDamageReportLog;
	protected ImageWidget m_wDamageRegionHead;
	protected ImageWidget m_wDamageRegionTorso;
	protected ImageWidget m_wDamageRegionLeftArm;
	protected ImageWidget m_wDamageRegionRightArm;
	protected ImageWidget m_wDamageRegionLeftLeg;
	protected ImageWidget m_wDamageRegionRightLeg;
	protected ref array<ref COA_SpectatorDamageReportEntry> m_aDamageReportEntries = {};
	protected IEntity m_eDamageReportEntity;	// who the report was last built for
	protected int m_iDamageReportLifeStart;		// index in m_aDamageReportEntries where the subject's current life begins

	// Respawn / wave ETA panel (top centre) for players who died in a slot - see UpdateRespawnStatus
	protected static const int RESPAWN_STATUS_HIDDEN = 0;
	protected static const int RESPAWN_STATUS_WAITING = 1;	// timer running
	protected static const int RESPAWN_STATUS_READY = 2;	// timer done, waiting on a spawn point
	protected static const int RESPAWN_STATUS_NONE = 3;		// respawns off / used up
	protected Widget m_wRespawnStatus;
	protected TextWidget m_wRespawnStatusTitle;
	protected RichTextWidget m_wRespawnStatusDetail;
	protected ImageWidget m_wRespawnStatusPill;
	protected string m_sRespawnStatusTitle;
	protected string m_sRespawnStatusDetail;
	protected int m_iRespawnStatusState = -1;

	// Follow my squad by default - see TryAutoFollowSquad / UpdateSquadFollow
	protected static const float SQUAD_FOLLOW_SWITCH_DELAY = 4;	// seconds to stay on a followed teammate's death before moving on
	protected static const int AUTO_FOLLOW_MAX_TRIES = 3;			// teammates may still be streaming in right after death
	protected static RplId s_AutoFollowSpectatorId;					// spectator entity the auto-follow last ran for (one per death)
	protected static bool s_bAutoFollowRan;
	protected IEntity m_SquadFollowTarget;		// teammate picked by the squad follow; following stops counting once the player picks someone else
	protected float m_fSquadFollowDeadTime;
	protected int m_iAutoFollowTries;

	//=================================================================================================
	// MENU LIFECYCLE METHODS
	//=================================================================================================
	
	/**
	 * Called when the menu is opened
	 * Sets up UI elements, registers action listeners, and initializes slots
	 */
	override void OnMenuOpen()
	{
		super.OnMenuOpen();

		COA_NewPlayerHints.Show(COA_NewPlayerHints.SPECTATOR, 6000);

		// Reset the death low-pass audio filter (CharacterLifeState FMOD variable).
		// SCR_NoiseFilterEffect sets this to DEAD on death and relies on SCR_DeployMenuBase.SGetOnMenuOpen()
		// to reset it, which never fires when using a custom spectator menu.
		AudioSystem.SetVariableByName("CharacterLifeState", ECharacterLifeState.ALIVE, "{A60F08955792B575}Sounds/_SharedData/Variables/GlobalVariables.conf");

		// Initialize HUD visibility
		SCR_HUDManagerComponent hudManager = GetGame().GetHUDManager();
		if (hudManager) 
		{
			hudManager.SetVisible(true);
			hudManager.SetVisibleLayers(EHudLayers.ALWAYS_TOP);
		}
		
		// Initialize widget references
		m_wRoot = GetRootWidget();
		Widget wChatPanel = m_wRoot.FindAnyWidget("ChatPanel");
		if (wChatPanel)
			m_ChatPanel = SCR_ChatPanel.Cast(wChatPanel.FindHandler(SCR_ChatPanel));
		
		// Get game components
		m_Gamemode = COA_Gamemode.GetInstance();
		m_MenuManager = COA_MenuManager.GetInstance();
		
		// Initialize UI components
		m_wMapFrame = FrameWidget.Cast(m_wRoot.FindAnyWidget("MapFrame"));
		m_wSlotWarning = FrameWidget.Cast(m_wRoot.FindAnyWidget("SlotWarning"));
		m_wPlayerSlotWidget = m_wRoot.FindAnyWidget("PlayerSlots");
		m_wPlayerSlots = COA_ListboxComponent.Cast(m_wPlayerSlotWidget.FindHandler(COA_ListboxComponent));
		m_wVONChannels = COA_ListboxComponent.Cast(m_wRoot.FindAnyWidget("VONChannels").FindHandler(COA_ListboxComponent));
		
		m_RespawnManager = COA_RespawnManager.GetInstance();
		m_wBLUFORTicketsText = TextWidget.Cast(m_wRoot.FindAnyWidget("BLUFORTicketsText"));
		m_wOPFORTicketsText = TextWidget.Cast(m_wRoot.FindAnyWidget("OPFORTicketsText"));
		m_wINDFORTicketsText = TextWidget.Cast(m_wRoot.FindAnyWidget("INDFORTicketsText"));
		m_wCIVTicketsText = TextWidget.Cast(m_wRoot.FindAnyWidget("CIVTicketsText"));
		m_wBLUFORTickets = m_wRoot.FindAnyWidget("BLUFORTickets");
		m_wOPFORTickets = m_wRoot.FindAnyWidget("OPFORTickets");
		m_wINDFORTickets = m_wRoot.FindAnyWidget("INDFORTickets");
		m_wCIVTickets = m_wRoot.FindAnyWidget("CIVTickets");
		
		m_wDismissSlottingButton = SCR_ButtonComponent.Cast(m_wRoot.FindAnyWidget("DismissWarning").FindHandler(SCR_ButtonComponent));
		m_wDismissSlottingButton.m_OnClicked.Insert(DismissSlottingWarning);
		
		// Register input action listeners
		RegisterActionListeners();
		
		// Initialize slots
		InitSlots();
		
		// Select default faction based on availability
		SelectDefaultFaction();
		
		// Initialize faction buttons
		InitFactionButtons();
		
		// Get follow-mode HUD overlay
		Widget entityInfoDisplay = m_wRoot.FindAnyWidget("EntityInfoDisplay");
		m_EntityInfoDisplay = COA_EntityInfoDisplay.Cast(entityInfoDisplay.FindHandler(COA_EntityInfoDisplay));
		InitCameraModeButtons();
		InitRadioListen();
		SetupKeyHints();
		m_wKillFeedList = VerticalLayoutWidget.Cast(m_wRoot.FindAnyWidget("KillFeedList"));
		InitDamageReportWidgets();
		InitRespawnStatus();

		// Follow my squad by default, once the death has settled (camera set up, teammates streamed in)
		m_iAutoFollowTries = 0;
		GetGame().GetCallqueue().CallLater(TryAutoFollowSquad, 1000);

		// Initialize VON (Voice Over Network)
		if (!CVON_VONGameModeComponent.GetInstance())
		{
			InitVON();
			// Surgical per-player channel-move updates patch only the affected rows instead of a
			// full VON channel list rebuild; the existing m_iChannelChanges poll in OnMenuUpdate
			// remains as a fallback for structural channel create/remove.
			m_MenuManager.GetOnPlayerChannelChanged().Insert(OnPlayerChannelChanged);
		}

		// Mute buttons and icons in the channel list follow the muted list
		m_MenuManager.GetOnSpectatorMutesChanged().Insert(OnSpectatorMutesChanged);
		
		// Update slots and register for slot updates
		UpdateSlots();
		COA_SlottingManager.GetInstance().GetOnSlottingUpdate().Insert(QueueUpdateSlots);
		// Surgical player-ID delta updates patch only the affected group instead of a full rebuild
		COA_SlottingManager.GetInstance().GetOnSlotChanged().Insert(OnSlotPlayerIdChanged);
		// Separate handler checks only whether the local player was just slotted during the game phase
		COA_SlottingManager.GetInstance().GetOnSlotChanged().Insert(OnSlotChangedCheckAutoInsert);
		
		// Get game system references
		m_SafestartManager = COA_SafestartManager.GetInstance();
		
		// Find and cast main timer widgets
		m_wTimer = TextWidget.Cast(m_wRoot.FindAnyWidget("timeLeftTimer"));
		m_wBackground = ImageWidget.Cast(m_wRoot.FindAnyWidget("timeLeftBackground"));

		// Get notification system reference
		m_PopUpNotification = SCR_PopUpNotification.GetInstance();

		// Subscribe to notification events to track kill locations for R-key teleport
		SCR_NotificationsComponent notifComp = SCR_NotificationsComponent.GetInstance();
		if (notifComp)
			notifComp.GetOnNotification().Insert(OnKillfeedNotification);

		// Hover feedback on buttons without their own (COA_UIPolish). Not on the in-world player icons:
		// their buttons are invisible hit areas, where a hover highlight shows as a grey box.
		array<string> noHoverContainers = {"IconsFrame"};
		m_UIPolish = new COA_MenuPolish(GetRootWidget(), false, noHoverContainers);
	}
	
	void DismissSlottingWarning()
	{
		m_bWarningDismissed = true;
	}
	
	/**
	 * Registers all action listeners for the menu
	 */
	protected void RegisterActionListeners()
	{
		InputManager inputManager = GetGame().GetInputManager();
		if (!CVON_VONGameModeComponent.GetInstance())
		{
			inputManager.AddActionListener("VONDirect", EActionTrigger.DOWN, Action_VONon);
			inputManager.AddActionListener("VONDirect", EActionTrigger.UP, Action_VONOff);
		}
		inputManager.AddActionListener("ChatToggle", EActionTrigger.DOWN, Action_OnCOA_ChatToggleAction);
		inputManager.AddActionListener("MenuBack", EActionTrigger.DOWN, Action_Exit);
		inputManager.AddActionListener("GadgetMap", EActionTrigger.DOWN, Action_ToggleMap);
		inputManager.AddActionListener("ManualCameraTeleport", EActionTrigger.DOWN, Action_ManualCameraTeleport);
		inputManager.AddActionListener("EditorToggleUI", EActionTrigger.DOWN, HideUI);
		inputManager.AddActionListener("COA_ShowDamageReport", EActionTrigger.DOWN, Action_ToggleDamageReport);
		inputManager.AddActionListener("COA_SpecNVG", EActionTrigger.DOWN, ToggleNVGs);
		inputManager.AddActionListener("COA_SpecToggleCamMode", EActionTrigger.DOWN, ToggleCameraMode);
		inputManager.AddActionListener("COA_SpecKillTeleport", EActionTrigger.DOWN, Action_TeleportToKill);
		inputManager.AddActionListener("COA_SpecFollowSquad", EActionTrigger.DOWN, Action_FollowSquad);
		inputManager.AddActionListener("COA_SpecRespawnMenu", EActionTrigger.DOWN, Action_ChooseSpawn);
		inputManager.AddActionListener("COA_SpecNextPlayer", EActionTrigger.DOWN, Action_NextPlayer);
		inputManager.AddActionListener("COA_SpecPrevPlayer", EActionTrigger.DOWN, Action_PrevPlayer);
		inputManager.AddActionListener("COA_SpecToggleNames", EActionTrigger.DOWN, Action_ToggleNames);
	}

	//------------------------------------------------------------------------------------------------
	protected void InitDamageReportWidgets()
	{
		m_wDamageReportPanel = m_wRoot.FindAnyWidget("DamageReportPanel");
		if (!m_wDamageReportPanel)
			return;

		m_wDamageReportSubject = TextWidget.Cast(m_wRoot.FindAnyWidget("DamageReportSubject"));
		m_wDamageReportSummary = TextWidget.Cast(m_wRoot.FindAnyWidget("DamageReportSummary"));
		m_wDamageReportFatalRegion = TextWidget.Cast(m_wRoot.FindAnyWidget("DamageReportFatalRegion"));
		m_wDamageReportLog = RichTextWidget.Cast(m_wRoot.FindAnyWidget("DamageReportLog"));
		m_wDamageReportBodyOutline = ImageWidget.Cast(m_wRoot.FindAnyWidget("DamageReportBodyOutline"));
		m_wDamageRegionHead = ImageWidget.Cast(m_wRoot.FindAnyWidget("DamageRegionHead"));
		m_wDamageRegionTorso = ImageWidget.Cast(m_wRoot.FindAnyWidget("DamageRegionTorso"));
		m_wDamageRegionLeftArm = ImageWidget.Cast(m_wRoot.FindAnyWidget("DamageRegionLeftArm"));
		m_wDamageRegionRightArm = ImageWidget.Cast(m_wRoot.FindAnyWidget("DamageRegionRightArm"));
		m_wDamageRegionLeftLeg = ImageWidget.Cast(m_wRoot.FindAnyWidget("DamageRegionLeftLeg"));
		m_wDamageRegionRightLeg = ImageWidget.Cast(m_wRoot.FindAnyWidget("DamageRegionRightLeg"));

		m_wDamageReportPanel.SetVisible(false);
		LoadDamageReportImages();
		ResetDamageRegionColors();
	}

	//------------------------------------------------------------------------------------------------
	protected void LoadDamageReportImages()
	{
		if (m_wDamageReportBodyOutline)
		{
			m_wDamageReportBodyOutline.LoadImageTexture(0, "{FA3183D43A82BEFB}UI/Images/DamageReport/ace_player_model.edds");
			m_wDamageReportBodyOutline.SetImage(0);
			m_wDamageReportBodyOutline.SetColor(Color.FromRGBA(255, 255, 255, 255));
		}

		LoadDamageReportImage(m_wDamageRegionHead, "{DD56B2D615DF6168}UI/Images/DamageReport/damage_head.edds");
		LoadDamageReportImage(m_wDamageRegionTorso, "{624C15FE16D3E6D9}UI/Images/DamageReport/damage_torso.edds");
		LoadDamageReportImage(m_wDamageRegionLeftArm, "{635CFD77538EF5B5}UI/Images/DamageReport/damage_left_arm.edds");
		LoadDamageReportImage(m_wDamageRegionRightArm, "{96DD13FD6E5A7CAA}UI/Images/DamageReport/damage_right_arm.edds");
		LoadDamageReportImage(m_wDamageRegionLeftLeg, "{48EDAB246566DEB3}UI/Images/DamageReport/damage_left_leg.edds");
		LoadDamageReportImage(m_wDamageRegionRightLeg, "{6B1AFAA6450E91FA}UI/Images/DamageReport/damage_right_leg.edds");
	}

	//------------------------------------------------------------------------------------------------
	protected void LoadDamageReportImage(ImageWidget widget, ResourceName texture)
	{
		if (!widget)
			return;

		widget.LoadImageTexture(0, texture);
		widget.SetImage(0);
	}

	//------------------------------------------------------------------------------------------------
	void Action_ToggleDamageReport()
	{
		if (!m_wDamageReportPanel)
			InitDamageReportWidgets();

		if (!m_wDamageReportPanel)
			return;

		bool visible = !m_wDamageReportPanel.IsVisible();
		m_wDamageReportPanel.SetVisible(visible);

		if (visible)
			RefreshDamageReport();
	}

	//------------------------------------------------------------------------------------------------
	//! Rebuilds the panel. Called when an event arrives, when the panel opens and when the spectated
	//! entity changes - never every frame.
	void RefreshDamageReport()
	{
		m_eDamageReportEntity = m_eSpecEntity;

		if (!m_wDamageReportPanel || !m_wDamageReportPanel.IsVisible())
			return;

		int playerId = GetDamageReportPlayerId();
		COA_SpectatorDamageReportStore.GetEventsForPlayer(playerId, m_aDamageReportEntries);

		string subjectName = GetDamageReportPlayerName(playerId);
		if (m_wDamageReportSubject)
			m_wDamageReportSubject.SetText(subjectName);

		// The hit map and the fatal region are about one life: the hits taken since the last death that
		// was followed by more hits (a respawn). Without this a respawned player keeps the previous
		// death's red region and the damage of every earlier life.
		m_iDamageReportLifeStart = 0;
		bool lastTakenFatal;
		foreach (int entryIndex, COA_SpectatorDamageReportEntry takenEntry : m_aDamageReportEntries)
		{
			if (takenEntry.m_iVictimPlayerId != playerId)
				continue;

			if (lastTakenFatal)
				m_iDamageReportLifeStart = entryIndex;

			lastTakenFatal = takenEntry.m_bFatal;
		}

		string fatalRegion;
		if (lastTakenFatal)
			fatalRegion = COA_SpectatorDamageReportStore.GetFatalBodyRegion(playerId);

		SetDamageReportFatalRegion(fatalRegion);
		SetDamageRegionColors(fatalRegion, playerId);
		UpdateDamageReportSummary(playerId);

		if (!m_wDamageReportLog)
			return;

		if (m_aDamageReportEntries.IsEmpty())
		{
			m_wDamageReportLog.SetText("No damage recorded.");
			return;
		}

		// One readable line per hit, colour-coded: TAKEN (red) / DEALT (green), damage in bold,
		// then where, how and who. Flagged at the end: DOWN (knocked the victim out), KILL (the kill is
		// this attacker's - also the knock-out of a victim somebody else then finished) and FINISH
		// (killing hit on a victim somebody else had knocked out; not a kill)
		string reportText;
		int startIndex = Math.Max(0, m_aDamageReportEntries.Count() - 14);
		for (int i = startIndex; i < m_aDamageReportEntries.Count(); i++)
		{
			COA_SpectatorDamageReportEntry entry = m_aDamageReportEntries[i];
			bool taken = entry.m_iVictimPlayerId == playerId;

			string direction = "<color rgba='108,200,128,255'><b>DEALT</b></color>";
			string otherName = "to <b>" + entry.m_sVictimName + "</b>";
			if (taken)
			{
				direction = "<color rgba='240,96,96,255'><b>TAKEN</b></color>";
				otherName = "from <b>" + entry.m_sAttackerName + "</b>";
			}

			if (entry.m_iAttackerPlayerId == entry.m_iVictimPlayerId)
				otherName = "self-inflicted";

			string rangeText = "?";
			if (entry.m_fRangeMeters >= 0)
				rangeText = Math.Round(entry.m_fRangeMeters).ToString();

			// A merged event (one blast over several hit zones) names its worst-hit zone
			string where = entry.m_sBodyRegion;
			if (entry.m_iHitCount > 1)
				where = string.Format("%1 zones, worst %2", entry.m_iHitCount, entry.m_sBodyRegion);
			else if (!entry.m_sHitZone.IsEmpty() && entry.m_sHitZone != entry.m_sBodyRegion)
				where = where + " (" + entry.m_sHitZone + ")";

			// Gunshots name the weapon
			string how = entry.m_sDamageType;
			if (!entry.m_sWeaponName.IsEmpty())
				how = entry.m_sWeaponName;

			string line = string.Format("<color rgba='140,150,171,255'>%1</color>   %2   <b>%3</b> dmg   %4   <color rgba='169,180,204,255'>%5 · %6m</color>   %7",
				FormatDamageReportTime(entry.m_iWorldTime), direction, Math.Round(entry.m_fDamageValue), where,
				how, rangeText, otherName);

			if (entry.m_bVictimDown && !entry.m_bFatal)
				line = line + "   <color rgba='140,150,171,255'>unconscious</color>";

			if (entry.m_bDowned)
				line = line + "   <color rgba='240,176,80,255'><b>DOWN</b></color>";

			if (entry.IsKill())
				line = line + "   <color rgba='240,96,96,255'><b>KILL</b></color>";
			else if (entry.m_bFinish)
				line = line + "   <color rgba='200,130,130,255'><b>FINISH</b></color>";

			if (reportText.IsEmpty())
				reportText = line;
			else
				reportText = reportText + "\n" + line;
		}

		m_wDamageReportLog.SetText(reportText);
	}

	//------------------------------------------------------------------------------------------------
	//! "3 hits taken · 120 dmg · 2 kills · 3 downs · 1 finish" for the header (downs and finishes only when there are any)
	protected void UpdateDamageReportSummary(int playerId)
	{
		if (!m_wDamageReportSummary)
			return;

		int hitsTaken, kills, downs, finishes;
		float damageTaken;
		foreach (COA_SpectatorDamageReportEntry entry : m_aDamageReportEntries)
		{
			if (entry.m_iVictimPlayerId == playerId)
			{
				hitsTaken++;
				damageTaken += entry.m_fDamageValue;
			}
			else
			{
				if (entry.IsKill())
					kills++;
				else if (entry.m_bFinish)
					finishes++;

				if (entry.m_bDowned)
					downs++;
			}
		}

		string summary = string.Format("%1 hits taken  ·  %2 dmg  ·  %3 kills", hitsTaken, Math.Round(damageTaken), kills);
		if (downs > 0)
			summary = summary + string.Format("  ·  %1 downs", downs);

		if (finishes > 0)
			summary = summary + string.Format("  ·  %1 finishes", finishes);
		m_wDamageReportSummary.SetText(summary);
	}

	//------------------------------------------------------------------------------------------------
	protected int GetDamageReportPlayerId()
	{
		PlayerManager playerManager = GetGame().GetPlayerManager();
		if (m_eSpecEntity && playerManager)
		{
			int controlledPlayerId = playerManager.GetPlayerIdFromControlledEntity(m_eSpecEntity);
			if (controlledPlayerId > 0)
				return controlledPlayerId;

			RplComponent rpl = RplComponent.Cast(m_eSpecEntity.FindComponent(RplComponent));
			if (rpl)
			{
				COA_SlotData slotData = COA_SlottingManager.GetInstance().GetSlotDataFromCharacter(rpl.Id());
				if (slotData && slotData.GetSlotCurrentPlayerId() > 0)
					return slotData.GetSlotCurrentPlayerId();
			}
		}

		return SCR_PlayerController.GetLocalPlayerId();
	}

	//------------------------------------------------------------------------------------------------
	protected string GetDamageReportPlayerName(int playerId)
	{
		if (playerId <= 0)
			return "No Player Selected";

		string playerName = GetGame().GetPlayerManager().GetPlayerName(playerId);
		if (!playerName.IsEmpty())
			return playerName;

		return string.Format("Player %1", playerId);
	}

	//------------------------------------------------------------------------------------------------
	protected string FormatDamageReportTime(int worldTime)
	{
		int totalSeconds = worldTime / 1000;
		int minutes = totalSeconds / 60;
		int seconds = totalSeconds - (minutes * 60);
		string secondsText = seconds.ToString();

		if (seconds < 10)
			secondsText = "0" + secondsText;

		return string.Format("%1:%2", minutes, secondsText);
	}

	//------------------------------------------------------------------------------------------------
	protected void SetDamageReportFatalRegion(string fatalRegion)
	{
		if (!m_wDamageReportFatalRegion)
			return;

		if (fatalRegion.IsEmpty())
		{
			m_wDamageReportFatalRegion.SetText("No fatal damage recorded");
			m_wDamageReportFatalRegion.SetColor(Color.FromSRGBA(169, 180, 204, 255));
		}
		else
		{
			string regionLabel = fatalRegion;
			regionLabel.ToUpper(); // in place - returns the length, not the string
			m_wDamageReportFatalRegion.SetText("FATAL  ·  " + regionLabel);
			m_wDamageReportFatalRegion.SetColor(Color.FromSRGBA(240, 96, 96, 255));
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void ResetDamageRegionColors()
	{
		Color inactiveColor = Color.FromRGBA(255, 255, 255, 0);
		SetDamageRegionColor(m_wDamageRegionHead, inactiveColor);
		SetDamageRegionColor(m_wDamageRegionTorso, inactiveColor);
		SetDamageRegionColor(m_wDamageRegionLeftArm, inactiveColor);
		SetDamageRegionColor(m_wDamageRegionRightArm, inactiveColor);
		SetDamageRegionColor(m_wDamageRegionLeftLeg, inactiveColor);
		SetDamageRegionColor(m_wDamageRegionRightLeg, inactiveColor);
	}

	//------------------------------------------------------------------------------------------------
	//! Hit map: every body region the player took damage in is shaded amber, stronger the more damage
	//! it took (relative to the worst-hit region); the fatal region is drawn red on top.
	protected void SetDamageRegionColors(string fatalRegion, int playerId)
	{
		ResetDamageRegionColors();

		// Damage per region overlay: head, torso, left arm, right arm, left leg, right leg
		// (this life only, see m_iDamageReportLifeStart)
		array<float> damage = {0, 0, 0, 0, 0, 0};
		foreach (int entryIndex, COA_SpectatorDamageReportEntry entry : m_aDamageReportEntries)
		{
			if (entryIndex < m_iDamageReportLifeStart || entry.m_iVictimPlayerId != playerId)
				continue;

			COA_SpectatorDamageReportStore.AddEntryRegionDamage(damage, entry);
		}

		float maxDamage;
		foreach (float regionDamage : damage)
		{
			maxDamage = Math.Max(maxDamage, regionDamage);
		}

		array<ImageWidget> overlays = {m_wDamageRegionHead, m_wDamageRegionTorso, m_wDamageRegionLeftArm,
			m_wDamageRegionRightArm, m_wDamageRegionLeftLeg, m_wDamageRegionRightLeg};

		if (maxDamage > 0)
		{
			foreach (int i, ImageWidget overlay : overlays)
			{
				if (damage[i] <= 0)
					continue;

				// 30% for a graze up to 80% for the worst-hit region
				int alpha = Math.Round(255 * (0.3 + 0.5 * damage[i] / maxDamage));
				SetDamageRegionColor(overlay, Color.FromSRGBA(232, 150, 48, alpha));
			}
		}

		if (fatalRegion.IsEmpty())
			return;

		array<float> fatal = {0, 0, 0, 0, 0, 0};
		AddRegionDamage(fatal, fatalRegion, 1);
		foreach (int i, ImageWidget overlay : overlays)
		{
			if (fatal[i] > 0)
				SetDamageRegionColor(overlay, Color.FromSRGBA(220, 40, 40, 220));
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Body region names from COA_SpectatorDamageReportStore -> overlay index (see SetDamageRegionColors);
	//! "Arm"/"Leg" without a side mark both overlays
	protected void AddRegionDamage(notnull array<float> damage, string region, float value)
	{
		COA_SpectatorDamageReportStore.AddRegionDamage(damage, region, value);
	}

	//------------------------------------------------------------------------------------------------
	protected void SetDamageRegionColor(Widget widget, Color color)
	{
		if (widget)
			widget.SetColor(color);
	}
	
	/**
	 * Cycles between first-person (helmet cam), true first-person (eye cam), and third-person
	 * spectator camera modes. Can be triggered by the HUD button or a key binding.
	 * If currently following an entity, the camera switches mode immediately.
	 */
	void ToggleCameraMode()
	{
		if (!m_eSpecEntity || !m_bFrameEventRegistered)
		{
			m_bTPPMode = !m_bTPPMode;
			return;
		}

		SetCameraMode((m_iCamCycle + 1) % 3);
	}

	/**
	 * Switches the camera to a specific mode (0 = helmet FPP, 1 = eye-cam, 2 = TPP orbit) on the
	 * currently spectated entity. Shared by ToggleCameraMode and the CameraModeButtons HUD row.
	 */
	protected void SetCameraMode(int mode)
	{
		if (!m_eSpecEntity || !m_bFrameEventRegistered)
			return;

		m_iCamCycle = mode;

		COA_PlayerCameraManager camManager = COA_PlayerCameraManager.GetInstance();

		switch (m_iCamCycle)
		{
			case 0:
				m_bTPPMode = false;
				camManager.SetCameraOnRailsEntity(m_eSpecEntity, false);
				break;

			case 1:
				m_bTPPMode = false;
				camManager.SetCameraOnRailsEntityEyeMode(m_eSpecEntity);
				break;

			case 2:
				m_bTPPMode = true;
				camManager.SetCameraOnRailsEntity(m_eSpecEntity, true);
				break;
		}

		UpdateCameraModeButtonsUI();
	}

	/**
	 * Finds the CameraModeButtons HUD row (see CameraModeButtons.layout) and wires its three
	 * buttons directly to SetCameraMode.
	 */
	protected void InitCameraModeButtons()
	{
		m_wCameraModeButtons = m_wRoot.FindAnyWidget("CameraModeButtons");
		if (!m_wCameraModeButtons)
			return;

		m_wHelmetCamBG = m_wRoot.FindAnyWidget("HelmetCamBG");
		m_wEyeCamBG = m_wRoot.FindAnyWidget("EyeCamBG");
		m_wOrbitCamBG = m_wRoot.FindAnyWidget("OrbitCamBG");

		SCR_ButtonTextComponent.Cast(ButtonWidget.Cast(m_wRoot.FindAnyWidget("HelmetCamSelectButton")).FindHandler(SCR_ButtonTextComponent)).m_OnClicked.Insert(SelectCameraModeHelmet);
		SCR_ButtonTextComponent.Cast(ButtonWidget.Cast(m_wRoot.FindAnyWidget("EyeCamSelectButton")).FindHandler(SCR_ButtonTextComponent)).m_OnClicked.Insert(SelectCameraModeEye);
		SCR_ButtonTextComponent.Cast(ButtonWidget.Cast(m_wRoot.FindAnyWidget("OrbitCamSelectButton")).FindHandler(SCR_ButtonTextComponent)).m_OnClicked.Insert(SelectCameraModeOrbit);

		UpdateCameraModeButtonsUI();
	}

	//------------------------------------------------------------------------------------------------
	void SelectCameraModeHelmet()
	{
		SetCameraMode(0);
	}

	//------------------------------------------------------------------------------------------------
	void SelectCameraModeEye()
	{
		SetCameraMode(1);
	}

	//------------------------------------------------------------------------------------------------
	void SelectCameraModeOrbit()
	{
		SetCameraMode(2);
	}

	/**
	 * Highlights whichever CameraModeButtons entry matches m_iCamCycle so the row reflects the
	 * active camera mode.
	 */
	protected void UpdateCameraModeButtonsUI()
	{
		if (!m_wHelmetCamBG || !m_wEyeCamBG || !m_wOrbitCamBG)
			return;
		
		Color active = Color.FromRGBA(0, 149, 255, 153);
		SCR_ChimeraCharacter player = SCR_ChimeraCharacter.Cast(m_eSpecEntity);
		if (!player)
			return;
		
		if (player.m_pFactionComponent && player.m_pFactionComponent.GetAffiliatedFaction())
			active = player.m_pFactionComponent.GetAffiliatedFaction().GetFactionColor();

		// Segmented control: the active segment is filled with the faction colour, the others clear
		Color inactive = Color.FromSRGBA(28, 31, 40, 0);
		Color activeText = Color.FromSRGBA(239, 242, 247, 255);
		Color inactiveText = Color.FromSRGBA(169, 180, 204, 255);

		array<Widget> backgrounds = {m_wHelmetCamBG, m_wEyeCamBG, m_wOrbitCamBG};
		array<string> labels = {"HelmetCamText", "EyeCamText", "OrbitCamText"};
		foreach (int i, Widget background : backgrounds)
		{
			bool isActive = i == m_iCamCycle;
			if (isActive)
				background.SetColor(active);
			else
				background.SetColor(inactive);

			Widget label = m_wRoot.FindAnyWidget(labels[i]);
			if (label && isActive)
				label.SetColor(activeText);
			else if (label)
				label.SetColor(inactiveText);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! "Listen to their radio" on the follow card: hear what the followed player's radios receive (CVON radio
	//! listening - the server checks a spectator may, see COA_CVON_VONGameModeComponent)
	protected void InitRadioListen()
	{
		m_wRadioListenRow = m_wRoot.FindAnyWidget("RadioListenRow");
		m_wRadioListenCheck = m_wRoot.FindAnyWidget("RadioListenCheck");
		Widget button = m_wRoot.FindAnyWidget("RadioListenButton");
		if (button)
			m_RadioListenButton = SCR_ButtonTextComponent.Cast(button.FindHandler(SCR_ButtonTextComponent));

		if (m_RadioListenButton)
			m_RadioListenButton.m_OnClicked.Insert(OnRadioListenClicked);

		SetRadioListenChecked(false);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnRadioListenClicked()
	{
		SetRadioListenChecked(!m_bListenToRadio);
	}

	//------------------------------------------------------------------------------------------------
	protected void SetRadioListenChecked(bool listen)
	{
		m_bListenToRadio = listen;
		if (m_wRadioListenCheck)
			m_wRadioListenCheck.SetVisible(listen);

		if (m_RadioListenButton && m_RadioListenButton.IsToggled() != listen)
			m_RadioListenButton.SetToggled(listen, false, false);
	}

	//------------------------------------------------------------------------------------------------
	//! Every frame: the box shows only while following a living player; following someone else (or nobody)
	//! unticks it; CVON listens to whoever is ticked
	protected void UpdateRadioListening()
	{
		// A CVON build without radio listening: no checkbox
#ifndef CVON_RADIO_LISTEN
		if (m_wRadioListenRow)
			m_wRadioListenRow.SetVisible(false);
#endif
#ifdef CVON_RADIO_LISTEN
		// Without CVON on the mission there are no radios to listen to
		if (!CVON_VONGameModeComponent.GetInstance())
		{
			if (m_wRadioListenRow)
				m_wRadioListenRow.SetVisible(false);
			return;
		}

		int followedId;
		if (m_eSpecEntity && !COA_EntityHelper.IsSpectator(m_eSpecEntity))
			followedId = GetGame().GetPlayerManager().GetPlayerIdFromControlledEntity(m_eSpecEntity);

		if (followedId != m_iRadioListenFollowed)
		{
			m_iRadioListenFollowed = followedId;
			SetRadioListenChecked(false);
		}

		if (m_wRadioListenRow)
			m_wRadioListenRow.SetVisible(followedId != 0);

		int target;
		if (m_bListenToRadio)
			target = followedId;

		SCR_PlayerController playerController = SCR_PlayerController.Cast(GetGame().GetPlayerController());
		if (playerController && playerController.GetRadioListenTarget() != target)
			playerController.SetRadioListenTarget(target);
#endif
	}

	//------------------------------------------------------------------------------------------------
	//! Leaving the spectator (respawning, the menu closing) stops listening
	protected void StopRadioListening()
	{
		SetRadioListenChecked(false);
		m_iRadioListenFollowed = 0;
#ifdef CVON_RADIO_LISTEN
		if (!CVON_VONGameModeComponent.GetInstance())
			return;

		SCR_PlayerController playerController = SCR_PlayerController.Cast(GetGame().GetPlayerController());
		if (playerController)
			playerController.SetRadioListenTarget(0);
#endif
	}

	/**
	 * Toggles night vision goggles in spectator mode
	 */
	void ToggleNVGs()
	{
		m_bNVGActivated = !m_bNVGActivated;
		
		const BaseWorld world = GetGame().GetWorld();
		if (!world)
		{
			return;
		}
		
		const int cameraId = world.GetCurrentCameraId();
		
		if (m_bNVGActivated)
		{
			world.SetCameraPostProcessEffect(cameraId, 16, PostProcessEffectType.HDR, "{511CD467ED159EA2}Assets/Materials/Nightvision/NVG_Spectator_HDR.emat");
			world.SetCameraHDRBrightness(cameraId, 0.4);
		}
		else
		{
			world.SetCameraPostProcessEffect(cameraId, 16, PostProcessEffectType.HDR, "{9DEECCABE8357209}Common/Postprocess/HDR.emat");
			world.SetCameraHDRBrightness(cameraId, -1);
		}
	}
	
	/**
	 * forces night vision goggles off in spectator mode
	 */
	void ForceNVGsOff()
	{
		const BaseWorld world = GetGame().GetWorld();
		if (!world)
			return;
		
		const int cameraId = world.GetCurrentCameraId();
		
		world.SetCameraPostProcessEffect(cameraId, 16, PostProcessEffectType.HDR, "{9DEECCABE8357209}Common/Postprocess/HDR.emat");
		world.SetCameraHDRBrightness(cameraId, -1);
	}
	
	/**
	 * Initializes faction buttons and their click handlers
	 */
	protected void InitFactionButtons()
	{
		m_wBluforButton = m_wRoot.FindAnyWidget("BLUSelectButton");
		m_wOpforButton = m_wRoot.FindAnyWidget("OPFSelectButton");
		m_wIndforButton = m_wRoot.FindAnyWidget("INDSelectButton");
		m_wCivButton = m_wRoot.FindAnyWidget("CIVSelectButton");
		m_wFrameSlots = FrameWidget.Cast(m_wRoot.FindAnyWidget("FrameSlots"));
		m_wSlotSelector = m_wRoot.FindAnyWidget("SlotSelector");
		m_wFrameChannels = FrameWidget.Cast(m_wRoot.FindAnyWidget("VONSlots"));
		m_wFrameGameInfo = FrameWidget.Cast(m_wRoot.FindAnyWidget("GameInfo"));
		SetupPopOutDrawers();

		// Register faction button click handlers
		SCR_ButtonTextComponent.Cast(ButtonWidget.Cast(m_wBluforButton).FindHandler(SCR_ButtonTextComponent)).m_OnClicked.Insert(SelectFactionBlufor);
		SCR_ButtonTextComponent.Cast(ButtonWidget.Cast(m_wOpforButton).FindHandler(SCR_ButtonTextComponent)).m_OnClicked.Insert(SelectFactionOpfor);
		SCR_ButtonTextComponent.Cast(ButtonWidget.Cast(m_wIndforButton).FindHandler(SCR_ButtonTextComponent)).m_OnClicked.Insert(SelectFactionIndfor);
		SCR_ButtonTextComponent.Cast(ButtonWidget.Cast(m_wCivButton).FindHandler(SCR_ButtonTextComponent)).m_OnClicked.Insert(SelectFactionCiv);
		
		// Register create channel button click handler
		SCR_ButtonTextComponent.Cast(ButtonWidget.Cast(m_wRoot.FindAnyWidget("CreateChannel")).FindHandler(SCR_ButtonTextComponent)).m_OnClicked.Insert(CreateChannel);
		
		// Apply faction restrictions if enabled
		ApplyFactionRestrictions();
	}
	
	/**
	 * Applies faction-based spectator restrictions to UI elements
	 * Disables faction buttons that the spectator is not allowed to view
	 */
	protected void ApplyFactionRestrictions()
	{
		// Only apply restrictions if the setting is enabled
		if (!m_Gamemode || !m_Gamemode.m_bHideOtherSpectatorFactions)
			return;
		
		int localPlayerId = SCR_PlayerController.GetLocalPlayerId();
		Faction localPlayerFaction = COA_SlottingManager.GetInstance().GetSpectatorSideFilter(localPlayerId);

		// No slot (or an admin): don't restrict anything
		if (!localPlayerFaction)
			return;

		string localFactionKey = localPlayerFaction.GetFactionKey();

		// Disable faction buttons that don't match the player's faction
		if (localFactionKey != "BLUFOR" && m_wBluforButton)
			m_wBluforButton.SetEnabled(false);
		
		if (localFactionKey != "OPFOR" && m_wOpforButton)
			m_wOpforButton.SetEnabled(false);
		
		if (localFactionKey != "INDFOR" && m_wIndforButton)
			m_wIndforButton.SetEnabled(false);
		
		if (localFactionKey != "CIV" && m_wCivButton)
			m_wCivButton.SetEnabled(false);
	}
	
	/**
	 * Select default faction based on availability
	 * When faction restrictions are enabled, automatically selects the player's own faction
	 */
	protected void SelectDefaultFaction()
	{
		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		
		// If faction restrictions are enabled, select the player's own faction
		if (m_Gamemode && m_Gamemode.m_bHideOtherSpectatorFactions)
		{
			int localPlayerId = SCR_PlayerController.GetLocalPlayerId();
			Faction localPlayerFaction = slottingManager.GetSpectatorSideFilter(localPlayerId);

			if (localPlayerFaction)
			{
				string localFactionKey = localPlayerFaction.GetFactionKey();
				
				if (localFactionKey == "BLUFOR" && slottingManager.IsFactionValid("BLUFOR"))
					SelectFactionBlufor();
				else if (localFactionKey == "OPFOR" && slottingManager.IsFactionValid("OPFOR"))
					SelectFactionOpfor();
				else if (localFactionKey == "INDFOR" && slottingManager.IsFactionValid("INDFOR"))
					SelectFactionIndfor();
				else if (localFactionKey == "CIV" && slottingManager.IsFactionValid("CIV"))
					SelectFactionCiv();
				
				return;
			}
		}
		
		// Default behavior: select first valid faction
		if(slottingManager.IsFactionValid("BLUFOR"))
			SelectFactionBlufor();
		else if(slottingManager.IsFactionValid("OPFOR"))
			SelectFactionOpfor();
		else if(slottingManager.IsFactionValid("INDFOR"))
			SelectFactionIndfor();
		else if(slottingManager.IsFactionValid("CIV"))
			SelectFactionCiv();
	}
	
	protected void InitVON()
	{
		// Initialize VON with a slight delay to ensure proper setup
		GetGame().GetCallqueue().Call(Action_VONon);
		GetGame().GetCallqueue().Call(Action_VONOff);
	}
	
	/**
	 * Updates the compass UI based on camera orientation
	 */
	// Width in pixels of one full 360-degree compass tile (see UpdateCompass)
	protected const float COMPASS_TILE_WIDTH = 1880;

	void UpdateCompass()
	{
		// Get camera yaw angle (double negation cancels — equivalent to raw [0] value)
		float yaw = COA_PlayerCameraManager.GetInstance().m_eCamera.GetYawPitchRoll()[0];
		
		// Normalise to 0-360
		yaw = yaw - 360 * Math.Floor(yaw / 360);
		if (yaw < 0)
			yaw += 360;
		
		FrameWidget compassMoveable = FrameWidget.Cast(GetCachedWidget("CompassFrameMoveable"));
		if (!compassMoveable)
			return;
		
		// Only shift horizontally — vertical offsets are pinned to the exact layout values
		// so the bar cannot shift up/down regardless of yaw.
		// COMPASS_TILE_WIDTH must equal the width of each of the three Compass/Compass0/Compass1
		// tiles in SpectatorHUD.layout, which must sit edge to edge exactly one tile apart - otherwise
		// a seam shows up at certain headings and the strip jumps when wrapping past north.
		float scroll = COMPASS_TILE_WIDTH * (yaw / 360);
		FrameSlot.SetOffsets(compassMoveable, -1090 - scroll, -67.785, -2750 + scroll, -990.214);
	}
	
	/**
	 * Called every frame to update the menu
	 * @param tDelta - Time since last frame
	 */
	float m_fUpdateBuffer = 0;
	override void OnMenuUpdate(float tDelta)
	{
		if (m_UIPolish)
			m_UIPolish.Update(tDelta);

		super.OnMenuUpdate(tDelta);

		// One rebuild per frame however many slot updates arrived
		if (m_bSlotsDirty)
		{
			m_bSlotsDirty = false;
			UpdateSlots();
		}

		UpdateRadioListening();

		// Update compass
		UpdateCompass();
		
		// Ensure map context is active when map is open. Only then: while the map is closed its tool
		// hotkeys (N pencil, K compass, O watch...) must not fire - the drawing tool crashes on them
		if (m_MapEntity && m_MapEntity.IsOpen())
			GetGame().GetInputManager().ActivateContext("MapContext");
		
		// Update VON channels if needed and handle radio frequency updates
		if(m_iLocalChannelUpdates != m_MenuManager.m_iChannelChanges)
		{
			UpdateChannel();
			// Radio frequency is updated within UpdateChannel() method
		}
		
		// Handle spectator camera
		UpdateSpectatorCamera(tDelta);

		// Kill feed ages / expiry (once a second)
		m_fKillFeedRefresh += tDelta;
		if (m_fKillFeedRefresh >= 1)
		{
			UpdateKillFeed(m_fKillFeedRefresh);
			m_fKillFeedRefresh = 0;
		}

		// When CVON is disabled, keep the spectator entity parked far away from the playing area so
		// neither its direct speech nor the proximity playback of its radio speech reaches alive players.
		// No-op once parked; re-parks if anything moves the entity.
		if (!CVON_VONGameModeComponent.GetInstance())
			COA_EntityHelper.ParkLocalSpectatorForVoN();

		// Respawn / wave ETA, and moving on when a followed teammate dies
		UpdateRespawnStatus();
		UpdateSquadFollow(tDelta);

		// Update follow-mode HUD overlay
		m_EntityInfoDisplay.UpdateEntityInfoDisplay(m_eSpecEntity);
		if (m_wCameraModeButtons)
			m_wCameraModeButtons.SetVisible(m_eSpecEntity != null);

		// Damage report: rebuilt when its events change (see RefreshDamageReport); here only when the
		// spectated entity changed
		if (m_eSpecEntity != m_eDamageReportEntity)
			RefreshDamageReport();
		
		// Process channel requests
		ProcessChannelRequests(tDelta);
		
		// Update UI panel visibility based on cursor position
		UpdateUIPanelVisibility(tDelta);
		
		// Update icons
		UpdateIcons();
		
		//Hmm I wonder if this updates tickets
		UpdateTickets();
		
		// Update chat if available
		if (m_ChatPanel)
			m_ChatPanel.OnUpdateChat(tDelta);
		
		// Set kill feed type to dead local (re-applied each frame: it depends on whether the editor is open)
		if (!m_KillFeedSender)
			m_KillFeedSender = SCR_NotificationSenderComponent.Cast(GetGame().GetGameMode().FindComponent(SCR_NotificationSenderComponent));
		if (m_KillFeedSender)
			m_KillFeedSender.SetKillFeedTypeDeadLocal();
		
		UpdateTimer();
		
		if (m_fUpdateBuffer >= 1)
		{
			UpdatePlayerIcons();
			m_fUpdateBuffer = 0;
		}
		m_fUpdateBuffer += tDelta;
		
		if (m_SafestartManager.GetSafestartStatus() && !m_bWarningDismissed)
			m_wSlotWarning.SetVisible(true);
		else
			m_wSlotWarning.SetVisible(false);
	}
	
	//Used to update tickets
	void UpdateTickets()
	{
		//BLUFOR LOGIC
		if (m_RespawnManager.m_iBLUFORTickets > 0 && !m_bBLUFORTicketsActive) //Lets tickets stay on screen even if they reach 0 as they are considered an active faction.
			m_bBLUFORTicketsActive = true;
		
		if (m_bBLUFORTicketsActive)
		{
			m_wBLUFORTickets.SetVisible(true);
			m_wBLUFORTicketsText.SetText("BLUFOR Tickets: " + m_RespawnManager.m_iBLUFORTickets.ToString());
		}
		else
			m_wBLUFORTickets.SetVisible(false);
		
		//OPFOR LOGIC
		if (m_RespawnManager.m_iOPFORTickets > 0 && !m_bOPFORTicketsActive)
			m_bOPFORTicketsActive = true;
		
		if (m_bOPFORTicketsActive)
		{
			m_wOPFORTickets.SetVisible(true);
			m_wOPFORTicketsText.SetText("OPFOR Tickets: " + m_RespawnManager.m_iOPFORTickets.ToString());
		}
		else
			m_wOPFORTickets.SetVisible(false);
		
		//INDFOR LOGIC
		if (m_RespawnManager.m_iINDFORTickets > 0 && !m_bINDFORTicketsActive)
			m_bINDFORTicketsActive = true;
		
		if (m_bINDFORTicketsActive)
		{
			m_wINDFORTickets.SetVisible(true);
			m_wINDFORTicketsText.SetText("INDFOR Tickets: " + m_RespawnManager.m_iINDFORTickets.ToString());
		}
		else
			m_wINDFORTickets.SetVisible(false);
		
		//CIV LOGIC
		if (m_RespawnManager.m_iCIVTickets > 0 && !m_bCIVTicketsActive)
			m_bCIVTicketsActive = true;
		
		if (m_bCIVTicketsActive)
		{
			m_wCIVTickets.SetVisible(true);
			m_wCIVTicketsText.SetText("CIV Tickets: " + m_RespawnManager.m_iCIVTickets.ToString());
		}
		else
			m_wCIVTickets.SetVisible(false);

	}

	/**
	 * Handle spectator camera updates
	 * @param tDelta - Time since last frame
	 */
	protected void UpdateSpectatorCamera(float tDelta)
	{
		COA_PlayerCameraManager cameraManager = COA_PlayerCameraManager.GetInstance();
		
		if (m_eSpecEntity)
		{
			InputManager im = GetGame().GetInputManager();
			
			// Check if user is trying to control camera manually or if entity is a spectator.
			// In TPP mode we ignore ManualCameraRotate — mouse movement doesn't mean the
			// user has taken control of the free camera, so we keep following the entity.
			bool isManualControl = 
				im.GetActionValue("ManualCameraMoveLateral") != 0 || 
				im.GetActionValue("ManualCameraMoveVertical") != 0 || 
				im.GetActionValue("ManualCameraMoveLongitudinal") != 0 || 
				(!m_bTPPMode && im.GetActionValue("ManualCameraRotate") != 0) || 
				COA_EntityHelper.IsSpectator(m_eSpecEntity);
				
			if (isManualControl)
			{
				// Reset spectator entity and unregister frame event
				m_eSpecEntity = null;
				UnregisterFrameEvent();
				
				// Reset camera angle after leaving FPP
				vector mat = cameraManager.m_eCamera.GetAngles();
				cameraManager.m_eCamera.SetAngles(Vector(mat[0], mat[1], 0));
			}
			else
			{
				// Register frame event for smooth camera tracking if not already registered
				if (!m_bFrameEventRegistered)
				{
					RegisterFrameEvent();
				}
			}
		} 
		else if(!m_eSpecEntity)
		{
			// Reset camera roll when not spectating and unregister frame event
			vector mat = cameraManager.m_eCamera.GetAngles();
			cameraManager.m_eCamera.SetAngles(Vector(mat[0], mat[1], 0));
			UnregisterFrameEvent();
		}
	}
	
	/**
	 * Switch the followed entity. The camera's on-rails link is only set up when nothing is
	 * attached yet, so it has to be released before attaching to someone else - otherwise the
	 * camera keeps following the previous player (the slots list bug: only the first pick worked
	 * until the camera was moved by hand). null just stops following.
	 */
	protected void FollowEntity(IEntity entity)
	{
		UnregisterFrameEvent();
		m_eSpecEntity = entity;
		if (m_eSpecEntity)
		{
			RegisterFrameEvent();

			// RegisterFrameEvent only knows orbit vs first person; re-apply the chosen mode so
			// helmet / eye / orbit carries over to the new player (also refreshes the selector)
			SetCameraMode(m_iCamCycle);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Entity the camera is following, null in free camera (the spectator map highlights it)
	IEntity GetSpecEntity()
	{
		return m_eSpecEntity;
	}

	//------------------------------------------------------------------------------------------------
	//! Spectator map pin clicked: close the map and follow that player
	void FollowFromMap(IEntity entity)
	{
		if (!entity)
			return;

		CloseMap();
		FollowEntity(entity);
	}

	//------------------------------------------------------------------------------------------------
	//! Spectator map pin of a body clicked: close the map and fly the free camera there
	void MoveCameraFromMap(vector position)
	{
		CloseMap();
		FollowEntity(null);
		MoveCamera(position);
	}

	/**
	 * Registers the frame event for smooth spectator camera tracking
	 */
	protected void RegisterFrameEvent()
	{
		if (!m_bFrameEventRegistered)
		{
			IEntity specEntity = SCR_PlayerController.GetLocalMainEntity();
			
			if (!COA_EntityHelper.IsSpectator(specEntity))
				return;
			
			COA_PlayerCameraManager camManager = COA_PlayerCameraManager.GetInstance();
			camManager.SetCameraOnRailsEntity(m_eSpecEntity, m_bTPPMode);
			
			m_bFrameEventRegistered = true;
		}
	}
	
	/**
	 * Unregisters the frame event for spectator camera tracking
	 */
	protected void UnregisterFrameEvent()
	{
		if (m_bFrameEventRegistered)
		{
			IEntity specEntity = SCR_PlayerController.GetLocalMainEntity();
			
			if (!COA_EntityHelper.IsSpectator(specEntity))
				return;
			
			COA_PlayerCameraManager camManager = COA_PlayerCameraManager.GetInstance();
			camManager.SetCameraOnRailsEntity(null);
			
			m_bFrameEventRegistered = false;
		}
	}
	
	/**
	 * Process channel join requests
	 * @param tDelta - Time since last frame
	 */
	protected void ProcessChannelRequests(float tDelta)
	{
		// Process each request widget
		for (int i = m_aRequest.Count() - 1; i >= 0; i--)
		{
			Widget request = m_aRequest[i];
			COA_ListBoxElementComponent comp = COA_ListBoxElementComponent.Cast(request.FindHandler(COA_ListBoxElementComponent));
			
			// Check if player has joined the channel
			if (m_MenuManager.IsPlayerInChannel(comp.m_iPlayerId, comp.m_iChannelId))
			{
				request.RemoveFromHierarchy();
				m_aRequest.RemoveOrdered(i);
				continue;
			}
			
			// Handle request deletion animation
			if (comp.m_bDeleteRequest)
			{
				Widget buttonAnim = request.FindAnyWidget("ButtonAnim");
				float posX = FrameSlot.GetPosX(buttonAnim);
				
				if (posX > 500)
				{
					request.RemoveFromHierarchy();
					m_aRequest.RemoveOrdered(i);
					continue;
				}
				
				FrameSlot.SetPosX(buttonAnim, posX + tDelta * 2000);
				continue;
			}
			else if (FrameSlot.GetPosX(request.FindAnyWidget("ButtonAnim")) > 0)
			{
				// Handle request appearance animation
				Widget buttonAnim = request.FindAnyWidget("ButtonAnim");
				float posX = FrameSlot.GetPosX(buttonAnim);
				
				if (posX - tDelta * 2000 > 0)
					FrameSlot.SetPosX(buttonAnim, posX - tDelta * 2000);
				else 
					FrameSlot.SetPosX(buttonAnim, 0);
			}
			
			// Update request timer
			comp.GetProgress().SetCurrent(comp.GetProgress().GetCurrent() - tDelta);
			if (comp.GetProgress().GetCurrent() <= 0)
			{
				request.RemoveFromHierarchy();
				m_aRequest.RemoveOrdered(i);
			}
		}
	}
	
	/**
	 * Update player icons in the spectator UI
	 */
	protected void UpdatePlayerIcons()
	{
		array<RplId> comparisonRplIds = {};
		IEntity localMainEnt = SCR_PlayerController.GetLocalMainEntity();
		
		//------------------------------------------------------------------------------------------------
		// ALL LOBBY-BASED CHARACTERS
		//------------------------------------------------------------------------------------------------
		if(m_Gamemode)
		{
			foreach (COA_PlayerCharacter lobbyEntity : m_Gamemode.GetActiveCharacters())
			{	
				if (lobbyEntity && lobbyEntity != localMainEnt)
				{
					RplComponent playerRplComponent = RplComponent.Cast(lobbyEntity.FindComponent(RplComponent));
					if (!playerRplComponent)
						continue;

					RplId playerRplId = playerRplComponent.Id();
					comparisonRplIds.Insert(playerRplId);
					SetIconForEntity(lobbyEntity, playerRplId);
				};
			};
		};
		
		//------------------------------------------------------------------------------------------------
		// CLEAR ICONS THAT DONT EXIST
		//------------------------------------------------------------------------------------------------
		
		// Walk from the end so RemoveOrdered doesn't shift the indices still to be checked
		for (int index = m_aEntityIcons.Count() - 1; index >= 0; index--)
		{
			RplId rplId = m_aEntityIcons[index];
			if (rplId.IsValid() && comparisonRplIds.Contains(rplId))
				continue;

			m_aEntityIcons.RemoveOrdered(index);
			delete m_aSpectatorWidgets.Get(index);
			m_aSpectatorWidgets.RemoveOrdered(index);
			m_aSpectatorIcons.RemoveOrdered(index);
		}
		
		//------------------------------------------------------------------------------------------------
		// GROUP NATO ICONS - Create/update floating NATO group icons for all groups
		//------------------------------------------------------------------------------------------------
		UpdateGroupIcons();
	}
	
	/**
	 * Checks if an entity's icon should be shown based on faction restrictions
	 * @param entity - The entity to check
	 * @return true if the icon should be shown, false otherwise
	 */
	protected bool ShouldShowEntityIcon(IEntity entity)
	{
		if (!entity)
			return false;
		
		// Get the local spectator's faction
		int localPlayerId = SCR_PlayerController.GetLocalPlayerId();
		Faction localPlayerFaction = COA_SlottingManager.GetInstance().GetSpectatorSideFilter(localPlayerId);

		if (!localPlayerFaction)
			return true; // No slot (or an admin): show all icons
		
		// Get the entity's faction
		FactionAffiliationComponent factionComp = FactionAffiliationComponent.Cast(entity.FindComponent(FactionAffiliationComponent));
		if (!factionComp)
			return true; // If entity has no faction component, show it
		
		Faction entityFaction = factionComp.GetAffiliatedFaction();
		if (!entityFaction)
			return true; // If entity has no faction, show it
		
		// Only show entities from the same faction
		return (entityFaction == localPlayerFaction);
	}
	
	/**
	 * Set the icon for the provided entity
	 * @param entity - Entity to pass along to the icon
	 * @param entityId - EntityId to use to insert into the icon arrays
	 */
	protected void SetIconForEntity(IEntity entity, RplId entityId)
	{
		// Skip if icon already exists
		if (m_aEntityIcons.Contains(entityId))
			return;
		
		// Check faction restrictions - hide icons from other factions if enabled
		if (m_Gamemode && m_Gamemode.m_bHideOtherSpectatorFactions)
		{
			if (!ShouldShowEntityIcon(entity))
				return;
		}
		
		// Create new spectator icon
		Widget spectatorIconWidget = GetGame().GetWorkspace().CreateWidgets(
			"{68625BAD23CEE68F}UI/Spectator/SpectatorLabelIconCharacter.layout", 
			FrameWidget.Cast(GetRootWidget().FindAnyWidget("IconsFrame"))
		);
		
		COA_SpectatorLabelIconCharacter spectatorIcon = COA_SpectatorLabelIconCharacter.Cast(
			spectatorIconWidget.FindHandler(COA_SpectatorLabelIconCharacter)
		);
		
		// If the character is alive and not a spectator, let spectators spectate them
		if (!COA_EntityHelper.IsSpectator(entity))
		{
			// Give the icon a reference to this menu so its click callbacks can call SelectSpecCursorFPP/TPP directly
			spectatorIcon.SetSpectatorMenu(this);
			
			// LMB — follow in FPP (helmet cam) via direct entity reference, bypassing cursor hit-testing
			spectatorIcon.GetButton().m_OnClicked.Insert(spectatorIcon.OnLMBClicked);
		}
		
		spectatorIcon.SetEntity(entity, "Spine3");
		
		// Store references to the icon
		m_aEntityIcons.Insert(entityId);
		m_aSpectatorIcons.Insert(spectatorIcon);
		m_aSpectatorWidgets.Insert(spectatorIconWidget);
	};
	
	//=================================================================================================
	// GROUP NATO ICON METHODS
	//=================================================================================================
	
	/**
	 * Updates group NATO icons across all factions
	 * Creates new icons for groups that don't have them, removes stale ones
	 */
	protected void UpdateGroupIcons()
	{
		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		if (!slottingManager)
			return;
		
		// Collect all current group IDs across all factions
		array<int> currentGroupIds = {};
		array<SCR_AIGroup> allGroups = slottingManager.GetAllGroups();
		
		foreach (SCR_AIGroup group : allGroups)
		{
			if (!group || group.IsPrivate())
				continue;
			
			int groupId = group.GetGroupID();
			currentGroupIds.Insert(groupId);
			
			// Create icon if it doesn't exist yet
			SetIconForGroup(group, groupId);
		}
		
		// Remove group icons that no longer exist.
		// Collect IDs to remove first, then delete from highest index downward
		// so that RemoveOrdered doesn't invalidate subsequent indices.
		array<int> groupIdsToDelete = {};

		foreach (int storedGroupId : m_aGroupIconIds)
		{
			if (!currentGroupIds.Contains(storedGroupId))
				groupIdsToDelete.Insert(storedGroupId);
		}

		foreach (int idToDelete : groupIdsToDelete)
		{
			int index = m_aGroupIconIds.Find(idToDelete);
			if (index == -1)
				continue;

			m_aGroupIconIds.RemoveOrdered(index);
			delete m_aGroupIconWidgets.Get(index);
			m_aGroupIconWidgets.RemoveOrdered(index);
			m_aGroupIcons.RemoveOrdered(index);
		}
	}
	
	/**
	 * Checks if a group's icon should be shown based on faction restrictions
	 * @param group - The group to check
	 * @return true if the icon should be shown, false otherwise
	 */
	protected bool ShouldShowGroupIcon(SCR_AIGroup group)
	{
		if (!group)
			return false;
		
		// Get the local spectator's faction
		int localPlayerId = SCR_PlayerController.GetLocalPlayerId();
		Faction localPlayerFaction = COA_SlottingManager.GetInstance().GetSpectatorSideFilter(localPlayerId);

		if (!localPlayerFaction)
			return true; // No slot (or an admin): show all group icons
		
		// Get the group's faction
		Faction groupFaction = group.GetFaction();
		if (!groupFaction)
			return true; // If group has no faction, show it
		
		// Only show groups from the same faction
		return (groupFaction == localPlayerFaction);
	}
	
	/**
	 * Creates a floating NATO group icon for the specified group
	 * @param group - The SCR_AIGroup to create an icon for
	 * @param groupId - The group's unique ID
	 */
	protected void SetIconForGroup(SCR_AIGroup group, int groupId)
	{
		// Skip if icon already exists for this group
		if (m_aGroupIconIds.Contains(groupId))
			return;
		
		// Check faction restrictions - hide group icons from other factions if enabled
		if (m_Gamemode && m_Gamemode.m_bHideOtherSpectatorFactions)
		{
			if (!ShouldShowGroupIcon(group))
				return;
		}
		
		// Create new group icon widget
		Widget groupIconWidget = GetGame().GetWorkspace().CreateWidgets(
			"{B19F5B7D61B4E1C1}UI/Spectator/SpectatorLabelIconGroup.layout",
			FrameWidget.Cast(GetRootWidget().FindAnyWidget("IconsFrame"))
		);
		
		if (!groupIconWidget)
			return;
		
		COA_SpectatorLabelIconGroup groupIcon = COA_SpectatorLabelIconGroup.Cast(
			groupIconWidget.FindHandler(COA_SpectatorLabelIconGroup)
		);
		
		if (!groupIcon)
		{
			groupIconWidget.RemoveFromHierarchy();
			return;
		}
		
		groupIcon.SetGroup(group);
		
		// Store references
		m_aGroupIconIds.Insert(groupId);
		m_aGroupIcons.Insert(groupIcon);
		m_aGroupIconWidgets.Insert(groupIconWidget);
	}
	
	/**
	 * Update UI panel visibility based on cursor position
	 * @param tDelta - Time since last frame
	 */
	// Widgets looked up by name from OnMenuUpdate, cached because FindAnyWidget searches the whole tree
	protected ref map<string, Widget> m_mCachedWidgets = new map<string, Widget>();
	protected Widget m_wCachedWidgetsRoot;
	protected SCR_NotificationSenderComponent m_KillFeedSender;

	//------------------------------------------------------------------------------------------------
	//! FindAnyWidget with a per-menu cache. OnMenuUpdate looks the same widgets up every frame, and
	//! each FindAnyWidget call is a recursive search of the whole menu layout. The cache resets if
	//! m_wRoot is replaced.
	protected Widget GetCachedWidget(string name)
	{
		if (m_wCachedWidgetsRoot != m_wRoot)
		{
			m_mCachedWidgets.Clear();
			m_wCachedWidgetsRoot = m_wRoot;
		}

		Widget widget = m_mCachedWidgets.Get(name);
		if (widget)
			return widget;

		widget = m_wRoot.FindAnyWidget(name);
		if (widget)
			m_mCachedWidgets.Set(name, widget);

		return widget;
	}

	/**
	 * Slots (left), game info (far left) and VON channels (right) pop out while the cursor is over
	 * them - eased slide with hover hysteresis, shared with the briefing and AAR drawers
	 */
	protected void SetupPopOutDrawers()
	{
		if (m_wFrameSlots)
		{
			m_SlotsDrawer = new COA_HoverDrawer(m_wFrameSlots, SLOTS_DRAWER_CLOSED_X, SLOTS_DRAWER_OPEN_X);
			m_SlotsDrawer.m_OnOpenChanged.Insert(OnSlotsDrawerChanged);
		}

		if (m_wFrameChannels)
		{
			m_ChannelsDrawer = new COA_HoverDrawer(m_wFrameChannels, CHANNELS_DRAWER_CLOSED_X, CHANNELS_DRAWER_OPEN_X);
			m_ChannelsDrawer.m_OnOpenChanged.Insert(OnChannelsDrawerChanged);
		}

		if (m_wFrameGameInfo)
		{
			m_GameInfoDrawer = new COA_HoverDrawer(m_wFrameGameInfo, GAMEINFO_DRAWER_CLOSED_X, GAMEINFO_DRAWER_OPEN_X);
			m_GameInfoDrawer.m_OnOpenChanged.Insert(OnGameInfoDrawerChanged);
		}

		// Tabs start shown; their fades are driven by opacity from here on
		array<string> tabWidgets = {"SliderBGL", "ArrowL", "SliderBGR", "ArrowR", "SliderBGLL", "ArrowLL"};
		foreach (string tabWidget : tabWidgets)
		{
			Widget tab = m_wRoot.FindAnyWidget(tabWidget);
			if (!tab)
				continue;

			tab.SetVisible(true);
			tab.SetOpacity(1);
		}
	}

	protected void UpdateUIPanelVisibility(float tDelta)
	{
		if (m_SlotsDrawer)
			m_SlotsDrawer.Update(tDelta);

		if (m_ChannelsDrawer)
			m_ChannelsDrawer.Update(tDelta);

		if (m_GameInfoDrawer)
			m_GameInfoDrawer.Update(tDelta);

		if (m_HintDrawer)
			m_HintDrawer.Update(tDelta);
	}

	protected void OnSlotsDrawerChanged(bool open)
	{
		FadeDrawerTab("SliderBGL", "ArrowL", open);
	}

	protected void OnChannelsDrawerChanged(bool open)
	{
		FadeDrawerTab("SliderBGR", "ArrowR", open);
	}

	protected void OnGameInfoDrawerChanged(bool open)
	{
		FadeDrawerTab("SliderBGLL", "ArrowLL", open);
	}

	/**
	 * Fade a pop-out's edge tab out while it is open and back in when it closes
	 */
	protected void FadeDrawerTab(string sliderName, string arrowName, bool open)
	{
		float target = 1;
		if (open)
			target = 0;

		array<string> names = {sliderName, arrowName};
		foreach (string widgetName : names)
		{
			Widget tab = GetCachedWidget(widgetName);
			if (!tab)
				continue;

			WidgetAnimationOpacity fade = AnimateWidget.Opacity(tab, target, DRAWER_TAB_FADE_SPEED);
			if (fade)
				fade.SetCurve(EAnimationCurve.EASE_OUT_CUBIC);
			else
				tab.SetOpacity(target);
		}
	}
	
	/**
	 * Create a new VON channel
	 */
	void CreateChannel()
	{
		int localPlayerId = SCR_PlayerController.GetLocalPlayerId();
		string expectedChannelName = GetGame().GetPlayerManager().GetPlayerName(localPlayerId) + "'s Channel (" + localPlayerId + ")";
		string localPlayerIdStr = localPlayerId.ToString();

		// Check if player already owns an active channel - i.e. a channel bearing their name that
		// they are still actually a member of, not just a name match. A name match alone isn't
		// enough: if this client's replicated copy of m_aVONChannels is a frame behind the server
		// (e.g. right after leaving the room, before the empty-channel cleanup has replicated
		// back down), blindly matching on name would silently refuse to create a new channel with
		// no feedback at all, making it look permanently stuck.
		foreach(string channel: m_MenuManager.m_aVONChannels)
		{
			ref array<string> channelSplit = {};
			channel.Split("|", channelSplit, true);
			if (channelSplit.Get(0) != expectedChannelName)
				continue;

			if (channelSplit.Count() > 1)
			{
				ref array<string> members = {};
				channelSplit.Get(1).Split(",", members, true);
				if (members.Contains(localPlayerIdStr))
				{
					if (m_PopUpNotification)
						m_PopUpNotification.PopupMsg("You already have an active voice channel.", 5);

					return;
				}
			}

			// Name matches but the player isn't actually a member (stale/orphaned entry) -
			// don't block creation on it, keep looking/fall through.
		}

		// Create a new channel
		COA_PlayerRplToAuthorityManager.GetInstance().CreateChannel(localPlayerId);

		// Schedule radio frequency update after channel creation
		// Use a longer delay to allow server replication and channel assignment to complete
		if (!CVON_VONGameModeComponent.GetInstance())
			GetGame().GetCallqueue().CallLater(UpdateRadioFrequency, 500, false);
	}
	
	/**
	 * Toggle UI visibility
	 */
	void HideUI()
	{
		SCR_HUDManagerComponent hudManager = SCR_HUDManagerComponent.Cast(
			SCR_PlayerController.Cast(GetGame().GetPlayerController()).GetHUDManagerComponent()
		);
		
		if (m_wRoot.IsVisible())
		{
			// Hide UI
			m_wRoot.SetVisible(false);
			hudManager.GetHUDRootWidget().SetVisible(false);
		}
		else
		{
			// Show UI
			m_wRoot.SetVisible(true);
			hudManager.GetHUDRootWidget().SetVisible(true);
		}
	}
	
	/**
	 * Updates the Voice Over Network (VON) channels display in the UI
	 * Shows available channels and their members
	 */
	void UpdateChannel()
	{
		// Clear existing channels
		m_wVONChannels.Clear();
		m_mChannelHeaderIndex.Clear();
		m_mChannelPlayerRowIndex.Clear();

		PlayerManager playerManager = GetGame().GetPlayerManager();
		if (!playerManager)
			return;

		// Iterate through all available channels
		foreach(int channelIndex, string channelData: m_MenuManager.m_aVONChannels)
		{
			BuildChannelRows(channelIndex, channelData);
		}

		// Update local channel counter to match server state
		m_iLocalChannelUpdates = m_MenuManager.m_iChannelChanges;

		UpdateLocalPlayerRadioState();
	}

	/**
	 * Builds the header + player rows for a single channel, appending them at the current end of
	 * m_wVONChannels and recording their indices so a later per-player move can patch just the
	 * affected rows without reparsing/rebuilding the whole channel list.
	 * @param channelIndex Index of this channel within m_MenuManager.m_aVONChannels
	 * @param channelData Raw "ChannelName|PlayerID1,PlayerID2,..." string for this channel
	 */
	protected void BuildChannelRows(int channelIndex, string channelData)
	{
		PlayerManager playerManager = GetGame().GetPlayerManager();
		if (!playerManager)
			return;

		// Parse channel data format: "ChannelName|PlayerID1,PlayerID2,..."
		ref array<string> channelParts = {};
		channelData.Split("|", channelParts, true);

		if (channelParts.Count() == 0)
			return;

		string channelName = channelParts.Get(0);

		// Add channel to the list
		int headerIndex = m_wVONChannels.AddItemChannel(null, channelName);
		COA_ListBoxElementComponent channelComponent = m_wVONChannels.GetCRFElementComponent(headerIndex);

		if (!channelComponent)
			return;

		// Store channel ID and register join button click handler
		channelComponent.m_iChannelId = channelIndex;
		channelComponent.GetChannelButton().m_OnClicked.Insert(JoinChannelDelay);

		m_mChannelHeaderIndex.Set(channelIndex, headerIndex);
		map<int, int> playerRowIndex = new map<int, int>();
		m_mChannelPlayerRowIndex.Set(channelIndex, playerRowIndex);

		// If channel has no players, nothing more to add
		if (channelParts.Count() <= 1)
			return;

		// Parse player IDs in the channel
		ref array<string> playerIds = {};
		channelParts.Get(1).Split(",", playerIds, true);

		// Add each player in the channel to the display
		foreach(string playerIdStr: playerIds)
		{
			// Skip invalid player IDs
			if (playerIdStr.IsEmpty())
				continue;

			int playerId = playerIdStr.ToInt();

			if (!IsPlayerVisibleInChannel(playerId, channelName))
				continue;

			AppendChannelPlayerRow(channelIndex, playerId, playerManager);
		}
	}

	/**
	 * Surgical handler for COA_MenuManager's per-player channel-move notification (see
	 * COA_MenuManager.GetOnPlayerChannelChanged()): patches only the affected rows instead of
	 * reparsing/rebuilding the whole VON channel list.
	 */
	void OnPlayerChannelChanged(int playerId, int newChannelIndex, int oldChannelIndex)
	{
		bool handledFully = true;

		if (oldChannelIndex >= 0 && !RemoveChannelPlayerRow(oldChannelIndex, playerId))
			handledFully = false;

		if (newChannelIndex >= 0 && IsPlayerVisibleInChannel(playerId, GetChannelName(newChannelIndex)))
		{
			if (!AddChannelPlayerRow(newChannelIndex, playerId))
				handledFully = false;
		}

		if (playerId == SCR_PlayerController.GetLocalPlayerId())
			UpdateLocalPlayerRadioState();

		// Only suppress the structural fallback poll (OnMenuUpdate's m_iChannelChanges check) when
		// the surgical patch actually covered this change in full - e.g. NOT a brand-new channel the
		// client hasn't built a header for yet, which still needs the full UpdateChannel() rebuild.
		if (handledFully)
			m_iLocalChannelUpdates = m_MenuManager.m_iChannelChanges;
	}

	/**
	 * Removes a single player's row from a channel, if one is currently tracked there.
	 * @return False if the channel itself was never built (caller should fall back to a full rebuild)
	 */
	protected bool RemoveChannelPlayerRow(int channelIndex, int playerId)
	{
		if (!m_mChannelHeaderIndex.Contains(channelIndex))
			return false;

		if (!m_mChannelPlayerRowIndex.Contains(channelIndex))
			return true;

		map<int, int> playerRowIndex = m_mChannelPlayerRowIndex.Get(channelIndex);
		if (!playerRowIndex.Contains(playerId))
			return true;

		int rowIndex = playerRowIndex.Get(playerId);
		playerRowIndex.Remove(playerId);

		m_wVONChannels.RemoveItemRange(rowIndex, rowIndex);
		ShiftChannelIndicesAfter(rowIndex, 1);
		return true;
	}

	/**
	 * Adds a single player's row to a channel. Since the listbox is append-only, this rebuilds the
	 * channel's whole block (header + its already-tracked players, reconstructed from
	 * m_mChannelPlayerRowIndex rather than by reparsing the replicated array - see
	 * COA_MenuManager.AddPlayerToChannel for why re-parsing here would be racy) at the end of the
	 * list, plus the new player - so the channel visibly moves to the bottom on membership changes.
	 * @return False if the channel itself was never built (caller should fall back to a full rebuild)
	 */
	protected bool AddChannelPlayerRow(int channelIndex, int playerId)
	{
		if (!m_mChannelHeaderIndex.Contains(channelIndex))
			return false;

		PlayerManager playerManager = GetGame().GetPlayerManager();
		if (!playerManager)
			return true;

		map<int, int> playerRowIndex = m_mChannelPlayerRowIndex.Get(channelIndex);
		if (playerRowIndex.Contains(playerId))
			return true; // already shown

		array<int> existingPlayerIds = {};
		foreach (int existingPlayerId, int existingRowIdx : playerRowIndex)
			existingPlayerIds.Insert(existingPlayerId);

		int headerIndex = m_mChannelHeaderIndex.Get(channelIndex);
		int lastIndex = headerIndex;
		foreach (int existingRowIdx : playerRowIndex)
		{
			if (existingRowIdx > lastIndex)
				lastIndex = existingRowIdx;
		}

		string channelName = GetChannelName(channelIndex);

		m_mChannelHeaderIndex.Remove(channelIndex);
		m_mChannelPlayerRowIndex.Remove(channelIndex);
		m_wVONChannels.RemoveItemRange(headerIndex, lastIndex);
		ShiftChannelIndicesAfter(headerIndex, lastIndex - headerIndex + 1);

		int newHeaderIndex = m_wVONChannels.AddItemChannel(null, channelName);
		COA_ListBoxElementComponent channelComponent = m_wVONChannels.GetCRFElementComponent(newHeaderIndex);
		if (channelComponent)
		{
			channelComponent.m_iChannelId = channelIndex;
			channelComponent.GetChannelButton().m_OnClicked.Insert(JoinChannelDelay);
		}

		m_mChannelHeaderIndex.Set(channelIndex, newHeaderIndex);
		map<int, int> newPlayerRowIndex = new map<int, int>();
		m_mChannelPlayerRowIndex.Set(channelIndex, newPlayerRowIndex);

		foreach (int existingPlayerId : existingPlayerIds)
			AppendChannelPlayerRow(channelIndex, existingPlayerId, playerManager);

		AppendChannelPlayerRow(channelIndex, playerId, playerManager);
		return true;
	}

	/**
	 * Appends one player row at the current end of m_wVONChannels and records its index.
	 * Caller is responsible for making sure this lands within the correct channel's block.
	 */
	protected void AppendChannelPlayerRow(int channelIndex, int playerId, PlayerManager playerManager)
	{
		int playerIndex = m_wVONChannels.AddItem(
			playerManager.GetPlayerName(playerId),
			null,
			"{68D74FF57296AFFB}UI/Listbox/PlayerListboxElementVON.layout"
		);

		COA_ListBoxElementComponent playerComponent = m_wVONChannels.GetCRFElementComponent(playerIndex);
		if (playerComponent)
		{
			playerComponent.m_iPlayerId = playerId;
			playerComponent.m_bIsPlayer = true;
			SetupMuteButton(playerComponent, playerId);
		}

		m_mChannelPlayerRowIndex.Get(channelIndex).Set(playerId, playerIndex);
	}

	protected const string MUTE_BUTTON_NAME = "MuteButton";	//!< COA_IconButton in PlayerListboxElementVON.layout
	protected const string MUTED_ICON = "sound-off";		//!< wrapperUI-32 image for a muted player
	protected const string UNMUTED_ICON = "sound-on";		//!< wrapperUI-32 image for an unmuted player

	//------------------------------------------------------------------------------------------------
	//! Staff get a mute toggle on other players' rows; everyone sees the muted icon
	//! \param[in] row
	//! \param[in] playerId the row's player
	protected void SetupMuteButton(notnull COA_ListBoxElementComponent row, int playerId)
	{
		COA_IconButtonComponent button = COA_IconButtonComponent.GetIconButton(MUTE_BUTTON_NAME, row.GetRootWidget());
		if (!button)
			return;

		if (CanMuteSpectator(playerId))
		{
			button.m_OnClicked.Insert(OnMuteButtonClicked);
			COA_UIHoverEffect.AttachAuto(button.GetRootWidget());
		}
		else
		{
			button.SetEnabled(false, false);
		}

		UpdateMuteButton(button, playerId);
	}

	//------------------------------------------------------------------------------------------------
	//! True when the local player is staff and the row's player isn't
	//! \param[in] playerId the row's player
	//! \return
	protected bool CanMuteSpectator(int playerId)
	{
		COA_PermissionManager permissionManager = COA_PermissionManager.GetInstance();
		if (!permissionManager)
			return false;

		bool localStaff = SCR_Global.IsAdmin() || permissionManager.IsModerator();
		bool targetStaff = permissionManager.IsAdminOnline(playerId) || permissionManager.IsModerator(playerId);
		return localStaff && !targetStaff;
	}

	//------------------------------------------------------------------------------------------------
	//! Shown to staff who may click it, and to everyone while the player is muted
	//! \param[in] button
	//! \param[in] playerId the row's player
	protected void UpdateMuteButton(notnull COA_IconButtonComponent button, int playerId)
	{
		bool muted = m_MenuManager.IsSpectatorMuted(playerId);
		button.SetShown(muted || button.IsEnabled());
		if (muted)
			button.SetIcon(MUTED_ICON);
		else
			button.SetIcon(UNMUTED_ICON);

		button.SetActive(muted);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnMuteButtonClicked(SCR_ButtonBaseComponent button)
	{
		// The row component sits on an ancestor of the button
		Widget widget = button.GetRootWidget();
		COA_ListBoxElementComponent row;
		for (int i = 0; i < 8 && widget && !row; i++)
		{
			widget = widget.GetParent();
			if (widget)
				row = COA_ListBoxElementComponent.Cast(widget.FindHandler(COA_ListBoxElementComponent));
		}

		COA_PlayerRplToAuthorityManager authorityManager = COA_PlayerRplToAuthorityManager.GetInstance();
		if (row && authorityManager)
			authorityManager.SetSpectatorMuted(row.m_iPlayerId, !m_MenuManager.IsSpectatorMuted(row.m_iPlayerId));
	}

	//------------------------------------------------------------------------------------------------
	protected void OnSpectatorMutesChanged()
	{
		foreach (int channelIndex, map<int, int> playerRowIndex : m_mChannelPlayerRowIndex)
		{
			foreach (int playerId, int rowIndex : playerRowIndex)
			{
				COA_ListBoxElementComponent row = m_wVONChannels.GetCRFElementComponent(rowIndex);
				if (!row)
					continue;

				COA_IconButtonComponent button = COA_IconButtonComponent.GetIconButton(MUTE_BUTTON_NAME, row.GetRootWidget());
				if (button)
					UpdateMuteButton(button, playerId);
			}
		}

		// Without CVON a newly muted player's channel radio stops at once
		if (!CVON_VONGameModeComponent.GetInstance() && m_MenuManager.IsSpectatorMuted(SCR_PlayerController.GetLocalPlayerId()))
			LobbyVoNDisableDelayed();
	}

	/**
	 * After removing rows starting at removedFromIndex, every other tracked channel/player row index
	 * past that point needs to shift down by the removed count to stay accurate for future patches.
	 */
	protected void ShiftChannelIndicesAfter(int removedFromIndex, int delta)
	{
		foreach (int channelIdx, int headerIdx : m_mChannelHeaderIndex)
		{
			if (headerIdx > removedFromIndex)
				m_mChannelHeaderIndex.Set(channelIdx, headerIdx - delta);
		}

		foreach (int channelIdx, map<int, int> playerRowIndex : m_mChannelPlayerRowIndex)
		{
			array<int> playerIds = {};
			foreach (int pid, int rowIdx : playerRowIndex)
				playerIds.Insert(pid);

			foreach (int pid : playerIds)
			{
				int rowIdx = playerRowIndex.Get(pid);
				if (rowIdx > removedFromIndex)
					playerRowIndex.Set(pid, rowIdx - delta);
			}
		}
	}

	/**
	 * Resolves a channel's display name from its stable name portion of the replicated array entry.
	 * Only the name is read (never the player-list portion, which can be stale relative to a
	 * just-arrived per-player notification - see COA_MenuManager.AddPlayerToChannel).
	 */
	protected string GetChannelName(int channelIndex)
	{
		if (channelIndex < 0 || channelIndex >= m_MenuManager.m_aVONChannels.Count())
			return "";

		ref array<string> nameParts = {};
		m_MenuManager.m_aVONChannels[channelIndex].Split("|", nameParts, true);
		if (nameParts.IsEmpty())
			return "";

		return nameParts.Get(0);
	}

	/**
	 * Visibility rules for the spectator VON display: connected, "Deafen" shows only the local
	 * player, and spectator channels only show dead players. Deliberately takes the channel name
	 * (not an index) so callers control whether it comes from a stable read (see GetChannelName).
	 */
	protected bool IsPlayerVisibleInChannel(int playerId, string channelName)
	{
		PlayerManager playerManager = GetGame().GetPlayerManager();
		if (!playerManager || !playerManager.IsPlayerConnected(playerId))
			return false;

		if (playerId != SCR_PlayerController.GetLocalPlayerId() && channelName == "Deafen")
			return false;

		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		if (slottingManager)
		{
			COA_SlotData playerSlotData = slottingManager.GetPlayerSlotData(playerId);
			if (playerSlotData && !playerSlotData.GetIsDeadSlot())
				return false; // Skip alive players
		}

		return true;
	}

	/**
	 * Toggles radio power/frequency for the local player based on their current channel. Runs
	 * unconditionally after a full UpdateChannel() rebuild, and after any surgical channel change
	 * that affects the local player specifically (see OnPlayerChannelChanged).
	 */
	protected void UpdateLocalPlayerRadioState()
	{
		if (CVON_VONGameModeComponent.GetInstance())
			return;

		int localPlayerId = SCR_PlayerController.GetLocalPlayerId();
		bool isInChannel = m_MenuManager.GetChannel(localPlayerId) != 0;
		SetRadioPower(isInChannel);

		// Update radio frequency to match current channel assignment
		// This ensures the radio frequency is correct after channel changes
		if (isInChannel)
		{
			// Schedule frequency update after a small delay to ensure replication is complete
			GetGame().GetCallqueue().CallLater(UpdateRadioFrequency, 100, false);
		}
	}
	
	/**
	 * Updates the radio frequency to match the current channel assignment
	 * Called after channel changes to ensure proper frequency synchronization
	 */
	protected void UpdateRadioFrequency()
	{
		// Get the current transceiver and update its frequency
		RadioTransceiver transceiver = GetVoNTransiver();
		// The GetVoNTransiver() call automatically sets the correct frequency
		// No additional work needed here as the frequency is set in that method
	}
	
	/**
	 * Schedules channel join with a short delay to prevent UI issues
	 */
	void JoinChannelDelay()
	{
		GetGame().GetCallqueue().Call(JoinChannel);
	}
	
	/**
	 * Joins the currently selected VON channel
	 */
	void JoinChannel()
	{
		// Get the selected channel component
		COA_ListBoxElementComponent selectedComponent = m_wVONChannels.GetCRFElementComponent(m_wVONChannels.GetSelectedItem());
		if (!selectedComponent)
			return;
		
		int localPlayerId = SCR_PlayerController.GetLocalPlayerId();
		int channelId = selectedComponent.m_iChannelId;
		
		// Handle channel join through appropriate manager based on channel type
		if (channelId > 1)
		{
			// Request to join non-default channel via RPC
			Print(string.Format("[VON] Client %1 requesting to join channel %2", localPlayerId, channelId), LogLevel.NORMAL);
			COA_PlayerRplToAuthorityManager.GetInstance().RequestToJoinChannel(channelId, localPlayerId);
		}
		else
		{
			// Join default channel directly
			COA_PlayerRplToAuthorityManager.GetInstance().JoinChannel(localPlayerId, channelId);
		}
		
		if (!CVON_VONGameModeComponent.GetInstance())
		{
			// Schedule radio frequency update after channel join
			// Use a delay to allow server replication to complete
			GetGame().GetCallqueue().CallLater(UpdateRadioFrequency, 200, false);
		}
	}

	/**
	 * Selects a specific entity to spectate in true first-person (eye cam) mode - the default for
	 * left-click. Called directly from the icon's left-click handler with the known entity,
	 * bypassing cursor hit-testing which is unreliable inside button callbacks.
	 * @param entity - The entity to follow in eye-cam mode
	 */
	void SelectSpecCursor(IEntity entity)
	{
		if (!entity)
			return;

		IEntity specEntity = SCR_PlayerController.GetLocalMainEntity();
		if (!COA_EntityHelper.IsSpectator(specEntity))
			return;

		// Toggle off if already following this entity in FPP mode (helmet or eye cam)
		if (m_bFrameEventRegistered && m_eSpecEntity == entity)
		{
			m_eSpecEntity = null;
			UnregisterFrameEvent();
			return;
		};
			
		m_eSpecEntity = entity;

		m_bFrameEventRegistered = true;
		SetCameraMode(m_iCamCycle);
		UpdateCameraModeButtonsUI();
	}
	
	/**
	 * Called only on GetOnSlotChanged events. Closes the spectator menu and inserts the local player
	 * if the slot that just changed now belongs to them and is not a dead slot.
	 * Checking the specific changed slot (rather than IsPlayerInASlot) ensures only the slotted
	 * player's own client reacts, not every spectator who happens to be in a live slot.
	 */
	protected void OnSlotChangedCheckAutoInsert()
	{
		if (!m_Gamemode || m_Gamemode.m_GamemodeState != COA_EGamemodeState.GAME)
			return;

		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		int changedSlotId = slottingManager.GetLastChangedSlotId();
		if (changedSlotId <= 0)
			return;

		COA_SlotData changedSlot = slottingManager.GetSlotData(changedSlotId);
		if (!changedSlot)
			return;

		int localPlayerId = SCR_PlayerController.GetLocalPlayerId();
		if (changedSlot.GetSlotCurrentPlayerId() == localPlayerId && !changedSlot.GetIsDeadSlot())
		{
			GetGame().GetMenuManager().CloseMenuByPreset(ChimeraMenuPreset.COA_SpectatorMenu);
			COA_PlayerRplToAuthorityManager.GetInstance().RequestInitilizePlayer(localPlayerId);
		}
	}

	/**
	 * Selects BLUFOR faction for display
	 */
	void SelectFactionBlufor()
	{
		m_fSelectedFaction = GetGame().GetFactionManager().GetFactionByKey("BLUFOR");
		UpdateSlots();
	}
	
	/**
	 * Selects OPFOR faction for display
	 */
	void SelectFactionOpfor()
	{
		m_fSelectedFaction = GetGame().GetFactionManager().GetFactionByKey("OPFOR");
		UpdateSlots();
	}
	
	/**
	 * Selects INDFOR faction for display
	 */
	void SelectFactionIndfor()
	{
		m_fSelectedFaction = GetGame().GetFactionManager().GetFactionByKey("INDFOR");
		UpdateSlots();
	}
	
	/**
	 * Selects Civilian faction for display
	 */
	void SelectFactionCiv()
	{
		m_fSelectedFaction = GetGame().GetFactionManager().GetFactionByKey("CIV");
		UpdateSlots();
	}
	
	/**
	 * Initializes slot counters for all factions
	 * Counts total and alive slots for each faction
	 */
	void InitSlots()
	{
		// Get all slots from the slotting manager
		map<int, ref COA_SlotData> slotMap = COA_SlottingManager.GetInstance().GetSlotMap();
		
		// Process each slot to count by faction
		foreach (int slotId, COA_SlotData slotData : slotMap)
		{
			// Skip locked or empty slots
			if(slotData.GetIsLockedSlot() || slotData.GetSlotCurrentPlayerId() == 0)
				continue;
			
			// Update counters based on faction
			string factionKey = slotData.GetSlotFactionKey();
			bool isAlive = !slotData.GetIsDeadSlot();
			
			if (factionKey == "BLUFOR")
			{
				m_iBluforSlots++;
				if(isAlive) 
					m_iAliveBluforSlots++;
			}
			else if (factionKey == "OPFOR")
			{
				m_iOpforSlots++;
				if(isAlive) 
					m_iAliveOpforSlots++;
			}
			else if (factionKey == "INDFOR")
			{
				m_iIndforSlots++;
				if(isAlive) 
					m_iAliveIndforSlots++;
			}
			else if (factionKey == "CIV")
			{
				m_iCivSlots++;
				if(isAlive) 
					m_iAliveCivSlots++;
			}
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void QueueUpdateSlots()
	{
		m_bSlotsDirty = true;
	}
	
	/**
	 * Updates the UI to display slots for the selected faction
	 * Shows faction flags, player counts, and player lists by group
	 */
	void UpdateSlots()
	{
		// Reset faction counters
		m_iBluforSlots = 0;
		m_iOpforSlots = 0;
		m_iIndforSlots = 0;
		m_iCivSlots = 0;
		m_iAliveBluforSlots = 0;
		m_iAliveOpforSlots = 0;
		m_iAliveIndforSlots = 0;
		m_iAliveCivSlots = 0;

		// Clear player slots list
		m_wPlayerSlots.Clear();
		m_mGroupHeaderIndex.Clear();
		m_mGroupSlotIndices.Clear();

		// Initialize slot counters
		InitSlots();

		// Update faction UI elements
		UpdateFactionUI("BLUFOR", m_wRoot.FindAnyWidget("BLUButton"),
			m_wRoot.FindAnyWidget("BLUFlag"), m_wRoot.FindAnyWidget("BLURatio"),
			m_iAliveBluforSlots, m_iBluforSlots);

		UpdateFactionUI("OPFOR", m_wRoot.FindAnyWidget("OPFButton"),
			m_wRoot.FindAnyWidget("OPFFlag"), m_wRoot.FindAnyWidget("OPFRatio"),
			m_iAliveOpforSlots, m_iOpforSlots);

		UpdateFactionUI("INDFOR", m_wRoot.FindAnyWidget("INDButton"),
			m_wRoot.FindAnyWidget("INDFlag"), m_wRoot.FindAnyWidget("INDRatio"),
			m_iAliveIndforSlots, m_iIndforSlots);

		UpdateFactionUI("CIV", m_wRoot.FindAnyWidget("CIVButton"),
			m_wRoot.FindAnyWidget("CIVFlag"), m_wRoot.FindAnyWidget("CIVRatio"),
			m_iAliveCivSlots, m_iCivSlots);

		array<SCR_AIGroup> factionGroups = {};

		if (m_fSelectedFaction)
			factionGroups = COA_SlottingManager.GetInstance().GetAllGroups(m_fSelectedFaction.GetFactionKey());

		if (factionGroups.IsEmpty())
			return;

		// Process each group and its players
		foreach(SCR_AIGroup group : factionGroups)
		{
			// Skip private groups
			if(group.IsPrivate())
				continue;

			BuildGroupRows(group);
		}
	}

	/**
	 * Builds (or rebuilds, if called via RebuildGroupRows) the header + slot rows for a single group,
	 * appending them at the current end of m_wPlayerSlots and recording their indices in
	 * m_mGroupHeaderIndex/m_mGroupSlotIndices so a later per-slot change can patch just this group.
	 * @param group The group to build rows for
	 */
	protected void BuildGroupRows(SCR_AIGroup group)
	{
		map<int, ref COA_SlotData> slotMap = COA_SlottingManager.GetInstance().GetSlotMap();

		int playersInGroup = 0;
		int deadPlayersInGroup = 0;

		// Add group to the player slots UI
		int groupIndex = m_wPlayerSlots.AddItemSpecGroup(null, group);
		COA_ListBoxElementComponent groupComponent = m_wPlayerSlots.GetCRFElementComponent(groupIndex);

		if (groupComponent)
		{
			// Set group colors and icon
			Color factionColor = group.GetFaction().GetFactionColor();
			groupComponent.GetGroupUnderline().SetColor(factionColor);

			if(group.GetFaction().GetFactionKey() == "INDFOR")
				groupComponent.GetGroupIcon().SetColor(factionColor);

			groupComponent.GetGroupIcon().LoadImageFromSet(0, SCR_Faction.Cast(group.GetFaction()).GetGroupFlagImageSet(), group.GetGroupFlag());
		}

		// Get group ID
		RplId groupId = 0;
		RplComponent groupRplComp = RplComponent.Cast(group.FindComponent(RplComponent));
		if (groupRplComp)
		{
			groupId = groupRplComp.Id();
		}

		array<int> slotIndices = {};

		// Process all slots in this group
		foreach(int slotId, COA_SlotData slotData : slotMap)
		{
			// Skip slots that don't belong to this group/faction
			if (slotData.GetSlotCurrentGroup() != groupId ||
				slotData.GetIsLockedSlot() ||
				slotData.GetSlotCurrentPlayerId() == 0 ||
				GetGame().GetFactionManager().GetFactionByKey(slotData.GetSlotFactionKey()) != m_fSelectedFaction)
				continue;

			// Count dead players
			if (slotData.GetIsDeadSlot())
			{
				deadPlayersInGroup++;
				continue;
			}

			// Skip locked slots
			if(slotData.GetIsLockedSlot() && slotData.GetSlotCurrentPlayerId() <= 0)
				continue;

			// Add slot to the UI
			int slotIndex = m_wPlayerSlots.AddItemSpecSlot(null, slotId);
			COA_ListBoxElementComponent slotComponent = m_wPlayerSlots.GetCRFElementComponent(slotIndex);
			slotIndices.Insert(slotIndex);

			// Count occupied slots
			if (slotData.GetSlotCurrentPlayerId() > 0)
				playersInGroup++;

			// Add click handler for spectating
			if (slotComponent && slotComponent.GetSlotButton())
			{
				slotComponent.GetSlotButton().m_OnClicked.Insert(SelectSpecDelay);
			}

			// Set player name if slot is occupied
			if (slotData.GetSlotCurrentPlayerId() > 0 && slotComponent)
			{
				PlayerManager playerManager = GetGame().GetPlayerManager();
				if (playerManager)
				{
					slotComponent.SetPlayerText(playerManager.GetPlayerName(slotData.GetSlotCurrentPlayerId()));

					// Show disconnected indicator if player is no longer connected
					if (!playerManager.IsPlayerConnected(slotData.GetSlotCurrentPlayerId()))
					{
						slotComponent.GetDisconnectWidget().SetVisible(true);
					}
				}
			}
		}

		// Remove empty groups; only track groups that actually have visible rows, so a later
		// per-slot change knows there's nothing to remove before rebuilding.
		if (playersInGroup == 0)
		{
			m_wPlayerSlots.RemoveItem(groupIndex);
		}
		else
		{
			m_mGroupHeaderIndex.Set(group, groupIndex);
			m_mGroupSlotIndices.Set(group, slotIndices);
		}
	}

	/**
	 * Surgical handler for COA_SlottingManager's per-slot player-ID change invoker (see
	 * COA_SlottingManager.GetOnSlotChanged()): patches only the affected group's rows instead of
	 * rebuilding the entire slot list.
	 */
	void OnSlotPlayerIdChanged()
	{
		int slotId = COA_SlottingManager.GetInstance().GetLastChangedSlotId();
		COA_SlotData slotData = COA_SlottingManager.GetInstance().GetSlotData(slotId);
		if (!slotData)
			return;

		// Not the currently-displayed faction — nothing visible is affected.
		if (GetGame().GetFactionManager().GetFactionByKey(slotData.GetSlotFactionKey()) != m_fSelectedFaction)
			return;

		SCR_AIGroup group = COA_EntityHelper.GetGroupFromRplId(slotData.GetSlotCurrentGroup());
		if (!group || group.IsPrivate())
			return;

		RebuildGroupRows(group);
	}

	/**
	 * Removes a group's existing rows (if any are currently tracked/visible) and rebuilds them,
	 * freshly appended at the end of the list — the engine's listbox widgets are append-only, so a
	 * changed group's rows land at the end rather than back in their original position.
	 * @param group The group whose rows should be refreshed
	 */
	protected void RebuildGroupRows(SCR_AIGroup group)
	{
		if (m_mGroupHeaderIndex.Contains(group))
		{
			int headerIndex = m_mGroupHeaderIndex.Get(group);
			array<int> slotIndices = m_mGroupSlotIndices.Get(group);

			int lastIndex = headerIndex;
			if (slotIndices && !slotIndices.IsEmpty())
				lastIndex = slotIndices[slotIndices.Count() - 1];

			int removedCount = lastIndex - headerIndex + 1;

			m_mGroupHeaderIndex.Remove(group);
			m_mGroupSlotIndices.Remove(group);

			m_wPlayerSlots.RemoveItemRange(headerIndex, lastIndex);
			ShiftGroupIndicesAfter(headerIndex, removedCount);
		}

		BuildGroupRows(group);
	}

	/**
	 * After removing rows starting at removedFromIndex, every other tracked group's row indices
	 * past that point need to shift down by the removed count to stay accurate for future patches.
	 */
	protected void ShiftGroupIndicesAfter(int removedFromIndex, int delta)
	{
		foreach (SCR_AIGroup otherGroup, int headerIdx : m_mGroupHeaderIndex)
		{
			if (headerIdx > removedFromIndex)
				m_mGroupHeaderIndex.Set(otherGroup, headerIdx - delta);
		}

		foreach (SCR_AIGroup otherGroup, array<int> slotIndices : m_mGroupSlotIndices)
		{
			for (int i = 0; i < slotIndices.Count(); i++)
			{
				if (slotIndices[i] > removedFromIndex)
					slotIndices[i] = slotIndices[i] - delta;
			}
		}
	}

	/**
	 * Helper method to update a single faction's UI elements
	 * @param factionKey - The faction key (e.g., "BLUFOR", "OPFOR")
	 * @param buttonWidget - Button widget for this faction
	 * @param flagWidget - Flag image widget for this faction
	 * @param ratioWidget - Text widget showing player count ratio
	 * @param aliveCount - Number of alive players in faction
	 * @param totalCount - Total number of players in faction
	 */
	protected void UpdateFactionUI(string factionKey, 
		Widget buttonWidget, Widget flagWidget, Widget ratioWidget, int aliveCount, int totalCount)
	{
		// Skip if faction is not valid
		if (!COA_SlottingManager.GetInstance().IsFactionValid(factionKey))
			return;
			
		// Show faction button
		if (buttonWidget)
			buttonWidget.SetVisible(true);
		
		// Determine faction icon (resolved once per faction - it cannot change mid-mission)
		ResourceName iconPath;
		if (!m_mFactionIconCache.Find(factionKey, iconPath))
		{
			// Try to get icon from gearscript first
			ResourceName gearScriptResource = COA_Gamemode.GetInstance().GetGearScriptResource(factionKey);
			if (!gearScriptResource.IsEmpty())
			{
				COA_GearScriptConfig gearConfig = COA_GearScriptConfig.Cast(
					BaseContainerTools.CreateInstanceFromContainer(
						BaseContainerTools.LoadContainer(gearScriptResource).GetResource().ToBaseContainer()
					)
				);

				if (gearConfig && !gearConfig.m_FactionIcon.IsEmpty())
				{
					iconPath = gearConfig.m_FactionIcon;
				}
			}

			// Fallback to default faction flag
			if (iconPath.IsEmpty())
			{
				SCR_Faction faction = SCR_Faction.Cast(GetGame().GetFactionManager().GetFactionByKey(factionKey));
				if (faction)
					iconPath = faction.GetFactionFlag();
			}

			m_mFactionIconCache.Set(factionKey, iconPath);
		}

		// Set flag image (only when it changed) and player count ratio
		ImageWidget flagImage = ImageWidget.Cast(flagWidget);
		if (flagImage && !iconPath.IsEmpty() && m_mLoadedFactionFlag.Get(factionKey) != iconPath)
		{
			flagImage.LoadImageTexture(0, iconPath);
			m_mLoadedFactionFlag.Set(factionKey, iconPath);
		}
			
		TextWidget ratioText = TextWidget.Cast(ratioWidget);
		if (ratioText)
			ratioText.SetText(aliveCount.ToString() + "/" + totalCount.ToString());
	}
	
	/**
	 * Schedules the spectator selection with a small delay
	 * This prevents potential UI issues from immediate execution
	 */
	void SelectSpecDelay()
	{
		// Use a short delay to allow UI to update before selection occurs
		GetGame().GetCallqueue().Call(SelectSpec);
	}
	
	/**
	 * Selects an entity to spectate based on the currently selected slot in the player list
	 * This allows the player to view the game from another player's perspective
	 */
	void SelectSpec()
	{
		// Get the component for the selected item in the player slots list
		COA_ListBoxElementComponent selectedComponent = COA_ListBoxElementComponent.Cast(
			m_wPlayerSlots.GetElementComponent(m_wPlayerSlots.GetSelectedItem())
		);
		
		// Return if no valid slot is selected
		if (!selectedComponent || selectedComponent.m_iSlotId == 0)
			return;
		
		// Get slot data from the slotting manager
		COA_SlotData slotData = COA_SlottingManager.GetInstance().GetSlotData(selectedComponent.m_iSlotId);
		if (!slotData)
			return;
		
		// Check if faction-based spectator restriction is enabled
		if (m_Gamemode && m_Gamemode.m_bHideOtherSpectatorFactions)
		{
			int localPlayerId = SCR_PlayerController.GetLocalPlayerId();
			Faction localPlayerFaction = COA_SlottingManager.GetInstance().GetSpectatorSideFilter(localPlayerId);
			Faction targetFaction = GetGame().GetFactionManager().GetFactionByKey(slotData.GetSlotFactionKey());
			
			// Prevent spectating players from other factions
			if (localPlayerFaction && targetFaction && localPlayerFaction != targetFaction)
				return;
		}
		
		// Find the entity associated with the slot and set it as the spectator target
		RplComponent rplComponent = RplComponent.Cast(Replication.FindItem(slotData.GetSlotCurrentCharacter()));
		if (rplComponent)
		{
			FollowEntity(rplComponent.GetEntity());
		}
		else
		{
			// Not streamed in here: drop the current follow so the server's camera move isn't
			// overridden by the camera staying on rails to the previous player
			FollowEntity(null);
			int playerId = SCR_PlayerController.GetLocalPlayerId();
			COA_PlayerRplToAuthorityManager.GetInstance().MoveSpecCamToSlot(selectedComponent.m_iSlotId, playerId);
		}
	}
	
	/**
	 * Initializes the menu when it's first created
	 * Sets up root widget and map references
	 */
	override void OnMenuInit()
	{		
		// Call parent class initialization
		super.OnMenuInit();

		// Store reference to the root widget
		m_wRoot = GetRootWidget();
		
		// Initialize map entity if not already done
		if (!m_MapEntity)
		{
			m_MapEntity = SCR_MapEntity.GetMapInstance();
		}
		
		// Hide the map frame initially
		Widget mapFrame = m_wRoot.FindAnyWidget("MapFrame");
		if (mapFrame)
		{
			mapFrame.SetVisible(false);
		}
	}
	
	/**
	 * Performs cleanup when the menu is closed
	 * Unregisters event handlers and resets game state
	 */
	override void OnMenuClose()
	{
		if (m_UIPolish)
		{
			m_UIPolish.Cleanup();
			m_UIPolish = null;
		}

		StopRadioListening();
		GetGame().GetCallqueue().Remove(TryAutoFollowSquad);

		// Close our map with the menu (U to the slotting menu, or a respawn, with the map up). Left
		// open, SCR_MapEntity stays "open" with its root gone: the map UI components keep running and
		// the scripted map markers were rebuilt on the workspace root, over every menu, eating clicks
		// (CRF #1110, #1744, #1745). Only our own map, as the respawn menu does.
		Widget ourMapRoot = m_wMapFrame;
		if (m_MapEntity && m_MapEntity.IsOpen() && ourMapRoot && m_MapEntity.GetMapMenuRoot() == ourMapRoot)
			CloseMap();

		// Call parent class cleanup
		super.OnMenuClose();
		
		// Unregister spectator camera frame event
		UnregisterFrameEvent();
		
		// Unregister from slotting updates
		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		if (slottingManager)
		{
			slottingManager.GetOnSlottingUpdate().Remove(QueueUpdateSlots);
			slottingManager.GetOnSlotChanged().Remove(OnSlotPlayerIdChanged);
			slottingManager.GetOnSlotChanged().Remove(OnSlotChangedCheckAutoInsert);
		}

		// Unregister from VON channel updates
		if (m_MenuManager)
		{
			m_MenuManager.GetOnPlayerChannelChanged().Remove(OnPlayerChannelChanged);
			m_MenuManager.GetOnSpectatorMutesChanged().Remove(OnSpectatorMutesChanged);
		}
		
		// Remove all action listeners
		InputManager inputManager = GetGame().GetInputManager();
		if (inputManager)
		{
			if (!CVON_VONGameModeComponent.GetInstance())
			{
				inputManager.RemoveActionListener("VONDirect", EActionTrigger.DOWN, Action_VONon);
				inputManager.RemoveActionListener("VONDirect", EActionTrigger.UP, Action_VONOff);
			}
			inputManager.RemoveActionListener("ChatToggle", EActionTrigger.DOWN, Action_OnCOA_ChatToggleAction);
			inputManager.RemoveActionListener("MenuBack", EActionTrigger.DOWN, Action_Exit);
			inputManager.RemoveActionListener("GadgetMap", EActionTrigger.DOWN, Action_ToggleMap);
			inputManager.RemoveActionListener("ManualCameraTeleport", EActionTrigger.DOWN, Action_ManualCameraTeleport);
			inputManager.RemoveActionListener("EditorToggleUI", EActionTrigger.DOWN, HideUI);
			inputManager.RemoveActionListener("COA_ShowDamageReport", EActionTrigger.DOWN, Action_ToggleDamageReport);
			inputManager.RemoveActionListener("COA_SpecNVG", EActionTrigger.DOWN, ToggleNVGs);
			inputManager.RemoveActionListener("COA_SpecToggleCamMode", EActionTrigger.DOWN, ToggleCameraMode);
			inputManager.RemoveActionListener("COA_SpecKillTeleport", EActionTrigger.DOWN, Action_TeleportToKill);
		inputManager.RemoveActionListener("COA_SpecFollowSquad", EActionTrigger.DOWN, Action_FollowSquad);
		inputManager.RemoveActionListener("COA_SpecRespawnMenu", EActionTrigger.DOWN, Action_ChooseSpawn);
		inputManager.RemoveActionListener("COA_SpecNextPlayer", EActionTrigger.DOWN, Action_NextPlayer);
		inputManager.RemoveActionListener("COA_SpecPrevPlayer", EActionTrigger.DOWN, Action_PrevPlayer);
		inputManager.RemoveActionListener("COA_SpecToggleNames", EActionTrigger.DOWN, Action_ToggleNames);
		m_aKillFeed.Clear();
		}
		
		ForceNVGsOff();
		
		// Restore workspace opacity if it was set to 0
		WorkspaceWidget workspace = GetGame().GetWorkspace();
		if (workspace && workspace.GetOpacity() == 0)
		{
			workspace.SetOpacity(1);
		}
		
		// Reset kill feed type to default
		SCR_NotificationSenderComponent sender = SCR_NotificationSenderComponent.Cast(
			GetGame().GetGameMode().FindComponent(SCR_NotificationSenderComponent)
		);
		if (sender)
			sender.SetKillFeedTypeNoneLocal();
	}
	
	/**
	 * Opens the player list when the scoreboard key is pressed
	 */
	protected static void OnShowPlayerList()
	{
		ArmaReforgerScripted.OpenPlayerList();
	}
	
	/**
	 * Called when any notification is received locally.
	 * For killfeed notifications, resolves and stores the victim's world position
	 * so Action_TeleportToKill can jump to it.
	 */
	protected void OnKillfeedNotification(SCR_NotificationData data)
	{
		int id = data.GetID();
		if (id != ENotification.PLAYER_DIED &&
			id != ENotification.PLAYER_KILLED_PLAYER &&
			id != ENotification.AI_KILLED_PLAYER &&
			id != ENotification.POSSESSED_AI_DIED &&
			id != ENotification.POSSESSED_AI_KILLED_PLAYER &&
			id != ENotification.POSSESSED_AI_KILLED_POSSESSED_AI &&
			id != ENotification.AI_KILLED_POSSESSED_AI)
			return;

		// Force the display data to resolve the entity position into the notification data
		SCR_NotificationDisplayData displayData = data.GetDisplayData();
		if (displayData)
			displayData.SetPosition(data);

		vector pos;
		data.GetPosition(pos);
		if (pos != vector.Zero)
			m_vLastKillPosition = pos;

		AddKillFeedEntry(data, pos);
	}

	//------------------------------------------------------------------------------------------------
	// Kill feed
	//------------------------------------------------------------------------------------------------

	//------------------------------------------------------------------------------------------------
	protected void AddKillFeedEntry(SCR_NotificationData data, vector position)
	{
		if (!m_wKillFeedList)
			m_wKillFeedList = VerticalLayoutWidget.Cast(m_wRoot.FindAnyWidget("KillFeedList"));
		if (!m_wKillFeedList)
			return;

		string killText;
		string pillFactionKey;
		int param1, param2;
		data.GetParams(param1, param2);
		int id = data.GetID();
		if (id == ENotification.PLAYER_KILLED_PLAYER)
		{
			killText = string.Format("%1  <color rgba='120,128,148,255'>›</color>  %2", ColoredPlayerName(param1), ColoredPlayerName(param2));
			pillFactionKey = GetPlayerFactionKey(param2);
		}
		else if (id == ENotification.PLAYER_DIED)
		{
			killText = string.Format("%1  <color rgba='120,128,148,255'>died</color>", ColoredPlayerName(param1));
			pillFactionKey = GetPlayerFactionKey(param1);
		}
		else
		{
			killText = data.GetText();
		}

		if (killText.IsEmpty())
			return;

		Widget row = GetGame().GetWorkspace().CreateWidgets(KILL_FEED_ROW_LAYOUT, m_wKillFeedList);
		if (!row)
			return;

		RichTextWidget textWidget = RichTextWidget.Cast(row.FindAnyWidget("KillText"));
		if (textWidget)
			textWidget.SetText(killText);

		Widget pill = row.FindAnyWidget("KillPill");
		if (pill)
			pill.SetColor(GetFactionAccent(pillFactionKey));

		SCR_ButtonComponent button = SCR_ButtonComponent.Cast(row.FindHandler(SCR_ButtonComponent));
		if (button && position != vector.Zero)
			button.m_OnClicked.Insert(OnKillFeedRowClicked);

		// Fading marker on the spectator map and in the world, in the victim's faction colour
		COA_SpectatorMapOverlay.RecordKill(position, GetFactionAccent(pillFactionKey));
		if (m_WorldMarkers)
			m_WorldMarkers.AddKill(position, GetFactionAccent(pillFactionKey));

		COA_SpecKillFeedEntry entry = new COA_SpecKillFeedEntry();
		entry.m_wRow = row;
		entry.m_vPosition = position;
		m_aKillFeed.Insert(entry);

		while (m_aKillFeed.Count() > KILL_FEED_MAX)
			RemoveKillFeedEntry(0);
	}

	//------------------------------------------------------------------------------------------------
	protected void RemoveKillFeedEntry(int index)
	{
		if (!m_aKillFeed.IsIndexValid(index))
			return;

		if (m_aKillFeed[index].m_wRow)
			m_aKillFeed[index].m_wRow.RemoveFromHierarchy();

		m_aKillFeed.RemoveOrdered(index);
	}

	//------------------------------------------------------------------------------------------------
	protected void UpdateKillFeed(float elapsed)
	{
		for (int i = m_aKillFeed.Count() - 1; i >= 0; i--)
		{
			COA_SpecKillFeedEntry entry = m_aKillFeed[i];
			entry.m_fAge += elapsed;
			if (entry.m_fAge > KILL_FEED_LIFETIME || !entry.m_wRow)
			{
				RemoveKillFeedEntry(i);
				continue;
			}

			TextWidget age = TextWidget.Cast(entry.m_wRow.FindAnyWidget("KillAge"));
			if (!age)
				continue;

			int seconds = entry.m_fAge;
			if (seconds < 5)
				age.SetText("now");
			else if (seconds < 60)
				age.SetText(string.Format("%1s", seconds));
			else
				age.SetText(string.Format("%1m", seconds / 60));
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Jump the free camera to where that kill happened
	protected void OnKillFeedRowClicked(SCR_ButtonBaseComponent button)
	{
		if (!button)
			return;

		foreach (COA_SpecKillFeedEntry entry : m_aKillFeed)
		{
			if (entry.m_wRow != button.GetRootWidget())
				continue;

			if (m_eSpecEntity)
			{
				m_eSpecEntity = null;
				UnregisterFrameEvent();
			}

			MoveCamera(entry.m_vPosition);
			return;
		}
	}

	//------------------------------------------------------------------------------------------------
	protected string GetPlayerFactionKey(int playerId)
	{
		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		if (!slottingManager || playerId <= 0)
			return "";

		Faction faction = slottingManager.GetPlayerSlotFaction(playerId, true);
		if (!faction)
			return "";

		return faction.GetFactionKey();
	}

	//------------------------------------------------------------------------------------------------
	protected Color GetFactionAccent(string factionKey)
	{
		switch (factionKey)
		{
			case "BLUFOR": return Color.FromSRGBA(64, 150, 255, 255);
			case "OPFOR": return Color.FromSRGBA(232, 80, 80, 255);
			case "INDFOR": return Color.FromSRGBA(92, 196, 128, 255);
			case "CIV": return Color.FromSRGBA(176, 120, 220, 255);
		}

		return Color.FromSRGBA(169, 180, 204, 255);
	}

	//------------------------------------------------------------------------------------------------
	//! Player name in their faction's colour, for rich text
	protected string ColoredPlayerName(int playerId)
	{
		string name = GetGame().GetPlayerManager().GetPlayerName(playerId);
		if (name.IsEmpty())
			name = "Unknown";

		string rgba = "239,242,247,255";
		switch (GetPlayerFactionKey(playerId))
		{
			case "BLUFOR": rgba = "64,150,255,255"; break;
			case "OPFOR": rgba = "232,80,80,255"; break;
			case "INDFOR": rgba = "92,196,128,255"; break;
			case "CIV": rgba = "176,120,220,255"; break;
		}

		return string.Format("<color rgba='%1'><b>%2</b></color>", rgba, name);
	}

	//------------------------------------------------------------------------------------------------
	// Key hints
	//------------------------------------------------------------------------------------------------

	//------------------------------------------------------------------------------------------------
	//! Bottom bar listing the spectator shortcuts with the player's own key glyphs
	protected void SetupKeyHints()
	{
		RichTextWidget hints = RichTextWidget.Cast(m_wRoot.FindAnyWidget("KeyHintText"));
		if (!hints)
			return;

		string separator = "      ";
		string text = "<action name='COA_SpecPrevPlayer'/><action name='COA_SpecNextPlayer'/> Switch player";
		text += separator + "<action name='COA_SpecFollowSquad'/> Follow squad";
		text += separator + "<action name='COA_SpecToggleCamMode'/> Camera";
		text += separator + "<action name='COA_SpecKillTeleport'/> Last kill";
		text += separator + "<action name='COA_ShowDamageReport'/> Damage report";
		text += separator + "<action name='COA_SpecNVG'/> NVG";
		text += separator + "<action name='COA_SpecToggleNames'/> Names";
		text += separator + "<action name='GadgetMap'/> Map";
		text += separator + "<action name='EditorToggleUI'/> Hide UI";
		hints.SetText(text);

		Widget bar = m_wRoot.FindAnyWidget("KeyHintBar");
		if (bar && !m_HintDrawer)
		{
			m_HintDrawer = new COA_HoverDrawer(bar, HINT_DRAWER_CLOSED_Y, HINT_DRAWER_OPEN_Y);
			m_HintDrawer.SetVertical(true);
			m_HintDrawer.SetClosedHitArea(bar.FindAnyWidget("KeyHintTab"));
		}
	}

	//------------------------------------------------------------------------------------------------
	// Target switching
	//------------------------------------------------------------------------------------------------

	//------------------------------------------------------------------------------------------------
	void Action_NextPlayer()
	{
		CyclePlayer(1);
	}

	//------------------------------------------------------------------------------------------------
	void Action_PrevPlayer()
	{
		CyclePlayer(-1);
	}

	//------------------------------------------------------------------------------------------------
	//! Cycle player names above heads: when close -> always shown -> hidden
	void Action_ToggleNames()
	{
		COA_ESpecNameMode mode = COA_SpectatorLabelIconCharacter.CycleNameMode();

		if (!m_PopUpNotification)
			return;

		if (mode == COA_ESpecNameMode.ALWAYS)
			m_PopUpNotification.PopupMsg("Player names: always shown", 2);
		else if (mode == COA_ESpecNameMode.HIDDEN)
			m_PopUpNotification.PopupMsg("Player names: hidden", 2);
		else
			m_PopUpNotification.PopupMsg("Player names: when close", 2);
	}

	//------------------------------------------------------------------------------------------------
	//! Follow the next / previous living slotted player in slot order, respecting the mission's
	//! "hide other spectator factions" setting
	protected void CyclePlayer(int direction)
	{
		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		if (!slottingManager)
			return;

		Faction localFaction;
		if (m_Gamemode && m_Gamemode.m_bHideOtherSpectatorFactions)
			localFaction = slottingManager.GetSpectatorSideFilter(SCR_PlayerController.GetLocalPlayerId());

		array<int> playerIds = {};
		GetGame().GetPlayerManager().GetPlayers(playerIds);

		array<IEntity> targets = {};
		array<int> order = {};
		foreach (int playerId : playerIds)
		{
			COA_SlotData slotData = slottingManager.GetPlayerSlotData(playerId);
			if (!slotData || slotData.GetIsDeadSlot())
				continue;

			if (localFaction && slotData.GetSlotFactionKey() != localFaction.GetFactionKey())
				continue;

			IEntity character = COA_EntityHelper.GetEntityFromRplId(slotData.GetSlotCurrentCharacter());
			if (!character || !COA_DamageHelper.CheckIfEntityAlive(character) || COA_EntityHelper.IsSpectator(character))
				continue;

			// Insert sorted by slot id so the cycle follows the ORBAT
			int slotId = slottingManager.GetPlayerSlotID(playerId);
			int at = order.Count();
			for (int i = 0; i < order.Count(); i++)
			{
				if (slotId < order[i])
				{
					at = i;
					break;
				}
			}

			order.InsertAt(slotId, at);
			targets.InsertAt(character, at);
		}

		if (targets.IsEmpty())
			return;

		int count = targets.Count();
		int current = targets.Find(m_eSpecEntity);
		int next;
		if (current < 0)
		{
			if (direction > 0)
				next = 0;
			else
				next = count - 1;
		}
		else
		{
			next = (current + direction + count) % count;
		}

		FollowEntity(targets[next]);
	}

	/**
	 * Follows a living member of the player's own squad; pressing again cycles to the next one
	 */
	void Action_FollowSquad()
	{
		array<IEntity> squadmates = {};
		array<int> squadmateIds = {};
		if (!GetLivingSquadmates(squadmates, squadmateIds))
		{
			ShowFollowSquadMessage("Follow squad: you aren't in a squad");
			return;
		}

		if (squadmates.IsEmpty())
		{
			ShowFollowSquadMessage("Follow squad: no living squadmates");
			return;
		}

		// Continue from whoever is being followed now, so repeated presses walk the squad
		int next = 0;
		int current = squadmates.Find(m_eSpecEntity);
		if (current >= 0)
			next = (current + 1) % squadmates.Count();

		FollowEntity(squadmates[next]);
		m_SquadFollowTarget = squadmates[next];
		m_fSquadFollowDeadTime = 0;
		ShowFollowSquadMessage(string.Format("Following %1 (%2/%3)", GetGame().GetPlayerManager().GetPlayerName(squadmateIds[next]), next + 1, squadmates.Count()));
	}

	//------------------------------------------------------------------------------------------------
	//! Living, streamed-in members of the local player's squad (not the player), in slot order.
	//! The squad comes from the slot's group ID - the group entity itself isn't needed (and isn't
	//! guaranteed to exist on this client once its members have died or been moved around).
	//! \return false when the player isn't in a squad
	protected bool GetLivingSquadmates(notnull array<IEntity> squadmates, notnull array<int> squadmateIds)
	{
		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		if (!slottingManager)
			return false;

		int localPlayerId = SCR_PlayerController.GetLocalPlayerId();
		COA_SlotData ownSlot = slottingManager.GetPlayerSlotData(localPlayerId);
		if (!ownSlot)
			return false;

		RplId groupId = ownSlot.GetSlotCurrentGroup();
		if (groupId == RplId.Invalid())
			return false;

		foreach (int slotId : slottingManager.GetAllSlotIDsForGroup(groupId))
		{
			COA_SlotData slotData = slottingManager.GetSlotData(slotId);
			if (!slotData || slotData.GetIsDeadSlot())
				continue;

			int playerId = slotData.GetSlotCurrentPlayerId();
			if (playerId <= 0 || playerId == localPlayerId)
				continue;

			IEntity character = COA_EntityHelper.GetEntityFromRplId(slotData.GetSlotCurrentCharacter());
			if (character && COA_DamageHelper.CheckIfEntityAlive(character) && !COA_EntityHelper.IsSpectator(character))
			{
				squadmates.Insert(character);
				squadmateIds.Insert(playerId);
			}
		}

		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! Living, streamed-in players on the local player's OWN side (not the player), in slot order.
	//! Always the player's own faction, whatever the spectating restriction, so the squad-follow
	//! fallback can never put the camera on an enemy.
	protected void GetLivingSidePlayers(notnull array<IEntity> targets, notnull array<int> targetIds)
	{
		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		if (!slottingManager)
			return;

		int localPlayerId = SCR_PlayerController.GetLocalPlayerId();
		COA_SlotData ownSlot = slottingManager.GetPlayerSlotData(localPlayerId);
		if (!ownSlot)
			return;

		FactionKey ownFactionKey = ownSlot.GetSlotFactionKey();
		if (ownFactionKey.IsEmpty())
			return;

		array<int> playerIds = {};
		GetGame().GetPlayerManager().GetPlayers(playerIds);

		array<int> order = {};
		foreach (int playerId : playerIds)
		{
			if (playerId == localPlayerId)
				continue;

			COA_SlotData slotData = slottingManager.GetPlayerSlotData(playerId);
			if (!slotData || slotData.GetIsDeadSlot() || slotData.GetSlotFactionKey() != ownFactionKey)
				continue;

			IEntity character = COA_EntityHelper.GetEntityFromRplId(slotData.GetSlotCurrentCharacter());
			if (!character || !COA_DamageHelper.CheckIfEntityAlive(character) || COA_EntityHelper.IsSpectator(character))
				continue;

			// Insert sorted by slot id so it follows the ORBAT, like CyclePlayer
			int slotId = slotData.GetSlotId();
			int at = order.Count();
			for (int i = 0; i < order.Count(); i++)
			{
				if (slotId < order[i])
				{
					at = i;
					break;
				}
			}

			order.InsertAt(slotId, at);
			targets.InsertAt(character, at);
			targetIds.InsertAt(playerId, at);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Follow the next living squadmate, or when the whole squad is down someone alive on the player's
	//! own side. Nobody alive: leaves the camera alone and returns false.
	protected bool FollowNextTeammate(bool announce)
	{
		array<IEntity> targets = {};
		array<int> targetIds = {};
		GetLivingSquadmates(targets, targetIds);

		bool squad = !targets.IsEmpty();
		if (!squad)
			GetLivingSidePlayers(targets, targetIds);

		if (targets.IsEmpty())
			return false;

		int next = 0;
		int current = targets.Find(m_eSpecEntity);
		if (current >= 0)
			next = (current + 1) % targets.Count();

		FollowEntity(targets[next]);
		m_SquadFollowTarget = targets[next];
		m_fSquadFollowDeadTime = 0;

		if (announce)
		{
			string name = GetGame().GetPlayerManager().GetPlayerName(targetIds[next]);
			if (squad)
				ShowFollowSquadMessage("Following squadmate " + name);
			else
				ShowFollowSquadMessage("Squad is down - following " + name);
		}

		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! Follow my squad by default: a player who just died in a slot starts on a living squadmate
	//! (else someone alive on their own side, else the free camera stays where it is). Runs once per
	//! death - reopening the menu (Game Master, respawn re-init) leaves the camera to the player.
	protected void TryAutoFollowSquad()
	{
		// Already watching someone the player picked
		if (m_eSpecEntity)
			return;

		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		if (!slottingManager || !m_Gamemode || m_Gamemode.m_GamemodeState != COA_EGamemodeState.GAME)
			return;

		// Only players who died in a slot - not observers or players who never slotted
		COA_SlotData ownSlot = slottingManager.GetPlayerSlotData(SCR_PlayerController.GetLocalPlayerId());
		if (!ownSlot || !ownSlot.GetIsDeadSlot())
			return;

		IEntity spectator = SCR_PlayerController.GetLocalMainEntity();
		if (!COA_EntityHelper.IsSpectator(spectator))
			return;

		// A new spectator entity is created for every death (COA_GamemodeManager.GetOrCreateSpectatorEntity)
		RplId spectatorId;
		bool hasSpectatorId = COA_ReplicationHelper.GetRplId(spectator, spectatorId);
		if (hasSpectatorId && s_bAutoFollowRan && spectatorId == s_AutoFollowSpectatorId)
			return;

		// No popup while the respawn menu covers the spectator - the player sees who it is when they get here
		if (!FollowNextTeammate(GetGame().GetMenuManager().GetTopMenu() == this))
		{
			// Teammates near the death may still be streaming in - try again shortly
			m_iAutoFollowTries++;
			if (m_iAutoFollowTries < AUTO_FOLLOW_MAX_TRIES)
			{
				GetGame().GetCallqueue().CallLater(TryAutoFollowSquad, 1500);
				return;
			}
		}

		if (hasSpectatorId)
		{
			s_AutoFollowSpectatorId = spectatorId;
			s_bAutoFollowRan = true;
		}
	}

	//------------------------------------------------------------------------------------------------
	//! While following a teammate the squad follow picked: once they die, give it a moment, then move
	//! on to the next living squadmate / side member, or the free camera when nobody is left
	protected void UpdateSquadFollow(float tDelta)
	{
		if (m_SquadFollowTarget == null)
			return;

		// The player switched to someone else or took the camera - no longer squad following
		if (m_eSpecEntity != m_SquadFollowTarget)
		{
			m_SquadFollowTarget = null;
			return;
		}

		if (COA_DamageHelper.CheckIfEntityAlive(m_SquadFollowTarget))
		{
			m_fSquadFollowDeadTime = 0;
			return;
		}

		m_fSquadFollowDeadTime += tDelta;
		if (m_fSquadFollowDeadTime < SQUAD_FOLLOW_SWITCH_DELAY)
			return;

		if (!FollowNextTeammate(true))
		{
			m_SquadFollowTarget = null;
			FollowEntity(null);
			ShowFollowSquadMessage("No living teammates - free camera");
		}
	}

	//------------------------------------------------------------------------------------------------
	// Respawn / wave ETA
	//------------------------------------------------------------------------------------------------

	//------------------------------------------------------------------------------------------------
	protected void InitRespawnStatus()
	{
		m_wRespawnStatus = m_wRoot.FindAnyWidget("RespawnStatus");
		if (!m_wRespawnStatus)
			return;

		m_wRespawnStatusTitle = TextWidget.Cast(m_wRespawnStatus.FindAnyWidget("RespawnStatusTitle"));
		m_wRespawnStatusDetail = RichTextWidget.Cast(m_wRespawnStatus.FindAnyWidget("RespawnStatusDetail"));
		m_wRespawnStatusPill = ImageWidget.Cast(m_wRespawnStatus.FindAnyWidget("RespawnStatusPill"));
		m_sRespawnStatusTitle = string.Empty;
		m_sRespawnStatusDetail = string.Empty;
		m_iRespawnStatusState = -1;
		m_wRespawnStatus.SetVisible(false);

		SCR_ButtonComponent button = SCR_ButtonComponent.Cast(m_wRespawnStatus.FindHandler(SCR_ButtonComponent));
		if (button)
			button.m_OnClicked.Insert(OnRespawnStatusClicked);
	}

	//------------------------------------------------------------------------------------------------
	//! Respawn ETA for a player who died in a slot. Everything shown is read from replicated respawn
	//! settings and the local respawn timer every frame, so admin changes (respawns on/off, wave
	//! toggle, new time, tickets) show straight away; text is only pushed to widgets when it changes.
	//! - waiting on a respawn: "Respawning in 0:42" / "Next wave in 1:15" (wave time is on the synced
	//!   server clock, see COA_RespawnManager.GetWaveSecondsRemaining) plus respawns left if limited
	//! - otherwise "No respawns - spectating"
	protected void UpdateRespawnStatus()
	{
		if (!m_wRespawnStatus)
			return;

		int state = RESPAWN_STATUS_HIDDEN;
		string title;
		string detail;
		string separator = "      ";
		string squadHint = "<action name='COA_SpecFollowSquad'/> Follow squad";

		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		COA_SlotData ownSlot;
		if (slottingManager)
			ownSlot = slottingManager.GetPlayerSlotData(SCR_PlayerController.GetLocalPlayerId());

		if (ownSlot != null && ownSlot.GetIsDeadSlot() && m_RespawnManager != null && m_Gamemode != null && m_Gamemode.m_GamemodeState == COA_EGamemodeState.GAME)
		{
			if (m_RespawnManager.IsLocalRespawnPending())
			{
				float remaining = m_RespawnManager.m_fRespawnTimer;
				if (remaining > 0)
				{
					state = RESPAWN_STATUS_WAITING;
					if (m_RespawnManager.m_bCurrentWaveRespawn)
						title = "Next wave in " + FormatRespawnCountdown(remaining);
					else
						title = "Respawning in " + FormatRespawnCountdown(remaining);
				}
				else
				{
					state = RESPAWN_STATUS_READY;
					title = "Respawn ready - pick a spawn point";
				}

				string pool = GetRespawnPoolText(ownSlot);
				if (!pool.IsEmpty())
					detail = pool + separator;

				COA_SpawnPointData spawnPoint = m_RespawnManager.m_SelectedSpawnPoint;
				if (m_RespawnManager.m_RespawnConfirmed && spawnPoint != null)
					detail += "<action name='COA_SpecRespawnMenu'/> Spawn: " + spawnPoint.GetSpawnPointName();
				else
					detail += "<action name='COA_SpecRespawnMenu'/> Choose spawn";

				detail += separator + squadHint;
			}
			else
			{
				state = RESPAWN_STATUS_NONE;
				title = "No respawns - spectating";
				detail = squadHint;
			}
		}

		if (state == RESPAWN_STATUS_HIDDEN)
		{
			if (m_iRespawnStatusState != state)
			{
				m_wRespawnStatus.SetVisible(false);
				m_iRespawnStatusState = state;
			}
			return;
		}

		if (title != m_sRespawnStatusTitle && m_wRespawnStatusTitle != null)
		{
			m_wRespawnStatusTitle.SetText(title);
			m_sRespawnStatusTitle = title;
		}

		if (detail != m_sRespawnStatusDetail && m_wRespawnStatusDetail != null)
		{
			m_wRespawnStatusDetail.SetText(detail);
			m_sRespawnStatusDetail = detail;
		}

		if (state != m_iRespawnStatusState)
		{
			m_wRespawnStatus.SetVisible(true);
			m_iRespawnStatusState = state;

			// Accent pill - linear colours: amber = counting down, green = ready, muted = no respawn
			if (m_wRespawnStatusPill)
			{
				if (state == RESPAWN_STATUS_WAITING)
					m_wRespawnStatusPill.SetColor(new Color(0.807, 0.402, 0.0648, 1));
				else if (state == RESPAWN_STATUS_READY)
					m_wRespawnStatusPill.SetColor(new Color(0.107, 0.552, 0.216, 1));
				else
					m_wRespawnStatusPill.SetColor(new Color(0.3968, 0.4564, 0.6038, 1));
			}
		}
	}

	//------------------------------------------------------------------------------------------------
	//! "Respawns left" text for the respawn mode in use, empty when unlimited. The respawn being waited
	//! on was already taken from the pool at death, so this is what's left after it.
	protected string GetRespawnPoolText(notnull COA_SlotData ownSlot)
	{
		if (m_Gamemode.m_eRespawnMode == COA_ERespawnMode.SLOT)
		{
			int remaining = ownSlot.GetSlotRespawnsRemaining();
			if (remaining < 0)
				return string.Empty;

			if (ownSlot.GetRespawnPoolType() == COA_ERespawnPoolType.PER_GROUP)
				return "Squad respawns left: " + remaining.ToString();

			return "Respawns left: " + remaining.ToString();
		}

		int tickets = m_RespawnManager.GetFactionTickets(ownSlot.GetSlotFactionKey());
		if (tickets < 0)
			return string.Empty;

		// Team pool: shared with the rest of the side (and vehicle respawns), so call it what it is
		return "Side tickets left: " + tickets.ToString();
	}

	//------------------------------------------------------------------------------------------------
	//! 0:42 / 1:15 / 1:02:05
	protected static string FormatRespawnCountdown(float seconds)
	{
		int total = (int)Math.Ceil(seconds);
		int hours = total / 3600;
		int minutes = (total % 3600) / 60;
		int secs = total % 60;

		if (hours > 0)
			return string.Format("%1:%2:%3", hours, minutes.ToString(2), secs.ToString(2));

		return string.Format("%1:%2", minutes, secs.ToString(2));
	}

	//------------------------------------------------------------------------------------------------
	protected void OnRespawnStatusClicked()
	{
		if (!m_RespawnManager || !m_RespawnManager.IsLocalRespawnPending())
			return;

		OpenRespawnMenu();
	}

	//------------------------------------------------------------------------------------------------
	//! COA_SpecRespawnMenu key: back to the respawn menu (spawn point list) while waiting on a respawn
	void Action_ChooseSpawn()
	{
		if (GetGame().GetMenuManager().GetTopMenu() != this)
			return;

		if (!m_RespawnManager || !m_RespawnManager.IsLocalRespawnPending() || !m_RespawnManager.ConsumeRespawnMenuToggle())
			return;

		OpenRespawnMenu();
	}

	//------------------------------------------------------------------------------------------------
	protected void OpenRespawnMenu()
	{
		m_RespawnManager.SetSpectateWhileWaiting(false);
		PrepareForRespawnMenu();
		GetGame().GetMenuManager().OpenMenu(ChimeraMenuPreset.COA_RespawnMenu);
	}

	//------------------------------------------------------------------------------------------------
	//! The respawn menu is about to open over this one: it brings its own map, so close ours first
	void PrepareForRespawnMenu()
	{
		if (m_MapEntity != null && m_MapEntity.IsOpen())
			CloseMap();
	}

	//------------------------------------------------------------------------------------------------
	//! Feedback for the follow squad key, so a press always shows something - with one squadmate left
	//! (already followed) it otherwise looked like the key did nothing
	protected void ShowFollowSquadMessage(string message)
	{
		if (m_PopUpNotification)
			m_PopUpNotification.PopupMsg(message, 2);
	}

	/**
	 * Teleports the spectator camera to the location of the most recent killfeed event.
	 * Mirrors the Zeus "R" shortcut for jumping to kill events.
	 * If currently following a player, detaches first so the free-cam teleport takes effect.
	 */
	void Action_TeleportToKill()
	{
		if (m_vLastKillPosition == vector.Zero)
			return;

		// Detach from any followed entity so the teleport takes effect
		if (m_eSpecEntity)
		{
			m_eSpecEntity = null;
			UnregisterFrameEvent();
		}

		MoveCamera(m_vLastKillPosition);
	}

	/**
	 * Teleports the camera to the position under the cursor
	 * Triggered by the manual camera teleport action
	 */
	void Action_ManualCameraTeleport()
	{
		vector worldPosition = GetCursorWorldPos();
		if (worldPosition != vector.Zero)
		{
			MoveCamera(worldPosition);
		}
	}
	
	/**
	 * Moves the camera to the specified world position
	 * 
	 * @param worldPosition - The target position in world coordinates
	 */
	void MoveCamera(vector worldPosition)
	{
		// Get the current camera
		SCR_ManualCamera camera = SCR_ManualCamera.Cast(GetGame().GetCameraManager().CurrentCamera());
		if (!camera)
			return;
		
		// Find the teleport component and use it to move the camera
		SCR_TeleportToCursorManualCameraComponent teleportComponent = SCR_TeleportToCursorManualCameraComponent.Cast(
			camera.FindCameraComponent(SCR_TeleportToCursorManualCameraComponent)
		);
		
		if (teleportComponent)
		{
			teleportComponent.TeleportCamera(worldPosition, true, false);
		}
	}
	
	/**
	 * Calculates the world position corresponding to the cursor position
	 * Handles both map cursor and 3D world cursor positions
	 * 
	 * @return The world position vector under the cursor
	 */
	vector GetCursorWorldPos()
	{
		ArmaReforgerScripted game = GetGame();
		WorkspaceWidget workspace = game.GetWorkspace();
		BaseWorld world = game.GetWorld();
		
		vector worldPos = vector.Zero;
		
		// If map is open, get position from map cursor
		SCR_MapEntity mapEntity = SCR_MapEntity.GetMapInstance();
		if (mapEntity && mapEntity.IsOpen())
		{
			float worldX, worldY;
			mapEntity.GetMapCursorWorldPosition(worldX, worldY);
			
			worldPos[0] = worldX;
			worldPos[2] = worldY;
			
			// Get the terrain height at this position
			if (world)
			{
				worldPos[1] = world.GetSurfaceY(worldPos[0], worldPos[2]);
			}
			
			return worldPos;
		}
		
		// If map is not open, perform a raycast from the camera through the cursor
		vector cursorPos = GetCursorPos();
		vector outDir;
		
		// Project from screen to world
		vector startPos = workspace.ProjScreenToWorld(cursorPos[0], cursorPos[1], outDir, world, -1);
		outDir *= 1000.0; // Extend ray to ensure it hits something
	
		// Set up trace parameters
		TraceParam trace = new TraceParam();
		trace.Start = startPos;
		trace.End = startPos + outDir;
		trace.Flags = TraceFlags.ANY_CONTACT | TraceFlags.WORLD | TraceFlags.ENTS | TraceFlags.OCEAN; 
		
		// Perform the trace
		float traceDis = 0;
		if (world)
		{
			traceDis = world.TraceMove(trace, null);
		}
		
		worldPos = startPos + outDir * traceDis;
		return worldPos;
	}
	
	/**
	 * Gets the current cursor position in screen coordinates
	 * 
	 * @return The cursor position vector (x, y, 0)
	 */
	vector GetCursorPos()
	{
		InputManager inputManager = GetGame().GetInputManager();
		WorkspaceWidget workspace = GetGame().GetWorkspace();
		
		// For mouse and keyboard, return actual cursor position
		if (inputManager && inputManager.IsUsingMouseAndKeyboard())
		{
			int cursorX, cursorY;
			WidgetManager.GetMousePos(cursorX, cursorY);
			
			float scaledX = workspace.DPIUnscale(cursorX);
			float scaledY = workspace.DPIUnscale(cursorY);
			
			return Vector(scaledX, scaledY, 0);
		} 
		else 
		{
			// For gamepad or other input methods, use screen center
			float centerX = workspace.DPIUnscale(workspace.GetWidth() / 2.0);
			float centerY = workspace.DPIUnscale(workspace.GetHeight() / 2.0);
			
			return Vector(centerX, centerY, 0);
		}
	}
	
	//=================================================================================================
	// RADIO AND VOICE COMMUNICATION METHODS
	//=================================================================================================

	/**
	 * Retrieves the player's radio transceiver and configures it for voice communication
	 * @return The configured RadioTransceiver object
	 */
	RadioTransceiver GetVoNTransiver()
	{
		// Get local player entity
		IEntity playerEntity = SCR_PlayerController.GetLocalMainEntity();
		if (!playerEntity)
			return null;

		// Get all items in player's inventory
		ref array<IEntity> inventoryItems = {};
		SCR_InventoryStorageManagerComponent inventoryManager = SCR_InventoryStorageManagerComponent.Cast(
			playerEntity.FindComponent(SCR_InventoryStorageManagerComponent)
		);

		if (!inventoryManager)
			return null;

		inventoryManager.GetItems(inventoryItems);

		// Find the radio entity in inventory
		IEntity radioEntity = null;
		foreach (IEntity item : inventoryItems)
		{
			if (item && item.FindComponent(BaseRadioComponent))
			{
				radioEntity = item;
				break;
			}
		}

		if (!radioEntity)
			return null;

		// Get radio component and power it on
		BaseRadioComponent radioComponent = BaseRadioComponent.Cast(radioEntity.FindComponent(BaseRadioComponent));
		if (!radioComponent)
			return null;

		radioComponent.SetPower(true);

		// Get transceiver and set frequency based on channel
		RadioTransceiver transceiver = RadioTransceiver.Cast(radioComponent.GetTransceiver(0));
		if (!transceiver)
			return null;

		// Get the current player's channel with improved frequency calculation
		int localPlayerId = SCR_PlayerController.GetLocalPlayerId();
		int playerChannelId = COA_MenuManager.GetInstance().GetChannel(localPlayerId);

		// Calculate unique frequency for the channel to prevent conflicts
		// Use a base frequency of 10000 + (channelId * 1000) to ensure separation
		// This prevents frequency collisions between different channels
		float frequency = 10000.0 + (playerChannelId * 1000.0);

		// For custom channels (ID > 1), add additional offset based on channel name hash
		// This ensures each custom channel gets a truly unique frequency
		if (playerChannelId > 1 && m_MenuManager.m_aVONChannels.IsIndexValid(playerChannelId))
		{
			string channelData = m_MenuManager.m_aVONChannels[playerChannelId];
			ref array<string> channelParts = {};
			channelData.Split("|", channelParts, true);

			if (channelParts.Count() > 0)
			{
				string channelName = channelParts[0];
				// Use channel name hash to create unique frequency offset
				int nameHash = channelName.Hash();
				// Ensure positive hash and limit range to prevent frequency overlap
				int frequencyOffset = Math.AbsInt(nameHash) % 500;
				frequency += frequencyOffset;
			}
		}

		transceiver.SetFrequency(frequency);

		return transceiver;
	}

	/**
	 * Sets the power state of the player's radio
	 * @param input - true to power on, false to power off
	 */
	void SetRadioPower(bool input)
	{
		// Get local player entity
		IEntity playerEntity = SCR_PlayerController.GetLocalMainEntity();
		if (!playerEntity)
			return;

		// Get inventory manager
		SCR_InventoryStorageManagerComponent inventoryManager = SCR_InventoryStorageManagerComponent.Cast(
			playerEntity.FindComponent(SCR_InventoryStorageManagerComponent)
		);

		if (!inventoryManager)
			return;

		// Get all inventory items
		ref array<IEntity> inventoryItems = {};
		inventoryManager.GetItems(inventoryItems);

		// Find radio in inventory
		IEntity radioEntity = null;
		foreach (IEntity item : inventoryItems)
		{
			if (item && item.FindComponent(BaseRadioComponent))
			{
				radioEntity = item;
				break;
			}
		}

		if (!radioEntity)
			return;

		// Set radio power state
		BaseRadioComponent radioComponent = BaseRadioComponent.Cast(radioEntity.FindComponent(BaseRadioComponent));
		if (radioComponent)
		{
			radioComponent.SetPower(input);
		}
	}

	/**
	 * Activates voice transmission when PTT key is pressed
	 * Connects to the appropriate radio channel
	 */
	void Action_VONon()
	{
		// Check if player is in a valid channel
		int playerChannel = COA_MenuManager.GetInstance().GetChannel(SCR_PlayerController.GetLocalPlayerId());
		if (playerChannel == 0)
			return;

		// Muted by staff: no channel voice
		if (COA_MenuManager.GetInstance().IsSpectatorMuted(SCR_PlayerController.GetLocalPlayerId()))
			return;

		// Cancel any pending VoN disable calls
		GetGame().GetCallqueue().Remove(LobbyVoNDisableDelayed);

		// Get VoN component from player entity
		IEntity playerEntity = SCR_PlayerController.GetLocalMainEntity();
		if (!playerEntity)
			return;

		SCR_VoNComponent vonComponent = SCR_VoNComponent.Cast(playerEntity.FindComponent(SCR_VoNComponent));
		if (!vonComponent)
			return;

		// Configure and activate voice transmission
		// Get fresh transceiver with updated frequency each time VON is activated
		RadioTransceiver transceiver = GetVoNTransiver();
		if (!transceiver)
			return;

		vonComponent.SetTransmitRadio(transceiver);
		vonComponent.SetCommMethod(ECommMethod.SQUAD_RADIO);
		vonComponent.SetCapture(true);
	}

	/**
	 * Deactivates voice transmission when PTT key is released
	 * Uses a delay to prevent audio cutoff
	 */
	void Action_VONOff()
	{
		// Check if player is in a valid channel
		int playerChannel = COA_MenuManager.GetInstance().GetChannel(SCR_PlayerController.GetLocalPlayerId());
		if (playerChannel == 0)
			return;

		// Schedule delayed VoN deactivation to prevent audio cutoff
		GetGame().GetCallqueue().Call(LobbyVoNDisableDelayed);
	}

	/**
	 * Delayed method to disable voice transmission
	 * Used to prevent audio cutoff when releasing PTT key
	 */
	void LobbyVoNDisableDelayed()
	{
		// Get VoN component from player entity
		IEntity playerEntity = SCR_PlayerController.GetLocalMainEntity();
		if (!playerEntity)
			return;

		SCR_VoNComponent vonComponent = SCR_VoNComponent.Cast(playerEntity.FindComponent(SCR_VoNComponent));
		if (!vonComponent)
			return;

		// Reset communication method and stop capturing
		vonComponent.SetCommMethod(ECommMethod.DIRECT);
		vonComponent.SetCapture(false);
	}
	
	//=================================================================================================
	// UI UPDATE METHODS
	//=================================================================================================
	
	/**
	 * Updates all spectator icons on the screen
	 * Refreshes position, visibility, and status of player markers
	 */
	void UpdateIcons()
	{
		if (!m_aSpectatorIcons)
			return;

		COA_SpectatorLabelIconCharacter hoveredCharacter;
		COA_SpectatorLabelIconGroup hoveredGroup;

		// Update each spectator icon
		foreach (COA_SpectatorLabelIconCharacter spectatorIcon : m_aSpectatorIcons)
		{
			if (!spectatorIcon)
				continue;

			spectatorIcon.Update();
			if (spectatorIcon.IsHoveredNow())
				hoveredCharacter = spectatorIcon;
		}

		// Update each group icon
		if (m_aGroupIcons)
		{
			foreach (COA_SpectatorLabelIconGroup groupIcon : m_aGroupIcons)
			{
				if (!groupIcon)
					continue;

				groupIcon.Update();
				if (groupIcon.IsHoveredNow())
					hoveredGroup = groupIcon;
			}
		}

		UpdateWorldMarkers(hoveredCharacter, hoveredGroup);
	}

	//------------------------------------------------------------------------------------------------
	//! Vehicle / kill markers, then the hover card for whichever marker is under the cursor
	//! (player first, then vehicle, then squad)
	protected void UpdateWorldMarkers(COA_SpectatorLabelIconCharacter hoveredCharacter, COA_SpectatorLabelIconGroup hoveredGroup)
	{
		Widget iconsFrame = GetCachedWidget("IconsFrame");
		if (!iconsFrame)
			return;

		if (!m_WorldMarkers)
			m_WorldMarkers = new COA_SpecWorldMarkers(iconsFrame);
		if (!m_HoverCard)
			m_HoverCard = new COA_SpecHoverCard(iconsFrame);

		bool hideOtherFactions = m_Gamemode && m_Gamemode.m_bHideOtherSpectatorFactions;
		Faction localFaction;
		if (hideOtherFactions)
			localFaction = COA_SlottingManager.GetInstance().GetSpectatorSideFilter(SCR_PlayerController.GetLocalPlayerId());

		array<COA_PlayerCharacter> characters;
		if (m_Gamemode)
			characters = m_Gamemode.GetActiveCharacters();
		m_WorldMarkers.Update(characters, hideOtherFactions, localFaction);

		COA_SpecWorldVehicle hoveredVehicle = m_WorldMarkers.GetHoveredVehicle();
		if (hoveredCharacter && hoveredCharacter.GetRootWidget())
		{
			SCR_ChimeraCharacter character = SCR_ChimeraCharacter.Cast(hoveredCharacter.m_eEntity);
			Widget root = hoveredCharacter.GetRootWidget();
			m_HoverCard.ShowCharacter(character, FrameSlot.GetPosX(root), FrameSlot.GetPosY(root));
		}
		else if (hoveredVehicle)
		{
			m_HoverCard.ShowVehicle(hoveredVehicle.m_Vehicle, hoveredVehicle.m_aCrew, hoveredVehicle.m_fScreenX, hoveredVehicle.m_fScreenY);
		}
		else if (hoveredGroup && hoveredGroup.GetRootWidget())
		{
			Widget groupRoot = hoveredGroup.GetRootWidget();
			m_HoverCard.ShowSquad(hoveredGroup.GetGroup(), FrameSlot.GetPosX(groupRoot), FrameSlot.GetPosY(groupRoot));
		}
		else
		{
			m_HoverCard.Hide();
		}
	}
	
	/**
	 * Handles the chat toggle action
	 * Opens the chat panel with a small delay to prevent UI issues
	 */
	void Action_OnCOA_ChatToggleAction()
	{
		if (!m_ChatPanel)
			return;
		
		// Use a small delay to ensure UI is ready
		GetGame().GetCallqueue().Call(OpenChatWrap);
	}
	
	/**
	 * Opens the chat panel if it's currently closed
	 */
	void OpenChatWrap()
	{
		if (!m_ChatPanel)
			return;
			
		if (!m_ChatPanel.IsOpen())
		{
			SCR_ChatPanelManager chatManager = SCR_ChatPanelManager.GetInstance();
			if (chatManager)
			{
				chatManager.OpenChatPanel(m_ChatPanel);
			}
		}
	}
	
	/**
	 * Handles the exit action
	 * Opens pause menu instead of directly exiting game to prevent accidental exits
	 */
	void Action_Exit()
	{
		// Note: Opening pause menu instead of directly exiting the game
		// because players often accidentally exit the game
		GetGame().GetCallqueue().Call(OpenPauseMenuWrap);
	}
	
	/**
	 * Opens the pause menu
	 */
	void OpenPauseMenuWrap()
	{
		ArmaReforgerScripted.OpenPauseMenu();
	}
	
	//=================================================================================================
	// MAP CONTROL METHODS
	//=================================================================================================
	
	/**
	 * Toggles the map display on/off
	 */
	void Action_ToggleMap()
	{
		if (!m_MapEntity)
			return;

		// Only while this menu is on top. Under the respawn menu the map entity is the respawn menu's
		// own map: toggling here closed it (leaving its icons frozen on screen) and a second press opened
		// ours underneath it as a second copy.
		if (GetGame().GetMenuManager().GetTopMenu() != this)
			return;

		if (!m_MapEntity.IsOpen())
		{
			OpenMap();
		}
		else
		{
			CloseMap();
		}
	}
	
	/**
	 * Opens the map and configures it for display
	 * Disables camera input while the map is open
	 */
	void OpenMap()
	{
		// Disable camera input while map is open
		SCR_ManualCamera camera = SCR_ManualCamera.Cast(GetGame().GetCameraManager().CurrentCamera());
		if (camera)
		{
			camera.SetInputEnabled(false);
		}
		
		// Show map frame
		if (m_wMapFrame)
		{
			m_wMapFrame.SetVisible(true);
		}
		
		// Clear any tool menu widgets
		Widget toolMenu = GetRootWidget().FindAnyWidget("ToolMenuHoriz");
		if (toolMenu)
		{
			SCR_WidgetHelper.RemoveAllChildren(toolMenu);
		}
		
		// Get map configuration from game mode
		BaseGameMode gameMode = GetGame().GetGameMode();
		if (!gameMode)
			return;
		
		SCR_MapConfigComponent configComponent = SCR_MapConfigComponent.Cast(
			gameMode.FindComponent(SCR_MapConfigComponent)
		);
		
		if (!configComponent || !m_MapEntity)
			return;
		
		// Configure and open the map
		MapConfiguration mapConfig = m_MapEntity.SetupMapConfig(
			EMapEntityMode.FULLSCREEN, 
			configComponent.GetEditorMapConfig(), 
			m_wMapFrame
		);
		
		m_MapEntity.OpenMap(mapConfig);
	}
	
	/**
	 * Closes the map and re-enables camera input
	 */
	void CloseMap()
	{
		// Re-enable camera input
		SCR_ManualCamera camera = SCR_ManualCamera.Cast(GetGame().GetCameraManager().CurrentCamera());
		if (camera)
		{
			camera.SetInputEnabled(true);
		}
		
		// Hide map frame
		if (m_wMapFrame)
		{
			m_wMapFrame.SetVisible(false);
		}
		
		// Close the map
		if (m_MapEntity)
		{
			m_MapEntity.CloseMap();
		}
	}
	
	//-------------------------------------------------------------------------
	// Timer Update - Called every second
	//-------------------------------------------------------------------------
	void UpdateTimer()
	{	
		// Get current mission time
		m_sServerWorldTime = COA_GameTimerManager.GetInstance().GetServerWorldTime();
		
		// Skip update if in safestart, time is empty, or hasn't changed
		if (m_sServerWorldTime == "N/A" ||
			m_SafestartManager.GetSafestartStatus() || 
			m_sServerWorldTime.IsEmpty() || 
			m_sStoredServerWorldTime == m_sServerWorldTime) 
		{
			return;
		}
		
		// Store time for comparison in next update
		m_sStoredServerWorldTime = m_sServerWorldTime;
		
		// Handle time warnings (15min, 5min, end)
		HandleTimeWarnings();
		
		// Format and display time remaining
		UpdateTimeDisplay();
	}
	
	//-------------------------------------------------------------------------
	// Helper Methods
	//-------------------------------------------------------------------------
	
	/**
	* Handles time warnings at specific thresholds
	*/
	protected void HandleTimeWarnings()
	{
		// Play sound and show notification at specific time thresholds
		if (m_sServerWorldTime == "00:15:00" || 
			m_sServerWorldTime == "00:05:00" || 
			m_sServerWorldTime == "Mission Time Expired!") 
		{
			// Play warning sound
			AudioSystem.PlaySound("{6A5000BE907EFD34}Sounds/Vehicles/Helicopters/Mi-8MT/Samples/WarningVoiceLines/Vehicles_Mi-8MT_WarningBeep_LP.wav");
			
			// Show appropriate message based on time
			if (m_sServerWorldTime == "00:15:00") 
			{
				m_PopUpNotification.PopupMsg("Mission Ends In 15 Minutes!", 10);
			}
			else if (m_sServerWorldTime == "00:05:00") 
			{
				m_PopUpNotification.PopupMsg("Mission Ends In 5 Minutes!", 10);
			}
			else if (m_sServerWorldTime == "Mission Time Expired!") 
			{
				GetGame().GetCallqueue().Remove(UpdateTimer);
				m_PopUpNotification.PopupMsg(m_sServerWorldTime, 10);
				m_wTimer.SetText(m_sServerWorldTime);
				return;
			}
		}
	}
	
	/**
	* Updates the time display including formatting and visibility
	*/
	protected void UpdateTimeDisplay()
	{
		// Split time string into components
		array<string> timeParts = {};
		m_sServerWorldTime.Split(":", timeParts, false);
		if (timeParts.Count() < 3 || !m_wTimer)
			return;
		
		// Format time display (drop the hour part if it's 00)
		string displayTime = m_sServerWorldTime;
		if (timeParts[0] == "00")
		{
			displayTime = string.Format("%1:%2", timeParts[1], timeParts[2]);
		}
		
		m_wTimer.SetText("Mission End: " + displayTime);
		
		// Set color based on time remaining
		if (timeParts[0] == "00" && timeParts[1].ToInt() < 5)
		{
			// Less than 5 minutes - red
			m_wTimer.SetColorInt(ARGB(255, 200, 65, 65));
		}
		else if (timeParts[0] == "00" && timeParts[1].ToInt() < 15)
		{
			// Less than 15 minutes - yellow
			m_wTimer.SetColorInt(ARGB(255, 230, 230, 0));
		}
		else
		{
			// Normal - light gray
			m_wTimer.SetColorInt(ARGB(255, 215, 215, 215));
		}
	}
}


//------------------------------------------------------------------------------------------------
//! One row of the spectator kill feed
class COA_SpecKillFeedEntry
{
	Widget m_wRow;
	vector m_vPosition;
	float m_fAge;
}
