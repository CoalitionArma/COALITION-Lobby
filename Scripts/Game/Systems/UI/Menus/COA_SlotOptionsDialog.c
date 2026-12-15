//! Admin popup over the slotting menu: squad order per side, adding squads and the rolling options
class COA_SlotOptionsDialog : ChimeraMenuBase
{
	protected static const ResourceName SQUAD_ROW_LAYOUT = "{6B10A1C0D2E3F405}UI/layouts/Menus/Slotting/COA_SlotOptionsSquadRow.layout";
	protected static const int SIDE_COUNT = 4;			//!< BLUFOR, OPFOR, INDFOR, CIV
	protected static const int MODE_COUNT = 3;			//!< COA_ERollMode values

	protected ref COA_MenuPolish m_UIPolish;
	protected ref ScriptInvoker m_Unbound = new ScriptInvoker();	//!< Stands in for a button missing from the layout

	protected COA_SlottingManager m_SlottingManager;
	protected COA_Gamemode m_Gamemode;
	protected Widget m_wSquadRows;

	protected int m_iSide = COA_EFactions.BLUFOR;		//!< Side being edited
	protected int m_iTemplate;						//!< Template list index, -1 = empty squad
	protected ref map<int, ref array<int>> m_mOrders = new map<int, ref array<int>>();	//!< COA_EFactions -> pending squad order
	protected ref map<int, int> m_mModes = new map<int, int>();						//!< COA_EFactions -> pending COA_ERollMode
	protected bool m_bRollSpecialties;
	protected bool m_bRollOnPhaseOpen;
	protected ref map<Widget, int> m_mRowGroups = new map<Widget, int>();				//!< Squad row -> group ID

	//------------------------------------------------------------------------------------------------
	static void Open()
	{
		if (SCR_Global.IsAdmin())
			GetGame().GetMenuManager().OpenMenu(ChimeraMenuPreset.COA_SlotOptionsDialog, 0, true, false);
	}

	//------------------------------------------------------------------------------------------------
	override void OnMenuOpen()
	{
		super.OnMenuOpen();

		Widget root = GetRootWidget();
		m_wSquadRows = root.FindAnyWidget("SquadRows");
		m_SlottingManager = COA_SlottingManager.GetInstance();
		m_Gamemode = COA_Gamemode.GetInstance();
		if (!m_SlottingManager || !m_Gamemode)
		{
			Close();
			return;
		}

		m_bRollSpecialties = m_Gamemode.m_bRollSpecialties;
		m_bRollOnPhaseOpen = m_Gamemode.m_bRollOnPhaseOpen;
		for (int faction = 0; faction < SIDE_COUNT; faction++)
		{
			m_mOrders.Set(faction, m_SlottingManager.GetSquadOrder(faction));
			m_mModes.Set(faction, m_Gamemode.GetRollMode(GetSideKey(faction)));
		}

		for (int faction = SIDE_COUNT - 1; faction >= 0; faction--)
		{
			if (!m_mOrders.Get(faction).IsEmpty())
				m_iSide = faction;
		}

		for (int i = 0; i < SIDE_COUNT; i++)
		{
			GetButtonClicked("Side" + i).Insert(OnSideClicked);
		}

		for (int i = 0; i < MODE_COUNT; i++)
		{
			GetButtonClicked("Mode" + i).Insert(OnModeClicked);
		}

		GetButtonClicked("TemplatePrev").Insert(OnTemplatePrev);
		GetButtonClicked("TemplateNext").Insert(OnTemplateNext);
		GetButtonClicked("AddSquad").Insert(OnAddSquad);
		GetButtonClicked("RollSpecialties").Insert(OnRollSpecialties);
		GetButtonClicked("RollOnPhaseOpen").Insert(OnRollOnPhaseOpen);
		GetButtonClicked("ClearSignUps").Insert(OnClearSignUps);
		GetButtonClicked("RollNow").Insert(OnRollNow);
		GetButtonClicked("Cancel").Insert(Close);
		GetButtonClicked("Apply").Insert(OnApply);

		m_SlottingManager.GetOnSlottingUpdate().Insert(OnSlottingUpdate);
		m_UIPolish = new COA_MenuPolish(root, true);

		Refresh();
	}

