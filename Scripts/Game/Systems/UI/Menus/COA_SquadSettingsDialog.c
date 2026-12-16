//! Popup for one squad: every setting for admins before the mission, color teams only for its Squad Leader
class COA_SquadSettingsDialog : ChimeraMenuBase
{
//====================================================================================================================
//	 RUNTIME VARIABLES
//====================================================================================================================

	protected static const ResourceName SLOT_ROW_LAYOUT = "{6B10A1C0D2E3F407}UI/layouts/Menus/Slotting/COA_SquadSettingsSlotRow.layout";
	protected static const int RESPAWN_PER_SLOT = 0;
	protected static const int RESPAWN_SHARED = 1;
	protected static const int RESPAWN_UNLIMITED = 2;
	protected static const int COLOR_DEFAULT = -1;		//!< Slot follows its default color team

	protected ref COA_MenuPolish m_UIPolish;
	protected ref ScriptInvoker m_Unbound = new ScriptInvoker();	//!< Stands in for a button missing from the layout

	protected COA_SlottingManager m_SlottingManager;
	protected Widget m_wSlotRows;
	protected RplId m_GroupRplId;
	protected bool m_bColorOnly;
	protected FactionKey m_sFactionKey;

	protected ref array<int> m_aSlotIds = {};				//!< Pending order top-down, 0 = new slot
	protected ref array<int> m_aRoles = {};					//!< COA_EGearRole per pending slot
	protected ref array<int> m_aRolled = {};				//!< 1 = chosen for rolling
	protected ref array<int> m_aColors = {};				//!< COA_EColorTeam override, COLOR_DEFAULT = none
	protected ref array<COA_EGearRole> m_aRoleChoices = {};
	protected ref array<string> m_aRoleNames = {};			//!< Display name per role choice
	protected ref array<COA_ComboBoxComponent> m_aComboBoxes = {};	//!< Every dropdown shown, rows included
	protected ref array<string> m_aFlagNames = {};

	protected int m_iFlag;
	protected int m_iRespawnMode;
	protected int m_iShared = 1;
	protected int m_iSharedAtOpen = -1;		//!< Shared count when the popup opened, -1 = not shared then
	protected bool m_bSharedEdited;			//!< The shared count was changed in the popup
	protected int m_iPerSlotRespawns;
	protected bool m_bHidden;
	protected bool m_bSquadRolled;
	protected bool m_bLocked;		//!< Every slot locked; sent back unchanged
	protected bool m_bRefreshQueued;	//!< Refresh once no dropdown is open
	protected COA_ComboBoxComponent m_FlagCombo;
	protected COA_ComboBoxComponent m_RespawnCombo;

//====================================================================================================================
//	 MENU LIFECYCLE
//====================================================================================================================

	//------------------------------------------------------------------------------------------------
	//! \param[in] group
	//! \param[in] colorOnly true for the Squad Leader's color teams popup
	static void Open(notnull SCR_AIGroup group, bool colorOnly)
	{
		RplId groupRplId;
		if (!COA_ReplicationHelper.GetRplId(group, groupRplId))
			return;

		COA_SquadSettingsDialog dialog = COA_SquadSettingsDialog.Cast(GetGame().GetMenuManager().OpenMenu(ChimeraMenuPreset.COA_SquadSettingsDialog, 0, true, false));
		if (dialog)
			dialog.Init(groupRplId, colorOnly);
	}

	//------------------------------------------------------------------------------------------------
	override void OnMenuOpen()
	{
		super.OnMenuOpen();

		Widget root = GetRootWidget();
		m_wSlotRows = root.FindAnyWidget("SlotRows");
		m_SlottingManager = COA_SlottingManager.GetInstance();

		GetButtonClicked("SharedMinus").Insert(OnSharedMinus);
		GetButtonClicked("SharedPlus").Insert(OnSharedPlus);
		GetButtonClicked("Hidden").Insert(OnHidden);
		GetButtonClicked("SquadDice").Insert(OnSquadDice);
		GetButtonClicked("AddSlot").Insert(OnAddSlot);
		GetButtonClicked("DeleteSquad").Insert(OnDeleteSquad);
		GetButtonClicked("KeepSquad").Insert(OnKeepSquad);
		GetButtonClicked("ConfirmDelete").Insert(OnConfirmDelete);
		GetButtonClicked("ResetColors").Insert(OnResetColors);
		GetButtonClicked("Cancel").Insert(Close);
		GetButtonClicked("Apply").Insert(OnApply);
		SetVisible("ConfirmFrame", false);

		m_UIPolish = new COA_MenuPolish(root, true);
	}

