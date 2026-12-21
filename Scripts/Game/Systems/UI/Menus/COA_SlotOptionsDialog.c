//! Admin popup over the slotting menu: squad order per side, adding squads and the rolling options
class COA_SlotOptionsDialog : ChimeraMenuBase
{
//====================================================================================================================
//	 RUNTIME VARIABLES
//====================================================================================================================

	protected static const ResourceName SQUAD_ROW_LAYOUT = "{6B10A1C0D2E3F405}UI/layouts/Menus/Slotting/COA_SlotOptionsSquadRow.layout";
	protected static const int SIDE_COUNT = 4;			//!< BLUFOR, OPFOR, INDFOR, CIV
	protected static const int MODE_COUNT = 3;			//!< COA_ERollMode values
	protected static ref array<string> s_Lazy_ROLLING_WIDGETS;
	//! Filled on first use: a static array initialiser counts against the Game module's shared static-init budget
	protected static array<string> ROLLING_WIDGETS() //!< Hidden once the mission runs
	{
		if (!s_Lazy_ROLLING_WIDGETS)
		{
			array<string> values = {"AllSidesHeader", "RollSpecialties", "RollOnPhaseOpen", "SideHeader",
		"Mode0", "Mode1", "Mode2", "SignUpCount", "ClearSignUps", "RollNow"};
			s_Lazy_ROLLING_WIDGETS = values;
		}
		return s_Lazy_ROLLING_WIDGETS;
	}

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
	protected COA_ComboBoxComponent m_TemplateCombo;
	protected bool m_bRollingShown = true;

	protected static int s_iOpenSide = -1;			//!< Side to show first, -1 = first side with squads

//====================================================================================================================
//	 MENU LIFECYCLE
//====================================================================================================================

	//------------------------------------------------------------------------------------------------
	//! \param[in] side COA_EFactions to show first, used when it has squads
	static void Open(int side = -1)
	{
		if (!SCR_Global.IsAdmin())
			return;

		s_iOpenSide = side;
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

		if (m_mOrders.Contains(s_iOpenSide) && !m_mOrders.Get(s_iOpenSide).IsEmpty())
			m_iSide = s_iOpenSide;

		for (int i = 0; i < SIDE_COUNT; i++)
		{
			GetButtonClicked("Side" + i).Insert(OnSideClicked);
		}

		for (int i = 0; i < MODE_COUNT; i++)
		{
			GetButtonClicked("Mode" + i).Insert(OnModeClicked);
		}

		InitTemplateCombo();
		GetButtonClicked("AddSquad").Insert(OnAddSquad);
		GetButtonClicked("RollSpecialties").Insert(OnRollSpecialties);
		GetButtonClicked("RollOnPhaseOpen").Insert(OnRollOnPhaseOpen);
		GetButtonClicked("ClearSignUps").Insert(OnClearSignUps);
		GetButtonClicked("RollNow").Insert(OnRollNow);
		GetButtonClicked("Cancel").Insert(Close);
		GetButtonClicked("Apply").Insert(OnApply);

		m_SlottingManager.GetOnSlottingUpdate().Insert(OnSlottingUpdate);
		m_SlottingManager.GetOnRollSignUpsChanged().Insert(OnSlottingUpdate);
		m_UIPolish = new COA_MenuPolish(root, true);

		Refresh();
	}

