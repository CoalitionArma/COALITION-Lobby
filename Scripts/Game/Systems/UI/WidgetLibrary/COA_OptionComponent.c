//! Clickable option with a label, an optional hint and parts shown only while checked:
//! check rows (COA_CheckOption.layout), radio rows (COA_RadioOption.layout) and side tabs (COA_SideTab.layout)
class COA_OptionComponent : SCR_ButtonTextComponent
{
//====================================================================================================================
//	 ATTRIBUTES
//====================================================================================================================

	protected const string HINT_WIDGET_NAME = "Hint";

	[Attribute("", desc: "Second line under the label")]
	protected string m_sHint;

	[Attribute(desc: "Widgets shown only while checked")]
	protected ref array<string> m_aCheckedWidgetNames;

	[Attribute("", desc: "Background that lightens on hover; empty leaves hover to COA_UIPolish")]
	protected string m_sHoverBackgroundName;

//====================================================================================================================
//	 RUNTIME VARIABLES
//====================================================================================================================

	protected ref array<Widget> m_aCheckedWidgets = {};
	protected bool m_bChecked;

//====================================================================================================================
//	 INITIALIZATION
//====================================================================================================================

	//------------------------------------------------------------------------------------------------
	override void HandlerAttached(Widget w)
	{
		super.HandlerAttached(w);

		TextWidget hint = TextWidget.Cast(w.FindAnyWidget(HINT_WIDGET_NAME));
		if (hint)
			hint.SetText(m_sHint);

		if (m_aCheckedWidgetNames)
		{
			foreach (string name : m_aCheckedWidgetNames)
			{
				Widget checkedWidget = w.FindAnyWidget(name);
				if (checkedWidget)
					m_aCheckedWidgets.Insert(checkedWidget);
				else
					Print("COA_OptionComponent: " + w.GetName() + " has no " + name + " widget", LogLevel.WARNING);
			}
		}

		if (!m_sHoverBackgroundName.IsEmpty())
		{
			Widget background = w.FindAnyWidget(m_sHoverBackgroundName);
			if (background)
				COA_UIHoverEffect.Attach(w, background);
			else
				Print("COA_OptionComponent: " + w.GetName() + " has no " + m_sHoverBackgroundName + " widget", LogLevel.WARNING);
		}

		if (!SCR_Global.IsEditMode())
			SetChecked(false);
	}

//====================================================================================================================
//	 PUBLIC METHODS
//====================================================================================================================

	//------------------------------------------------------------------------------------------------
	void SetChecked(bool checked)
	{
		m_bChecked = checked;
		foreach (Widget checkedWidget : m_aCheckedWidgets)
		{
			checkedWidget.SetVisible(checked);
		}
	}

	//------------------------------------------------------------------------------------------------
	bool IsChecked()
	{
		return m_bChecked;
	}

	//------------------------------------------------------------------------------------------------
	void SetTextColor(Color color)
	{
		if (m_wText && color)
			m_wText.SetColor(color);
	}

	//------------------------------------------------------------------------------------------------
	void SetShown(bool shown)
	{
		m_wRoot.SetVisible(shown);
	}

//====================================================================================================================
//	 STATIC ACCESSORS
//====================================================================================================================

	//------------------------------------------------------------------------------------------------
	//! \param[in] name widget name
	//! \param[in] parent
	//! \param[in] searchAllChildren
	//! \return null if not found
	static COA_OptionComponent GetOption(string name, Widget parent, bool searchAllChildren = true)
	{
		return COA_OptionComponent.Cast(SCR_WLibComponentBase.GetComponent(COA_OptionComponent, name, parent, searchAllChildren));
	}
}