	//------------------------------------------------------------------------------------------------
	override void OnMenuUpdate(float tDelta)
	{
		super.OnMenuUpdate(tDelta);
		if (m_UIPolish)
			m_UIPolish.Update(tDelta);

		// A refresh rebuilds the rows, which would close an open dropdown
		if (m_bRefreshQueued && !COA_ComboBoxComponent.IsAnyOpen(m_aComboBoxes))
			Refresh();
	}

	//------------------------------------------------------------------------------------------------
	override void OnMenuClose()
	{
		super.OnMenuClose();

		if (m_SlottingManager)
		{
			m_SlottingManager.GetOnSlottingUpdate().Remove(OnSlottingUpdate);
			m_SlottingManager.GetOnRollSignUpsChanged().Remove(OnSlottingUpdate);
		}

		if (m_UIPolish)
		{
			m_UIPolish.Cleanup();
			m_UIPolish = null;
		}
	}

//====================================================================================================================
//	 INITIALIZATION
//====================================================================================================================

	//------------------------------------------------------------------------------------------------
	//! \param[in] groupRplId
	//! \param[in] colorOnly true for the Squad Leader's color teams popup
	void Init(RplId groupRplId, bool colorOnly)
	{
		m_GroupRplId = groupRplId;
		m_bColorOnly = colorOnly;

		SCR_AIGroup group = GetGroup();
		if (!group || !m_SlottingManager)
		{
			Close();
			return;
		}

		SCR_Faction faction = SCR_Faction.Cast(group.GetFaction());
		if (faction)
		{
			m_sFactionKey = faction.GetFactionKey();
			faction.GetFlagNames(m_aFlagNames);
		}

		m_iFlag = Math.Max(m_aFlagNames.Find(group.GetGroupFlag()), 0);
		m_bHidden = group.IsPrivate();
		m_bSquadRolled = m_SlottingManager.IsSquadRolled(group.GetGroupID());

		COA_RolesConfig rolesConfig = COA_GearscriptManager.GetRolesConfig();
		if (rolesConfig)
		{
			foreach (COA_RoleConfig roleConfig : rolesConfig.GetRoleConfigArray())
			{
				m_aRoleChoices.Insert(roleConfig.m_Role);
				m_aRoleNames.Insert(GetRoleName(roleConfig.m_Role));
			}
		}

		m_bLocked = true;
		foreach (int slotId : m_SlottingManager.GetAllSlotIDsForGroup(m_GroupRplId))
		{
			COA_SlotData slotData = m_SlottingManager.GetSlotData(slotId);
			if (!slotData)
				continue;

			if (m_aSlotIds.IsEmpty())
				ReadRespawns(slotData);

			m_aSlotIds.Insert(slotId);
			m_aRoles.Insert(slotData.GetSlotRole());
			int rolled;
			if ((slotData.GetRollFlags() & COA_SlotData.ROLL_CHOSEN) != 0)
				rolled = 1;

			m_aRolled.Insert(rolled);
			m_aColors.Insert(slotData.GetColorOverride());
			if (!slotData.GetIsLockedSlot())
				m_bLocked = false;
		}

		if (m_aSlotIds.IsEmpty())
			m_bLocked = false;

		EditBoxWidget callsign = EditBoxWidget.Cast(GetRootWidget().FindAnyWidget("CallsignEdit"));
		if (callsign)
		{
			string name = group.GetCustomName();
			if (name.IsEmpty())
				name = group.COA_GetMissionCallsign();

			callsign.SetText(name);
		}

		if (m_bColorOnly)
		{
			// The slot list takes the room of the admin fields
			MoveWidget("SlotsHeader", -322, 0);
			MoveWidget("SlotListBG", -296, 588);
			MoveWidget("SlotScroll", -296, 588);
		}

		InitFlagCombo();
		InitRespawnCombo();

		m_SlottingManager.GetOnSlottingUpdate().Insert(OnSlottingUpdate);
		m_SlottingManager.GetOnRollSignUpsChanged().Insert(OnSlottingUpdate);
		Refresh();
	}

	//------------------------------------------------------------------------------------------------
	protected void InitFlagCombo()
	{
		m_FlagCombo = COA_ComboBoxComponent.GetComboBox("FlagCombo", GetRootWidget());
		if (!m_FlagCombo)
			return;

		foreach (string flagName : m_aFlagNames)
		{
			flagName.Replace("_", " ");
			m_FlagCombo.AddItem(flagName);
		}

		if (m_aFlagNames.IsIndexValid(m_iFlag))
			m_FlagCombo.SetCurrentItem(m_iFlag);

		m_FlagCombo.m_OnChanged.Insert(OnFlagChanged);
	}

	//------------------------------------------------------------------------------------------------
	//! Items follow the RESPAWN_ values
	protected void InitRespawnCombo()
	{
		m_RespawnCombo = COA_ComboBoxComponent.GetComboBox("RespawnCombo", GetRootWidget());
		if (!m_RespawnCombo)
			return;

		m_RespawnCombo.AddItem("Per slot");
		m_RespawnCombo.AddItem("Shared by the squad");
		m_RespawnCombo.AddItem("Unlimited");
		m_RespawnCombo.SetCurrentItem(m_iRespawnMode);
		m_RespawnCombo.m_OnChanged.Insert(OnRespawnChanged);
	}

