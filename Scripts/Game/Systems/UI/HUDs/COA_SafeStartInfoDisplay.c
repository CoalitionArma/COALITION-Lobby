class COA_SafeStartInfoDisplay : SCR_InfoDisplayExtended
{
	//------------------------------------------------------------------------------------------------
	// UI widget references
	//------------------------------------------------------------------------------------------------
	protected OverlayWidget m_wSafeStartInfoPanel;
	
	// Mission Info
	protected TextWidget m_wMissionTitleValue;
	protected TextWidget m_wMissionAuthorValue;
	protected TextWidget m_wMissionTypeValue;
	protected TextWidget m_wSideRatiosValue;
	protected TextWidget m_wSafeStartHardLimitValue;
	protected TextWidget m_wMissionLengthValue;
	protected TextWidget m_wJIPAfterSafestartValue;
	protected TextWidget m_wRespawnValue;
	protected TextWidget m_wRespawnDetail;		// tickets / cutoff line under the respawn row
	protected Widget m_wMissionMetaDot;
	protected TextWidget m_wRallyPointsValue;
	protected TextWidget m_wEspionageValue;
	
	// Equipment
	protected TextWidget m_wFactionNameValue;
	protected TextWidget m_wRadiosValue;
	protected TextWidget m_wMapValue;
	protected TextWidget m_wBinocularsValue;
	protected TextWidget m_wEntrenchingToolValue;
	protected TextWidget m_wNightVisionValue;
	protected TextWidget m_wFlashlightValue;
	
	//------------------------------------------------------------------------------------------------
	// Manager references
	//------------------------------------------------------------------------------------------------
	protected COA_SafestartManager m_SafestartManager = null;
	protected COA_Gamemode m_Gamemode = null;
	
	//------------------------------------------------------------------------------------------------
	// State variables
	//------------------------------------------------------------------------------------------------
	protected bool m_bInitialized = false;
	protected bool m_bDataLoaded = false;
	protected int m_iSettingsRevision;	//!< mission settings the shown data was read from

	// Values that mean "not available" are drawn muted (linear palette)
	protected static ref Color s_Lazy_s_ValueColor;
	//! Created on first use: a static initialiser that runs code counts against the Game module's shared static-init budget
	protected static Color s_ValueColor()
	{
		if (!s_Lazy_s_ValueColor)
		{
			s_Lazy_s_ValueColor = new Color(0.8632, 0.8879, 0.9301, 1);
		}
		return s_Lazy_s_ValueColor;
	}
	protected static ref Color s_Lazy_s_MutedColor;
	//! Created on first use: a static initialiser that runs code counts against the Game module's shared static-init budget
	protected static Color s_MutedColor()
	{
		if (!s_Lazy_s_MutedColor)
		{
			s_Lazy_s_MutedColor = new Color(0.3968, 0.4564, 0.6038, 1);
		}
		return s_Lazy_s_MutedColor;
	}
	
	//------------------------------------------------------------------------------------------------
	// Override functions
	//------------------------------------------------------------------------------------------------
	
	/**
	 * Main update method called each frame
	 */
	override protected void DisplayUpdate(IEntity owner, float timeSlice)
	{
		super.DisplayUpdate(owner, timeSlice);
		
		// Initialize references if needed
		if (!m_bInitialized)
		{
			if (!InitializeReferences())
				return;
			m_bInitialized = true;
		}
		
		// An admin changed a mission setting: read it all again
		if (m_Gamemode && m_iSettingsRevision != m_Gamemode.GetMissionSettingsRevision())
		{
			m_iSettingsRevision = m_Gamemode.GetMissionSettingsRevision();
			m_bDataLoaded = false;
		}

		// Load mission data once, but only after player has taken a playable slot (not spectator)
		if (!m_bDataLoaded && m_Gamemode)
		{
			// Get player ID and check if they have a faction slot
			int playerId = SCR_PlayerController.GetLocalPlayerId();
			COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
			
			if (slottingManager)
			{
				Faction playerFaction = slottingManager.GetPlayerSlotFaction(playerId, true);
				
				// Only load data if player has a faction AND is not in spectator
				if (playerFaction)
				{
					IEntity playerEntity = SCR_PlayerController.GetLocalControlledEntity();
					if (playerEntity && !COA_EntityHelper.IsSpectator(playerEntity))
					{
						LoadMissionData();
						m_bDataLoaded = true;
					}
				}
			}
		}
		
		// Handle visibility based on safestart status
		if (m_SafestartManager && m_wSafeStartInfoPanel)
		{
			bool safestartActive = m_SafestartManager.GetSafestartStatus();
			COA_PlayerControllerManager playerControllerManager = COA_PlayerControllerManager.GetInstance();
			bool hudVisible = playerControllerManager.m_bHUDVisible;
			bool infoVisible = playerControllerManager.m_bSafestartInfoVisible;

			m_wSafeStartInfoPanel.SetVisible(safestartActive && hudVisible && infoVisible);
		}
	}
	
	//------------------------------------------------------------------------------------------------
	/**
	 * Initializes all widget and manager references
	 */
	protected bool InitializeReferences()
	{
		// Get manager references
		m_SafestartManager = COA_SafestartManager.GetInstance();
		m_Gamemode = COA_Gamemode.GetInstance();
		
		if (!m_SafestartManager || !m_Gamemode)
			return false;
		
		// Get main panel
		m_wSafeStartInfoPanel = OverlayWidget.Cast(m_wRoot.FindAnyWidget("SafeStartInfoPanel"));
		
		// Get mission info widgets
		m_wMissionTitleValue = TextWidget.Cast(m_wRoot.FindAnyWidget("MissionTitleValue"));
		m_wMissionAuthorValue = TextWidget.Cast(m_wRoot.FindAnyWidget("MissionAuthorValue"));
		m_wMissionTypeValue = TextWidget.Cast(m_wRoot.FindAnyWidget("MissionTypeValue"));
		m_wSideRatiosValue = TextWidget.Cast(m_wRoot.FindAnyWidget("SideRatiosValue"));
		m_wSafeStartHardLimitValue = TextWidget.Cast(m_wRoot.FindAnyWidget("SafeStartHardLimitValue"));
		m_wMissionLengthValue = TextWidget.Cast(m_wRoot.FindAnyWidget("MissionLengthValue"));
		m_wJIPAfterSafestartValue = TextWidget.Cast(m_wRoot.FindAnyWidget("JIPAfterSafestartValue"));
		m_wRespawnValue = TextWidget.Cast(m_wRoot.FindAnyWidget("RespawnValue"));
		m_wRespawnDetail = TextWidget.Cast(m_wRoot.FindAnyWidget("RespawnDetail"));
		m_wMissionMetaDot = m_wRoot.FindAnyWidget("MissionMetaDot");
		m_wRallyPointsValue = TextWidget.Cast(m_wRoot.FindAnyWidget("RallyPointsValue"));
		m_wEspionageValue = TextWidget.Cast(m_wRoot.FindAnyWidget("EspionageValue"));
		
		// Get equipment widgets
		m_wFactionNameValue = TextWidget.Cast(m_wRoot.FindAnyWidget("FactionNameValue"));
		m_wRadiosValue = TextWidget.Cast(m_wRoot.FindAnyWidget("RadiosValue"));
		m_wMapValue = TextWidget.Cast(m_wRoot.FindAnyWidget("MapValue"));
		m_wBinocularsValue = TextWidget.Cast(m_wRoot.FindAnyWidget("BinocularsValue"));
		m_wEntrenchingToolValue = TextWidget.Cast(m_wRoot.FindAnyWidget("EntrenchingToolValue"));
		m_wNightVisionValue = TextWidget.Cast(m_wRoot.FindAnyWidget("NightVisionValue"));
		m_wFlashlightValue = TextWidget.Cast(m_wRoot.FindAnyWidget("FlashlightValue"));
		
		return AreWidgetsValid();
	}
	
	//------------------------------------------------------------------------------------------------
	/**
	 * Validates that all required widgets are present
	 */
	protected bool AreWidgetsValid()
	{
		return m_wSafeStartInfoPanel && m_wMissionTitleValue && m_wMissionAuthorValue && 
		       m_wMissionTypeValue && m_wSideRatiosValue && m_wSafeStartHardLimitValue && 
		       m_wMissionLengthValue && m_wJIPAfterSafestartValue && m_wRespawnValue && 
		       m_wEspionageValue && m_wFactionNameValue && m_wRadiosValue && m_wMapValue &&
			   m_wRallyPointsValue;
	}
	
	//------------------------------------------------------------------------------------------------
	//! Sets a row value; "No" / "Off" / "N/A" style values are drawn muted so what you do have stands out
	protected void SetValue(TextWidget widget, string value)
	{
		if (!widget)
			return;

		widget.SetText(value);

		string lower = value;
		lower.ToLower();
		if (lower == "no" || lower == "off" || lower == "n/a" || lower == "none" || lower == "unknown")
			widget.SetColor(s_MutedColor());
		else
			widget.SetColor(s_ValueColor());
	}

	//------------------------------------------------------------------------------------------------
	/**
	 * Loads and displays mission data
	 */
	protected void LoadMissionData()
	{
		if (!m_Gamemode)
			return;
		
		// Load mission info
		LoadMissionInfo();
		
		// Load equipment info
		LoadEquipmentInfo();
	}
	
	//------------------------------------------------------------------------------------------------
	/**
	 * Loads basic mission information
	 */
	protected void LoadMissionInfo()
	{
		// Mission Title - Get from GetGame().GetMissionName()
		string missionTitle = "Unknown Mission";
		if (GetGame().GetMissionName())
			missionTitle = GetGame().GetMissionName();
		m_wMissionTitleValue.SetText(missionTitle);
		
		// Mission Author - Get from mission header
		string missionAuthor = "Unknown";
		SCR_MissionHeader missionHeader = SCR_MissionHeader.Cast(GetGame().GetMissionHeader());
		if (missionHeader && missionHeader.m_sAuthor && !missionHeader.m_sAuthor.IsEmpty())
			missionAuthor = missionHeader.m_sAuthor;
		m_wMissionAuthorValue.SetText(string.Format("by %1", missionAuthor));
		
		// Mission Type - Get from mission header's game mode (the separator dot hides with it)
		string missionType;
		if (missionHeader && missionHeader.m_sGameMode && !missionHeader.m_sGameMode.IsEmpty())
			missionType = missionHeader.m_sGameMode;
		m_wMissionTypeValue.SetText(missionType);
		m_wMissionTypeValue.SetVisible(!missionType.IsEmpty());
		if (m_wMissionMetaDot)
			m_wMissionMetaDot.SetVisible(!missionType.IsEmpty());
		
		// Side Ratios
		string sideRatios = "N/A";
		if (m_Gamemode.m_sFactionOneKey && m_Gamemode.m_sFactionTwoKey)
		{
			string factionOneName = m_Gamemode.m_sFactionOneKey;
			string factionTwoName = m_Gamemode.m_sFactionTwoKey;
			int ratioOne = m_Gamemode.m_iFactionOneRatio;
			int ratioTwo = m_Gamemode.m_iFactionTwoRatio;
			
			sideRatios = string.Format("%1 %2:%3 %4", factionOneName, ratioOne, ratioTwo, factionTwoName);
		}
		m_wSideRatiosValue.SetText(sideRatios);
		
		// Safe Start Limit
		string safeStartLimit;
		if (m_Gamemode.m_bUseSafestartTimeLimit && m_Gamemode.m_iSafestartTimeLimit > 0)
		{
			int minutes = m_Gamemode.m_iSafestartTimeLimit;
			safeStartLimit = string.Format("%1:00", minutes.ToString(2));
		}
		else
		{
			safeStartLimit = "No";
		}
		SetValue(m_wSafeStartHardLimitValue, safeStartLimit);
		
		// Mission Length
		string missionLength;
		if (m_Gamemode.m_iTimeLimitMinutes > 0)
		{
			int hours = m_Gamemode.m_iTimeLimitMinutes / 60;
			int minutes = m_Gamemode.m_iTimeLimitMinutes % 60;
			missionLength = string.Format("%1:%2:00", hours, minutes.ToString(2));
		}
		else
		{
			missionLength = "Unlimited";
		}
		SetValue(m_wMissionLengthValue, missionLength);
		
		// JIP After Safestart
		string jipAfterSafestart;
		if (m_Gamemode.m_bLockUnusedSlots)
			jipAfterSafestart = "No";
		else
			jipAfterSafestart = "Yes";
		SetValue(m_wJIPAfterSafestartValue, jipAfterSafestart);
		
		// Respawn
		string respawnStatus;
		string respawnDetail;
		if (m_Gamemode.m_bRespawnEnabled)
		{
			int seconds = m_Gamemode.m_iTimeToRespawn;
			int minutes = seconds / 60;
			int remainingSeconds = seconds % 60;
			string timeString;
			
			if (minutes > 0)
				timeString = string.Format("%1:%2", minutes, remainingSeconds.ToString(2));
			else
				timeString = string.Format("0:%1", seconds.ToString(2));
			
			// Get player's faction tickets
			int tickets = 0;
			SCR_PlayerController playerController = SCR_PlayerController.Cast(GetGame().GetPlayerController());
			if (playerController)
			{
				SCR_FactionManager factionManager = SCR_FactionManager.Cast(GetGame().GetFactionManager());
				if (factionManager)
				{
					Faction playerFaction = factionManager.GetPlayerFaction(playerController.GetPlayerId());
					if (playerFaction)
					{
						string factionKey = playerFaction.GetFactionKey();
						switch (factionKey)
						{
							case "BLUFOR":
								tickets = m_Gamemode.m_iBLUFORTickets;
								break;
							case "OPFOR":
								tickets = m_Gamemode.m_iOPFORTickets;
								break;
							case "INDFOR":
								tickets = m_Gamemode.m_iINDFORTickets;
								break;
							case "CIV":
								tickets = m_Gamemode.m_iCIVTickets;
								break;
						}
					}
				}
			}
			
			// Tickets and cutoff go on the detail line under the row
			if (tickets > 0)
				respawnDetail = string.Format("%1 tickets", tickets);
			else if (tickets == -1)
				respawnDetail = "Unlimited tickets";
			else
				respawnDetail = "No tickets";
			
			if (m_Gamemode.m_iRespawnCutoffMinutes > 0)
				respawnDetail += string.Format("  ·  ends after %1 min", m_Gamemode.m_iRespawnCutoffMinutes);
			
			if (m_Gamemode.m_bWaveRespawn)
				respawnStatus = string.Format("Waves  ·  %1", timeString);
			else
				respawnStatus = string.Format("On  ·  %1", timeString);
		}
		else
		{
			respawnStatus = "Off";
		}
		SetValue(m_wRespawnValue, respawnStatus);
		if (m_wRespawnDetail)
		{
			m_wRespawnDetail.SetText(respawnDetail);
			m_wRespawnDetail.SetVisible(!respawnDetail.IsEmpty());
		}
		
		// Rally Points
		string rallyPointsStatus;
		if (m_Gamemode.m_bRallyPointsEnabled)
			rallyPointsStatus = "On";
		else
			rallyPointsStatus = "Off";
		SetValue(m_wRallyPointsValue, rallyPointsStatus);
		
		// Espionage
		string espionageStatus;
		if (m_Gamemode.m_bMissionAllowsEspionage)
			espionageStatus = "On";
		else
			espionageStatus = "Off";
		SetValue(m_wEspionageValue, espionageStatus);
	}
	
	//------------------------------------------------------------------------------------------------
	/**
	 * Loads equipment availability information
	 */
	protected void LoadEquipmentInfo()
	{
		// Get player's faction and role to check gear script settings
		string factionName = "Unknown";
		string radiosValue = "None";
		string mapValue = "N/A";
		string binocularsValue = "N/A";
		string entrenchingToolValue = "N/A";
		string nightVisionValue = "N/A";
		string flashlightValue = "N/A";
		
		SCR_PlayerController playerController = SCR_PlayerController.Cast(GetGame().GetPlayerController());
		if (playerController)
		{
			int playerId = playerController.GetPlayerId();
			COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
			
			if (slottingManager)
			{
				// Get player's slot data to determine role
				COA_SlotData slotData = slottingManager.GetPlayerSlotData(playerId);
				if (slotData)
				{
					// Get player role from slot resource
					ResourceName slotResource = slotData.GetSlotResource();
					COA_EGearRole playerRole = COA_RoleHelper.ResourceToRole(slotResource);
					string factionKey = slotData.GetSlotFactionKey();
					COA_GearScriptContainer gearScriptSettings = null;
					
					// Get the appropriate gear script settings based on faction
					switch (factionKey)
					{
						case "BLUFOR":
							gearScriptSettings = m_Gamemode.m_BLUFORGearScriptSettings;
							break;
						case "OPFOR":
							gearScriptSettings = m_Gamemode.m_OPFORGearScriptSettings;
							break;
						case "INDFOR":
							gearScriptSettings = m_Gamemode.m_INDFORGearScriptSettings;
							break;
						case "CIV":
							gearScriptSettings = m_Gamemode.m_CIVILIANGearScriptSettings;
							break;
					}
					
					if (gearScriptSettings)
					{
						// Load the gear script config to get faction name and equipment details
						ResourceName gearScriptResource = gearScriptSettings.m_rGearScript;
						if (gearScriptResource)
						{
							COA_GearScriptConfig gearConfig = COA_GearScriptConfig.Cast(
								BaseContainerTools.CreateInstanceFromContainer(
									BaseContainerTools.LoadContainer(gearScriptResource).GetResource().ToBaseContainer()
								)
							);
							
							if (gearConfig)
							{
								// Get faction name
								if (gearConfig.m_FactionName != "")
									factionName = gearConfig.m_FactionName;
								
								// Get role configuration for binoculars
								COA_RoleConfig roleConfig = COA_GearscriptManager.GetRolesConfig().FindRoleConfig(playerRole);
								if (roleConfig)
								{
									// Check for binoculars (leadership/assistant get them)
									COA_ESlotType slotType = roleConfig.m_SlottingType;
									if (slotType == COA_ESlotType.SQUAD_LEADER || 
									    slotType == COA_ESlotType.TEAM_LEADER || 
									    slotType == COA_ESlotType.ASSISTANT)
									{
										ResourceName binocularsPrefab;
										if (slotType == COA_ESlotType.ASSISTANT && gearConfig.m_sAssistantBinocularsPrefab)
											binocularsPrefab = gearConfig.m_sAssistantBinocularsPrefab;
										else if (gearConfig.m_sLeadershipBinocularsPrefab)
											binocularsPrefab = gearConfig.m_sLeadershipBinocularsPrefab;
										
										if (binocularsPrefab)
										{
											// Extract binocular name from prefab path
											string binocularsName = binocularsPrefab;
											int lastSlashIndex = binocularsName.LastIndexOf("/");
											if (lastSlashIndex >= 0)
												binocularsName = binocularsName.Substring(lastSlashIndex + 1, binocularsName.Length() - lastSlashIndex - 1);
											
											// Remove file extension if present
											int dotIndex = binocularsName.LastIndexOf(".");
											if (dotIndex >= 0)
												binocularsName = binocularsName.Substring(0, dotIndex);
											
											binocularsValue = binocularsName;
										}
									}
								}
								
								// Check default inventory items for equipment
								if (gearConfig.m_DefaultInventoryItems)
								{
									foreach (COA_Inventory_Item invItem : gearConfig.m_DefaultInventoryItems)
									{
										if (invItem && invItem.m_sItemPrefab)
										{
											string itemPath = invItem.m_sItemPrefab;
											itemPath.ToLower();
											
											if (itemPath.Contains("map") || itemPath.Contains("Map"))
											{
												mapValue = "Yes";
											}
											else if (itemPath.Contains("etool") || itemPath.Contains("ETool") || itemPath.Contains("entrench") || itemPath.Contains("shovel"))
											{
												entrenchingToolValue = "Yes";
											}
											else if (itemPath.Contains("nvg") || itemPath.Contains("nightvision") || itemPath.Contains("NVG") || itemPath.Contains("NightVision"))
											{
												nightVisionValue = "Yes";
											}
											else if (itemPath.Contains("flashlight") || itemPath.Contains("torch") || itemPath.Contains("Flashlight") || itemPath.Contains("Torch"))
											{
												flashlightValue = "Yes";
											}
										}
									}
								}
								
								// Also check custom gear for the role
								foreach (ref COA_Role_Custom_Gear customGear : gearConfig.m_RolesToSetCustomSettings)
								{
									if (customGear.m_Role != playerRole)
										continue;
									
									foreach (COA_Inventory_Item invItem : customGear.m_AdditionalInventoryItems)
									{
										if (invItem && invItem.m_sItemPrefab)
										{
											string itemPath = invItem.m_sItemPrefab;
											itemPath.ToLower();
											
											if (itemPath.Contains("map") || itemPath.Contains("Map"))
											{
												mapValue = "Yes";
											}
											else if (itemPath.Contains("etool") || itemPath.Contains("ETool") || itemPath.Contains("entrench") || itemPath.Contains("shovel"))
											{
												entrenchingToolValue = "Yes";
											}
											else if (itemPath.Contains("nvg") || itemPath.Contains("nightvision") || itemPath.Contains("NVG") || itemPath.Contains("NightVision"))
											{
												nightVisionValue = "Yes";
											}
											else if (itemPath.Contains("flashlight") || itemPath.Contains("torch") || itemPath.Contains("Flashlight") || itemPath.Contains("Torch"))
											{
												flashlightValue = "Yes";
											}
										}
									}
								}
							}
						}
						
						// Determine radio configuration
						if (gearScriptSettings.m_bEnableRTORadios)
						{
							radiosValue = "RTO Radios";
						}
						else if (gearScriptSettings.m_bEnableGIRadios && gearScriptSettings.m_bEnableLeadershipRadios)
						{
							radiosValue = "SR + LR";
						}
						else if (gearScriptSettings.m_bEnableGIRadios)
						{
							radiosValue = "Short Range Only";
						}
						else if (gearScriptSettings.m_bEnableLeadershipRadios)
						{
							radiosValue = "LR Only";
						}
					}
				}
			}
		}
		
		// Labels live in the layout; values only
		SetValue(m_wFactionNameValue, factionName);
		SetValue(m_wRadiosValue, radiosValue);
		SetValue(m_wMapValue, mapValue);
		SetValue(m_wBinocularsValue, binocularsValue);
		SetValue(m_wEntrenchingToolValue, entrenchingToolValue);
		SetValue(m_wNightVisionValue, nightVisionValue);
		SetValue(m_wFlashlightValue, flashlightValue);
	}
}
