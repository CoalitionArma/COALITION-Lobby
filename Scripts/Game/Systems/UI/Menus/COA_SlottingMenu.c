class COA_SlottingMenu: ChimeraMenuBase
{
	// Hover/press feedback and entrance animation - see COA_UIPolish
	protected ref COA_MenuPolish m_UIPolish;

	// Loadout card shown while hovering a slot row - see COA_LoadoutPreviewTooltip
	protected ref COA_LoadoutPreviewTooltip m_LoadoutPreview;

	// "Quick slot" button: the open slot matching a role this player recently played (COA_PlayerProfile)
	protected int m_iQuickSlotId = -1;

	protected static COA_SlottingMenu s_OpenMenu;		//!< The open slotting menu, if any
	protected static int s_iPendingRollWonSlot = -1;	//!< Slot won while the menu was closed
	protected static int s_iPendingRollWonKind;		//!< COA_ERollSignUpKind of that win

	protected static const ResourceName SIDE_ROLL_POPUP_LAYOUT = "{6B10A1C0D2E3F401}UI/layouts/Menus/Slotting/COA_SideRollPopup.layout";
	protected static const ResourceName ROLL_WON_POPUP_LAYOUT = "{6B10A1C0D2E3F402}UI/layouts/Menus/Slotting/COA_RollWonPopup.layout";
	protected Widget m_wSideRollPopup;								//!< Side roll sign-up popup, players only
	protected Widget m_wRollWonPopup;
	protected ref set<int> m_ClosedSideRollPopups = new set<int>();	//!< Sides whose roll popup this player closed
	protected bool m_bLocalHoldsSlot;								//!< Local player held a slot at the last roll refresh

	//---------------------------------------------------------------------
	// UI Widgets
	//---------------------------------------------------------------------
	// Guards InitilizePlayer() so the explicit "confirm" button and the auto-fire in UpdateSlotInPlace
	// (both of which call it) can't both send a RequestInitilizePlayer RPC for the same slot pick.
	protected bool m_bInitializeRequested = false;

	protected Widget m_wRoot;                   // Root widget for the entire menu
	protected ImageWidget m_wPreview;           // Phase indicator for preview phase
	protected ImageWidget m_wSlotting;          // Phase indicator for slotting phase
	protected ImageWidget m_wGame;              // Phase indicator for game phase
	protected ImageWidget m_wAAR;               // Phase indicator for After Action Report phase
	
	//---------------------------------------------------------------------
	// List Components
	//---------------------------------------------------------------------
	protected SCR_ListBoxComponent m_cPlayerListBoxComponent;         // Component for showing all players
	protected SCR_ListBoxComponent m_cUnslotPlayerListBoxComponent;   // Component for showing unslotted players
	protected COA_ListboxComponent m_cSlotListBoxComponent;           // Component for showing available slots
	protected COA_ListboxComponent m_cOrbatListBoxComponent;          // Component for showing organization structure
	
	//---------------------------------------------------------------------
	// Game Systems
	//---------------------------------------------------------------------
	protected COA_Gamemode m_Gamemode;          		// Reference to the current gamemode
	protected COA_MenuManager m_MenuManager;   	 		// Reference to the menu manager
	protected SCR_ChatPanel m_ChatPanel;        		// Reference to the chat panel
	protected SCR_PlayerController m_PlayerController;	// Reference to the player controller
	protected SCR_VONController m_VONController;		// Reference to the VON Controlle;
	
	//---------------------------------------------------------------------
	// UI Components
	//---------------------------------------------------------------------
	protected SCR_ButtonTextComponent m_wAdvanceButton;   // Button to advance gamemode phase
	protected SCR_ButtonTextComponent m_wPreviewButton;   // Button to return to preview
	
	//---------------------------------------------------------------------
	// Faction Slot Counts
	//---------------------------------------------------------------------
	protected int m_iBluforSlots = 0;           // Total number of BLUFOR slots
	protected int m_iOpforSlots = 0;            // Total number of OPFOR slots
	protected int m_iIndforSlots = 0;           // Total number of INDFOR slots
	protected int m_iCivSlots = 0;              // Total number of CIV slots
	
	protected int m_iTakenBluforSlots = 0;      // Number of taken BLUFOR slots
	protected int m_iTakenOpforSlots = 0;       // Number of taken OPFOR slots
	protected int m_iTakenIndforSlots = 0;      // Number of taken INDFOR slots
	protected int m_iTakenCivSlots = 0;         // Number of taken CIV slots

	//---------------------------------------------------------------------
	// Selection State
	//---------------------------------------------------------------------
	protected Faction m_fSelectedFaction;       // Currently selected faction
	protected int m_iSelectedplayerId = 0;      // Currently selected player ID
	protected string m_sPlayerListSignature;    // Player list state last rendered by UpdatePlayerLists()
	protected int m_LocalSlottingState;         // Local copy of slotting state
	protected int m_iLocalRollSettings = -1;	//!< GetRollSettingsKey() last applied to the list
	protected bool m_bSlotsDirty;				//!< Slot list rebuilds on the next frame
	protected bool m_bRollStatesDirty;			//!< Dice and roll counts refresh on the next frame

	//---------------------------------------------------------------------
	// Layout (UI/Phases/Slotting.layout)
	//---------------------------------------------------------------------
	protected static const float COLUMN_BOTTOM_MARGIN = 20;	// gap under the three columns
	protected static const float ADMIN_STRIP_HEIGHT = 76;	// AdminStrip height, added to that gap for admins
	protected bool m_bAdminStripLaidOut;
	protected string m_sYourSlotText;             // last text shown in the "Your slot" chip
	protected string m_sCommandListSignature;     // last leader list shown in the Command panel
	protected float m_fCommandListTimer;
	protected static const float COMMAND_LIST_INTERVAL = 0.5;
	protected static const ResourceName COMMAND_ROW_LAYOUT = "{6A5D3C0A7E21B4F2}UI/Listbox/COA_CommandRow.layout";
	//---------------------------------------------------------------------
	// Faction Resources
	//---------------------------------------------------------------------
	ResourceName m_rBluforIcon;                 // BLUFOR faction icon resource
	ResourceName m_rOpforIcon;                  // OPFOR faction icon resource
	ResourceName m_rIndforIcon;                 // INDFOR faction icon resource
	ResourceName m_rCivIcon;                    // CIV faction icon resource
	
	//---------------------------------------------------------------------
	// Player Panel State
	//---------------------------------------------------------------------
	protected bool m_bShowingUnslotted = false;  // Whether the unslotted tab is active

	//---------------------------------------------------------------------
	// Controller Slot List Navigation
	//---------------------------------------------------------------------
	protected int m_iFocusedSlotIndex = -1;      // Index in m_cSlotListBoxComponent currently focus-highlighted, -1 if none
	protected Widget m_wHighlightedSlotWidget;   // PlayerName TextWidget of the currently focus-highlighted slot row
	protected ref Color m_cSlotListOriginalColor; // Captured original color of m_wHighlightedSlotWidget, to restore on move-away
	protected float m_fSlotListHoldTimer = 0;    // Time the current d-pad list-nav direction has been held
	protected int m_iSlotListHoldDirection = 0;  // -1/0/1 - which direction COA_SlottingListNext/Prev is currently held in

	//---------------------------------------------------------------------
	// Consts
	//---------------------------------------------------------------------
	const string EMPTY_RESOURCE = "{2E717F4664C6E49D}UI/Textures/Nametags/Nametag-Filter-Icons/Player.edds";

	//------------------------------------------------------------------------------------------------
	//! Shows a roll win now, or when the menu next opens
	//! \param[in] slotId
	//! \param[in] kind COA_ERollSignUpKind
	static void ReceiveRollWon(int slotId, int kind)
	{
		if (s_OpenMenu)
		{
			s_OpenMenu.ShowRollWon(slotId, kind);
			return;
		}

		s_iPendingRollWonSlot = slotId;
		s_iPendingRollWonKind = kind;
	}

	//------------------------------------------------------------------------------------------------
	//! Roll won popup over the slot list
	//! \param[in] slotId
	//! \param[in] kind COA_ERollSignUpKind the player won with
	void ShowRollWon(int slotId, int kind)
	{
		COA_SlotData slotData = COA_SlottingManager.GetInstance().GetSlotData(slotId);
		if (!slotData || !m_wRoot)
			return;

		CloseRollWon();
		m_wRollWonPopup = GetGame().GetWorkspace().CreateWidgets(ROLL_WON_POPUP_LAYOUT, m_wRoot);
		if (!m_wRollWonPopup)
			return;

		FactionKey factionKey = slotData.GetSlotFactionKey();
		string from = "Slot roll";
		string note = "Your slot sign-up is used up.";
		if (kind == COA_ERollSignUpKind.SQUAD)
		{
			from = "Squad roll";
			note = "Your squad sign-up is used up.";
		}
		else if (kind == COA_ERollSignUpKind.SIDE)
		{
			from = factionKey + " side roll";
			note = "Your side sign-up is used up.";
		}

		string role = slotData.GetSlotName();
		role.ToUpper();

		string squad;
		SCR_AIGroup group = COA_EntityHelper.GetGroupFromRplId(slotData.GetSlotCurrentGroup());
		if (group)
			squad = "  ·  " + group.GetCustomNameWithOriginal();

		Color sideColor;
		Faction faction = GetGame().GetFactionManager().GetFactionByKey(factionKey);
		if (faction)
			sideColor = faction.GetFactionColor();

		COA_RollWonPopupComponent popup = COA_RollWonPopupComponent.Cast(m_wRollWonPopup.FindHandler(COA_RollWonPopupComponent));
		if (popup)
		{
			popup.SetWin(from, role, factionKey, sideColor, squad, note);
			popup.GetOnClose().Insert(CloseRollWon);
		}

		AudioSystem.PlaySound("{A4D15A2A486BD70A}Sounds/UI/Samples/Editor/UI_E_Notification_Default.wav");
	}

	//------------------------------------------------------------------------------------------------
	protected void CloseRollWon()
	{
		if (m_wRollWonPopup)
			m_wRollWonPopup.RemoveFromHierarchy();

		m_wRollWonPopup = null;
	}

	/**
	 * Called when the menu is opened
	 * Initializes UI elements and sets up event listeners
	 */
	override void OnMenuOpen()
	{	
		super.OnMenuOpen();

		// Don't open this menu on dedicated servers
		if (RplSession.Mode() == RplMode.Dedicated) {
			Close();
			return;
		}

		m_bInitializeRequested = false;

		// Add input event listeners
		SetupInputListeners();
		
		// Initialize UI components
		InitializeUIComponents();
		
		// Initialize faction display
		InitializeFactionDisplay();
		
		// Setup ratio display
		SetupRatioDisplay();
		
		// Select default faction
		SelectDefaultFaction();

		// Initialize and update slots
		UpdateSlots();

		s_OpenMenu = this;
		if (s_iPendingRollWonSlot >= 0)
		{
			ShowRollWon(s_iPendingRollWonSlot, s_iPendingRollWonKind);
			s_iPendingRollWonSlot = -1;
		}
		
		// Register for slot updates
		COA_SlottingManager.GetInstance().GetOnSlottingUpdate().Insert(QueueUpdateSlots);
		COA_SlottingManager.GetInstance().GetOnRollSignUpsChanged().Insert(QueueRefreshRollStates);

		// Squad names, map symbols and hidden squads change on the group, not the slots
		SCR_AIGroup.GetOnCustomNameChanged().Insert(QueueUpdateSlots);
		SCR_AIGroup.GetOnFlagSelected().Insert(QueueUpdateSlots);
		SCR_AIGroup.GetOnPrivateGroupChanged().Insert(QueueUpdateSlots);

		// Register for surgical per-slot player-ID updates (no full rebuild needed)
		COA_SlottingManager.GetInstance().GetOnSlotChanged().Insert(UpdateSlotInPlace);
		
		// Setup faction button event handlers
		SetupFactionButtons();

		// Give a widget default focus so controller D-pad/stick navigation has somewhere to start
		SetupDefaultFocus();

		// Hover feedback on buttons without their own, and a quick staggered fade-in (COA_UIPolish)
		m_UIPolish = new COA_MenuPolish(GetRootWidget(), true);

		m_LoadoutPreview = new COA_LoadoutPreviewTooltip(GetRootWidget());

		COA_NewPlayerHints.Show(COA_NewPlayerHints.SLOTTING, 1500);
	}
	
	/**
	 * Sets up input event listeners for the menu
	 */
	protected void SetupInputListeners()
	{
		if (!CVON_VONGameModeComponent.GetInstance())
		{
			GetGame().GetInputManager().AddActionListener("VONDirect", EActionTrigger.DOWN, Action_VONon);
			GetGame().GetInputManager().AddActionListener("VONDirect", EActionTrigger.UP, Action_VONOff);
		}
		GetGame().GetInputManager().AddActionListener("MenuBack", EActionTrigger.DOWN, Action_Exit);
		GetGame().GetInputManager().AddActionListener("ChatToggle", EActionTrigger.DOWN, Action_OnCOA_ChatToggleAction);

		// Controller shoulder-button faction cycling (also bound to [ and ] on keyboard)
		GetGame().GetInputManager().AddActionListener("COA_SlottingFactionNext", EActionTrigger.DOWN, Action_CycleFactionNext);
		GetGame().GetInputManager().AddActionListener("COA_SlottingFactionPrev", EActionTrigger.DOWN, Action_CycleFactionPrev);

		// Controller Y button / keyboard Tab toggles the admin-only Players/Unslotted tab
		GetGame().GetInputManager().AddActionListener("COA_SlottingToggleTab", EActionTrigger.DOWN, Action_ToggleUnslottedTab);

		// Controller D-pad / keyboard Up-Down navigate the slot/role list, since these
		// dynamically-created list items are not reachable via the engine's default focus navigation
		GetGame().GetInputManager().AddActionListener("COA_SlottingListNext", EActionTrigger.DOWN, Action_SlotListNext);
		GetGame().GetInputManager().AddActionListener("COA_SlottingListPrev", EActionTrigger.DOWN, Action_SlotListPrev);
	}

	/**
	 * Initializes all UI components
	 */
	protected void InitializeUIComponents()
	{
		// Find chat panel widget
		Widget wChatPanel = GetRootWidget().FindAnyWidget("ChatPanel");
		if (wChatPanel)
			m_ChatPanel = SCR_ChatPanel.Cast(wChatPanel.FindHandler(SCR_ChatPanel));
		
		// Store root widget
		m_wRoot = GetRootWidget();
		
		// Get gamemode and menu manager references
		m_Gamemode = COA_Gamemode.GetInstance();
		m_MenuManager = COA_MenuManager.GetInstance();
		
		// Store local slotting state
		m_LocalSlottingState = m_Gamemode.m_SlottingState;
		
		m_PlayerController = SCR_PlayerController.Cast(GetGame().GetPlayerController());
		
		m_VONController = SCR_VONController.Cast(GetGame().GetPlayerController().FindComponent(SCR_VONController));
		
		// Setup mission info text
		SetupMissionInfo();
		
		// Setup weather text
		SetupWeatherInfo();
		
		// Setup phase indicators
		SetupPhaseIndicators();
		
		// Setup buttons
		SetupButtons();
		
		// Initialize list components
		InitializeListComponents();
	}
	
	/**
	 * Sets up mission information display
	 */
	protected void SetupMissionInfo()
	{
		TextWidget missionText = TextWidget.Cast(m_wRoot.FindAnyWidget("MissionText"));
		
		if(GetGame().GetMissionName())
			missionText.SetText(GetGame().GetMissionName());
		else
			missionText.SetText("Unknown Mission");
		
		// Add author information if available
		SCR_MissionHeader missionHeader = SCR_MissionHeader.Cast(GetGame().GetMissionHeader());
		if(missionHeader)
			missionText.SetText(missionText.GetText() + " | By " + missionHeader.m_sAuthor);
		else
			missionText.SetText(missionText.GetText() + " | By " + "Unknown");
	}
	
	/**
	 * Sets up weather information display
	 */
	protected void SetupWeatherInfo()
	{
		string currentStateName = ChimeraWorld.CastFrom(GetGame().GetWorld()).GetTimeAndWeatherManager().GetCurrentWeatherState().GetStateName();
		TextWidget.Cast(m_wRoot.FindAnyWidget("WeatherText")).SetText(currentStateName);
	}
	
	/**
	 * Sets up phase indicator widgets
	 */
	protected void SetupPhaseIndicators()
	{
		// Get phase indicator widgets
		m_wPreview = ImageWidget.Cast(m_wRoot.FindAnyWidget("PreviewBorder"));
		m_wSlotting = ImageWidget.Cast(m_wRoot.FindAnyWidget("SlottingBorder"));
		m_wGame = ImageWidget.Cast(m_wRoot.FindAnyWidget("GameBorder"));
		m_wAAR = ImageWidget.Cast(m_wRoot.FindAnyWidget("AARBorder"));
		
		// Highlight the current phase
		int gameState = COA_Gamemode.Cast(GetGame().GetGameMode()).m_GamemodeState; 
		switch(gameState)
		{
			case 0: {m_wPreview.SetColor(COA_PhaseUI.ACCENT); break;}
			case 1: {m_wSlotting.SetColor(COA_PhaseUI.ACCENT); break;}
			case 2: {m_wGame.SetColor(COA_PhaseUI.ACCENT); break;}
			case 3: {m_wAAR.SetColor(COA_PhaseUI.ACCENT); break;}
		}

		COA_PhaseUI.StyleStepper(m_wRoot, gameState);
	}
	
	/**
	 * Sets up button widgets and attaches event handlers
	 */
	protected void SetupButtons()
	{
		ButtonWidget quickSlotButton = ButtonWidget.Cast(m_wRoot.FindAnyWidget("QuickSlotButton"));
		if (quickSlotButton)
		{
			SCR_ButtonTextComponent quickSlotComp = SCR_ButtonTextComponent.Cast(quickSlotButton.FindHandler(SCR_ButtonTextComponent));
			if (quickSlotComp)
				quickSlotComp.m_OnClicked.Insert(TakeQuickSlot);
		}

		ButtonWidget previewButton = ButtonWidget.Cast(m_wRoot.FindAnyWidget("PreviewButton"));
		ButtonWidget gameButton = ButtonWidget.Cast(m_wRoot.FindAnyWidget("GameButton"));
		ButtonWidget aarButton = ButtonWidget.Cast(m_wRoot.FindAnyWidget("AARButton"));
		ButtonWidget advanceButton = ButtonWidget.Cast(m_wRoot.FindAnyWidget("Advance"));
		
		// Disable buttons by default
		aarButton.SetEnabled(false);
		advanceButton.SetEnabled(false);
		gameButton.SetEnabled(false);
		
		// Hide admin-only UI elements by default; show Unslotted tab for admins
		bool isAdmin = SCR_Global.IsAdmin(SCR_PlayerController.GetLocalPlayerId());
		m_wRoot.FindAnyWidget("TabButtonUnslotted").SetVisible(isAdmin);
		m_wRoot.FindAnyWidget("SlottingPhases").SetOpacity(0);
		FrameWidget.Cast(m_wRoot.FindAnyWidget("AdvanceFrame")).SetOpacity(0);
		SetAdminStripVisible(false);

		// If in game state, enable game button
		if(m_Gamemode.m_GamemodeState == COA_EGamemodeState.GAME)
			gameButton.SetEnabled(true);
		
		// Set up button click handlers
		SCR_ButtonTextComponent.Cast(gameButton.FindHandler(SCR_ButtonTextComponent)).m_OnClicked.Insert(InitilizePlayer);
		SCR_ButtonTextComponent.Cast(previewButton.FindHandler(SCR_ButtonTextComponent)).m_OnClicked.Insert(OpenSlottingMenu);
		SCR_ButtonTextComponent.Cast(ButtonWidget.Cast(m_wRoot.FindAnyWidget("SlotPhaseButton")).FindHandler(SCR_ButtonTextComponent)).m_OnClicked.Insert(AdvanceSlottingPhase);
		SCR_ButtonTextComponent slotOptions = SCR_ButtonTextComponent.GetButtonText("SlotOptionsButton", m_wRoot);
		if (slotOptions)
			slotOptions.m_OnClicked.Insert(OpenSlotOptions);
		SCR_ButtonTextComponent.Cast(advanceButton.FindHandler(SCR_ButtonTextComponent)).m_OnClicked.Insert(AdvanceMenu);
		SCR_ButtonTextComponent.Cast(ButtonWidget.Cast(m_wRoot.FindAnyWidget("TabButtonPlayers")).FindHandler(SCR_ButtonTextComponent)).m_OnClicked.Insert(ShowPlayersTab);
		SCR_ButtonTextComponent.Cast(ButtonWidget.Cast(m_wRoot.FindAnyWidget("TabButtonUnslotted")).FindHandler(SCR_ButtonTextComponent)).m_OnClicked.Insert(ShowUnslottedTab);
	}
	
	/**
	 * Shows or hides the admin strip along the bottom edge (slot ratio, next slot phase, start
	 * mission) and lifts the three columns above it while it is shown
	 */
	protected void SetAdminStripVisible(bool visible)
	{
		Widget strip = m_wRoot.FindAnyWidget("AdminStrip");
		if (!strip)
			return;

		if (m_bAdminStripLaidOut && strip.IsVisible() == visible)
			return;

		m_bAdminStripLaidOut = true;
		strip.SetVisible(visible);

		float bottom = COLUMN_BOTTOM_MARGIN;
		if (visible)
			bottom += ADMIN_STRIP_HEIGHT;

		array<string> columns = {"LeftFaction", "Center", "PlayerPanel"};
		foreach (string column : columns)
		{
			Widget columnWidget = m_wRoot.FindAnyWidget(column);
			if (!columnWidget)
				continue;

			float left, top, right, oldBottom;
			FrameSlot.GetOffsets(columnWidget, left, top, right, oldBottom);
			FrameSlot.SetOffsets(columnWidget, left, top, right, bottom);
		}
	}

	/**
	 * Initializes list components
	 */
	protected void InitializeListComponents()
	{
		m_cPlayerListBoxComponent = SCR_ListBoxComponent.Cast(OverlayWidget.Cast(m_wRoot.FindAnyWidget("PlayerList")).FindHandler(SCR_ListBoxComponent));
		m_cOrbatListBoxComponent = COA_ListboxComponent.Cast(OverlayWidget.Cast(m_wRoot.FindAnyWidget("OrbatList")).FindHandler(COA_ListboxComponent));
		m_cUnslotPlayerListBoxComponent = COA_ListboxComponent.Cast(OverlayWidget.Cast(m_wRoot.FindAnyWidget("UnslotPlayerList")).FindHandler(COA_ListboxComponent));
		m_cSlotListBoxComponent = COA_ListboxComponent.Cast(OverlayWidget.Cast(m_wRoot.FindAnyWidget("RoleList")).FindHandler(COA_ListboxComponent));
	}
	
	/**
	 * Initializes faction display with faction icons
	 */
	protected void InitializeFactionDisplay()
	{
		// Set up each faction if valid
		SetupFactionUIDisplay("BLUFOR", m_rBluforIcon, "BluforFrame", "FlagBlufor", "BluforBGSelect", Color.FromSRGBA(28, 31, 40, 255));
		SetupFactionUIDisplay("OPFOR", m_rOpforIcon, "OpforFrame", "FlagOpfor", "OpforBGSelect", Color.FromSRGBA(28, 31, 40, 255));
		SetupFactionUIDisplay("INDFOR", m_rIndforIcon, "IndforFrame", "FlagIndfor", "IndforBGSelect", Color.FromSRGBA(28, 31, 40, 255));
		SetupFactionUIDisplay("CIV", m_rCivIcon, "CivFrame", "FlagCiv", "CivBGSelect", Color.FromSRGBA(28, 31, 40, 255));
	}
	
	/**
	 * Sets up UI display for a single faction
	 * @param factionKey Key identifying the faction
	 * @param iconResource Resource to store the faction icon
	 * @param frameWidget Name of the faction frame widget
	 * @param flagWidget Name of the faction flag widget
	 * @param bgSelectWidget Name of the faction background select widget
	 * @param bgColor Background color for the faction
	 */
	protected void SetupFactionUIDisplay(string factionKey, out ResourceName iconResource, string frameWidget, string flagWidget, string bgSelectWidget, Color bgColor)
	{
		// Only process if faction is valid
		if(!COA_SlottingManager.GetInstance().IsFactionValid(factionKey))
			return;
		
		// Try to get faction icon from gearscript if available
		ResourceName gearScriptResource = COA_Gamemode.GetInstance().GetGearScriptResource(factionKey);
		if(!gearScriptResource.IsEmpty())
		{
			COA_GearScriptConfig gearConfig = COA_GearScriptConfig.Cast(BaseContainerTools.CreateInstanceFromContainer(
				BaseContainerTools.LoadContainer(gearScriptResource).GetResource().ToBaseContainer()));
				
			if(gearConfig && !gearConfig.m_FactionIcon.IsEmpty())
				iconResource = gearConfig.m_FactionIcon;
		}
		
		// If no icon was set from gearscript, use default faction flag
		if(iconResource.IsEmpty())
			iconResource = SCR_Faction.Cast(GetGame().GetFactionManager().GetFactionByKey(factionKey)).GetFactionFlag();
		
		// Set up UI elements
		m_wRoot.FindAnyWidget(frameWidget).SetVisible(true);
		ImageWidget.Cast(m_wRoot.FindAnyWidget(flagWidget)).LoadImageTexture(0, iconResource);
		m_wRoot.FindAnyWidget(bgSelectWidget).SetColor(bgColor);

		// Faction card: the faction's own name under the key, and the fill bar in its colour
		// (card widgets are named after the frame: "BluforFrame" -> "BluforSub", "BluforFill")
		string cardPrefix = frameWidget.Substring(0, frameWidget.Length() - 5);
		Faction faction = GetGame().GetFactionManager().GetFactionByKey(factionKey);

		TextWidget subText = TextWidget.Cast(m_wRoot.FindAnyWidget(cardPrefix + "Sub"));
		if (subText && faction)
			subText.SetText(faction.GetFactionName());

		Widget fill = m_wRoot.FindAnyWidget(cardPrefix + "Fill");
		if (fill && faction)
			fill.SetColor(faction.GetFactionColor());
	}
	
	/**
	 * Sets up ratio display between factions
	 */
	protected void SetupRatioDisplay()
	{
		COA_Gamemode gamemode = COA_Gamemode.GetInstance();
		bool validRatios = true;
		
		// Set up first faction ratio
		if (gamemode.m_iFactionOneRatio > 0 && !gamemode.m_sFactionOneKey.IsEmpty())
		{
			EditBoxWidget.Cast(m_wRoot.FindAnyWidget("RatioBox1")).SetText(gamemode.m_iFactionOneRatio.ToString());
			TextWidget.Cast(m_wRoot.FindAnyWidget("RatioBox1Text")).SetText(gamemode.m_sFactionOneKey);
		
			// Set appropriate color
			Color colorOne = GetFactionColor(gamemode.m_sFactionOneKey);
			ImageWidget.Cast(m_wRoot.FindAnyWidget("RatioBox1Image")).SetColor(colorOne);
		}
		else
		{
			validRatios = false;
		}
		
		// Set up second faction ratio
		if (gamemode.m_iFactionTwoRatio > 0 && !gamemode.m_sFactionTwoKey.IsEmpty())
		{
			EditBoxWidget.Cast(m_wRoot.FindAnyWidget("RatioBox2")).SetText(gamemode.m_iFactionTwoRatio.ToString());
			TextWidget.Cast(m_wRoot.FindAnyWidget("RatioBox2Text")).SetText(gamemode.m_sFactionTwoKey);
		
			// Set appropriate color
			Color colorTwo = GetFactionColor(gamemode.m_sFactionTwoKey);
			ImageWidget.Cast(m_wRoot.FindAnyWidget("RatioBox2Image")).SetColor(colorTwo);
		} else {
			validRatios = false;
		}

		// Hide ratio display if ratios are invalid
		if (!validRatios)
			HideRatioDisplay();
	}
	
	/**
	 * Gets a color for a faction based on its key
	 * @param factionKey Abbreviated faction key (BLU, OPF, IND, CIV)
	 * @return Color representation of the faction
	 */
	protected Color GetFactionColor(string factionKey)
	{
		switch(factionKey)
		{
			case "BLU": return Color.FromSRGBA(46, 94, 191, 255);
			case "OPF": return Color.FromSRGBA(166, 44, 44, 255);
			case "IND": return Color.FromSRGBA(36, 128, 72, 255);
			case "CIV": return Color.FromSRGBA(117, 62, 158, 255);
		}
		
		return Color.White;
	}
	
	/**
	 * Hides all ratio display elements when ratio info is invalid
	 */
	protected void HideRatioDisplay()
	{
		EditBoxWidget.Cast(m_wRoot.FindAnyWidget("RatioBox1")).SetVisible(false);
		ImageWidget.Cast(m_wRoot.FindAnyWidget("RatioBox1Image")).SetVisible(false);
		ImageWidget.Cast(m_wRoot.FindAnyWidget("RatioBox1IntImage")).SetVisible(false);
		TextWidget.Cast(m_wRoot.FindAnyWidget("RatioBox1Text")).SetVisible(false);
		EditBoxWidget.Cast(m_wRoot.FindAnyWidget("RatioBox2")).SetVisible(false);
		ImageWidget.Cast(m_wRoot.FindAnyWidget("RatioBox2Image")).SetVisible(false);
		ImageWidget.Cast(m_wRoot.FindAnyWidget("RatioBox2IntImage")).SetVisible(false);
		TextWidget.Cast(m_wRoot.FindAnyWidget("RatioBox2Text")).SetVisible(false);
		ImageWidget.Cast(m_wRoot.FindAnyWidget("FinalImage")).SetVisible(false);
		TextWidget.Cast(m_wRoot.FindAnyWidget("Final")).SetVisible(false);

		// ...and the admin strip's ratio group with its labels
		Widget ratioGroup = m_wRoot.FindAnyWidget("RatioCalc");
		if (ratioGroup)
			ratioGroup.SetVisible(false);
	}
	
	/**
	 * Selects the default faction based on availability
	 */
	protected void SelectDefaultFaction()
	{
		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		
		if(slottingManager.IsFactionValid("BLUFOR"))
			SelectFactionBlufor();
		else if(slottingManager.IsFactionValid("OPFOR"))
			SelectFactionOpfor();
		else if(slottingManager.IsFactionValid("INDFOR"))
			SelectFactionIndfor();
		else if(slottingManager.IsFactionValid("CIV"))
			SelectFactionCiv();
	}
	
	/**
	 * Sets up faction selection button handlers
	 */
	protected void SetupFactionButtons()
	{
		SCR_ButtonTextComponent.Cast(ButtonWidget.Cast(m_wRoot.FindAnyWidget("ButtonBlufor")).FindHandler(SCR_ButtonTextComponent)).m_OnClicked.Insert(SelectFactionBlufor);
		SCR_ButtonTextComponent.Cast(ButtonWidget.Cast(m_wRoot.FindAnyWidget("ButtonOpfor")).FindHandler(SCR_ButtonTextComponent)).m_OnClicked.Insert(SelectFactionOpfor);
		SCR_ButtonTextComponent.Cast(ButtonWidget.Cast(m_wRoot.FindAnyWidget("ButtonIndfor")).FindHandler(SCR_ButtonTextComponent)).m_OnClicked.Insert(SelectFactionIndfor);
		SCR_ButtonTextComponent.Cast(ButtonWidget.Cast(m_wRoot.FindAnyWidget("ButtonCiv")).FindHandler(SCR_ButtonTextComponent)).m_OnClicked.Insert(SelectFactionCiv);
	}

	/**
	 * Sets initial widget focus so controller D-pad/stick navigation has a starting point.
	 * Without this the engine's focus-based navigation has nothing focused to move from.
	 */
	protected void SetupDefaultFocus()
	{
		FocusSelectedFactionButton();
	}

	/**
	 * Cycles to the next valid faction (controller shoulder button / keyboard ])
	 */
	void Action_CycleFactionNext()
	{
		CycleFaction(1);
	}

	/**
	 * Cycles to the previous valid faction (controller shoulder button / keyboard [)
	 */
	void Action_CycleFactionPrev()
	{
		CycleFaction(-1);
	}

	/**
	 * Selects the next/previous valid faction relative to the currently selected one,
	 * wrapping around, and moves widget focus onto its button.
	 * @param direction - +1 for next, -1 for previous
	 */
	protected void CycleFaction(int direction)
	{
		array<string> factionKeys = GetValidFactionKeysOrdered();
		if (factionKeys.IsEmpty())
			return;

		int currentIndex = -1;
		if (m_fSelectedFaction)
			currentIndex = factionKeys.Find(m_fSelectedFaction.GetFactionKey());

		int nextIndex = (currentIndex + direction + factionKeys.Count()) % factionKeys.Count();

		switch (factionKeys[nextIndex])
		{
			case "BLUFOR": SelectFactionBlufor(); break;
			case "OPFOR": SelectFactionOpfor(); break;
			case "INDFOR": SelectFactionIndfor(); break;
			case "CIV": SelectFactionCiv(); break;
		}

		FocusSelectedFactionButton();
	}

	/**
	 * Returns the keys of all valid factions for this mission, in display order
	 */
	protected array<string> GetValidFactionKeysOrdered()
	{
		array<string> factionKeys = {};
		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();

		if (slottingManager.IsFactionValid("BLUFOR"))
			factionKeys.Insert("BLUFOR");
		if (slottingManager.IsFactionValid("OPFOR"))
			factionKeys.Insert("OPFOR");
		if (slottingManager.IsFactionValid("INDFOR"))
			factionKeys.Insert("INDFOR");
		if (slottingManager.IsFactionValid("CIV"))
			factionKeys.Insert("CIV");

		return factionKeys;
	}

	/**
	 * Moves widget focus onto the button of the currently selected faction
	 */
	protected void FocusSelectedFactionButton()
	{
		if (!m_fSelectedFaction)
			return;

		Widget focusTarget;
		switch (m_fSelectedFaction.GetFactionKey())
		{
			case "BLUFOR": focusTarget = m_wRoot.FindAnyWidget("ButtonBlufor"); break;
			case "OPFOR": focusTarget = m_wRoot.FindAnyWidget("ButtonOpfor"); break;
			case "INDFOR": focusTarget = m_wRoot.FindAnyWidget("ButtonIndfor"); break;
			case "CIV": focusTarget = m_wRoot.FindAnyWidget("ButtonCiv"); break;
		}

		if (focusTarget)
			GetGame().GetWorkspace().SetFocusedWidget(focusTarget);
	}

	/**
	 * Controller D-pad down / keyboard Down handler - moves the slot list focus highlight
	 * forward to the next selectable slot row.
	 */
	void Action_SlotListNext()
	{
		MoveSlotListFocus(1);
	}

	/**
	 * Controller D-pad up / keyboard Up handler - moves the slot list focus highlight
	 * back to the previous selectable slot row.
	 */
	void Action_SlotListPrev()
	{
		MoveSlotListFocus(-1);
	}

	/**
	 * Steps the focus-highlighted slot list row in the given direction, skipping over
	 * group-header rows (which have no m_iSlotId), and wrapping around at either end.
	 * Driven entirely by script since these dynamically-created list rows are not part
	 * of the engine's default widget focus-navigation graph.
	 * @param direction - +1 for next, -1 for previous
	 */
	protected void MoveSlotListFocus(int direction)
	{
		int itemCount = m_cSlotListBoxComponent.GetItemCount();
		if (itemCount <= 0)
			return;

		int index = m_iFocusedSlotIndex;

		for (int attempts = 0; attempts < itemCount; attempts++)
		{
			if (index < 0)
				index = 0;
			else
				index = (index + direction + itemCount) % itemCount;

			COA_ListBoxElementComponent elem = m_cSlotListBoxComponent.GetCRFElementComponent(index);
			if (elem && elem.m_iSlotId > 0)
			{
				FocusSlotListItem(index, elem);
				return;
			}
		}
	}

	/**
	 * Focuses and highlights a specific slot list row so it's unmistakable which slot
	 * a controller/keyboard user currently has selected.
	 * @param index - Index of the row within m_cSlotListBoxComponent
	 * @param elem - The row's element component
	 */
	protected void FocusSlotListItem(int index, COA_ListBoxElementComponent elem)
	{
		// The row's root/SlotButton widget has no Color authored in its .layout at all, so
		// GetColor() on it returns null and SetColor(null) crashes on restore. Highlight the
		// row's text instead - PlayerName has an authored default Color, so capture/restore
		// is safe there.
		TextWidget textWidget = elem.GetPlayerText();
		if (textWidget)
		{
			if (m_wHighlightedSlotWidget && m_wHighlightedSlotWidget != textWidget)
			{
				TextWidget prevText = TextWidget.Cast(m_wHighlightedSlotWidget);
				if (prevText && m_cSlotListOriginalColor)
					prevText.SetColor(m_cSlotListOriginalColor);
			}

			if (m_wHighlightedSlotWidget != textWidget)
			{
				// GetColor() returns a live handle to the widget's own color state, not a
				// snapshot - SetColor(gold) below would otherwise mutate this "captured"
				// reference in place too. Deep-copy the components instead.
				Color captured = textWidget.GetColor();
				if (captured)
					m_cSlotListOriginalColor = new Color(captured.R(), captured.G(), captured.B(), captured.A());
				else
					m_cSlotListOriginalColor = Color.White;
			}

			textWidget.SetColor(Color.FromRGBA(255, 196, 0, 255));
			m_wHighlightedSlotWidget = textWidget;
		}

		m_iFocusedSlotIndex = index;

		// Still move engine focus onto whichever widget actually owns the click handler
		// (dedicated inner SlotButton for admin layouts, row root otherwise), so confirm/A
		// fires the same click path a mouse click would.
		Widget clickTarget;
		SCR_ButtonTextComponent slotBtn = elem.GetSlotButton();
		if (slotBtn)
			clickTarget = slotBtn.GetRootWidget();
		else
			clickTarget = elem.GetRootWidget();

		if (clickTarget)
			GetGame().GetWorkspace().SetFocusedWidget(clickTarget);
	}

	/**
	 * Clears slot list focus-navigation state. Called whenever the list is rebuilt
	 * (faction change, initial load) so a stale index doesn't point at rebuilt content.
	 */
	protected void ResetSlotListFocus()
	{
		m_iFocusedSlotIndex = -1;
		m_wHighlightedSlotWidget = null;
	}

	/**
	 * Cleans up resources when the menu is closed
	 * Removes event listeners and slot update callback
	 */
	override void OnMenuClose()
	{
		if (s_OpenMenu == this)
			s_OpenMenu = null;

		CloseRollWon();
		CloseSideRollPopupWidget();

		if (m_UIPolish)
		{
			m_UIPolish.Cleanup();
			m_UIPolish = null;
		}

		m_LoadoutPreview = null;

		super.OnMenuClose();
		
		// Unregister from slot updates to prevent memory leaks
		COA_SlottingManager.GetInstance().GetOnSlottingUpdate().Remove(QueueUpdateSlots);
		COA_SlottingManager.GetInstance().GetOnRollSignUpsChanged().Remove(QueueRefreshRollStates);
		COA_SlottingManager.GetInstance().GetOnSlotChanged().Remove(UpdateSlotInPlace);
		SCR_AIGroup.GetOnCustomNameChanged().Remove(QueueUpdateSlots);
		SCR_AIGroup.GetOnFlagSelected().Remove(QueueUpdateSlots);
		SCR_AIGroup.GetOnPrivateGroupChanged().Remove(QueueUpdateSlots);

		// Remove all input action listeners
		if (!CVON_VONGameModeComponent.GetInstance())
		{
			GetGame().GetInputManager().RemoveActionListener("VONDirect", EActionTrigger.DOWN, Action_VONon);
			GetGame().GetInputManager().RemoveActionListener("VONDirect", EActionTrigger.UP, Action_VONOff);
		}
		GetGame().GetInputManager().RemoveActionListener("MenuBack", EActionTrigger.DOWN, Action_Exit);
		GetGame().GetInputManager().RemoveActionListener("ChatToggle", EActionTrigger.DOWN, Action_OnCOA_ChatToggleAction);

		GetGame().GetInputManager().RemoveActionListener("COA_SlottingFactionNext", EActionTrigger.DOWN, Action_CycleFactionNext);
		GetGame().GetInputManager().RemoveActionListener("COA_SlottingFactionPrev", EActionTrigger.DOWN, Action_CycleFactionPrev);
		GetGame().GetInputManager().RemoveActionListener("COA_SlottingToggleTab", EActionTrigger.DOWN, Action_ToggleUnslottedTab);
		GetGame().GetInputManager().RemoveActionListener("COA_SlottingListNext", EActionTrigger.DOWN, Action_SlotListNext);
		GetGame().GetInputManager().RemoveActionListener("COA_SlottingListPrev", EActionTrigger.DOWN, Action_SlotListPrev);
	}
	
	/**
	 * Advances to the next slotting phase if not already at final phase
	 * Admin-only functionality
	 */
	void AdvanceSlottingPhase()
	{
		// Skip if already at the final phase
		if(m_Gamemode.m_SlottingState == COA_ESlottingState.EVERYONE)
			return;
		
		// Request phase advancement through RPL system
		COA_PlayerRplToAuthorityManager.GetInstance().RequestAdvanceSlottingPhase();
	}
	
	/**
	 * Initializes the player and transitions from slotting to game
	 * Closes current menu and requests player initialization
	 */
	void InitilizePlayer()
	{
		// The explicit "confirm" button and the auto-fire in UpdateSlotInPlace can both reach this in
		// the same slot pick - only send the request once.
		if (m_bInitializeRequested)
			return;
		m_bInitializeRequested = true;

		// Close the slotting menu
		GetGame().GetMenuManager().CloseMenuByPreset(ChimeraMenuPreset.COA_SlottingMenu);

		// Request server to initialize the local player. Not a mass-join batch - this is a single,
		// standalone confirm, so it skips the staggered batch queue meant for connect/round-start bursts.
		COA_PlayerRplToAuthorityManager.GetInstance().RequestInitilizePlayer(SCR_PlayerController.GetLocalPlayerId(), false);
	}
	
	/**
	 * Schedules the player selection with a short delay
	 * Prevents immediate UI update issues
	 */
	void SelectPlayerDelay()
	{
		GetGame().GetCallqueue().CallLater(SelectPlayer);
	}
	
	/**
	 * Toggles selection of a player in the unslotted player list
	 * Used by admins to manage player slots
	 */
	void SelectPlayer()
	{
		int selectedPlayerId = m_cUnslotPlayerListBoxComponent.GetElementComponent(
			m_cUnslotPlayerListBoxComponent.GetSelectedItem()).m_iPlayerId;
		
		// Toggle selection state
		if(m_iSelectedplayerId == selectedPlayerId)
			m_iSelectedplayerId = 0; // Deselect if already selected
		else
			m_iSelectedplayerId = selectedPlayerId; // Select new player
			
		// Update UI to reflect changes
		UpdateSlots();
	}
	
	/**
	 * Switches the player panel to the Players tab
	 */
	void ShowPlayersTab()
	{
		m_bShowingUnslotted = false;
		m_wRoot.FindAnyWidget("PlayerList").SetVisible(true);
		m_wRoot.FindAnyWidget("UnslotPlayerList").SetVisible(false);
		SetPlayerPanelTab(true);
	}
	
	/**
	 * Switches the player panel to the Unslotted Players tab
	 */
	void ShowUnslottedTab()
	{
		m_bShowingUnslotted = true;
		m_wRoot.FindAnyWidget("PlayerList").SetVisible(false);
		m_wRoot.FindAnyWidget("UnslotPlayerList").SetVisible(true);
		SetPlayerPanelTab(false);
	}

	/**
	 * Marks the active player panel tab: a raised background and an accent underline
	 */
	protected void SetPlayerPanelTab(bool playersActive)
	{
		Color active = Color.FromSRGBA(28, 31, 40, 255);
		Color inactive = Color.FromSRGBA(21, 23, 29, 255);

		Widget playersTab = m_wRoot.FindAnyWidget("TabButtonPlayers");
		Widget unslottedTab = m_wRoot.FindAnyWidget("TabButtonUnslotted");
		if (playersTab && unslottedTab)
		{
			if (playersActive)
			{
				playersTab.SetColor(active);
				unslottedTab.SetColor(inactive);
			}
			else
			{
				playersTab.SetColor(inactive);
				unslottedTab.SetColor(active);
			}
		}

		Widget playersIndicator = m_wRoot.FindAnyWidget("TabPlayersIndicator");
		if (playersIndicator)
			playersIndicator.SetVisible(playersActive);

		Widget unslottedIndicator = m_wRoot.FindAnyWidget("TabUnslottedIndicator");
		if (unslottedIndicator)
			unslottedIndicator.SetVisible(!playersActive);
	}

	/**
	 * Controller Y / keyboard Tab handler - toggles between the Players and Unslotted tabs.
	 * No-op for non-admins since the Unslotted tab button is hidden for them.
	 */
	void Action_ToggleUnslottedTab()
	{
		if (!SCR_Global.IsAdmin(SCR_PlayerController.GetLocalPlayerId()))
			return;

		if (m_bShowingUnslotted)
			ShowPlayersTab();
		else
			ShowUnslottedTab();

		FocusActiveTabButton();
	}

	/**
	 * Moves widget focus onto whichever of the Players/Unslotted tab buttons is currently active
	 */
	protected void FocusActiveTabButton()
	{
		Widget focusTarget;
		if (m_bShowingUnslotted)
			focusTarget = m_wRoot.FindAnyWidget("TabButtonUnslotted");
		else
			focusTarget = m_wRoot.FindAnyWidget("TabButtonPlayers");

		if (focusTarget)
			GetGame().GetWorkspace().SetFocusedWidget(focusTarget);
	}
	
	/**
	 * Updates UI to show BLUFOR faction is selected
	 */
	void SelectFactionBlufor()
	{
		SelectFaction("BLUFOR", true, false, false, false);
	}

	/**
	 * Updates UI to show OPFOR faction is selected
	 */
	void SelectFactionOpfor()
	{
		SelectFaction("OPFOR", false, true, false, false);
	}

	/**
	 * Updates UI to show INDFOR faction is selected
	 */
	void SelectFactionIndfor()
	{
		SelectFaction("INDFOR", false, false, true, false);
	}

	/**
	 * Updates UI to show CIV faction is selected
	 */
	void SelectFactionCiv()
	{
		SelectFaction("CIV", false, false, false, true);
	}

	/**
	 * Common helper method for faction selection
	 * @param factionKey - Key identifying the faction
	 * @param bluforVisible - Whether Blufor highlight is visible
	 * @param opforVisible - Whether Opfor highlight is visible
	 * @param indforVisible - Whether Indfor highlight is visible
	 * @param civVisible - Whether Civilian highlight is visible
	 */
	protected void SelectFaction(string factionKey, bool bluforVisible, bool opforVisible, bool indforVisible, bool civVisible)
	{
		// Set selected faction
		m_fSelectedFaction = GetGame().GetFactionManager().GetFactionByKey(factionKey);

		// Command panel follows on the next update instead of waiting for its timer
		m_fCommandListTimer = COMMAND_LIST_INTERVAL;

		// Quick slot only offers slots on the faction being viewed
		UpdateQuickSlot();

		// Update UI visibility for faction selection indicators
		// This would be so much better if we had ternary operators #bohemiapls
		if (bluforVisible)
			m_wRoot.FindAnyWidget("BluforBGSelect").SetOpacity(1);
		else
			m_wRoot.FindAnyWidget("BluforBGSelect").SetOpacity(0);

		if (opforVisible)
			m_wRoot.FindAnyWidget("OpforBGSelect").SetOpacity(1);
		else
			m_wRoot.FindAnyWidget("OpforBGSelect").SetOpacity(0);

		if (indforVisible)
			m_wRoot.FindAnyWidget("IndforBGSelect").SetOpacity(1);
		else
			m_wRoot.FindAnyWidget("IndforBGSelect").SetOpacity(0);

		if (civVisible)
			m_wRoot.FindAnyWidget("CivBGSelect").SetOpacity(1);
		else
			m_wRoot.FindAnyWidget("CivBGSelect").SetOpacity(0);

		// Accent edge on the selected faction card
		SetSelectEdge("BluforSelectEdge", bluforVisible);
		SetSelectEdge("OpforSelectEdge", opforVisible);
		SetSelectEdge("IndforSelectEdge", indforVisible);
		SetSelectEdge("CivSelectEdge", civVisible);

		// Slot list header: faction key and name, with a bar in the faction colour
		if (m_fSelectedFaction)
		{
			TextWidget title = TextWidget.Cast(m_wRoot.FindAnyWidget("SlotListTitle"));
			if (title)
				title.SetText(factionKey + "  ·  " + m_fSelectedFaction.GetFactionName());

			Widget accent = m_wRoot.FindAnyWidget("SlotListAccent");
			if (accent)
				accent.SetColor(m_fSelectedFaction.GetFactionColor());
		}

		// Update slot list for selected faction
		UpdateSlots();
	}

	/**
	 * Shows or hides one faction card's selected-state edge
	 */
	protected void SetSelectEdge(string widgetName, bool selected)
	{
		Widget edge = m_wRoot.FindAnyWidget(widgetName);
		if (!edge)
			return;

		if (selected)
			edge.SetOpacity(1);
		else
			edge.SetOpacity(0);
	}
	
	/**
	 * Initializes slot counts for all factions
	 * Counts total and taken slots per faction
	 */
	void InitSlots()
	{	
		// Reset slot counters
		m_iBluforSlots = 0;
		m_iOpforSlots = 0;
		m_iIndforSlots = 0;
		m_iCivSlots = 0;
		m_iTakenBluforSlots = 0;
		m_iTakenOpforSlots = 0;
		m_iTakenIndforSlots = 0;
		m_iTakenCivSlots = 0;
		
		// Get all slot data
		map<int, ref COA_SlotData> slotMap = COA_SlottingManager.GetInstance().GetSlotMap();
		
		// Count slots for each faction
		foreach (int slotId, COA_SlotData slotData : slotMap)
		{			
			// Skip locked or dead slots
			if(slotData.GetIsLockedSlot())
				continue;
			
			// Increment appropriate faction counter
			switch(slotData.GetSlotFactionKey())
			{
				case "BLUFOR":
					m_iBluforSlots++;
					if(slotData.GetSlotCurrentPlayerId() > 0) 
						m_iTakenBluforSlots++;
					break;
					
				case "OPFOR":
					m_iOpforSlots++;
					if(slotData.GetSlotCurrentPlayerId() > 0) 
						m_iTakenOpforSlots++;
					break;
					
				case "INDFOR":
					m_iIndforSlots++;
					if(slotData.GetSlotCurrentPlayerId() > 0) 
						m_iTakenIndforSlots++;
					break;
					
				case "CIV":
					m_iCivSlots++;
					if(slotData.GetSlotCurrentPlayerId() > 0) 
						m_iTakenCivSlots++;
					break;
			}
		}
	}

	/**
	 * Called when roster changes (join/leave); rebuilds slot and unslotted lists
	 * so list-box state updates immediately without screen switches.
	 */
	protected void OnPlayerRosterChanged()
	{
		UpdateSlots();
	}

	//------------------------------------------------------------------------------------------------
	//! Marks the slot list for a rebuild on the next frame
	protected void QueueUpdateSlots()
	{
		m_bSlotsDirty = true;
	}

	//------------------------------------------------------------------------------------------------
	protected void QueueRefreshRollStates()
	{
		m_bRollStatesDirty = true;
	}

	void UpdateSlots()
	{
		// Re-initialize slot counts
		InitSlots();

		// Clear existing UI lists
		m_cSlotListBoxComponent.Clear();
		m_cOrbatListBoxComponent.Clear();

		// The list is being rebuilt, so any script-tracked controller focus index is now stale
		ResetSlotListFocus();
		
		// Exit if no faction is selected
		if(!m_fSelectedFaction)
			return;
		
		// Update UI border colors to match selected faction
		UpdateUIBorderColors();
		
		// Get slot data and groups for the selected faction
		map<int, ref COA_SlotData> slotMap = COA_SlottingManager.GetInstance().GetSlotMap();
		array<SCR_AIGroup> groups = GetPlayableGroupsForSelectedFaction();
		
		// Populate UI with groups and slots
		PopulateGroupsAndSlots(groups, slotMap);
		
		// Reset selected player if they are now in a slot
		if(COA_SlottingManager.GetInstance().IsPlayerInASlot(m_iSelectedplayerId))
			m_iSelectedplayerId = 0;

		// Update unslotted players list
		UpdateUnslottedPlayersList();

		m_bLocalHoldsSlot = COA_SlottingManager.GetInstance().IsPlayerInASlot(SCR_PlayerController.GetLocalPlayerId());
		UpdateSideRoll();
		UpdateRollHints();
	}
	
	/**
	 * Updates UI border colors to match selected faction
	 */
	private void UpdateUIBorderColors()
	{
		Color factionColor = m_fSelectedFaction.GetFactionColor();
		PanelWidget.Cast(m_wRoot.FindAnyWidget("PlayerBorder")).SetColor(factionColor);
		PanelWidget.Cast(m_wRoot.FindAnyWidget("UnslotPlayerBorder")).SetColor(factionColor);
		PanelWidget.Cast(m_wRoot.FindAnyWidget("RoleBorder")).SetColor(factionColor);
	}
	
	/**
	 * Surgically updates a single slot element when only its player ID has changed.
	 * Subscribed to GetOnSlotChanged() so only player-claim/vacate events trigger this —
	 * lock, death, group, and role deltas still fall through to UpdateSlots() via GetOnSlottingUpdate().
	 * Eliminates the full Clear+rebuild that previously fired on every client for every slot click.
	 */
	void UpdateSlotInPlace()
	{
		int slotId = COA_SlottingManager.GetInstance().GetLastChangedSlotId();
		if (slotId <= 0)
			return;
		
		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		COA_SlotData slotData = slottingManager.GetSlotData(slotId);
		
		if (!slotData || !m_fSelectedFaction)
			return;

		// A queued rebuild redraws every row
		if (m_bSlotsDirty)
		{
			InsertIfPlacedInGame(slotData);
			return;
		}
		
		// Update faction slot counters (lightweight, no widget changes)
		InitSlots();
		
		// If the changed slot belongs to a different faction than the one currently displayed,
		// we only need to refresh the unslotted player list (player may have moved in/out).
		if (GetGame().GetFactionManager().GetFactionByKey(slotData.GetSlotFactionKey()) != m_fSelectedFaction)
		{
			UpdateUnslottedPlayersList();
			return;
		}
		
		// Locate the matching element in the main slot list and update it in place
		int currentPlayerId = slotData.GetSlotCurrentPlayerId();
		int elemCount = m_cSlotListBoxComponent.GetItemCount();
		
		for (int i = 0; i < elemCount; i++)
		{
			COA_ListBoxElementComponent elem = COA_ListBoxElementComponent.Cast(
				m_cSlotListBoxComponent.GetElementComponent(i));
			
			if (!elem || elem.m_iSlotId != slotId)
				continue;
			
			if (currentPlayerId > 0)
			{
				string playerName = GetGame().GetPlayerManager().GetPlayerName(currentPlayerId);
				elem.SetPlayerText(playerName);
				
				Color factionColor = GetGame().GetFactionManager().GetFactionByKey(
					slotData.GetSlotFactionKey()).GetFactionColor();
				elem.GetPlayerText().SetColor(factionColor);
				elem.GetRoleText().SetColor(factionColor);
				elem.GetPlayerText().SetOpacity(0.5);
				elem.GetRoleText().SetOpacity(0.5);
				
				elem.GetDisconnectWidget().SetVisible(
					!GetGame().GetPlayerManager().IsPlayerConnected(currentPlayerId));
			}
			else
			{
				// Slot vacated — restore OPEN/CLOSED status text using the same phase/type
				// logic as COA_ListBoxComponent._AddItemSlot so the display matches initial state.
				string statusText = "OPEN";
				if (slotData.GetIsLockedSlot() || !IsSlotTypeOpenInPhase(slotData.GetSlotType()))
					statusText = "CLOSED";
				
				elem.SetPlayerText(statusText);
				elem.SetTagText("");
				elem.GetDisconnectWidget().SetVisible(false);
				elem.GetPlayerText().SetColor(Color.White);
				elem.GetRoleText().SetColor(Color.White);
				elem.GetPlayerText().SetOpacity(1.0);
				elem.GetRoleText().SetOpacity(1.0);
			}

			if (SCR_Global.IsAdmin(SCR_PlayerController.GetLocalPlayerId()))
			{
				elem.SetKickShown(currentPlayerId > 0);
				if (slotData.GetIsLockedSlot())
					elem.ShowLocked();
			}

			ApplySlotRollState(i, slotData);
			OnSlotRowBuilt(i, slotData);
			break;
		}

		// Taking or leaving a slot changes whether this player's dice work
		if (COA_SlottingManager.GetInstance().IsPlayerInASlot(SCR_PlayerController.GetLocalPlayerId()) != m_bLocalHoldsSlot)
			RefreshRollStates();
		
		// Rebuild orbat if this slot affects the ORBAT view (leader/medic roles)
		COA_ESlotType slotType = slotData.GetSlotType();
		if (slotType == COA_ESlotType.TEAM_LEADER
			|| slotType == COA_ESlotType.SQUAD_LEADER
			|| slotType == COA_ESlotType.MEDIC)
		{
			RebuildOrbat();
		}
		
		// Refresh unslotted players list
		UpdateUnslottedPlayersList();

		InsertIfPlacedInGame(slotData);
	}

	//------------------------------------------------------------------------------------------------
	//! Closes the menu and spawns the local player when they are placed in this slot during the mission
	//! \param[in] slotData the changed slot
	protected void InsertIfPlacedInGame(COA_SlotData slotData)
	{
		if (m_Gamemode.m_GamemodeState == COA_EGamemodeState.GAME
			&& slotData.GetSlotCurrentPlayerId() == SCR_PlayerController.GetLocalPlayerId()
			&& !slotData.GetIsDeadSlot())
			InitilizePlayer();
	}

	/**
	 * Rebuilds only the ORBAT list without touching the main slot list.
	 * Called by UpdateSlotInPlace when a leader or medic slot changes.
	 * Replicates the leader-insertion logic of PopulateGroupsAndSlots, but orbat-only.
	 */
	private void RebuildOrbat()
	{
		m_cOrbatListBoxComponent.Clear();
		
		if (!m_fSelectedFaction)
			return;
		
		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		array<SCR_AIGroup> groups = GetPlayableGroupsForSelectedFaction();
		bool isAdmin = SCR_Global.IsAdmin(GetGame().GetPlayerController().GetPlayerId());

		foreach (SCR_AIGroup group : groups)
		{
			if (group.IsPrivate() && !isAdmin)
				continue;

			RplId groupId;
			if (!COA_ReplicationHelper.GetRplId(group, groupId))
				continue;
			int leadersInGroup = 0;

			int orbatGroupIndex = m_cOrbatListBoxComponent.AddItemGroup(
				null, group, "{55D48B298362DA71}UI/Listbox/GroupListBoxOrbatElementNonAdmin.layout");

			Color groupColor = group.GetFaction().GetFactionColor();
			m_cOrbatListBoxComponent.GetCRFElementComponent(orbatGroupIndex).GetGroupUnderline().SetColor(groupColor);

			// Walk slots in their configured order (same as PopulateGroupsAndSlots) - look each one
			// up directly by ID instead of scanning the whole slot map for a resource match, which
			// could pair a slot to the wrong group/row depending on map<K,V>'s unspecified iteration
			// order (same bug class fixed in AddSlotsToGroup).
			foreach (int slotId : slottingManager.GetAllSlotIDsForGroup(groupId))
			{
				COA_SlotData slotData = slottingManager.GetSlotData(slotId);
				if (!slotData)
					continue;

				if (GetGame().GetFactionManager().GetFactionByKey(slotData.GetSlotFactionKey()) != m_fSelectedFaction)
					continue;

				COA_ESlotType slotType = slotData.GetSlotType();
				if ((slotType == COA_ESlotType.TEAM_LEADER
					|| slotType == COA_ESlotType.SQUAD_LEADER
					|| slotType == COA_ESlotType.MEDIC)
					&& slotData.GetSlotCurrentPlayerId() > 0)
				{
					AddLeaderToOrbat(slotData, slotId, orbatGroupIndex, leadersInGroup);
					leadersInGroup++;
				}
			}

			if (leadersInGroup == 0)
				m_cOrbatListBoxComponent.RemoveItem(orbatGroupIndex);
		}
	}
	
	/**
	 * Gets all playable groups for the selected faction
	 * @return Array of playable groups
	 */
	private array<SCR_AIGroup> GetPlayableGroupsForSelectedFaction()
	{
		array<SCR_AIGroup> factionGroups = COA_SlottingManager.GetInstance().GetAllGroups(m_fSelectedFaction.GetFactionKey());
		
		if (factionGroups.IsEmpty())
			return new array<SCR_AIGroup>;
		
		return factionGroups;
	}
	
	/**
	 * Populates the UI with groups and their slots
	 * @param groups - Array of groups to display
	 * @param slotMap - Array of all slot data
	 */
	private void PopulateGroupsAndSlots(array<SCR_AIGroup> groups, map<int, ref COA_SlotData> slotMap)
	{
		bool isAdmin = SCR_Global.IsAdmin(GetGame().GetPlayerController().GetPlayerId());
		
		foreach(SCR_AIGroup group : groups)
		{	
			// Skip private groups for non-admins
			if(group.IsPrivate() && !isAdmin)
				continue;
			
			//For UI
			bool isGroupFull = true;
			
			// Track counts for this group
			int leadersInGroup = 0;
			int playersInGroup = 0;
			int deadPlayersInGroup = 0;
			
			// Add group to UI
			int groupIndex = m_cSlotListBoxComponent.AddItemGroup(null, group);
			int orbatGroupIndex = m_cOrbatListBoxComponent.AddItemGroup(null, group, "{55D48B298362DA71}UI/Listbox/GroupListBoxOrbatElementNonAdmin.layout");
			
			// Set group colors
			Color groupColor = group.GetFaction().GetFactionColor();
			
			if(group.GetFaction().GetFactionKey() == "INDFOR")
				m_cSlotListBoxComponent.GetCRFElementComponent(groupIndex).GetGroupIcon().SetColor(groupColor);
			
			m_cSlotListBoxComponent.GetCRFElementComponent(groupIndex).GetGroupUnderline().SetColor(groupColor);
			m_cOrbatListBoxComponent.GetCRFElementComponent(orbatGroupIndex).GetGroupUnderline().SetColor(groupColor);
			m_cSlotListBoxComponent.GetCRFElementComponent(groupIndex).GetGroupIcon().LoadImageFromSet(0, SCR_Faction.Cast(group.GetFaction()).GetGroupFlagImageSet(), group.GetGroupFlag());
			
			// Add admin-only controls
			if(isAdmin)
			{	
				SCR_ButtonTextComponent lockGroupBtn = m_cSlotListBoxComponent.GetCRFElementComponent(groupIndex).GetLockButton();
				if (lockGroupBtn)
					lockGroupBtn.m_OnClicked.Insert(LockGroupSlotsDelayed);
				GetGame().GetCallqueue().Call(SetupAdminGroupIcons, group, groupIndex);
			}
			
			m_cSlotListBoxComponent.GetCRFElementComponent(groupIndex).GetGroupIcon().LoadImageFromSet(0, SCR_Faction.Cast(group.GetFaction()).GetGroupFlagImageSet(), group.GetGroupFlag());
			
			ApplySquadRollState(groupIndex, group);
			ApplySquadSettingsButton(groupIndex, group, isAdmin);

			// Add slots to this group
			AddSlotsToGroup(group, slotMap, groupIndex, orbatGroupIndex, leadersInGroup, playersInGroup, deadPlayersInGroup, isAdmin, isGroupFull);
			
			if (isGroupFull)
				m_cSlotListBoxComponent.GetCRFElementComponent(groupIndex).GetGroupText().SetColor(groupColor);
			
			// Clean up empty groups
			RemoveEmptyGroups(groupIndex, orbatGroupIndex, leadersInGroup, playersInGroup, deadPlayersInGroup, isAdmin);
		}
	}
	
	/**
	 * Sets up admin-specific icons for a group
	 * @param group - Group to set up controls for
	 * @param groupIndex - UI index of the group
	 */
	private void SetupAdminGroupIcons(SCR_AIGroup group, int groupIndex)
	{
		if(group.IsPrivate())
			m_cSlotListBoxComponent.GetCRFElementComponent(groupIndex).ShowLockedIcon();
	}
	
	/**
	 * Adds slots to a group in the UI
	 * @param group - Group to add slots to
	 * @param slotMap - Array of all slot data
	 * @param groupIndex - UI index of the group
	 * @param orbatGroupIndex - UI index in orbat view
	 * @param leadersInGroup - Counter for leaders in group
	 * @param playersInGroup - Counter for players in group
	 * @param deadPlayersInGroup - Counter for dead players in group
	 * @param isAdmin - Whether current player is admin
	 */
	protected void AddSlotsToGroup(SCR_AIGroup group, map<int, ref COA_SlotData> slotMap,
		int groupIndex, int orbatGroupIndex, out int leadersInGroup, out int playersInGroup,
		out int deadPlayersInGroup, bool isAdmin, out bool isGroupFull)
	{
		RplId groupId;
		if (!COA_ReplicationHelper.GetRplId(group, groupId))
			return;
		
		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();

		isGroupFull = true;
		// GetAllSlotIDsForGroup already returns exactly this group's slot IDs - look each one up
		// directly instead of scanning the whole slot map for a resource match. Two slots with the
		// same role (e.g. two Team Leads in one group) share the same resource, and map<K,V>
		// iteration order is unspecified in this engine, so the old resource-search could pair a
		// slot to the wrong visual row (e.g. showing "OPEN" for an occupied slot after a rebuild).
		foreach (int slotId: slottingManager.GetAllSlotIDsForGroup(groupId))
		{
			COA_SlotData slotData = slottingManager.GetSlotData(slotId);
			if (!slotData)
				continue;

			// Skip slots not in this faction
			if (GetGame().GetFactionManager().GetFactionByKey(slotData.GetSlotFactionKey()) != m_fSelectedFaction)
				continue;

			// Skip locked slots for non-admins
			if (slotData.GetIsLockedSlot() && !isAdmin && slotData.GetSlotCurrentPlayerId() <= 0)
				continue;

			// Dead slots that can respawn are hidden; the rest show as KIA
			bool killed = slotData.GetIsDeadSlot();
			if (killed)
			{
				deadPlayersInGroup++;
				if (!ShowAsKilled(slotData))
					continue;
			}

			// Skip dead empty slots
			if (slotData.GetSlotCurrentPlayerId() == 0 && slotData.GetIsDeadSlot())
				continue;

			// Add slot to UI
			int slotIndex = m_cSlotListBoxComponent.AddItemSlot(null, slotId);

			// Count players
			if (slotData.GetSlotCurrentPlayerId() >= 0)
				playersInGroup++;

			// Set player text if slot is taken
			if (slotData.GetSlotCurrentPlayerId() > 0)
			{
				string playerName = GetGame().GetPlayerManager().GetPlayerName(slotData.GetSlotCurrentPlayerId());
				m_cSlotListBoxComponent.GetCRFElementComponent(slotIndex).SetPlayerText(playerName);

				//Sets slot to faction color when selected
				//m_cSlotListBoxComponent.GetCRFElementComponent(slotIndex).GetSlottedWidget().SetVisible(true);
				Color factionColor = GetGame().GetFactionManager().GetFactionByKey(slotData.GetSlotFactionKey()).GetFactionColor();
				m_cSlotListBoxComponent.GetCRFElementComponent(slotIndex).GetPlayerText().SetColor(factionColor);
				m_cSlotListBoxComponent.GetCRFElementComponent(slotIndex).GetRoleText().SetColor(factionColor);

				//Sets the opacity too
				m_cSlotListBoxComponent.GetCRFElementComponent(slotIndex).GetPlayerText().SetOpacity(0.5);
				m_cSlotListBoxComponent.GetCRFElementComponent(slotIndex).GetRoleText().SetOpacity(0.5);

			}
			else
				isGroupFull = false;

			if (killed)
				ShowSlotKilled(slotIndex);

			ApplySlotRollState(slotIndex, slotData);
			OnSlotRowBuilt(slotIndex, slotData);

			// subscribe to SlotButton's m_OnClicked specifically so that
			// clicking LockButton or KickButton does NOT propagate up and accidentally trigger
			// slot selection. Fall back to the element's own m_OnClicked only for layouts that
			// have no dedicated SlotButton (those layouts also have no admin sub-buttons, so
			// propagation interference is not a concern).
			COA_ListBoxElementComponent slotElem = m_cSlotListBoxComponent.GetCRFElementComponent(slotIndex);
			if (slotElem)
			{
				SCR_ButtonTextComponent slotBtn = slotElem.GetSlotButton();
				if (slotBtn)
					slotBtn.m_OnClicked.Insert(SelectSlotDelay);
				else
					slotElem.m_OnClicked.Insert(SelectSlotDelay);
			}

			COA_ESlotType slotType = slotData.GetSlotType();

			// Add leaders/medics to ORBAT view
			if ((slotType == COA_ESlotType.TEAM_LEADER
				|| slotType == COA_ESlotType.SQUAD_LEADER
				|| slotType == COA_ESlotType.MEDIC)
				&& slotData.GetSlotCurrentPlayerId() > 0
				&& !killed)
			{
				AddLeaderToOrbat(slotData, slotId, orbatGroupIndex, leadersInGroup);
				leadersInGroup++;
			}

			// Add admin-only slot controls
			if (isAdmin)
				SetupAdminSlotControls(slotIndex, slotData);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! True when a dead slot shows as KIA instead of being hidden (it can't respawn)
	//! \param[in] slotData
	//! \return
	protected bool ShowAsKilled(COA_SlotData slotData)
	{
		COA_RespawnManager respawnManager = COA_RespawnManager.GetInstance();
		return !respawnManager || !respawnManager.CanSlotRespawn(slotData);
	}

	//------------------------------------------------------------------------------------------------
	protected void ShowSlotKilled(int slotIndex)
	{
		COA_ListBoxElementComponent elem = m_cSlotListBoxComponent.GetCRFElementComponent(slotIndex);
		if (!elem)
			return;

		FrameWidget killedWidget = elem.GetDeathWidget();
		if (killedWidget)
			killedWidget.SetVisible(true);
	}
	
	/**
	 * Adds a leader slot to the ORBAT view
	 * @param slotData - Slot data for the leader
	 * @param slotId - ID of the slot
	 * @param orbatGroupIndex - UI index of group in orbat view
	 * @param leadersInGroup - Counter for leaders in group
	 */
	protected void AddLeaderToOrbat(COA_SlotData slotData, int slotId, int orbatGroupIndex, int leadersInGroup)
	{
		int orbatIndex = m_cOrbatListBoxComponent.AddItemSlot(null, slotId, 
			"{BD36FFAE9AB69175}UI/Listbox/PlayerSlotListboxOrbatElementNonAdmin.layout");
		
		// Set player text
		string playerName = GetGame().GetPlayerManager().GetPlayerName(slotData.GetSlotCurrentPlayerId());
		m_cOrbatListBoxComponent.GetCRFElementComponent(orbatIndex).SetPlayerText(playerName);

		// Show disconnect indicator if player not connected
		if (!GetGame().GetPlayerManager().IsPlayerConnected(slotData.GetSlotCurrentPlayerId()))
			m_cOrbatListBoxComponent.GetCRFElementComponent(orbatIndex).GetDisconnectWidget().SetVisible(true);
		
		// Hide slot button in orbat view
		m_cOrbatListBoxComponent.GetCRFElementComponent(orbatIndex).GetSlotButton().SetVisible(false);
		
		// Set group icon based on first leader's role
		if (leadersInGroup == 0)
		{
			m_cOrbatListBoxComponent.GetCRFElementComponent(orbatGroupIndex).SetRoleImage(
				slotData.GetSlotIconResource(), "groupRoleName");
			
			Color factionColor = GetGame().GetFactionManager().GetFactionByKey(slotData.GetSlotFactionKey()).GetFactionColor();
			m_cOrbatListBoxComponent.GetCRFElementComponent(orbatGroupIndex).SetGroupIconColor(factionColor);
		}

		OnOrbatRowBuilt(orbatIndex, slotData);
	}

	//------------------------------------------------------------------------------------------------
	//! Called after a slot row is filled in (built or updated in place), for mods to add to it
	//! \param[in] slotIndex row index in the slot list
	//! \param[in] slotData
	protected void OnSlotRowBuilt(int slotIndex, COA_SlotData slotData)
	{
	}

	//------------------------------------------------------------------------------------------------
	//! Called after a leader row is added to the ORBAT list, for mods to add to it
	//! \param[in] orbatIndex row index in the ORBAT list
	//! \param[in] slotData
	protected void OnOrbatRowBuilt(int orbatIndex, COA_SlotData slotData)
	{
	}

	//------------------------------------------------------------------------------------------------
	//! \param[in] playerId
	//! \param[in] name
	//! \return the name shown for a player in the player and unslotted lists
	protected string GetPlayerListName(int playerId, string name)
	{
		return name;
	}

	//------------------------------------------------------------------------------------------------
	//! Called after a player row is added to the player or unslotted list, for mods to add to it
	//! \param[in] elem
	//! \param[in] playerId
	protected void OnPlayerRowBuilt(COA_ListBoxElementComponent elem, int playerId)
	{
	}

	//------------------------------------------------------------------------------------------------
	//! Dice, sign-up count and roll text on a slot row
	//! \param[in] slotIndex
	//! \param[in] slotData
	protected void ApplySlotRollState(int slotIndex, COA_SlotData slotData)
	{
		COA_ListBoxElementComponent elem = m_cSlotListBoxComponent.GetCRFElementComponent(slotIndex);
		if (!elem || !m_fSelectedFaction)
			return;

		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		int localPlayerId = SCR_PlayerController.GetLocalPlayerId();
		int slotId = slotData.GetSlotId();
		bool rollable = slottingManager.IsSlotRollable(slotData);

		if (rollable)
		{
			COA_ESlotType slotType = slotData.GetSlotType();
			if (IsSlotTypeOpenInPhase(slotType))
				elem.SetPlayerText("Rolling…");
			else
				elem.SetPlayerText(string.Format("Rolls in phase %1", COA_SlottingManager.GetSlotTypeOpenPhase(slotType) + 1));
		}

		// A rolled squad's slots have no dice of their own
		bool squadRolled = slottingManager.IsSquadRolled(slottingManager.GetSlotGroupId(slotData));
		bool joined = slottingManager.HasRollSignUp(localPlayerId, COA_ERollSignUpKind.SLOT, slotId);
		elem.SetRollState(rollable && !squadRolled, !slottingManager.IsPlayerInASlot(localPlayerId), joined, slottingManager.CountRollSignUps(COA_ERollSignUpKind.SLOT, slotId), m_fSelectedFaction.GetFactionColor());

		COA_RollButtonComponent rollButton = elem.GetRollButton();
		if (rollButton)
		{
			rollButton.m_OnClicked.Remove(OnSlotRollClicked);
			rollButton.m_OnClicked.Insert(OnSlotRollClicked);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! SQUAD ROLL button on a rolled squad's header
	//! \param[in] groupIndex
	//! \param[in] group
	protected void ApplySquadRollState(int groupIndex, SCR_AIGroup group)
	{
		COA_ListBoxElementComponent elem = m_cSlotListBoxComponent.GetCRFElementComponent(groupIndex);
		if (!elem || !group || !m_fSelectedFaction)
			return;

		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		int groupId = group.GetGroupID();
		bool shown;
		if (slottingManager.IsSquadRolled(groupId))
		{
			RplId groupRplId;
			if (COA_ReplicationHelper.GetRplId(group, groupRplId))
			{
				foreach (int slotId : slottingManager.GetAllSlotIDsForGroup(groupRplId))
				{
					if (slottingManager.IsSlotRollable(slottingManager.GetSlotData(slotId)))
					{
						shown = true;
						break;
					}
				}
			}
		}

		int localPlayerId = SCR_PlayerController.GetLocalPlayerId();
		bool joined = slottingManager.HasRollSignUp(localPlayerId, COA_ERollSignUpKind.SQUAD, groupId);
		elem.SetRollState(shown, !slottingManager.IsPlayerInASlot(localPlayerId), joined, slottingManager.CountRollSignUps(COA_ERollSignUpKind.SQUAD, groupId), m_fSelectedFaction.GetFactionColor());

		COA_RollButtonComponent rollButton = elem.GetRollButton();
		if (rollButton)
		{
			rollButton.m_OnClicked.Remove(OnSquadRollClicked);
			rollButton.m_OnClicked.Insert(OnSquadRollClicked);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Settings button on a squad header: admins and the squad's own Squad Leader
	//! \param[in] groupIndex
	//! \param[in] group
	//! \param[in] isAdmin
	protected void ApplySquadSettingsButton(int groupIndex, SCR_AIGroup group, bool isAdmin)
	{
		COA_ListBoxElementComponent elem = m_cSlotListBoxComponent.GetCRFElementComponent(groupIndex);
		if (!elem || !group)
			return;

		COA_IconButtonComponent settingsButton = elem.GetSettingsButton();
		if (!settingsButton)
			return;

		bool shown = isAdmin || COA_SlottingManager.GetInstance().IsSquadLeaderOf(SCR_PlayerController.GetLocalPlayerId(), group.GetGroupID());
		settingsButton.SetShown(shown);
		settingsButton.m_OnClicked.Remove(OnSquadSettingsClicked);
		if (shown)
			settingsButton.m_OnClicked.Insert(OnSquadSettingsClicked);
	}

	//------------------------------------------------------------------------------------------------
	//! Admins get every setting; Squad Leaders get color teams only
	//! \param[in] button
	protected void OnSquadSettingsClicked(SCR_ButtonBaseComponent button)
	{
		COA_ListBoxElementComponent elem = FindRowComponent(button);
		if (!elem || !elem.group)
			return;

		COA_SquadSettingsDialog.Open(elem.group, !SCR_Global.IsAdmin());
	}

	//------------------------------------------------------------------------------------------------
	protected void OpenSlotOptions()
	{
		int side = -1;
		if (m_fSelectedFaction)
			side = COA_SlottingManager.GetFactionEnum(m_fSelectedFaction.GetFactionKey());

		COA_SlotOptionsDialog.Open(side);
	}

	//------------------------------------------------------------------------------------------------
	//! \return one number for every side's roll mode and both all-side options
	protected int GetRollSettingsKey()
	{
		int key = m_Gamemode.GetRollMode("BLUFOR") + m_Gamemode.GetRollMode("OPFOR") * 3 + m_Gamemode.GetRollMode("INDFOR") * 9 + m_Gamemode.GetRollMode("CIV") * 27;
		if (m_Gamemode.m_bRollSpecialties)
			key += 81;

		if (m_Gamemode.m_bRollOnPhaseOpen)
			key += 162;

		return key;
	}

	//------------------------------------------------------------------------------------------------
	//! Re-applies every row's roll state without rebuilding the list
	protected void RefreshRollStates()
	{
		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		int count = m_cSlotListBoxComponent.GetItemCount();
		for (int i = 0; i < count; i++)
		{
			COA_ListBoxElementComponent elem = COA_ListBoxElementComponent.Cast(m_cSlotListBoxComponent.GetElementComponent(i));
			if (!elem)
				continue;

			if (elem.m_iSlotId > 0)
			{
				COA_SlotData slotData = slottingManager.GetSlotData(elem.m_iSlotId);
				if (slotData)
					ApplySlotRollState(i, slotData);
			}
			else if (elem.group)
			{
				ApplySquadRollState(i, elem.group);
			}
		}

		m_bLocalHoldsSlot = slottingManager.IsPlayerInASlot(SCR_PlayerController.GetLocalPlayerId());
		UpdateSideRoll();
		UpdateRollHints();
	}

	//------------------------------------------------------------------------------------------------
	//! Side roll button, rolling text and the players' side-roll popup for the viewed side
	protected void UpdateSideRoll()
	{
		if (!m_fSelectedFaction || !m_wRoot)
			return;

		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		FactionKey factionKey = m_fSelectedFaction.GetFactionKey();
		int faction = COA_SlottingManager.GetFactionEnum(factionKey);

		// The side roll needs the side to roll every slot; the rolling text shows for any rolled slot
		bool sideRollOpen = slottingManager.IsSideRollOpen(factionKey);
		bool hasRollable = sideRollOpen;
		if (!hasRollable)
		{
			foreach (int slotId, COA_SlotData slotData : slottingManager.GetSlotMap())
			{
				if (slotData.GetSlotFactionKey() == factionKey && slottingManager.IsSlotRollable(slotData))
				{
					hasRollable = true;
					break;
				}
			}
		}

		int sideSignUps = slottingManager.CountRollPlayersOnSide(faction);

		int localPlayerId = SCR_PlayerController.GetLocalPlayerId();
		bool holdsSlot = slottingManager.IsPlayerInASlot(localPlayerId);
		bool joined = slottingManager.HasRollSignUp(localPlayerId, COA_ERollSignUpKind.SIDE, faction);
		int count = slottingManager.CountRollSignUps(COA_ERollSignUpKind.SIDE, faction);
		Color sideColor = m_fSelectedFaction.GetFactionColor();
		bool popupWanted = sideRollOpen && !holdsSlot && !SCR_Global.IsAdmin(localPlayerId) && !m_ClosedSideRollPopups.Contains(faction);

		COA_RollButtonComponent headerButton = COA_RollButtonComponent.GetRollButton("SideRollButton", m_wRoot);
		if (headerButton)
		{
			bool headerShown = sideRollOpen && !popupWanted;
			headerButton.SetShown(headerShown);
			if (headerShown)
				headerButton.SetState(!holdsSlot, joined, count, sideColor);

			headerButton.m_OnClicked.Remove(OnSideRollClicked);
			headerButton.m_OnClicked.Insert(OnSideRollClicked);
		}

		TextWidget sideText = TextWidget.Cast(GetCachedWidget("SideRollText"));
		if (sideText)
		{
			string rollingText = GetRollingText(factionKey);
			if (hasRollable && !rollingText.IsEmpty())
				sideText.SetText(string.Format("%1  ·  %2 signed up", rollingText, sideSignUps));
			else
				sideText.SetText("");
		}

		if (!popupWanted)
		{
			CloseSideRollPopupWidget();
			return;
		}

		if (!m_wSideRollPopup)
		{
			m_wSideRollPopup = GetGame().GetWorkspace().CreateWidgets(SIDE_ROLL_POPUP_LAYOUT, m_wRoot);
			if (!m_wSideRollPopup)
				return;

			COA_SideRollPopupComponent newPopup = COA_SideRollPopupComponent.Cast(m_wSideRollPopup.FindHandler(COA_SideRollPopupComponent));
			if (newPopup)
			{
				newPopup.GetOnClose().Insert(CloseSideRollPopup);
				if (newPopup.GetJoinButton())
					newPopup.GetJoinButton().m_OnClicked.Insert(OnSideRollClicked);
			}
		}

		COA_SideRollPopupComponent popup = COA_SideRollPopupComponent.Cast(m_wSideRollPopup.FindHandler(COA_SideRollPopupComponent));
		if (popup)
		{
			popup.SetSide(factionKey);
			popup.SetSignedUp(joined, count, sideColor);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! \param[in] factionKey
	//! \return what a side rolls, e.g. "Rolling: chosen slots and specialties, as each phase opens", or empty
	protected string GetRollingText(FactionKey factionKey)
	{
		int mode = m_Gamemode.GetRollMode(factionKey);
		string what;
		if (mode == COA_ERollMode.EVERY_SLOT)
		{
			what = "every slot";
		}
		else if (mode == COA_ERollMode.CHOSEN)
		{
			what = "chosen slots";
			if (m_Gamemode.m_bRollSpecialties)
				what += " and specialties";
		}
		else if (m_Gamemode.m_bRollSpecialties)
		{
			what = "specialties";
		}
		else
		{
			return string.Empty;
		}

		if (m_Gamemode.m_bRollOnPhaseOpen)
			return "Rolling: " + what + ", as each phase opens";

		return "Rolling: " + what + ", when an admin rolls";
	}

	//------------------------------------------------------------------------------------------------
	//! Phase hint: the dice banner for players without a slot
	protected void UpdateRollHints()
	{
		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		if (!slottingManager || !m_Gamemode || !m_wRoot)
			return;

		int phase = m_Gamemode.m_SlottingState;
		bool anyRollable;
		foreach (int slotId, COA_SlotData slotData : slottingManager.GetSlotMap())
		{
			if (slottingManager.IsSlotRollable(slotData))
			{
				anyRollable = true;
				break;
			}
		}

		int localPlayerId = SCR_PlayerController.GetLocalPlayerId();
		TextWidget hint = TextWidget.Cast(GetCachedWidget("SlotPhaseHint"));
		if (hint)
		{
			bool showDice = anyRollable && !slottingManager.IsPlayerInASlot(localPlayerId);
			if (showDice)
			{
				string text = "No slot yet? Use the dice to sign up, for as many slots as you like.";
				if (m_Gamemode.m_bRollOnPhaseOpen && phase < COA_ESlottingState.EVERYONE)
					text += " Each rolled slot is rolled the moment its phase opens; " + GetPhaseRolesText(phase + 1) + " are next.";

				hint.SetText(text);
			}
			else
			{
				hint.SetText("Other roles unlock when an admin advances the phase.");
			}

			hint.SetVisible(showDice || phase < COA_ESlottingState.EVERYONE);
		}
	}

	//------------------------------------------------------------------------------------------------
	protected string GetPhaseRolesText(int phase)
	{
		if (phase == COA_ESlottingState.LEADERSANDMEDICS)
			return "leaders and medics";

		if (phase == COA_ESlottingState.SPECIALTIES)
			return "specialties";

		return "everyone else";
	}

	//------------------------------------------------------------------------------------------------
	protected void OnSlotRollClicked(SCR_ButtonBaseComponent button)
	{
		COA_ListBoxElementComponent elem = FindRowComponent(button);
		if (elem && elem.m_iSlotId > 0)
			COA_PlayerRplToAuthorityManager.GetInstance().RequestRollSignUp(COA_ERollSignUpKind.SLOT, elem.m_iSlotId);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnSquadRollClicked(SCR_ButtonBaseComponent button)
	{
		COA_ListBoxElementComponent elem = FindRowComponent(button);
		if (elem && elem.group)
			COA_PlayerRplToAuthorityManager.GetInstance().RequestRollSignUp(COA_ERollSignUpKind.SQUAD, elem.group.GetGroupID());
	}

	//------------------------------------------------------------------------------------------------
	protected void OnSideRollClicked()
	{
		if (m_fSelectedFaction)
			COA_PlayerRplToAuthorityManager.GetInstance().RequestRollSignUp(COA_ERollSignUpKind.SIDE, COA_SlottingManager.GetFactionEnum(m_fSelectedFaction.GetFactionKey()));
	}

	//------------------------------------------------------------------------------------------------
	//! Closes the side-roll popup for the viewed side; the header dice takes its place
	protected void CloseSideRollPopup()
	{
		if (m_fSelectedFaction)
			m_ClosedSideRollPopups.Insert(COA_SlottingManager.GetFactionEnum(m_fSelectedFaction.GetFactionKey()));

		CloseSideRollPopupWidget();
		UpdateSideRoll();
	}

	//------------------------------------------------------------------------------------------------
	protected void CloseSideRollPopupWidget()
	{
		if (m_wSideRollPopup)
			m_wSideRollPopup.RemoveFromHierarchy();

		m_wSideRollPopup = null;
	}

	//------------------------------------------------------------------------------------------------
	//! \param[in] button
	//! \return the list row a button sits in
	protected COA_ListBoxElementComponent FindRowComponent(SCR_ButtonBaseComponent button)
	{
		if (!button)
			return null;

		Widget widget = button.GetRootWidget();
		while (widget)
		{
			COA_ListBoxElementComponent elem = COA_ListBoxElementComponent.Cast(widget.FindHandler(COA_ListBoxElementComponent));
			if (elem)
				return elem;

			widget = widget.GetParent();
		}

		return null;
	}


	
	/**
	 * Sets up admin-specific controls for a slot
	 * @param slotIndex - UI index of the slot
	 * @param slotData - Slot data
	 */
	private void SetupAdminSlotControls(int slotIndex, COA_SlotData slotData)
	{
		SCR_ButtonTextComponent lockBtn = m_cSlotListBoxComponent.GetCRFElementComponent(slotIndex).GetLockButton();
		if (lockBtn)
			lockBtn.m_OnClicked.Insert(LockSlotDelay);
		SCR_ButtonTextComponent kickBtn = m_cSlotListBoxComponent.GetCRFElementComponent(slotIndex).GetKickButton();
		if (kickBtn)
			kickBtn.m_OnClicked.Insert(KickSlotDelay);

		// Kick only on slots with a player
		m_cSlotListBoxComponent.GetCRFElementComponent(slotIndex).SetKickShown(slotData.GetSlotCurrentPlayerId() > 0);
		
		if (slotData.GetIsLockedSlot())
			m_cSlotListBoxComponent.GetCRFElementComponent(slotIndex).ShowLocked();
	}
	
	/**
	 * Removes empty groups from the UI
	 * @param groupIndex - UI index of the group
	 * @param orbatGroupIndex - UI index in orbat view
	 * @param leadersInGroup - Counter for leaders in group
	 * @param playersInGroup - Counter for players in group
	 * @param deadPlayersInGroup - Counter for dead players in group
	 * @param isAdmin - Whether current player is admin
	 */
	private void RemoveEmptyGroups(int groupIndex, int orbatGroupIndex, int leadersInGroup, 
		int playersInGroup, int deadPlayersInGroup, bool isAdmin)
	{
		// Remove groups with no leaders from orbat view
		if(leadersInGroup == 0)	
			m_cOrbatListBoxComponent.RemoveItem(orbatGroupIndex);
		
		// Non-admins don't see empty groups
		if(playersInGroup == 0 && !isAdmin)
			m_cSlotListBoxComponent.RemoveItem(groupIndex);
		
		// Admins don't see groups that are empty and have only dead slots
		if(deadPlayersInGroup > 0 && playersInGroup == 0 && isAdmin)
			m_cSlotListBoxComponent.RemoveItem(groupIndex);
	}
	
	/**
	 * Updates the list of unslotted players
	 */
	protected void UpdateUnslottedPlayersList()
	{
		m_cUnslotPlayerListBoxComponent.Clear();
		
		// Get all player IDs
		array<int> playerIds = {};
		GetGame().GetPlayerManager().GetAllPlayers(playerIds);
		
		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		
		foreach(int playerId : playerIds)
		{	
			// Skip invalid players, players without faction, already slotted players, or disconnected players
			if (playerId <= 0)
				continue;
			
			if (slottingManager.GetPlayerSlotFaction(playerId, true))
				continue;
				
			if (!GetGame().GetPlayerManager().IsPlayerConnected(playerId))
				continue;
			
			// Add player to unslotted list
			string playerName = GetPlayerListName(playerId, GetGame().GetPlayerManager().GetPlayerName(playerId));

			int index = m_cUnslotPlayerListBoxComponent.AddItemAndIconPlayer(
				playerName, 
				EMPTY_RESOURCE, 
				"flag", 
				null,
				"{4B1BA5F8E3442E93}UI/Listbox/PlayerListboxElement.layout", 
				playerId);
			
			// Set up selection handler — subscribe to the element's own m_OnClicked
			// (same pattern as the slot list) because GetSelectButton() can return null
			// when SCR_ButtonTextComponent fails to attach, and even when it doesn't,
			// a sub-button click may not update the listbox's m_iCurrentItem before
			// SelectPlayer reads GetSelectedItem(). The element's m_OnClicked fires
			// after OnItemClick has already updated the selection state, so it's safe.
			SCR_ListBoxElementComponent comp = m_cUnslotPlayerListBoxComponent.GetElementComponent(index);
			COA_ListBoxElementComponent crfComp = COA_ListBoxElementComponent.Cast(comp);
			if (crfComp)
				crfComp.m_OnClicked.Insert(SelectPlayerDelay);
			
			// Highlight admins, moderators, and selected players
			SetPlayerStatusColor(playerId, comp);

			if (crfComp)
				OnPlayerRowBuilt(crfComp, playerId);
		}
	}
	
	/**
	 * Schedules the kick slot action with a short delay to avoid UI issues
	 */
	void KickSlotDelay()
	{
		GetGame().GetCallqueue().CallLater(KickSlot, 10, false);
	}
	
	/**
	 * Removes a player from their selected slot
	 * Sets the slot's player ID to 0 (empty)
	 */
	void KickSlot()
	{
		int selectedSlotId = m_cSlotListBoxComponent.GetCRFElementComponent(
			m_cSlotListBoxComponent.GetSelectedItem()).m_iSlotId;
		// Use batched RPC to remove player from slot
		COA_PlayerRplToAuthorityManager.GetInstance().UpdateSlotPlayerID(selectedSlotId, 0);
	}
	
	/**
	 * Schedules the group lock action with a short delay to avoid UI issues
	 */
	void LockGroupSlotsDelayed()
	{
		GetGame().GetCallqueue().Call(LockGroupSlots);
	}
	
	/**
	 * Locks or unlocks all slots in the selected group
	 * Toggles the locked state for the entire group
	 */
	void LockGroupSlots()
	{
		// Get selected group
		COA_ListBoxElementComponent selectedElement = m_cSlotListBoxComponent.GetCRFElementComponent(
			m_cSlotListBoxComponent.GetSelectedItem());
		
		if(!selectedElement || !selectedElement.group)
			return;
		
		SCR_AIGroup aiGroup = selectedElement.group;
		
		// Get group ID for network sync
		RplId groupRplID;
		if (!COA_ReplicationHelper.GetRplId(aiGroup, groupRplID))
			return;
		
		// Get all slot IDs for this group
		array<int> slotsInGroup = COA_SlottingManager.GetInstance().GetAllSlotIDsForGroup(groupRplID);
		
		// If group is currently private (locked), unlock it
		if(aiGroup.IsPrivate())
		{
			COA_PlayerRplToAuthorityManager.GetInstance().UpdateGroupLockedState(groupRplID, false);
			
			// Unlock all slots in group using batched updates
			foreach(int slotId : slotsInGroup)
			{
				// Use batched RPC to unlock slot
				COA_PlayerRplToAuthorityManager.GetInstance().UpdateSlotLockedState(slotId, false);
			}
		}
		// If group is currently unlocked, lock it
		else
		{
			COA_PlayerRplToAuthorityManager.GetInstance().UpdateGroupLockedState(groupRplID, true);
			
			// Lock all slots in group using batched updates
			foreach(int slotId : slotsInGroup)
			{
				// Use batched RPC: lock slot and remove player in one call
				COA_PlayerRplToAuthorityManager.GetInstance().UpdateSlotLockedState(slotId, true);
			}
		}
	}
	
	/**
	 * Schedules the slot lock action with a short delay to avoid UI issues
	 */
	void LockSlotDelay()
	{
		GetGame().GetCallqueue().Call(LockSlot);
	}
	
	/**
	 * Locks or unlocks a selected slot
	 * Toggles between locked and unlocked state
	 */
	void LockSlot()
	{
		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		if (!slottingManager || !m_cSlotListBoxComponent)
			return;

		COA_ListBoxElementComponent selectedComponent = m_cSlotListBoxComponent.GetCRFElementComponent(
			m_cSlotListBoxComponent.GetSelectedItem());
		if (!selectedComponent)
			return;

		int selectedSlotId = selectedComponent.m_iSlotId;
		
		RplComponent groupRplComponent = RplComponent.Cast(Replication.FindItem(slottingManager.GetSlotData(selectedSlotId).GetSlotCurrentGroup()));
		if (!groupRplComponent)
			return;

		SCR_AIGroup tempGroup = SCR_AIGroup.Cast(groupRplComponent.GetEntity());
		if (!tempGroup || tempGroup.IsPrivate())
			return;
		
		bool isCurrentlyLocked = slottingManager.GetSlotData(selectedSlotId).GetIsLockedSlot();
		
		// Toggle slot lock state using batched updates
		if(isCurrentlyLocked)
			// Use batched RPC to unlock slot
			COA_PlayerRplToAuthorityManager.GetInstance().UpdateSlotLockedState(selectedSlotId, false);
		else
			// Use batched RPC to lock slot
			COA_PlayerRplToAuthorityManager.GetInstance().UpdateSlotLockedState(selectedSlotId, true);
	}
	
	/**
	 * Opens the preview menu
	 * Closes the slotting menu and returns to the preview screen
	 */
	void OpenSlottingMenu()
	{
		GetGame().GetMenuManager().CloseMenuByPreset(ChimeraMenuPreset.COA_SlottingMenu);
		GetGame().GetMenuManager().OpenMenu(ChimeraMenuPreset.COA_PreviewMenu);
	}
	
	/**
	 * Advances the gamemode to the next state
	 * Admin-only functionality
	 */
	void AdvanceMenu()
	{
		COA_PlayerRplToAuthorityManager.GetInstance().RequestAdvanceGamemodeState(false);
	}
	
	/**
	 * Updates the menu each frame
	 * @param tDelta - Time since last update
	 */
	override void OnMenuUpdate(float tDelta)
	{
		if (m_UIPolish)
			m_UIPolish.Update(tDelta);

		// RoleList holds the slot list's rows (see InitializeListComponents)
		if (m_LoadoutPreview)
			m_LoadoutPreview.Update(tDelta, GetCachedWidget("RoleList"));

		super.OnMenuUpdate(tDelta);

		// One rebuild per frame however many slot updates arrived; a rebuild also redraws the dice
		if (m_bSlotsDirty)
		{
			m_bSlotsDirty = false;
			m_bRollStatesDirty = false;
			UpdateSlots();
		}
		else if (m_bRollStatesDirty)
		{
			m_bRollStatesDirty = false;
			RefreshRollStates();
		}
		
		// Update time display
		UpdateTimeDisplay();
		
		// Update player lists
		UpdatePlayerLists();
		
		// Update chat panel if available
		if (m_ChatPanel)
			m_ChatPanel.OnUpdateChat(tDelta);
		
		// Update player count text
		int playerCount = GetGame().GetPlayerManager().GetPlayerCount();
		TextWidget.Cast(GetCachedWidget("PlayersText")).SetText(playerCount.ToString() + " players");
		
		// Update faction ratio calculation
		UpdateRatioCalculation(playerCount);
		
		// Update faction slot counts
		UpdateFactionSlotCounts();
		
		// Command panel: leaders of the selected faction (checked twice a second)
		m_fCommandListTimer += tDelta;
		if (m_fCommandListTimer >= COMMAND_LIST_INTERVAL)
		{
			m_fCommandListTimer = 0;
			RefreshCommandList();
		}

		// Update slotting phase display
		UpdateSlottingPhaseDisplay();
		
		// Show additional controls for admins
		UpdateAdminUI();

		// Repeat slot-list navigation while D-pad up/down is held, not just on the initial tap
		UpdateSlotListRepeat(tDelta);
	}

	/**
	 * Polled every frame so holding COA_SlottingListNext/Prev keeps stepping through the slot
	 * list, not just the initial tap that AddActionListener's DOWN trigger already handles.
	 * The underlying list widget scrolls on its own while a d-pad direction is held (native
	 * engine behavior, unrelated to this), which is what motivated adding this: without it the
	 * list visibly scrolls but the script-tracked highlighted slot never follows along.
	 * @param tDelta - Time since last update
	 */
	protected void UpdateSlotListRepeat(float tDelta)
	{
		InputManager im = GetGame().GetInputManager();
		float nextVal = im.GetActionValue("COA_SlottingListNext");
		float prevVal = im.GetActionValue("COA_SlottingListPrev");

		int heldDirection = 0;
		if (nextVal > 0.5)
			heldDirection = 1;
		else if (prevVal > 0.5)
			heldDirection = -1;

		// Direction released or just changed - the DOWN-trigger listener already handles the
		// initial step for a fresh press, so just (re)start the hold timer here.
		if (heldDirection == 0 || heldDirection != m_iSlotListHoldDirection)
		{
			m_iSlotListHoldDirection = heldDirection;
			m_fSlotListHoldTimer = 0;
			return;
		}

		// Same direction still held - wait out an initial delay, then repeat at a steady rate
		m_fSlotListHoldTimer += tDelta;

		if (m_fSlotListHoldTimer >= 0.4)
		{
			m_fSlotListHoldTimer -= 0.12;
			MoveSlotListFocus(heldDirection);
		}
	}
	
	/**
	 * Updates the in-game time display with proper formatting
	 */
	private void UpdateTimeDisplay()
	{
		TimeContainer timeContainer = ChimeraWorld.CastFrom(GetGame().GetWorld()).GetTimeAndWeatherManager().GetTime();
		int hours = timeContainer.m_iHours;
		int minutes = timeContainer.m_iMinutes;
		
		string minuteString;
		string hourString;
		
		// Format minutes with leading zero if needed
		if(minutes < 10)
			minuteString = "0" + minutes.ToString();
		else
			minuteString = minutes.ToString();
		
		// Format hours with leading zero if needed
		if(hours < 10)
			hourString = "0" + hours.ToString();
		else
			hourString = hours.ToString();
		
		TextWidget.Cast(GetCachedWidget("TimeText")).SetText(hourString + ":" + minuteString);
	}
	
	/**
	 * Updates player lists in the UI
	 * Shows admins first, then regular players
	 */
	// Widgets looked up by name from OnMenuUpdate, cached because FindAnyWidget searches the whole tree
	protected ref map<string, Widget> m_mCachedWidgets = new map<string, Widget>();
	protected Widget m_wCachedWidgetsRoot;

	/**
	 * FindAnyWidget with a per-menu cache. OnMenuUpdate looks the same widgets up every frame, and
	 * each FindAnyWidget call is a recursive search of the whole menu layout.
	 * @param name - Widget name
	 * @return The widget, or null if it does not exist
	 */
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

	private void UpdatePlayerLists()
	{
		// Get all player IDs
		array<int> playerIds = {};
		GetGame().GetPlayerManager().GetAllPlayers(playerIds);

		// Called every frame - rebuilding re-creates every row's layout and reloads its faction flag texture
		// (a world flag texture logs a GUI error per load), so only rebuild when something the rows show changed
		string signature = BuildPlayerListSignature(playerIds);
		if (signature == m_sPlayerListSignature)
			return;
		m_sPlayerListSignature = signature;

		// Clear the player list
		m_cPlayerListBoxComponent.Clear();
		
		// First add admin players to list
		foreach(int playerId : playerIds)
		{
			if(!GetGame().GetPlayerManager().IsPlayerConnected(playerId) || !SCR_Global.IsAdmin(playerId))
				continue;
				
			AddPlayerToList(playerId);
		}
		
		// Then add non-admin players to list
		foreach(int playerId : playerIds)
		{
			if(!GetGame().GetPlayerManager().IsPlayerConnected(playerId) || SCR_Global.IsAdmin(playerId))
				continue;
				
			AddPlayerToList(playerId);
		}
	}
	
	/**
	 * Captures everything a player list row displays (order, name, faction icon, status color, talking)
	 * so UpdatePlayerLists() can skip rebuilding when nothing changed
	 * @param playerIds - All player IDs from the player manager
	 * @return Signature string of the current player list state
	 */
	private string BuildPlayerListSignature(array<int> playerIds)
	{
		PlayerManager playerManager = GetGame().GetPlayerManager();
		COA_PermissionManager permissionManager = COA_PermissionManager.GetInstance();
		string signature = m_iSelectedplayerId.ToString();

		foreach (int playerId : playerIds)
		{
			if (!playerManager.IsPlayerConnected(playerId))
				continue;

			string factionKey;
			Faction playerFaction = COA_SlottingManager.GetInstance().GetPlayerSlotFaction(playerId, true);
			if (playerFaction)
				factionKey = playerFaction.GetFactionKey();

			signature += string.Format("|%1:%2:%3:%4:%5:%6:%7", playerId, playerManager.GetPlayerName(playerId), factionKey,
				SCR_Global.IsAdmin(playerId), permissionManager.IsModerator(playerId), permissionManager.IsDonator(playerId), IsPlayerShownTalking(playerId));
		}

		return signature;
	}

	/**
	 * @param playerId - ID of the player
	 * @return True if the player list should show this player as talking
	 */
	private bool IsPlayerShownTalking(int playerId)
	{
		if (!CVON_VONGameModeComponent.GetInstance())
			return m_MenuManager.m_aPlayersTalking.Contains(playerId);

		return playerId == SCR_PlayerController.GetLocalPlayerId() && m_VONController.m_bIsBroadcasting;
	}

	private void SetPlayerStatusColor(int playerId, SCR_ListBoxElementComponent comp)
	{
		// Selected player
		if (playerId == m_iSelectedplayerId)
		{
			comp.SetColor(Color.DarkYellow);
			return;
		}
		// Enforce precedence: Admin > Moderator > Donator 
		if (SCR_Global.IsAdmin(playerId))
		{
			comp.SetColor(Color.Red);
			return;
		}

		if (COA_PermissionManager.GetInstance().IsModerator(playerId))
		{
			comp.SetColor(Color.Yellow);
			return;
		}
		
		if (COA_PermissionManager.GetInstance().IsDonator(playerId))
		{
			comp.SetColor(Color.Violet);
			return;
		}
	}
	
	/**
	 * Adds a player to the player list with appropriate faction icon and status color
	 * @param playerId - ID of the player to add
	 */
	protected void AddPlayerToList(int playerId)
	{
		int listIndex;
		ResourceName playerIconResource;
		Faction playerFaction = COA_SlottingManager.GetInstance().GetPlayerSlotFaction(playerId, true);
		
		// Add player with appropriate faction icon
		if (playerFaction)
			playerIconResource = GetFactionIcon(playerFaction.GetFactionKey());
		 else 
			playerIconResource = EMPTY_RESOURCE;
			
		string displayName = GetPlayerListName(playerId, GetGame().GetPlayerManager().GetPlayerName(playerId));

		listIndex = m_cPlayerListBoxComponent.AddItemAndIconPlayer(
			displayName, 
			playerIconResource, 
			"flag", 
			null, 
			"{4B1BA5F8E3442E93}UI/Listbox/PlayerListboxElement.layout");
		
		// Apply appropriate color based on player status
		SCR_ListBoxElementComponent comp = m_cPlayerListBoxComponent.GetElementComponent(listIndex);
		
		SetPlayerStatusColor(playerId, comp);
		
		// Highlight players who are talking
		if (IsPlayerShownTalking(playerId))
			comp.SetTalking();

		COA_ListBoxElementComponent crfComp = COA_ListBoxElementComponent.Cast(comp);
		if (crfComp)
			OnPlayerRowBuilt(crfComp, playerId);
	}
	
	/**
	 * Gets the faction icon resource for a given faction key
	 * @param factionKey - The faction key to get the icon for
	 * @return ResourceName of the faction icon
	 */
	private ResourceName GetFactionIcon(string factionKey)
	{
		if (factionKey == "BLUFOR")
			return m_rBluforIcon;
		if (factionKey == "OPFOR")
			return m_rOpforIcon;
		if (factionKey == "INDFOR")
			return m_rIndforIcon;
		if (factionKey == "CIV")
			return m_rCivIcon;
			
		return EMPTY_RESOURCE;
	}
	
	/**
	 * Updates the ratio calculation display based on player count
	 * @param playerCount - Current number of players
	 */
	private void UpdateRatioCalculation(int playerCount)
	{
		// Get ratio values from UI
		int leftRatio = EditBoxWidget.Cast(GetCachedWidget("RatioBox1")).GetText().ToInt();
		int rightRatio = EditBoxWidget.Cast(GetCachedWidget("RatioBox2")).GetText().ToInt();
		
		// Avoid division by zero
		if(leftRatio + rightRatio == 0)
			return;
		
		// Calculate and display actual player counts based on ratio
		int leftPlayers = Math.Round(playerCount / (leftRatio + rightRatio) * leftRatio);
		int rightPlayers = Math.Round(playerCount / (leftRatio + rightRatio) * rightRatio);
		
		TextWidget.Cast(GetCachedWidget("Final")).SetText(leftPlayers.ToString() + " : " + rightPlayers.ToString());
	}
	
	/**
	 * Updates the faction slot count displays for each valid faction
	 */
	private void UpdateFactionSlotCounts()
	{
		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		
		// Update BLUFOR slot count if faction is valid
		if(slottingManager.IsFactionValid("BLUFOR"))
		{
			TextWidget.Cast(GetCachedWidget("SlotsBlufor")).SetText(m_iTakenBluforSlots.ToString() + "/" + m_iBluforSlots);
			ImageWidget.Cast(GetCachedWidget("BluforFactionLockBG")).SetColor(Color.FromRGBA(63, 63, 63, 0));
			ImageWidget.Cast(GetCachedWidget("BluforFactionLock")).SetColor(Color.FromRGBA(255, 255, 255, 0));
			ButtonWidget.Cast(GetCachedWidget("ButtonBlufor")).SetEnabled(true);
		}

		// Update OPFOR slot count if faction is valid
		if(slottingManager.IsFactionValid("OPFOR"))
		{
			TextWidget.Cast(GetCachedWidget("SlotsOpfor")).SetText(m_iTakenOpforSlots.ToString() + "/" + m_iOpforSlots);
			ImageWidget.Cast(GetCachedWidget("OpforFactionLockBG")).SetColor(Color.FromRGBA(63, 63, 63, 0));
			ImageWidget.Cast(GetCachedWidget("OpforFactionLock")).SetColor(Color.FromRGBA(255, 255, 255, 0));
			ButtonWidget.Cast(GetCachedWidget("ButtonOpfor")).SetEnabled(true);
		}

		// Update INDFOR slot count if faction is valid
		if(slottingManager.IsFactionValid("INDFOR"))
		{
			TextWidget.Cast(GetCachedWidget("SlotsIndfor")).SetText(m_iTakenIndforSlots.ToString() + "/" + m_iIndforSlots);
			ImageWidget.Cast(GetCachedWidget("IndforFactionLockBG")).SetColor(Color.FromRGBA(63, 63, 63, 0));
			ImageWidget.Cast(GetCachedWidget("IndforFactionLock")).SetColor(Color.FromRGBA(255, 255, 255, 0));
			ButtonWidget.Cast(GetCachedWidget("ButtonIndfor")).SetEnabled(true);
		}

		// Update CIV slot count if faction is valid
		if(slottingManager.IsFactionValid("CIV"))
		{
			TextWidget.Cast(GetCachedWidget("SlotsCiv")).SetText(m_iTakenCivSlots.ToString() + "/" + m_iCivSlots);
			ImageWidget.Cast(GetCachedWidget("CivFactionLockBG")).SetColor(Color.FromRGBA(63, 63, 63, 0));
			ImageWidget.Cast(GetCachedWidget("CivFactionLock")).SetColor(Color.FromRGBA(255, 255, 255, 0));
			ButtonWidget.Cast(GetCachedWidget("ButtonCiv")).SetEnabled(true);
		}

		// Faction card fill bars and the slot list's "x / y slotted"
		SetFactionFill("BluforFill", m_iTakenBluforSlots, m_iBluforSlots);
		SetFactionFill("OpforFill", m_iTakenOpforSlots, m_iOpforSlots);
		SetFactionFill("IndforFill", m_iTakenIndforSlots, m_iIndforSlots);
		SetFactionFill("CivFill", m_iTakenCivSlots, m_iCivSlots);
		UpdateSlotListCount();
		UpdateYourSlot();
		UpdateQuickSlot();
	}

	/**
	 * Sizes a faction card's fill bar to taken / total
	 */
	protected void SetFactionFill(string widgetName, int taken, int total)
	{
		Widget fill = GetCachedWidget(widgetName);
		if (!fill)
			return;

		float ratio;
		if (total > 0)
		{
			ratio = taken;
			ratio = Math.Clamp(ratio / total, 0, 1);
		}

		FrameSlot.SetAnchorMax(fill, ratio, 1);
	}

	/**
	 * "18 / 24 slotted" for the faction shown in the slot list
	 */
	protected void UpdateSlotListCount()
	{
		TextWidget countText = TextWidget.Cast(GetCachedWidget("SlotListCount"));
		if (!countText || !m_fSelectedFaction)
			return;

		int taken, total;
		switch (m_fSelectedFaction.GetFactionKey())
		{
			case "BLUFOR": { taken = m_iTakenBluforSlots; total = m_iBluforSlots; break; }
			case "OPFOR": { taken = m_iTakenOpforSlots; total = m_iOpforSlots; break; }
			case "INDFOR": { taken = m_iTakenIndforSlots; total = m_iIndforSlots; break; }
			case "CIV": { taken = m_iTakenCivSlots; total = m_iCivSlots; break; }
		}

		countText.SetText(taken.ToString() + " / " + total.ToString() + " slotted");
	}

	/**
	 * Command panel (left column, "CommandRows"): each slotted squad leader of the selected faction -
	 * rank icon and name - in the same order as the slot list. Rebuilt only when that changes.
	 */
	protected void RefreshCommandList()
	{
		VerticalLayoutWidget rows = VerticalLayoutWidget.Cast(GetCachedWidget("CommandRows"));
		if (!rows || !m_fSelectedFaction)
			return;

		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		if (!slottingManager)
			return;

		PlayerManager playerManager = GetGame().GetPlayerManager();
		bool isAdmin = SCR_Global.IsAdmin(SCR_PlayerController.GetLocalPlayerId());

		array<ResourceName> icons = {};
		array<string> names = {};
		array<string> groupNames = {};
		string signature = m_fSelectedFaction.GetFactionKey();

		foreach (SCR_AIGroup group : GetPlayableGroupsForSelectedFaction())
		{
			if (!group || (group.IsPrivate() && !isAdmin))
				continue;

			RplId groupId;
			if (!COA_ReplicationHelper.GetRplId(group, groupId))
				continue;

			// Shown at the right end of each leader's row
			string groupName = group.GetCustomName();
			if (groupName.IsEmpty())
				groupName = group.GetCustomNameWithOriginal();

			foreach (int slotId : slottingManager.GetAllSlotIDsForGroup(groupId))
			{
				COA_SlotData slotData = slottingManager.GetSlotData(slotId);
				if (!slotData)
					continue;

				if (GetGame().GetFactionManager().GetFactionByKey(slotData.GetSlotFactionKey()) != m_fSelectedFaction)
					continue;

				// Squad leaders only, and only once someone has taken the slot
				if (slotData.GetSlotType() != COA_ESlotType.SQUAD_LEADER)
					continue;

				int playerId = slotData.GetSlotCurrentPlayerId();
				if (playerId <= 0)
					continue;

				string playerName = playerManager.GetPlayerName(playerId);
				icons.Insert(slotData.GetSlotIconResource());
				names.Insert(playerName);
				groupNames.Insert(groupName);
				signature += "|" + slotId.ToString() + ":" + playerName + ":" + groupName;
			}
		}

		if (signature == m_sCommandListSignature)
			return;

		m_sCommandListSignature = signature;

		while (rows.GetChildren())
		{
			rows.GetChildren().RemoveFromHierarchy();
		}

		WorkspaceWidget workspace = GetGame().GetWorkspace();
		foreach (int i, string playerName : names)
		{
			Widget row = workspace.CreateWidgets(COMMAND_ROW_LAYOUT, rows);
			if (!row)
				continue;

			TextWidget nameText = TextWidget.Cast(row.FindAnyWidget("NameText"));
			if (nameText)
				nameText.SetText(playerName);

			TextWidget groupText = TextWidget.Cast(row.FindAnyWidget("GroupText"));
			if (groupText)
				groupText.SetText(groupNames[i]);

			ImageWidget rankIcon = ImageWidget.Cast(row.FindAnyWidget("RankIcon"));
			if (!rankIcon)
				continue;

			// Same as the slot list's role image (COA_ListboxElementComponent.SetRoleImage)
			ResourceName icon = icons[i];
			if (icon.IsEmpty())
				rankIcon.SetVisible(false);
			else if (icon.EndsWith("imageset"))
				rankIcon.LoadImageFromSet(0, icon, "roleimage");
			else
				rankIcon.LoadImageTexture(0, icon);
		}
	}

	/**
	 * "Your slot" chip in the phase status row: the local player's group and role, hidden while
	 * they have no slot
	 */
	protected void UpdateYourSlot()
	{
		Widget chip = GetCachedWidget("YourSlotFrame");
		if (!chip)
			return;

		string slotText;
		int localPlayerId = SCR_PlayerController.GetLocalPlayerId();
		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		COA_SlotData slotData;
		if (slottingManager)
			slotData = slottingManager.GetPlayerSlotData(localPlayerId);

		if (slotData)
		{
			slotText = slotData.GetSlotName();
			SCR_AIGroup group = slottingManager.GetPlayerSlotGroup(localPlayerId);
			if (group)
				slotText = group.GetCustomNameWithOriginal() + "  ·  " + slotText;
		}

		if (slotText == m_sYourSlotText)
			return;

		m_sYourSlotText = slotText;
		chip.SetVisible(!slotText.IsEmpty());

		TextWidget chipText = TextWidget.Cast(GetCachedWidget("YourSlotText"));
		if (chipText)
			chipText.SetText(slotText);

		Widget dot = GetCachedWidget("YourSlotDot");
		Faction slotFaction;
		if (slottingManager)
			slotFaction = slottingManager.GetPlayerSlotFaction(localPlayerId, true);

		if (dot && slotFaction)
			dot.SetColor(slotFaction.GetFactionColor());
	}
	
	/**
	 * Updates the slotting phase display and plays notification sound when phase changes
	 */
	private void UpdateSlottingPhaseDisplay()
	{
		// Check if slotting state has changed
		if(m_LocalSlottingState != m_Gamemode.m_SlottingState)
		{
			// Update local state and play notification sound
			m_LocalSlottingState = m_Gamemode.m_SlottingState;
			AudioSystem.PlaySound("{A4D15A2A486BD70A}Sounds/UI/Samples/Editor/UI_E_Notification_Default.wav");
			UpdateRollHints();
		}

		int rollSettings = GetRollSettingsKey();
		if (rollSettings != m_iLocalRollSettings)
		{
			m_iLocalRollSettings = rollSettings;
			m_bSlotsDirty = true;
			UpdateSideRoll();
			UpdateRollHints();
		}
		
		// Update phase text based on current slotting state
		string phaseText;
		if(m_Gamemode.m_SlottingState == COA_ESlottingState.NOBODY)
			phaseText = "PHASE 1 OF 4  ·  NOBODY CAN SLOT";
		else if(m_Gamemode.m_SlottingState == COA_ESlottingState.LEADERSANDMEDICS)
			phaseText = "PHASE 2 OF 4  ·  LEADERS & MEDICS ONLY";
		else if(m_Gamemode.m_SlottingState == COA_ESlottingState.SPECIALTIES)
			phaseText = "PHASE 3 OF 4  ·  SPECIALTIES";
		else
			phaseText = "PHASE 4 OF 4  ·  OPEN TO EVERYONE";

		TextWidget.Cast(GetCachedWidget("CurrentSlotPhase")).SetText(phaseText);
	}
	
	/**
	 * Updates admin-only UI elements
	 * Shows additional controls for admins
	 */
	private void UpdateAdminUI()
	{
		// Only show admin controls for admins
		if(SCR_Global.IsAdmin(SCR_PlayerController.GetLocalPlayerId()))
		{
			ButtonWidget previewButton = ButtonWidget.Cast(GetCachedWidget("PreviewButton"));
			ButtonWidget gameButton = ButtonWidget.Cast(GetCachedWidget("GameButton"));
			ButtonWidget aarButton = ButtonWidget.Cast(GetCachedWidget("AARButton"));
			ButtonWidget advanceButton = ButtonWidget.Cast(GetCachedWidget("Advance"));
			
			// Enable admin buttons
			gameButton.SetEnabled(true);
			advanceButton.SetEnabled(true);
			
			// Show admin-only UI sections
			GetCachedWidget("SlottingPhases").SetOpacity(1);
			FrameWidget.Cast(GetCachedWidget("AdvanceFrame")).SetOpacity(1);
			GetCachedWidget("TabButtonUnslotted").SetVisible(true);
			SetAdminStripVisible(true);
		}
	}
	
	/**
	 * Schedules the slot selection action with a short delay to avoid UI issues
	 */
	void SelectSlotDelay()
	{
		GetGame().GetCallqueue().Call(SelectSlot);
	}
	
	/**
	 * Handles a player selecting a slot
	 * Different behavior for admins and regular players
	 */
	void SelectSlot()
	{
		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		if (!slottingManager || !m_cSlotListBoxComponent)
			return;
		
		// Get selected slot information
		COA_ListBoxElementComponent comp = COA_ListBoxElementComponent.Cast(
			m_cSlotListBoxComponent.GetElementComponent(m_cSlotListBoxComponent.GetSelectedItem()));
		if (!comp)
			return;

		int slotId = comp.m_iSlotId;
		
		// Exit if no valid slot selected
		if (slotId == 0)
			return;
		
		RplComponent groupRplComponent = RplComponent.Cast(Replication.FindItem(slottingManager.GetSlotData(slotId).GetSlotCurrentGroup()));
		if (!groupRplComponent)
			return;

		SCR_AIGroup tempGroup = SCR_AIGroup.Cast(groupRplComponent.GetEntity());
		if (!tempGroup || tempGroup.IsPrivate())
			return;
		
		// Get current player and slot information
		bool isAdmin = SCR_Global.IsAdmin(GetGame().GetPlayerController().GetPlayerId());
		int localPlayerId = SCR_PlayerController.GetLocalPlayerId();
		
		// Check phase restrictions (if not admin)
		if (!isAdmin && !IsSlotTypeOpenInPhase(slottingManager.GetSlotData(slotId).GetSlotType()))
			return;
		
		// Handle admin selecting a player for a slot
		if (m_iSelectedplayerId > 0 && isAdmin)
		{
			HandleAdminSlotSelection(slotId, slottingManager);
			return;
		}
		
		// Handle regular player slotting
		HandlePlayerSlotSelection(slotId, slottingManager, localPlayerId);
	}
	
	/**
	 * Whether non-admins may take a slot of this type in the current slotting phase
	 */
	protected bool IsSlotTypeOpenInPhase(COA_ESlotType slotType)
	{
		return COA_SlottingManager.IsSlotTypeOpenInPhase(slotType, m_Gamemode.m_SlottingState);
	}

	/**
	 * Finds the open slot on the viewed faction matching the most recent role this player played
	 * that is takeable right now. Lowest slot ID wins so the pick is stable between refreshes.
	 * @return slot ID, or -1 if none (or the player is already slotted)
	 */
	protected int FindQuickSlot()
	{
		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		if (!slottingManager || !m_fSelectedFaction || !m_Gamemode)
			return -1;

		int localPlayerId = SCR_PlayerController.GetLocalPlayerId();
		if (slottingManager.IsPlayerInASlot(localPlayerId))
			return -1;

		bool isAdmin = SCR_Global.IsAdmin(localPlayerId);
		FactionManager factionManager = GetGame().GetFactionManager();

		foreach (int recentRole : COA_PlayerProfile.GetRecentRoles())
		{
			int bestSlotId = -1;
			foreach (int slotId, COA_SlotData slotData : slottingManager.GetSlotMap())
			{
				// SelectSlot treats ID 0 as "nothing selected"
				if (slotId <= 0 || !slotData || slotData.GetSlotRole() != recentRole)
					continue;

				if (slotData.GetSlotCurrentPlayerId() != 0 || slotData.GetIsLockedSlot() || slotData.GetIsDeadSlot())
					continue;

				if (factionManager.GetFactionByKey(slotData.GetSlotFactionKey()) != m_fSelectedFaction)
					continue;

				// Rolled slots go only by roll, for admins too
				if ((!isAdmin && !IsSlotTypeOpenInPhase(slotData.GetSlotType())) || slottingManager.IsSlotRollable(slotData))
					continue;

				SCR_AIGroup group = COA_EntityHelper.GetGroupFromRplId(slotData.GetSlotCurrentGroup());
				if (!group || group.IsPrivate())
					continue;

				if (bestSlotId < 0 || slotId < bestSlotId)
					bestSlotId = slotId;
			}

			if (bestSlotId >= 0)
				return bestSlotId;
		}

		return -1;
	}

	/**
	 * Shows the quick slot button when the player is unslotted and one of their recent roles is open
	 */
	protected void UpdateQuickSlot()
	{
		Widget frame = GetCachedWidget("QuickSlotFrame");
		if (!frame)
			return;

		m_iQuickSlotId = FindQuickSlot();
		if (m_iQuickSlotId < 0)
		{
			frame.SetVisible(false);
			return;
		}

		COA_SlotData slotData = COA_SlottingManager.GetInstance().GetSlotData(m_iQuickSlotId);
		string text = slotData.GetSlotName();
		SCR_AIGroup group = COA_EntityHelper.GetGroupFromRplId(slotData.GetSlotCurrentGroup());
		if (group)
			text = group.GetCustomNameWithOriginal() + "  ·  " + text;

		TextWidget buttonText = TextWidget.Cast(frame.FindAnyWidget("ButtonText"));
		if (buttonText)
			buttonText.SetText(text);

		frame.SetVisible(true);
	}

	/**
	 * Quick slot button: takes the slot found by FindQuickSlot (re-checked, it may have been taken)
	 */
	protected void TakeQuickSlot()
	{
		int slotId = FindQuickSlot();
		if (slotId < 0)
		{
			UpdateQuickSlot();
			return;
		}

		HandlePlayerSlotSelection(slotId, COA_SlottingManager.GetInstance(), SCR_PlayerController.GetLocalPlayerId());
	}

	/**
	 * Handles an admin selecting a player for a slot
	 * @param slotId - ID of the selected slot
	 * @param slottingManager - Reference to the slotting manager
	 */
	private void HandleAdminSlotSelection(int slotId, COA_SlottingManager slottingManager)
	{
		int currentPlayerId = slottingManager.GetSlotData(slotId).GetSlotCurrentPlayerId();
		
		// If selected player is already in this slot, unslot them
		if (currentPlayerId == m_iSelectedplayerId)
		{
			// remove player from slot
			COA_PlayerRplToAuthorityManager.GetInstance().UpdateSlotPlayerID(slotId, 0);
			m_iSelectedplayerId = 0;
			// Clear visual selection from whichever player list is currently active
			if (m_bShowingUnslotted)
				m_cUnslotPlayerListBoxComponent.SetItemSelected(m_cUnslotPlayerListBoxComponent.GetSelectedItem(), false, false, false);
			else
				m_cPlayerListBoxComponent.SetItemSelected(m_cPlayerListBoxComponent.GetSelectedItem(), false, false, false);
		} 
		// If slot is empty, move player to this slot
		else if (currentPlayerId == 0) 
		{
			// If player is already in another slot, remove them first
			if (slottingManager.IsPlayerInASlot(m_iSelectedplayerId))
			{
				int currentSlotId = slottingManager.GetPlayerSlotID(m_iSelectedplayerId);
				// remove player from current slot
				COA_PlayerRplToAuthorityManager.GetInstance().UpdateSlotPlayerID(currentSlotId, 0);
			}
			
			// Move player to the new slot
			COA_PlayerRplToAuthorityManager.GetInstance().UpdateSlotPlayerID(slotId, m_iSelectedplayerId);
			
			// Reset selection
			m_iSelectedplayerId = 0;
			// Clear visual selection from whichever player list is currently active
			if (m_bShowingUnslotted)
				m_cUnslotPlayerListBoxComponent.SetItemSelected(m_cUnslotPlayerListBoxComponent.GetSelectedItem(), false, false, false);
			else
				m_cPlayerListBoxComponent.SetItemSelected(m_cPlayerListBoxComponent.GetSelectedItem(), false, false, false);
		}
	}
	
	/**
	 * Handles a regular player selecting a slot
	 * @param slotId - ID of the selected slot
	 * @param slottingManager - Reference to the slotting manager
	 * @param localPlayerId - ID of the local player
	 */
	private void HandlePlayerSlotSelection(int slotId, COA_SlottingManager slottingManager, int localPlayerId)
	{
		COA_SlotData slotData = slottingManager.GetSlotData(slotId);
		int currentPlayerId = slotData.GetSlotCurrentPlayerId();
		
		// Skip if slot is already taken by someone else, or is a KIA slot
		if ((currentPlayerId != 0 && currentPlayerId != localPlayerId) || slotData.GetIsDeadSlot())
			return;

		// Rolled slots go only by roll
		if (currentPlayerId == 0 && slottingManager.IsSlotRollable(slotData))
			return;
		
		// If player is already in this slot, unslot them
		if (currentPlayerId == localPlayerId)
		{
			// remove player from slot
			COA_PlayerRplToAuthorityManager.GetInstance().UpdateSlotPlayerID(slotId, 0);
		} 
		// If slot is empty, move player to this slot
		else if (currentPlayerId == 0) 
		{
			// If player is already in another slot, remove them first
			if (slottingManager.IsPlayerInASlot(localPlayerId))
			{
				int currentSlotId = slottingManager.GetPlayerSlotID(localPlayerId);
				// remove player from current slot
				COA_PlayerRplToAuthorityManager.GetInstance().UpdateSlotPlayerID(currentSlotId, 0);
			}
			
			// Move player to the new slot
			COA_PlayerRplToAuthorityManager.GetInstance().UpdateSlotPlayerID(slotId, localPlayerId);
		}
	}
	
	/**
	 * Enables Voice-Over-Network (VON) when the push-to-talk button is pressed
	 */
	void Action_VONon()
	{
		GetGame().GetCallqueue().Remove(LobbyVoNDisableDelayed);

		// Get VON component and configure for transmission
		SCR_VoNComponent von = SCR_VoNComponent.Cast(
			GetGame().GetPlayerController().GetControlledEntity().FindComponent(SCR_VoNComponent));

		von.SetTransmitRadio(GetVoNTransiver());
		von.SetCommMethod(ECommMethod.SQUAD_RADIO);
		von.SetCapture(true);
	}

	/**
	 * Gets a radio transceiver for VON communication
	 * @return RadioTransceiver object configured for voice communication
	 */
	RadioTransceiver GetVoNTransiver()
	{
		// Get player entity and inventory
		IEntity playerEntity = GetGame().GetPlayerController().GetControlledEntity();
		SCR_InventoryStorageManagerComponent inventory = SCR_InventoryStorageManagerComponent.Cast(
			playerEntity.FindComponent(SCR_InventoryStorageManagerComponent));

		// Get all items in inventory
		array<IEntity> items = {};
		inventory.GetItems(items);

		// Find radio entity
		IEntity radioEntity;
		foreach(IEntity item: items)
		{
			if(item.FindComponent(BaseRadioComponent))
				radioEntity = item;
		}

		// Configure radio
		BaseRadioComponent radio = BaseRadioComponent.Cast(radioEntity.FindComponent(BaseRadioComponent));
		radio.SetPower(true);

		// Configure and return transceiver
		RadioTransceiver transceiver = RadioTransceiver.Cast(radio.GetTransceiver(0));
		if (transceiver)
			transceiver.SetFrequency(10000);

		return transceiver;
	}

	/**
	 * Delayed function to disable VON
	 * Called after push-to-talk button is released
	 */
	void LobbyVoNDisableDelayed()
	{
		SCR_VoNComponent von = SCR_VoNComponent.Cast(
			GetGame().GetPlayerController().GetControlledEntity().FindComponent(SCR_VoNComponent));

		von.SetCommMethod(ECommMethod.DIRECT);
		von.SetCapture(false);
	}

	/**
	 * Disables VON when push-to-talk button is released
	 */
	void Action_VONOff()
	{
		GetGame().GetCallqueue().Call(LobbyVoNDisableDelayed);
	}
	
	/**
	 * Handles chat toggle action
	 * Opens chat panel when chat key is pressed
	 */
	void Action_OnCOA_ChatToggleAction()
	{
		if (!m_ChatPanel)
			return;
		
		// Use a small frame delay to avoid UI interaction issues
		GetGame().GetCallqueue().Call(OpenChatWrap);
	}
	
	/**
	 * Opens the chat panel if not already open
	 */
	void OpenChatWrap()
	{
		if (!m_ChatPanel.IsOpen())
		{
			SCR_ChatPanelManager.GetInstance().OpenChatPanel(m_ChatPanel);
		}
	}
	
	/**
	 * Handles exit/back action
	 * Opens pause menu instead of directly exiting to prevent accidental exits
	 */
	void Action_Exit()
	{
		// Use a small frame delay to avoid UI interaction issues
		GetGame().GetCallqueue().Call(OpenPauseMenuWrap);
	}
	
	/**
	 * Opens the pause menu
	 */
	void OpenPauseMenuWrap()
	{
		ArmaReforgerScripted.OpenPauseMenu();
	}
}

//! Roll won popup (COA_RollWonPopup.layout): what the player won, closed by its X or its OK button
class COA_RollWonPopupComponent : SCR_ScriptedWidgetComponent
{
	protected const string FROM_WIDGET_NAME = "RollWonFrom";
	protected const string ROLE_WIDGET_NAME = "RollWonRole";
	protected const string SIDE_WIDGET_NAME = "RollWonSide";
	protected const string SQUAD_WIDGET_NAME = "RollWonSquad";
	protected const string NOTE_WIDGET_NAME = "RollWonNote";
	protected const string CLOSE_BUTTON_NAME = "RollWonPopupCloseButton";
	protected const string OK_BUTTON_NAME = "RollWonOkButton";

	protected TextWidget m_wFrom;
	protected TextWidget m_wRole;
	protected TextWidget m_wSide;
	protected TextWidget m_wSquad;
	protected TextWidget m_wNote;
	protected ref ScriptInvoker m_OnClose = new ScriptInvoker();

	//------------------------------------------------------------------------------------------------
	override void HandlerAttached(Widget w)
	{
		super.HandlerAttached(w);

		m_wFrom = TextWidget.Cast(w.FindAnyWidget(FROM_WIDGET_NAME));
		m_wRole = TextWidget.Cast(w.FindAnyWidget(ROLE_WIDGET_NAME));
		m_wSide = TextWidget.Cast(w.FindAnyWidget(SIDE_WIDGET_NAME));
		m_wSquad = TextWidget.Cast(w.FindAnyWidget(SQUAD_WIDGET_NAME));
		m_wNote = TextWidget.Cast(w.FindAnyWidget(NOTE_WIDGET_NAME));

		SCR_ButtonBaseComponent close = SCR_ButtonBaseComponent.Cast(SCR_WLibComponentBase.GetComponent(SCR_ButtonBaseComponent, CLOSE_BUTTON_NAME, w));
		if (close)
			close.m_OnClicked.Insert(OnCloseClicked);

		SCR_ButtonBaseComponent ok = SCR_ButtonBaseComponent.Cast(SCR_WLibComponentBase.GetComponent(SCR_ButtonBaseComponent, OK_BUTTON_NAME, w));
		if (ok)
			ok.m_OnClicked.Insert(OnCloseClicked);

		if (!m_wFrom || !m_wRole || !m_wSide || !m_wSquad || !m_wNote || !close || !ok)
			Print("COA_RollWonPopupComponent: " + w.GetName() + " is missing a widget", LogLevel.WARNING);
	}

	//------------------------------------------------------------------------------------------------
	//! \param[in] from which roll won, e.g. "Squad roll"
	//! \param[in] role
	//! \param[in] side
	//! \param[in] sideColor
	//! \param[in] squad text after the side, e.g. "  ·  1-1"
	//! \param[in] note
	void SetWin(string from, string role, string side, Color sideColor, string squad, string note)
	{
		if (m_wFrom)
			m_wFrom.SetText(from);

		if (m_wRole)
			m_wRole.SetText(role);

		if (m_wSide)
		{
			m_wSide.SetText(side);
			if (sideColor)
				m_wSide.SetColor(sideColor);
		}

		if (m_wSquad)
			m_wSquad.SetText(squad);

		if (m_wNote)
			m_wNote.SetText(note);
	}

	//------------------------------------------------------------------------------------------------
	//! \return invoked when the X or OK button is clicked
	ScriptInvoker GetOnClose()
	{
		return m_OnClose;
	}

	//------------------------------------------------------------------------------------------------
	protected void OnCloseClicked()
	{
		m_OnClose.Invoke();
	}
}

//! Side roll popup (COA_SideRollPopup.layout): sign up for any rolled slot on a side
class COA_SideRollPopupComponent : SCR_ScriptedWidgetComponent
{
	protected const string TITLE_WIDGET_NAME = "SideRollPopupTitle";
	protected const string BODY_WIDGET_NAME = "SideRollPopupBody";
	protected const string TEXT_WIDGET_NAME = "SideRollPopupText";
	protected const string CLOSE_BUTTON_NAME = "SideRollPopupCloseButton";
	protected const string JOIN_BUTTON_NAME = "SideRollPopupButton";

	protected TextWidget m_wTitle;
	protected TextWidget m_wBody;
	protected TextWidget m_wText;
	protected COA_RollButtonComponent m_JoinButton;
	protected ref ScriptInvoker m_OnClose = new ScriptInvoker();

	//------------------------------------------------------------------------------------------------
	override void HandlerAttached(Widget w)
	{
		super.HandlerAttached(w);

		m_wTitle = TextWidget.Cast(w.FindAnyWidget(TITLE_WIDGET_NAME));
		m_wBody = TextWidget.Cast(w.FindAnyWidget(BODY_WIDGET_NAME));
		m_wText = TextWidget.Cast(w.FindAnyWidget(TEXT_WIDGET_NAME));
		m_JoinButton = COA_RollButtonComponent.GetRollButton(JOIN_BUTTON_NAME, w);

		SCR_ButtonBaseComponent close = SCR_ButtonBaseComponent.Cast(SCR_WLibComponentBase.GetComponent(SCR_ButtonBaseComponent, CLOSE_BUTTON_NAME, w));
		if (close)
			close.m_OnClicked.Insert(OnCloseClicked);

		if (!m_wTitle || !m_wBody || !m_wText || !m_JoinButton || !close)
			Print("COA_SideRollPopupComponent: " + w.GetName() + " is missing a widget", LogLevel.WARNING);
	}

	//------------------------------------------------------------------------------------------------
	void SetSide(FactionKey side)
	{
		if (m_wTitle)
			m_wTitle.SetText(string.Format("ROLL FOR ANY %1 SLOT", side));

		if (m_wBody)
			m_wBody.SetText(string.Format("Not picky about your role? Sign up and you're in the draw for every %1 slot being rolled. Win one and it's yours. You can close this; the Side Roll button next to “Rolling” above does the same.", side));

		if (m_wText)
			m_wText.SetText(string.Format("players in the %1 draw", side));
	}

	//------------------------------------------------------------------------------------------------
	//! \param[in] joined the local player is signed up
	//! \param[in] count sign-ups
	//! \param[in] sideColor
	void SetSignedUp(bool joined, int count, Color sideColor)
	{
		if (!m_JoinButton)
			return;

		m_JoinButton.SetState(true, joined, count, sideColor);
		if (joined)
			m_JoinButton.SetText("SIGNED UP");
		else
			m_JoinButton.SetText("JOIN SIDE ROLL");
	}

	//------------------------------------------------------------------------------------------------
	COA_RollButtonComponent GetJoinButton()
	{
		return m_JoinButton;
	}

	//------------------------------------------------------------------------------------------------
	//! \return invoked when the X button is clicked
	ScriptInvoker GetOnClose()
	{
		return m_OnClose;
	}

	//------------------------------------------------------------------------------------------------
	protected void OnCloseClicked()
	{
		m_OnClose.Invoke();
	}
}