	//------------------------------------------------------------------------------------------------
	protected void ReadRespawns(COA_SlotData slotData)
	{
		int remaining = slotData.GetSlotRespawnsRemaining();
		m_iPerSlotRespawns = remaining;
		if (slotData.GetRespawnPoolType() != COA_ERespawnPoolType.PER_GROUP)
			return;

		if (remaining == -1)
		{
			m_iRespawnMode = RESPAWN_UNLIMITED;
			return;
		}

		m_iRespawnMode = RESPAWN_SHARED;
		m_iShared = Math.Max(remaining, 0);
		m_iSharedAtOpen = m_iShared;
	}

//====================================================================================================================
//	 HELPERS
//====================================================================================================================

	//------------------------------------------------------------------------------------------------
	protected SCR_AIGroup GetGroup()
	{
		RplComponent rplComponent = RplComponent.Cast(Replication.FindItem(m_GroupRplId));
		if (!rplComponent)
			return null;

		return SCR_AIGroup.Cast(rplComponent.GetEntity());
	}

	//------------------------------------------------------------------------------------------------
	//! \param[in] index
	//! \return default COA_EColorTeam of the pending slot at index, -1 when the mission sets none
	protected int GetDefaultColor(int index)
	{
		return COLOR_DEFAULT;
	}

	//------------------------------------------------------------------------------------------------
	//! \param[in] index
	//! \return the color a pending slot shows: its override, else its default
	protected int GetShownColor(int index)
	{
		if (m_aColors[index] != COLOR_DEFAULT)
			return m_aColors[index];

		return GetDefaultColor(index);
	}

	//------------------------------------------------------------------------------------------------
	protected static string GetColorName(int color)
	{
		switch (color)
		{
			case COA_EColorTeam.NONE: return "None";
			case COA_EColorTeam.RED: return "Red";
			case COA_EColorTeam.GREEN: return "Green";
			case COA_EColorTeam.BLUE: return "Blue";
			case COA_EColorTeam.YELLOW: return "Yellow";
		}

		return "Default";
	}

	//------------------------------------------------------------------------------------------------
	protected static Color GetColorTint(int color)
	{
		switch (color)
		{
			case COA_EColorTeam.NONE: return Color.FromRGBA(0, 0, 0, 0);
			case COA_EColorTeam.RED: return Color.FromSRGBA(232, 80, 80, 255);
			case COA_EColorTeam.GREEN: return Color.FromSRGBA(92, 196, 128, 255);
			case COA_EColorTeam.BLUE: return Color.FromSRGBA(64, 150, 255, 255);
			case COA_EColorTeam.YELLOW: return Color.FromSRGBA(232, 170, 72, 255);
		}

		return new Color(0.3968, 0.4564, 0.6038, 1);
	}

	//------------------------------------------------------------------------------------------------
	//! \param[in] color
	//! \return the next color in the cycle Red, Green, Blue, Yellow, None
	protected static int GetNextColor(int color)
	{
		switch (color)
		{
			case COA_EColorTeam.RED: return COA_EColorTeam.GREEN;
			case COA_EColorTeam.GREEN: return COA_EColorTeam.BLUE;
			case COA_EColorTeam.BLUE: return COA_EColorTeam.YELLOW;
			case COA_EColorTeam.YELLOW: return COA_EColorTeam.NONE;
		}

		return COA_EColorTeam.RED;
	}

	//------------------------------------------------------------------------------------------------
	protected string GetRoleName(COA_EGearRole role)
	{
		COA_SlotData slotData = new COA_SlotData();
		slotData.SetSlotFactionKey(m_sFactionKey);
		slotData.SetSlotRole(role);
		return slotData.GetSlotName();
	}

	//------------------------------------------------------------------------------------------------
	//! \param[in] name
	//! \return click invoker of the named button, m_Unbound when the layout lacks it
	protected ScriptInvoker GetButtonClicked(string name)
	{
		SCR_ButtonBaseComponent button = SCR_ButtonBaseComponent.Cast(SCR_WLibComponentBase.GetComponent(SCR_ButtonBaseComponent, name, GetRootWidget()));
		if (button)
			return button.m_OnClicked;

		return m_Unbound;
	}

	//------------------------------------------------------------------------------------------------
	protected void MoveWidget(string name, float posY, float sizeY)
	{
		Widget widget = GetRootWidget().FindAnyWidget(name);
		if (!widget)
			return;

		FrameSlot.SetPosY(widget, posY);
		if (sizeY > 0)
			FrameSlot.SetSizeY(widget, sizeY);
	}