	//------------------------------------------------------------------------------------------------
	override void OnMenuUpdate(float tDelta)
	{
		super.OnMenuUpdate(tDelta);
		if (m_UIPolish)
			m_UIPolish.Update(tDelta);

		// Admins can't change slots once the mission runs
		if (m_Gamemode && m_Gamemode.m_GamemodeState >= COA_EGamemodeState.GAME)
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
	protected static FactionKey GetSideKey(int faction)
	{
		return typename.EnumToString(COA_EFactions, faction);
	}

	//------------------------------------------------------------------------------------------------
	//! \param[in] button
	//! \param[in] prefix
	//! \return the number at the end of a button's name ("Mode2" -> 2)
	protected static int GetButtonIndex(SCR_ButtonBaseComponent button, string prefix)
	{
		string name = button.GetRootWidget().GetName();
		return name.Substring(prefix.Length(), name.Length() - prefix.Length()).ToInt();
	}

	//------------------------------------------------------------------------------------------------
	//! Keeps the pending order of known squads; squads added or removed meanwhile follow the server
	protected void OnSlottingUpdate()
	{
		for (int faction = 0; faction < SIDE_COUNT; faction++)
		{
			array<int> current = m_SlottingManager.GetSquadOrder(faction);
			array<int> merged = {};
			foreach (int groupId : m_mOrders.Get(faction))
			{
				if (current.Contains(groupId))
					merged.Insert(groupId);
			}

			foreach (int groupId : current)
			{
				if (!merged.Contains(groupId))
					merged.Insert(groupId);
			}

			m_mOrders.Set(faction, merged);
		}

		Refresh();
	}

	//------------------------------------------------------------------------------------------------
	protected void Refresh()
	{
		Widget root = GetRootWidget();

		for (int i = 0; i < SIDE_COUNT; i++)
		{
			SetVisible("Side" + i + "Frame", !m_mOrders.Get(i).IsEmpty());
			SetVisible("Side" + i + "Active", i == m_iSide);
			SetVisible("Side" + i + "Line", i == m_iSide);
			SetText("Side" + i + "Text", GetSideKey(i));
		}

		int mode = m_mModes.Get(m_iSide);
		for (int i = 0; i < MODE_COUNT; i++)
		{
			SetVisible("Mode" + i + "Active", i == mode);
			SetVisible("Mode" + i + "Dot", i == mode);
		}

		SetVisible("RollSpecialtiesCheck", m_bRollSpecialties);
		SetVisible("RollOnPhaseOpenCheck", m_bRollOnPhaseOpen);

		if (m_iTemplate < 0)
			SetText("TemplateName", "Empty squad (1 slot)");
		else
			SetText("TemplateName", string.Format("%1 (%2 slots)", m_SlottingManager.GetSquadTemplateName(m_iTemplate), m_SlottingManager.GetSquadTemplateSlotCount(m_iTemplate)));

		int signUps;
		foreach (int playerId, COA_RollSignUp signUp : m_SlottingManager.GetRollSignUps())
		{
			if (m_SlottingManager.GetRollTargetFaction(signUp) == m_iSide)
				signUps++;
		}

		if (signUps == 1)
			SetText("SignUpCount", "1 player signed up on this side");
		else
			SetText("SignUpCount", string.Format("%1 players signed up on this side", signUps));

		RefreshSquadRows();
	}

	//------------------------------------------------------------------------------------------------
	protected void RefreshSquadRows()
	{
		if (!m_wSquadRows)
			return;

		Widget row = m_wSquadRows.GetChildren();
		while (row)
		{
			Widget next = row.GetSibling();
			row.RemoveFromHierarchy();
			row = next;
		}

		m_mRowGroups.Clear();

		SCR_GroupsManagerComponent groupsManager = SCR_GroupsManagerComponent.GetInstance();
		WorkspaceWidget workspace = GetGame().GetWorkspace();
		foreach (int i, int groupId : m_mOrders.Get(m_iSide))
		{
			SCR_AIGroup group = groupsManager.FindGroup(groupId);
			if (!group)
				continue;

			Widget newRow = workspace.CreateWidgets(SQUAD_ROW_LAYOUT, m_wSquadRows);
			if (!newRow)
				break;

			m_mRowGroups.Set(newRow, groupId);
			SetRowText(newRow, "NumText", (i + 1).ToString());
			SetRowText(newRow, "NameText", group.GetCustomNameWithOriginal());

			RplComponent rpl = RplComponent.Cast(group.FindComponent(RplComponent));
			int slots;
			if (rpl)
				slots = m_SlottingManager.GetAllSlotIDsForGroup(rpl.Id()).Count();

			SetRowText(newRow, "SlotsText", string.Format("%1 slots", slots));

			SCR_ButtonTextComponent up = SCR_ButtonTextComponent.GetButtonText("Up", newRow);
			if (up)
				up.m_OnClicked.Insert(OnMoveUp);

			SCR_ButtonTextComponent down = SCR_ButtonTextComponent.GetButtonText("Down", newRow);
			if (down)
				down.m_OnClicked.Insert(OnMoveDown);
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void SetRowText(Widget row, string name, string value)
	{
		TextWidget text = TextWidget.Cast(row.FindAnyWidget(name));
		if (text)
			text.SetText(value);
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
	//! \param[in] button
	//! \return the group ID of the squad row holding the button, or -1
	protected int GetRowGroupId(SCR_ButtonBaseComponent button)
	{
		Widget widget = button.GetRootWidget();
		while (widget)
		{
			int groupId;
			if (m_mRowGroups.Find(widget, groupId))
				return groupId;

			widget = widget.GetParent();
		}

		return -1;
	}

	//------------------------------------------------------------------------------------------------
	protected void MoveSquad(SCR_ButtonBaseComponent button, int step)
	{
		array<int> order = m_mOrders.Get(m_iSide);
		int index = order.Find(GetRowGroupId(button));
		int target = index + step;
		if (index < 0 || !order.IsIndexValid(target))
			return;

		order.SwapItems(index, target);
		RefreshSquadRows();
	}

	//------------------------------------------------------------------------------------------------
	protected void OnMoveUp(SCR_ButtonBaseComponent button)
	{
		MoveSquad(button, -1);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnMoveDown(SCR_ButtonBaseComponent button)
	{
		MoveSquad(button, 1);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnSideClicked(SCR_ButtonBaseComponent button)
	{
		m_iSide = GetButtonIndex(button, "Side");
		Refresh();
	}

	//------------------------------------------------------------------------------------------------
	protected void OnModeClicked(SCR_ButtonBaseComponent button)
	{
		m_mModes.Set(m_iSide, GetButtonIndex(button, "Mode"));
		Refresh();
	}

	//------------------------------------------------------------------------------------------------
	//! Templates in list order, then the empty squad
	protected void OnTemplatePrev()
	{
		if (m_iTemplate < 0)
			m_iTemplate = m_SlottingManager.GetSquadTemplateCount() - 1;
		else
			m_iTemplate--;

		Refresh();
	}

	//------------------------------------------------------------------------------------------------
	protected void OnTemplateNext()
	{
		m_iTemplate++;
		if (m_iTemplate >= m_SlottingManager.GetSquadTemplateCount())
			m_iTemplate = -1;

		Refresh();
	}

	//------------------------------------------------------------------------------------------------
	protected void OnAddSquad()
	{
		COA_PlayerRplToAuthorityManager.GetInstance().RequestAddSquad(GetSideKey(m_iSide), m_iTemplate);
		SetText("StatusText", "Squad added to the bottom of " + GetSideKey(m_iSide) + ".");
	}

	//------------------------------------------------------------------------------------------------
	protected void OnRollSpecialties()
	{
		m_bRollSpecialties = !m_bRollSpecialties;
		Refresh();
	}

	//------------------------------------------------------------------------------------------------
	protected void OnRollOnPhaseOpen()
	{
		m_bRollOnPhaseOpen = !m_bRollOnPhaseOpen;
		Refresh();
	}

	//------------------------------------------------------------------------------------------------
	protected void OnClearSignUps()
	{
		COA_PlayerRplToAuthorityManager.GetInstance().RequestClearRollSignUps(GetSideKey(m_iSide));
		SetText("StatusText", "Sign-ups cleared on " + GetSideKey(m_iSide) + ".");
	}

	//------------------------------------------------------------------------------------------------
	//! Rolls the side's rolled slots open in the current phase with its saved settings
	protected void OnRollNow()
	{
		COA_PlayerRplToAuthorityManager.GetInstance().RequestRollNow(GetSideKey(m_iSide));
		SetText("StatusText", "Rolled " + GetSideKey(m_iSide) + ".");
	}

	//------------------------------------------------------------------------------------------------
	//! Sends every side with squads; each request carries the options for all sides
	protected void OnApply()
	{
		COA_PlayerRplToAuthorityManager authority = COA_PlayerRplToAuthorityManager.GetInstance();
		for (int faction = 0; faction < SIDE_COUNT; faction++)
		{
			array<int> order = m_mOrders.Get(faction);
			if (!order.IsEmpty())
				authority.RequestApplySlotOptions(GetSideKey(faction), order, m_mModes.Get(faction), m_bRollSpecialties, m_bRollOnPhaseOpen);
		}

		Close();
	}
}