	//------------------------------------------------------------------------------------------------
	override void OnMenuUpdate(float tDelta)
	{
		super.OnMenuUpdate(tDelta);
		if (m_UIPolish)
			m_UIPolish.Update(tDelta);

		// Rolling ends with the last slotting phase
		bool rollingShown = !m_Gamemode || m_Gamemode.m_GamemodeState < COA_EGamemodeState.GAME;
		if (rollingShown != m_bRollingShown)
		{
			m_bRollingShown = rollingShown;
			foreach (string name : ROLLING_WIDGETS())
			{
				SetVisible(name, rollingShown);
			}
		}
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
//	 HELPERS
//====================================================================================================================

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
	//! Templates in list order, then the empty squad
	protected void InitTemplateCombo()
	{
		m_TemplateCombo = COA_ComboBoxComponent.GetComboBox("TemplateCombo", GetRootWidget());
		if (!m_TemplateCombo)
			return;

		int count = m_SlottingManager.GetSquadTemplateCount();
		for (int i = 0; i < count; i++)
		{
			m_TemplateCombo.AddItem(string.Format("%1 (%2 slots)", m_SlottingManager.GetSquadTemplateName(i), m_SlottingManager.GetSquadTemplateSlotCount(i)));
		}

		m_TemplateCombo.AddItem("Empty squad (1 slot)");
		if (count == 0)
			m_iTemplate = -1;

		if (m_iTemplate < 0)
			m_TemplateCombo.SetCurrentItem(count);
		else
			m_TemplateCombo.SetCurrentItem(m_iTemplate);

		m_TemplateCombo.m_OnChanged.Insert(OnTemplateChanged);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnTemplateChanged(SCR_ComboBoxComponent comboBox, int index)
	{
		if (index >= m_SlottingManager.GetSquadTemplateCount())
			m_iTemplate = -1;
		else
			m_iTemplate = index;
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

//====================================================================================================================
//	 UPDATE METHODS
//====================================================================================================================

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

		FactionManager factionManager = GetGame().GetFactionManager();
		for (int i = 0; i < SIDE_COUNT; i++)
		{
			COA_OptionComponent tab = COA_OptionComponent.GetOption("Side" + i, root);
			if (tab)
			{
				tab.SetShown(!m_mOrders.Get(i).IsEmpty());
				tab.SetChecked(i == m_iSide);
				tab.SetText(GetSideKey(i));
			}

			// Side names take their side's color; the panel outline takes the selected side's
			Faction faction;
			if (factionManager)
				faction = factionManager.GetFactionByKey(GetSideKey(i));

			if (!faction)
				continue;

			if (tab)
				tab.SetTextColor(faction.GetFactionColor());

			Widget border = root.FindAnyWidget("PanelBorder");
			if (border && i == m_iSide)
				border.SetColor(faction.GetFactionColor());
		}

		int mode = m_mModes.Get(m_iSide);
		for (int i = 0; i < MODE_COUNT; i++)
		{
			SetChecked("Mode" + i, i == mode);
		}

		SetChecked("RollSpecialties", m_bRollSpecialties);
		SetChecked("RollOnPhaseOpen", m_bRollOnPhaseOpen);

		int signUps = m_SlottingManager.CountRollPlayersOnSide(m_iSide);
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

		SCR_GroupsManagerComponent groupsManager = SCR_GroupsManagerComponent.GetInstance();
		WorkspaceWidget workspace = GetGame().GetWorkspace();
		foreach (int i, int groupId : m_mOrders.Get(m_iSide))
		{
			SCR_AIGroup group = groupsManager.FindGroup(groupId);
			if (!group)
				continue;

			Widget newRow = workspace.CreateWidgets(SQUAD_ROW_LAYOUT, m_wSquadRows);
			COA_SlotOptionsSquadRowComponent squadRow = COA_SlotOptionsSquadRowComponent.FindRow(newRow);
			if (!squadRow)
				break;

			RplComponent rpl = RplComponent.Cast(group.FindComponent(RplComponent));
			int slots;
			if (rpl)
				slots = m_SlottingManager.GetAllSlotIDsForGroup(rpl.Id()).Count();

			squadRow.SetSquad(groupId, i + 1, group.GetCustomNameWithOriginal(), slots);
			if (squadRow.GetUpButton())
				squadRow.GetUpButton().m_OnClicked.Insert(OnMoveUp);

			if (squadRow.GetDownButton())
				squadRow.GetDownButton().m_OnClicked.Insert(OnMoveDown);
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void SetText(string name, string value)
	{
		TextWidget text = TextWidget.Cast(GetRootWidget().FindAnyWidget(name));
		if (text)
			text.SetText(value);
	}

	//------------------------------------------------------------------------------------------------
	protected void SetChecked(string name, bool checked)
	{
		COA_OptionComponent option = COA_OptionComponent.GetOption(name, GetRootWidget());
		if (option)
			option.SetChecked(checked);
	}

	//------------------------------------------------------------------------------------------------
	protected void SetVisible(string name, bool visible)
	{
		Widget widget = GetRootWidget().FindAnyWidget(name);
		if (widget)
			widget.SetVisible(visible);
	}

//====================================================================================================================
//	 BUTTON HANDLERS
//====================================================================================================================

	//------------------------------------------------------------------------------------------------
	//! \param[in] button
	//! \return the group ID of the squad row holding the button, or -1
	protected int GetRowGroupId(SCR_ButtonBaseComponent button)
	{
		COA_SlotOptionsSquadRowComponent row = COA_SlotOptionsSquadRowComponent.FindRow(button.GetRootWidget());
		if (row)
			return row.GetGroupId();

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

//! Squad row of Slot options: number, name, slot count and move buttons
class COA_SlotOptionsSquadRowComponent : SCR_ScriptedWidgetComponent
{
//====================================================================================================================
//	 RUNTIME VARIABLES
//====================================================================================================================

	protected const string NUMBER_WIDGET_NAME = "NumText";
	protected const string NAME_WIDGET_NAME = "NameText";
	protected const string SLOTS_WIDGET_NAME = "SlotsText";
	protected const string UP_BUTTON_NAME = "Up";
	protected const string DOWN_BUTTON_NAME = "Down";

	protected TextWidget m_wNumber;
	protected TextWidget m_wName;
	protected TextWidget m_wSlots;
	protected COA_IconButtonComponent m_UpButton;
	protected COA_IconButtonComponent m_DownButton;
	protected int m_iGroupId = -1;

//====================================================================================================================
//	 INITIALIZATION
//====================================================================================================================

	//------------------------------------------------------------------------------------------------
	override void HandlerAttached(Widget w)
	{
		super.HandlerAttached(w);

		m_wNumber = TextWidget.Cast(w.FindAnyWidget(NUMBER_WIDGET_NAME));
		m_wName = TextWidget.Cast(w.FindAnyWidget(NAME_WIDGET_NAME));
		m_wSlots = TextWidget.Cast(w.FindAnyWidget(SLOTS_WIDGET_NAME));
		m_UpButton = COA_IconButtonComponent.GetIconButton(UP_BUTTON_NAME, w);
		m_DownButton = COA_IconButtonComponent.GetIconButton(DOWN_BUTTON_NAME, w);
		if (!m_wNumber || !m_wName || !m_wSlots || !m_UpButton || !m_DownButton)
			Print("COA_SlotOptionsSquadRowComponent: " + w.GetName() + " is missing a widget", LogLevel.WARNING);
	}

//====================================================================================================================
//	 PUBLIC METHODS
//====================================================================================================================

	//------------------------------------------------------------------------------------------------
	//! \param[in] groupId
	//! \param[in] number position shown in the list, from 1
	//! \param[in] name
	//! \param[in] slots
	void SetSquad(int groupId, int number, string name, int slots)
	{
		m_iGroupId = groupId;
		if (m_wNumber)
			m_wNumber.SetText(number.ToString());

		if (m_wName)
			m_wName.SetText(name);

		if (m_wSlots)
			m_wSlots.SetText(string.Format("%1 slots", slots));
	}

	//------------------------------------------------------------------------------------------------
	int GetGroupId()
	{
		return m_iGroupId;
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

//====================================================================================================================
//	 STATIC ACCESSORS
//====================================================================================================================

	//------------------------------------------------------------------------------------------------
	//! \param[in] w a widget in the row, or the row itself
	//! \return the row holding w, or null
	static COA_SlotOptionsSquadRowComponent FindRow(Widget w)
	{
		while (w)
		{
			COA_SlotOptionsSquadRowComponent row = COA_SlotOptionsSquadRowComponent.Cast(w.FindHandler(COA_SlotOptionsSquadRowComponent));
			if (row)
				return row;

			w = w.GetParent();
		}

		return null;
	}
}