	//------------------------------------------------------------------------------------------------
	protected void SetText(string name, string value)
	{
		TextWidget text = TextWidget.Cast(GetRootWidget().FindAnyWidget(name));
		if (text)
			text.SetText(value);
	}

	//------------------------------------------------------------------------------------------------
	protected void SetVisible(string name, bool visible)
	{
		Widget widget = GetRootWidget().FindAnyWidget(name);
		if (widget)
			widget.SetVisible(visible);
	}

	//------------------------------------------------------------------------------------------------
	protected void SetChecked(string name, bool checked)
	{
		COA_OptionComponent option = COA_OptionComponent.GetOption(name, GetRootWidget());
		if (option)
			option.SetChecked(checked);
	}

	//------------------------------------------------------------------------------------------------
	//! \return true until the mission starts
	protected static bool IsRollingOpen()
	{
		COA_Gamemode gamemode = COA_Gamemode.GetInstance();
		return gamemode && gamemode.m_GamemodeState < COA_EGamemodeState.GAME;
	}

	//------------------------------------------------------------------------------------------------
	protected string GetFlagDisplayName()
	{
		if (!m_aFlagNames.IsIndexValid(m_iFlag))
			return "Default";

		string name = m_aFlagNames[m_iFlag];
		name.Replace("_", " ");
		return name;
	}

	//------------------------------------------------------------------------------------------------
	protected string GetRespawnText()
	{
		if (m_iRespawnMode == RESPAWN_SHARED)
			return string.Format("Shared by the squad: %1", m_iShared);

		if (m_iRespawnMode == RESPAWN_UNLIMITED)
			return "Unlimited";

		return "Per slot";
	}

	//------------------------------------------------------------------------------------------------
	protected bool HasSlotRespawns()
	{
		COA_Gamemode gamemode = COA_Gamemode.GetInstance();
		return gamemode && gamemode.m_eRespawnMode == COA_ERespawnMode.SLOT;
	}

//====================================================================================================================
//	 UPDATE METHODS
//====================================================================================================================

	//------------------------------------------------------------------------------------------------
	protected void Refresh()
	{
		m_bRefreshQueued = false;
		SCR_AIGroup group = GetGroup();
		if (!group)
			return;

		string squadName = group.GetCustomNameWithOriginal();
		SetVisible("AdminFields", !m_bColorOnly);
		SetVisible("ColorFields", m_bColorOnly);

		if (m_bColorOnly)
		{
			string title = squadName;
			title.ToUpper();
			SetText("Title", title);

			if (m_SlottingManager.IsSquadLeaderOf(SCR_PlayerController.GetLocalPlayerId(), group.GetGroupID()))
				SetText("Subtitle", m_sFactionKey + "  ·  your squad  ·  color teams only");
			else
				SetText("Subtitle", m_sFactionKey + "  ·  color teams only");

			string rolling = "No squad roll";
			if (m_bSquadRolled)
				rolling = string.Format("Squad roll  ·  %1 signed up", m_SlottingManager.CountRollSignUps(COA_ERollSignUpKind.SQUAD, group.GetGroupID()));

			SetText("InfoText", string.Format("Map symbol: %1     Respawns: %2     Rolling: %3", GetFlagDisplayName(), GetRespawnText(), rolling));
			SetText("SlotsHeader", "SLOTS  ·  COLOR TEAMS");

			int changed;
			foreach (int color : m_aColors)
			{
				if (color != COLOR_DEFAULT)
					changed++;
			}

			if (changed > 0)
				SetText("ColorNote", string.Format("%1 changed from the default. Players get these colors when they take the slot.", changed));
			else
				SetText("ColorNote", "Defaults: each Team Leader starts a team (Red, Green, Blue, Yellow).");
		}
		else
		{
			SetText("Title", "SQUAD SETTINGS");
			SetText("Subtitle", squadName + "  ·  " + m_sFactionKey);
			SetText("SlotsHeader", "SLOTS");

			ImageWidget flagImage = ImageWidget.Cast(GetRootWidget().FindAnyWidget("FlagImage"));
			SCR_Faction faction = SCR_Faction.Cast(group.GetFaction());
			if (flagImage && faction && m_aFlagNames.IsIndexValid(m_iFlag))
				flagImage.LoadImageFromSet(0, faction.GetGroupFlagImageSet(), m_aFlagNames[m_iFlag]);

			bool slotRespawns = HasSlotRespawns();
			SetVisible("RespawnComboSize", slotRespawns);
			SetVisible("RespawnFixed", !slotRespawns);
			bool shared = slotRespawns && m_iRespawnMode == RESPAWN_SHARED;
			SetVisible("SharedMinus", shared);
			SetVisible("SharedBG", shared);
			SetVisible("SharedCount", shared);
			SetVisible("SharedPlus", shared);
			SetText("SharedCount", m_iShared.ToString());

			SetChecked("Hidden", m_bHidden);
			SetVisible("SquadDice", !m_bHidden && IsRollingOpen());
			SetChecked("SquadDice", m_bSquadRolled);
		}

		RefreshSlotRows();
	}

