//! Popup for one squad: every setting for admins before the mission, color teams only for its Squad Leader
class COA_SquadSettingsDialog : ChimeraMenuBase
{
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
	protected ref array<string> m_aFlagNames = {};
	protected ref map<Widget, int> m_mRowIndexes = new map<Widget, int>();	//!< Slot row -> pending index

	protected int m_iFlag;
	protected int m_iRespawnMode;
	protected int m_iShared = 1;
	protected int m_iPerSlotRespawns;
	protected bool m_bHidden;
	protected bool m_bSquadRolled;
	protected bool m_bLocked;		//!< Every slot locked; sent back unchanged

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

		GetButtonClicked("FlagPrev").Insert(OnFlagPrev);
		GetButtonClicked("FlagNext").Insert(OnFlagNext);
		GetButtonClicked("RespawnPrev").Insert(OnRespawnPrev);
		GetButtonClicked("RespawnNext").Insert(OnRespawnNext);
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

		m_UIPolish = new COA_MenuPolish(root, true);
	}

	//------------------------------------------------------------------------------------------------
	override void OnMenuUpdate(float tDelta)
	{
		super.OnMenuUpdate(tDelta);
		if (m_UIPolish)
			m_UIPolish.Update(tDelta);

		// Squads can't be edited once the mission runs; color teams still can
		COA_Gamemode gamemode = COA_Gamemode.GetInstance();
		if (!m_bColorOnly && gamemode && gamemode.m_GamemodeState >= COA_EGamemodeState.GAME)
			Close();
	}

	//------------------------------------------------------------------------------------------------
	override void OnMenuClose()
	{
		super.OnMenuClose();

		if (m_SlottingManager)
			m_SlottingManager.GetOnSlottingUpdate().Remove(OnSlottingUpdate);

		if (m_UIPolish)
		{
			m_UIPolish.Cleanup();
			m_UIPolish = null;
		}
	}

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

		m_SlottingManager.GetOnSlottingUpdate().Insert(OnSlottingUpdate);
		Refresh();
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
	}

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
		SCR_ButtonTextComponent button = SCR_ButtonTextComponent.GetButtonText(name, GetRootWidget());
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
	protected static void SetRowText(Widget row, string name, string value)
	{
		TextWidget text = TextWidget.Cast(row.FindAnyWidget(name));
		if (text)
			text.SetText(value);
	}

	//------------------------------------------------------------------------------------------------
	protected static void SetRowVisible(Widget row, string name, bool visible)
	{
		Widget widget = row.FindAnyWidget(name);
		if (widget)
			widget.SetVisible(visible);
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

	//------------------------------------------------------------------------------------------------
	protected void Refresh()
	{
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
			SetText("FlagName", GetFlagDisplayName());

			ImageWidget flagImage = ImageWidget.Cast(GetRootWidget().FindAnyWidget("FlagImage"));
			SCR_Faction faction = SCR_Faction.Cast(group.GetFaction());
			if (flagImage && faction && m_aFlagNames.IsIndexValid(m_iFlag))
				flagImage.LoadImageFromSet(0, faction.GetGroupFlagImageSet(), m_aFlagNames[m_iFlag]);

			bool slotRespawns = HasSlotRespawns();
			SetVisible("RespawnPrev", slotRespawns);
			SetVisible("RespawnBG", slotRespawns);
			SetVisible("RespawnText", slotRespawns);
			SetVisible("RespawnNext", slotRespawns);
			SetVisible("RespawnFixed", !slotRespawns);
			bool shared = slotRespawns && m_iRespawnMode == RESPAWN_SHARED;
			SetVisible("SharedMinus", shared);
			SetVisible("SharedBG", shared);
			SetVisible("SharedCount", shared);
			SetVisible("SharedPlus", shared);
			SetText("RespawnText", GetRespawnText());
			SetText("SharedCount", m_iShared.ToString());

			SetVisible("HiddenCheck", m_bHidden);
			SetVisible("SquadDiceCheck", m_bSquadRolled);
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

		m_mRowIndexes.Clear();

		WorkspaceWidget workspace = GetGame().GetWorkspace();
		PlayerManager playerManager = GetGame().GetPlayerManager();
		foreach (int i, int slotId : m_aSlotIds)
		{
			Widget newRow = workspace.CreateWidgets(SLOT_ROW_LAYOUT, m_wSlotRows);
			if (!newRow)
				break;

			m_mRowIndexes.Set(newRow, i);
			SetRowText(newRow, "NumText", (i + 1).ToString());
			SetRowText(newRow, "RoleText", GetRoleName(m_aRoles[i]));

			int playerId;
			COA_SlotData slotData = m_SlottingManager.GetSlotData(slotId);
			if (slotId != 0 && slotData)
				playerId = slotData.GetSlotCurrentPlayerId();

			if (playerId > 0)
				SetRowText(newRow, "PlayerText", playerManager.GetPlayerName(playerId));
			else if (m_bSquadRolled || m_aRolled[i] != 0)
				SetRowText(newRow, "PlayerText", "Rolling…");
			else
				SetRowText(newRow, "PlayerText", "(Empty)");

			int color = GetShownColor(i);
			SetRowText(newRow, "ColorText", GetColorName(color));
			ImageWidget chip = ImageWidget.Cast(newRow.FindAnyWidget("ColorChip"));
			if (chip)
				chip.SetColor(GetColorTint(color));

			SetRowVisible(newRow, "RolePrev", !m_bColorOnly);
			SetRowVisible(newRow, "RoleNext", !m_bColorOnly);
			SetRowVisible(newRow, "Up", !m_bColorOnly);
			SetRowVisible(newRow, "Down", !m_bColorOnly);
			SetRowVisible(newRow, "Remove", !m_bColorOnly);
			SetRowVisible(newRow, "Dice", !m_bColorOnly && !m_bSquadRolled);
			if (m_aRolled[i] != 0)
				SetRowText(newRow, "DiceText", "Rolled");
			else
				SetRowText(newRow, "DiceText", "Not rolled");

			GetRowClicked(newRow, "Color").Insert(OnColorClicked);
			GetRowClicked(newRow, "RolePrev").Insert(OnRolePrev);
			GetRowClicked(newRow, "RoleNext").Insert(OnRoleNext);
			GetRowClicked(newRow, "Dice").Insert(OnDiceClicked);
			GetRowClicked(newRow, "Up").Insert(OnMoveUp);
			GetRowClicked(newRow, "Down").Insert(OnMoveDown);
			GetRowClicked(newRow, "Remove").Insert(OnRemoveSlot);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! \param[in] row
	//! \param[in] name
	//! \return click invoker of a row's button, m_Unbound when the row lacks it
	protected ScriptInvoker GetRowClicked(Widget row, string name)
	{
		SCR_ButtonTextComponent button = SCR_ButtonTextComponent.GetButtonText(name, row);
		if (button)
			return button.m_OnClicked;

		return m_Unbound;
	}

	//------------------------------------------------------------------------------------------------
	//! \param[in] button
	//! \return the pending index of the slot row holding the button, or -1
	protected int GetRowIndex(SCR_ButtonBaseComponent button)
	{
		Widget widget = button.GetRootWidget();
		while (widget)
		{
			int index;
			if (m_mRowIndexes.Find(widget, index))
				return index;

			widget = widget.GetParent();
		}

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

		Refresh();
	}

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
	protected void CycleRole(SCR_ButtonBaseComponent button, int step)
	{
		int index = GetRowIndex(button);
		int count = m_aRoleChoices.Count();
		if (index < 0 || count == 0)
			return;

		int choice = m_aRoleChoices.Find(m_aRoles[index]);
		choice = (choice + step + count) % count;
		m_aRoles[index] = m_aRoleChoices[choice];
		Refresh();
	}

	//------------------------------------------------------------------------------------------------
	protected void OnRolePrev(SCR_ButtonBaseComponent button)
	{
		CycleRole(button, -1);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnRoleNext(SCR_ButtonBaseComponent button)
	{
		CycleRole(button, 1);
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
	protected void CycleFlag(int step)
	{
		int count = m_aFlagNames.Count();
		if (count == 0)
			return;

		m_iFlag = (m_iFlag + step + count) % count;
		Refresh();
	}

	//------------------------------------------------------------------------------------------------
	protected void OnFlagPrev()
	{
		CycleFlag(-1);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnFlagNext()
	{
		CycleFlag(1);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnRespawnPrev()
	{
		m_iRespawnMode = (m_iRespawnMode + 2) % 3;
		Refresh();
	}

	//------------------------------------------------------------------------------------------------
	protected void OnRespawnNext()
	{
		m_iRespawnMode = (m_iRespawnMode + 1) % 3;
		Refresh();
	}

	//------------------------------------------------------------------------------------------------
	protected void OnSharedMinus()
	{
		m_iShared = Math.Max(m_iShared - 1, 0);
		Refresh();
	}

	//------------------------------------------------------------------------------------------------
	protected void OnSharedPlus()
	{
		m_iShared++;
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
