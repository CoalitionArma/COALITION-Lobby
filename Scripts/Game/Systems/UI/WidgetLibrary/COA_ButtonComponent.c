//! Look of a COA_Button
enum COA_EButtonStyle
{
	SECONDARY,	//!< control fill, text label
	PRIMARY,	//!< accent fill: the one main action of a panel
	DANGER		//!< control fill, danger label: deletes
}

//! Text button (COA_Button.layout) in the design system's secondary, primary or danger look
class COA_ButtonComponent : SCR_ButtonTextComponent
{
//====================================================================================================================
//	 ATTRIBUTES
//====================================================================================================================

	protected const string SIZE_WIDGET_NAME = "Size";

	[Attribute("0", UIWidgets.ComboBox, "Look", "", ParamEnumArray.FromEnum(COA_EButtonStyle))]
	protected COA_EButtonStyle m_eStyle;

	[Attribute("15", desc: "Label font size")]
	protected int m_iFontSize;

	[Attribute("0", desc: "Fixed width, 0 = the slot's")]
	protected float m_fWidth;

	[Attribute("0", desc: "Fixed height, 0 = the slot's")]
	protected float m_fHeight;

	[Attribute("0.03 0.035 0.045 1", UIWidgets.ColorPicker, "Secondary and danger fill (control)")]
	protected ref Color m_ControlColor;

	[Attribute("0.5841 0.0369 0.0369 1", UIWidgets.ColorPicker, "Primary fill (accent)")]
	protected ref Color m_PrimaryColor;

	[Attribute("0.8632 0.8879 0.9301 1", UIWidgets.ColorPicker, "Label (text)")]
	protected ref Color m_LabelColor;

	[Attribute("0.807 0.117 0.117 1", UIWidgets.ColorPicker, "Danger label (danger)")]
	protected ref Color m_DangerLabelColor;

//====================================================================================================================
//	 INITIALIZATION
//====================================================================================================================

	//------------------------------------------------------------------------------------------------
	override void HandlerAttached(Widget w)
	{
		super.HandlerAttached(w);

		if (!m_wText)
			Print("COA_ButtonComponent: " + w.GetName() + " has no " + m_sTextWidgetName + " text", LogLevel.WARNING);
		else if (m_iFontSize > 0)
			m_wText.SetDesiredFontSize(m_iFontSize);

		SizeLayoutWidget size = SizeLayoutWidget.Cast(w.FindAnyWidget(SIZE_WIDGET_NAME));
		if (size && m_fWidth > 0)
		{
			size.EnableWidthOverride(true);
			size.SetWidthOverride(m_fWidth);
		}

		if (size && m_fHeight > 0)
		{
			size.EnableHeightOverride(true);
			size.SetHeightOverride(m_fHeight);
		}

		ApplyStyle();
	}

//====================================================================================================================
//	 PUBLIC METHODS
//====================================================================================================================

	//------------------------------------------------------------------------------------------------
	void SetStyle(COA_EButtonStyle style)
	{
		m_eStyle = style;
		ApplyStyle();
	}

	//------------------------------------------------------------------------------------------------
	COA_EButtonStyle GetStyle()
	{
		return m_eStyle;
	}

//====================================================================================================================
//	 HELPERS
//====================================================================================================================

	//------------------------------------------------------------------------------------------------
	protected void ApplyStyle()
	{
		if (m_eStyle == COA_EButtonStyle.PRIMARY)
			m_wRoot.SetColor(m_PrimaryColor);
		else
			m_wRoot.SetColor(m_ControlColor);

		if (!m_wText)
			return;

		if (m_eStyle == COA_EButtonStyle.DANGER)
			m_wText.SetColor(m_DangerLabelColor);
		else
			m_wText.SetColor(m_LabelColor);
	}

//====================================================================================================================
//	 STATIC ACCESSORS
//====================================================================================================================

	//------------------------------------------------------------------------------------------------
	//! \param[in] name widget name
	//! \param[in] parent
	//! \param[in] searchAllChildren
	//! \return null if not found
	static COA_ButtonComponent GetButton(string name, Widget parent, bool searchAllChildren = true)
	{
		return COA_ButtonComponent.Cast(SCR_WLibComponentBase.GetComponent(COA_ButtonComponent, name, parent, searchAllChildren));
	}
}