	//------------------------------------------------------------------------------------------------
	protected void RefreshSlotRows()
	{
		if (!m_wSlotRows)
			return;

		Widget row = m_wSlotRows.GetChildren();
		while (row)
		{
			Widget next = row.GetSibling();
			row.RemoveFromHierarchy();
			row = next;
		}

		m_aComboBoxes.Clear();
		if (m_FlagCombo)
			m_aComboBoxes.Insert(m_FlagCombo);

		if (m_RespawnCombo)
			m_aComboBoxes.Insert(m_RespawnCombo);

		WorkspaceWidget workspace = GetGame().GetWorkspace();
		PlayerManager playerManager = GetGame().GetPlayerManager();
		bool squadRollable = !m_bHidden && IsRollingOpen();
		foreach (int i, int slotId : m_aSlotIds)
		{
			Widget newRow = workspace.CreateWidgets(SLOT_ROW_LAYOUT, m_wSlotRows);
			COA_SquadSettingsSlotRowComponent slotRow = COA_SquadSettingsSlotRowComponent.FindRow(newRow);
			if (!slotRow)
				break;

			slotRow.SetIndex(i);
			slotRow.SetRole(GetRoleName(m_aRoles[i]), !m_bColorOnly);
			if (!m_bColorOnly)
				InitRoleCombo(slotRow.GetRoleCombo(), i);

			int playerId;
			COA_SlotData slotData = m_SlottingManager.GetSlotData(slotId);
			if (slotId != 0 && slotData)
				playerId = slotData.GetSlotCurrentPlayerId();

			bool rollable = squadRollable && m_aRoles[i] != COA_EGearRole.ZEUS && !(slotData && slotData.GetIsLockedSlot());
			if (playerId > 0)
				slotRow.SetPlayerText(playerManager.GetPlayerName(playerId));
			else if (rollable && (m_bSquadRolled || m_aRolled[i] != 0))
				slotRow.SetPlayerText("Rolling…");
			else
				slotRow.SetPlayerText("(Empty)");

			int color = GetShownColor(i);
			slotRow.SetColor(GetColorName(color), GetColorTint(color));
			slotRow.SetEditable(!m_bColorOnly);
			slotRow.SetDice(!m_bColorOnly && !m_bSquadRolled && rollable, m_aRolled[i] != 0);

			if (slotRow.GetColorButton())
				slotRow.GetColorButton().m_OnClicked.Insert(OnColorClicked);

			if (slotRow.GetDiceButton())
				slotRow.GetDiceButton().m_OnClicked.Insert(OnDiceClicked);

			if (slotRow.GetUpButton())
				slotRow.GetUpButton().m_OnClicked.Insert(OnMoveUp);

			if (slotRow.GetDownButton())
				slotRow.GetDownButton().m_OnClicked.Insert(OnMoveDown);

			if (slotRow.GetRemoveButton())
				slotRow.GetRemoveButton().m_OnClicked.Insert(OnRemoveSlot);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Role choices in config order; a role missing from the config shows last
	//! \param[in] comboBox
	//! \param[in] index pending slot index
	protected void InitRoleCombo(COA_ComboBoxComponent comboBox, int index)
	{
		if (!comboBox)
			return;

		foreach (string roleName : m_aRoleNames)
		{
			comboBox.AddItem(roleName);
		}

		int choice = m_aRoleChoices.Find(m_aRoles[index]);
		if (choice < 0)
		{
			comboBox.AddItem(GetRoleName(m_aRoles[index]));
			choice = comboBox.GetNumItems() - 1;
		}

		comboBox.SetCurrentItem(choice);
		comboBox.m_OnChanged.Insert(OnRoleChanged);
		m_aComboBoxes.Insert(comboBox);
	}

	//------------------------------------------------------------------------------------------------
	//! \param[in] button
	//! \return the pending index of the slot row holding the button, or -1
	protected int GetRowIndex(SCR_ScriptedWidgetComponent button)
	{
		COA_SquadSettingsSlotRowComponent row = COA_SquadSettingsSlotRowComponent.FindRow(button.GetRootWidget());
		if (row)
			return row.GetIndex();

		return -1;
	}

	//------------------------------------------------------------------------------------------------
	//! Drops pending slots another admin removed; closes when the squad is gone
	protected void OnSlottingUpdate()
	{
		if (!GetGroup())
		{
			Close();
			return;
		}

		array<int> current = m_SlottingManager.GetAllSlotIDsForGroup(m_GroupRplId);
		for (int i = m_aSlotIds.Count() - 1; i >= 0; i--)
		{
			if (m_aSlotIds[i] != 0 && !current.Contains(m_aSlotIds[i]))
				RemovePending(i);
		}

		m_bRefreshQueued = true;
	}

//====================================================================================================================
//	 BUTTON HANDLERS
//====================================================================================================================

	//------------------------------------------------------------------------------------------------
	protected void RemovePending(int index)
	{
		m_aSlotIds.RemoveOrdered(index);
		m_aRoles.RemoveOrdered(index);
		m_aRolled.RemoveOrdered(index);
		m_aColors.RemoveOrdered(index);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnColorClicked(SCR_ButtonBaseComponent button)
	{
		int index = GetRowIndex(button);
		if (index < 0)
			return;

		m_aColors[index] = GetNextColor(GetShownColor(index));
		Refresh();
	}

	//------------------------------------------------------------------------------------------------
	protected void OnRoleChanged(SCR_ComboBoxComponent comboBox, int index)
	{
		int row = GetRowIndex(comboBox);
		if (row < 0 || !m_aRoleChoices.IsIndexValid(index))
			return;

		m_aRoles[row] = m_aRoleChoices[index];
		m_bRefreshQueued = true;
	}

	//------------------------------------------------------------------------------------------------
	protected void OnDiceClicked(SCR_ButtonBaseComponent button)
	{
		int index = GetRowIndex(button);
		if (index < 0)
			return;

		m_aRolled[index] = 1 - m_aRolled[index];
		Refresh();
	}

	//------------------------------------------------------------------------------------------------
	protected void MoveSlot(SCR_ButtonBaseComponent button, int step)
	{
		int index = GetRowIndex(button);
		int target = index + step;
		if (index < 0 || !m_aSlotIds.IsIndexValid(target))
			return;

		m_aSlotIds.SwapItems(index, target);
		m_aRoles.SwapItems(index, target);
		m_aRolled.SwapItems(index, target);
		m_aColors.SwapItems(index, target);
		Refresh();
	}

	//------------------------------------------------------------------------------------------------
	protected void OnMoveUp(SCR_ButtonBaseComponent button)
	{
		MoveSlot(button, -1);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnMoveDown(SCR_ButtonBaseComponent button)
	{
		MoveSlot(button, 1);
	}

	//------------------------------------------------------------------------------------------------
	//! A squad keeps at least one slot; Delete squad removes the rest
	//! \param[in] button
	protected void OnRemoveSlot(SCR_ButtonBaseComponent button)
	{
		int index = GetRowIndex(button);
		if (index < 0 || m_aSlotIds.Count() <= 1)
			return;

		RemovePending(index);
		Refresh();
	}

	//------------------------------------------------------------------------------------------------
	protected void OnAddSlot()
	{
		m_aSlotIds.Insert(0);
		m_aRoles.Insert(COA_EGearRole.RIFLEMAN);
		m_aRolled.Insert(0);
		m_aColors.Insert(COLOR_DEFAULT);
		Refresh();
	}

	//------------------------------------------------------------------------------------------------
	protected void OnFlagChanged(SCR_ComboBoxComponent comboBox, int index)
	{
		m_iFlag = index;
		m_bRefreshQueued = true;
	}

	//------------------------------------------------------------------------------------------------
	protected void OnRespawnChanged(SCR_ComboBoxComponent comboBox, int index)
	{
		m_iRespawnMode = index;
		m_bRefreshQueued = true;
	}

	//------------------------------------------------------------------------------------------------
	protected void OnSharedMinus()
	{
		m_iShared = Math.Max(m_iShared - 1, 0);
		m_bSharedEdited = true;
		Refresh();
	}

	//------------------------------------------------------------------------------------------------
	protected void OnSharedPlus()
	{
		m_iShared++;
		m_bSharedEdited = true;
		Refresh();
	}

	//------------------------------------------------------------------------------------------------
	protected void OnHidden()
	{
		m_bHidden = !m_bHidden;
		Refresh();
	}

	//------------------------------------------------------------------------------------------------
	protected void OnSquadDice()
	{
		m_bSquadRolled = !m_bSquadRolled;
		Refresh();
	}

	//------------------------------------------------------------------------------------------------
	protected void OnResetColors()
	{
		foreach (int i, int color : m_aColors)
		{
			m_aColors[i] = COLOR_DEFAULT;
		}

		Refresh();
	}

	//------------------------------------------------------------------------------------------------
	//! Asks before deleting; names the players who lose their slot
	protected void OnDeleteSquad()
	{
		SCR_AIGroup group = GetGroup();
		if (!group)
			return;

		string title = "DELETE " + group.GetCustomNameWithOriginal() + "?";
		title.ToUpper();
		SetText("ConfirmTitle", title);

		array<int> slotIds = m_SlottingManager.GetAllSlotIDsForGroup(m_GroupRplId);
		array<string> players = {};
		PlayerManager playerManager = GetGame().GetPlayerManager();
		foreach (int slotId : slotIds)
		{
			COA_SlotData slotData = m_SlottingManager.GetSlotData(slotId);
			if (slotData && slotData.GetSlotCurrentPlayerId() > 0)
				players.Insert(playerManager.GetPlayerName(slotData.GetSlotCurrentPlayerId()));
		}

		string message = string.Format("Its %1 slots are removed. ", slotIds.Count());
		if (players.Count() == 1)
			message += players[0] + " goes back to unslotted. ";
		else if (players.Count() > 1)
			message += SCR_StringHelper.Join(", ", players) + " go back to unslotted. ";

		SetText("ConfirmText", message + "This can't be undone.");
		SetVisible("ConfirmFrame", true);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnKeepSquad()
	{
		SetVisible("ConfirmFrame", false);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnConfirmDelete()
	{
		COA_PlayerRplToAuthorityManager.GetInstance().RequestDeleteSquad(m_GroupRplId);
		Close();
	}

	//------------------------------------------------------------------------------------------------
	protected void OnApply()
	{
		COA_PlayerRplToAuthorityManager authority = COA_PlayerRplToAuthorityManager.GetInstance();
		if (m_bColorOnly)
		{
			authority.RequestApplySquadColors(m_GroupRplId, m_aSlotIds, m_aColors);
			Close();
			return;
		}

		string callsign;
		EditBoxWidget callsignEdit = EditBoxWidget.Cast(GetRootWidget().FindAnyWidget("CallsignEdit"));
		if (callsignEdit)
			callsign = callsignEdit.GetText();

		int poolType = COA_ERespawnPoolType.PER_SLOT;
		int respawns = m_iPerSlotRespawns;
		if (m_iRespawnMode == RESPAWN_SHARED)
		{
			poolType = COA_ERespawnPoolType.PER_GROUP;
			respawns = m_iShared;

			// An unedited count keeps respawns used since the popup opened
			if (m_iSharedAtOpen >= 0 && !m_bSharedEdited)
				respawns = COA_SlottingManager.SHARED_RESPAWNS_KEEP;
		}
		else if (m_iRespawnMode == RESPAWN_UNLIMITED)
		{
			poolType = COA_ERespawnPoolType.PER_GROUP;
			respawns = -1;
		}

		authority.RequestApplySquadSettings(m_GroupRplId, callsign, m_iFlag, poolType, respawns, m_bLocked, m_bHidden, m_bSquadRolled, m_aSlotIds, m_aRoles, m_aRolled, m_aColors);
		Close();
	}
}

//! Slot row of Squad settings: role, player, color team, roll toggle and edit buttons
class COA_SquadSettingsSlotRowComponent : SCR_ScriptedWidgetComponent
{
//====================================================================================================================
//	 RUNTIME VARIABLES
//====================================================================================================================

	protected const string NUMBER_WIDGET_NAME = "NumText";
	protected const string ROLE_WIDGET_NAME = "RoleText";
	protected const string ROLE_COMBO_SIZE_NAME = "RoleComboSize";
	protected const string ROLE_COMBO_NAME = "RoleCombo";
	protected const string PLAYER_WIDGET_NAME = "PlayerText";
	protected const string CHIP_WIDGET_NAME = "ColorChip";
	protected const string COLOR_BUTTON_NAME = "Color";
	protected const string DICE_BUTTON_NAME = "Dice";
	protected const string UP_BUTTON_NAME = "Up";
	protected const string DOWN_BUTTON_NAME = "Down";
	protected const string REMOVE_BUTTON_NAME = "Remove";

	protected TextWidget m_wNumber;
	protected TextWidget m_wRole;
	protected Widget m_wRoleComboSize;
	protected TextWidget m_wPlayer;
	protected Widget m_wChip;
	protected COA_ComboBoxComponent m_RoleCombo;
	protected COA_ButtonComponent m_ColorButton;
	protected COA_IconButtonComponent m_DiceButton;
	protected COA_IconButtonComponent m_UpButton;
	protected COA_IconButtonComponent m_DownButton;
	protected COA_ButtonComponent m_RemoveButton;
	protected int m_iIndex = -1;

//====================================================================================================================
//	 INITIALIZATION
//====================================================================================================================

	//------------------------------------------------------------------------------------------------
	override void HandlerAttached(Widget w)
	{
		super.HandlerAttached(w);

		m_wNumber = TextWidget.Cast(w.FindAnyWidget(NUMBER_WIDGET_NAME));
		m_wRole = TextWidget.Cast(w.FindAnyWidget(ROLE_WIDGET_NAME));
		m_wRoleComboSize = w.FindAnyWidget(ROLE_COMBO_SIZE_NAME);
		m_wPlayer = TextWidget.Cast(w.FindAnyWidget(PLAYER_WIDGET_NAME));
		m_wChip = w.FindAnyWidget(CHIP_WIDGET_NAME);
		m_RoleCombo = COA_ComboBoxComponent.GetComboBox(ROLE_COMBO_NAME, w);
		m_ColorButton = COA_ButtonComponent.GetButton(COLOR_BUTTON_NAME, w);
		m_DiceButton = COA_IconButtonComponent.GetIconButton(DICE_BUTTON_NAME, w);
		m_UpButton = COA_IconButtonComponent.GetIconButton(UP_BUTTON_NAME, w);
		m_DownButton = COA_IconButtonComponent.GetIconButton(DOWN_BUTTON_NAME, w);
		m_RemoveButton = COA_ButtonComponent.GetButton(REMOVE_BUTTON_NAME, w);
		if (!m_wNumber || !m_wRole || !m_wRoleComboSize || !m_wPlayer || !m_wChip || !m_RoleCombo || !m_ColorButton
			|| !m_DiceButton || !m_UpButton || !m_DownButton || !m_RemoveButton)
			Print("COA_SquadSettingsSlotRowComponent: " + w.GetName() + " is missing a widget", LogLevel.WARNING);
	}

//====================================================================================================================
//	 PUBLIC METHODS
//====================================================================================================================

	//------------------------------------------------------------------------------------------------
	//! \param[in] index pending slot index; the row shows it from 1
	void SetIndex(int index)
	{
		m_iIndex = index;
		if (m_wNumber)
			m_wNumber.SetText((index + 1).ToString());
	}

	//------------------------------------------------------------------------------------------------
	int GetIndex()
	{
		return m_iIndex;
	}

	//------------------------------------------------------------------------------------------------
	//! \param[in] name
	//! \param[in] editable shows the role dropdown instead of the name
	void SetRole(string name, bool editable)
	{
		if (m_wRole)
		{
			m_wRole.SetText(name);
			m_wRole.SetVisible(!editable);
		}

		if (m_wRoleComboSize)
			m_wRoleComboSize.SetVisible(editable);
	}

	//------------------------------------------------------------------------------------------------
	COA_ComboBoxComponent GetRoleCombo()
	{
		return m_RoleCombo;
	}

	//------------------------------------------------------------------------------------------------
	void SetPlayerText(string text)
	{
		if (m_wPlayer)
			m_wPlayer.SetText(text);
	}

	//------------------------------------------------------------------------------------------------
	//! \param[in] name color team name on the button
	//! \param[in] tint chip color
	void SetColor(string name, Color tint)
	{
		if (m_ColorButton)
			m_ColorButton.SetText(name);

		if (m_wChip)
			m_wChip.SetColor(tint);
	}

	//------------------------------------------------------------------------------------------------
	//! Shows or hides the move and remove buttons
	//! \param[in] editable
	void SetEditable(bool editable)
	{
		if (m_UpButton)
			m_UpButton.SetShown(editable);

		if (m_DownButton)
			m_DownButton.SetShown(editable);

		if (m_RemoveButton)
			m_RemoveButton.GetRootWidget().SetVisible(editable);
	}

	//------------------------------------------------------------------------------------------------
	//! \param[in] shown
	//! \param[in] rolled accent fill and a white dice, else grey
	void SetDice(bool shown, bool rolled)
	{
		if (!m_DiceButton)
			return;

		m_DiceButton.SetShown(shown);
		m_DiceButton.SetActive(rolled);
	}

	//------------------------------------------------------------------------------------------------
	COA_ButtonComponent GetColorButton()
	{
		return m_ColorButton;
	}

	//------------------------------------------------------------------------------------------------
	COA_IconButtonComponent GetDiceButton()
	{
		return m_DiceButton;
	}

	//------------------------------------------------------------------------------------------------
	COA_IconButtonComponent GetUpButton()
	{
		return m_UpButton;
	}

	//------------------------------------------------------------------------------------------------
	COA_IconButtonComponent GetDownButton()
	{
		return m_DownButton;
	}

	//------------------------------------------------------------------------------------------------
	COA_ButtonComponent GetRemoveButton()
	{
		return m_RemoveButton;
	}

//====================================================================================================================
//	 STATIC ACCESSORS
//====================================================================================================================

	//------------------------------------------------------------------------------------------------
	//! \param[in] w a widget in the row, or the row itself
	//! \return the row holding w, or null
	static COA_SquadSettingsSlotRowComponent FindRow(Widget w)
	{
		while (w)
		{
			COA_SquadSettingsSlotRowComponent row = COA_SquadSettingsSlotRowComponent.Cast(w.FindHandler(COA_SquadSettingsSlotRowComponent));
			if (row)
				return row;

			w = w.GetParent();
		}

		return null;
	}
}
