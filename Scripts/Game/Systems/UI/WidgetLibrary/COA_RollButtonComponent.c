//! Dice button for slot, squad and side rolls (COA_RollButton.layout, COA_RollButtonLabeled.layout).
//! Small dice: grey, accent once joined. Labeled: outline and count badge in the side color, solid accent once joined.
class COA_RollButtonComponent : SCR_ButtonTextComponent
{
//====================================================================================================================
//	 ATTRIBUTES
//====================================================================================================================

	protected const string BACKGROUND_WIDGET_NAME = "RollBG";
	protected const string OUTLINE_WIDGET_NAME = "RollOutline";
	protected const string BADGE_WIDGET_NAME = "RollBadgeBG";
	protected const string DICE_WIDGET_NAME = "RollImage";
	protected const string COUNT_WIDGET_NAME = "RollCount";

	[Attribute("0", desc: "Squad and side style: label, outline and count badge")]
	protected bool m_bLabeled;

	[Attribute("1", desc: "Hidden until SetShown(true); always shown in the layout editor")]
	protected bool m_bHiddenAtStart;

	[Attribute("0.5841 0.0369 0.0369 1", UIWidgets.ColorPicker, "Fill and dice once the local player has joined (accent)")]
	protected ref Color m_JoinedColor;

	[Attribute("0.3968 0.4564 0.6038 1", UIWidgets.ColorPicker, "Small dice and count before joining (muted)")]
	protected ref Color m_IdleColor;

	[Attribute("0.8632 0.8879 0.9301 1", UIWidgets.ColorPicker, "Labeled dice, label and count (text)")]
	protected ref Color m_ContentColor;

	[Attribute("0.0232 0.0284 0.0437 1", UIWidgets.ColorPicker, "Labeled fill before joining")]
	protected ref Color m_FillColor;

	[Attribute("0.0033 0.0037 0.0052 1", UIWidgets.ColorPicker, "Labeled count badge once joined")]
	protected ref Color m_JoinedBadgeColor;

	[Attribute("0.4", desc: "Opacity while it can't be clicked")]
	protected float m_fUnavailableOpacity;

//====================================================================================================================
//	 RUNTIME VARIABLES
//====================================================================================================================

	protected Widget m_wRollBackground;
	protected Widget m_wOutline;
	protected Widget m_wBadge;
	protected Widget m_wDice;
	protected TextWidget m_wCount;

//====================================================================================================================
//	 INITIALIZATION
//====================================================================================================================

	//------------------------------------------------------------------------------------------------
	override void HandlerAttached(Widget w)
	{
		super.HandlerAttached(w);

		m_wRollBackground = w.FindAnyWidget(BACKGROUND_WIDGET_NAME);
		m_wOutline = w.FindAnyWidget(OUTLINE_WIDGET_NAME);
		m_wBadge = w.FindAnyWidget(BADGE_WIDGET_NAME);
		m_wDice = w.FindAnyWidget(DICE_WIDGET_NAME);
		m_wCount = TextWidget.Cast(w.FindAnyWidget(COUNT_WIDGET_NAME));
		if (!m_wDice || !m_wCount || (m_bLabeled && (!m_wRollBackground || !m_wOutline || !m_wBadge)))
			Print("COA_RollButtonComponent: " + w.GetName() + " lacks a roll widget, its state won't show", LogLevel.WARNING);

		if (m_bHiddenAtStart && !SCR_Global.IsEditMode())
			w.SetVisible(false);
	}

//====================================================================================================================
//	 PUBLIC METHODS
//====================================================================================================================

	//------------------------------------------------------------------------------------------------
	void SetShown(bool shown)
	{
		m_wRoot.SetVisible(shown);
	}

	//------------------------------------------------------------------------------------------------
	//! \param[in] enabled false fades it and ignores clicks
	//! \param[in] joined the local player is signed up
	//! \param[in] count sign-ups
	//! \param[in] sideColor outline and badge color of the labeled style
	void SetState(bool enabled, bool joined, int count, Color sideColor)
	{
		m_wRoot.SetEnabled(enabled);
		if (enabled)
			m_wRoot.SetOpacity(1);
		else
			m_wRoot.SetOpacity(m_fUnavailableOpacity);

		if (m_wCount)
			m_wCount.SetText(count.ToString());

		if (!m_bLabeled)
		{
			Color diceColor = m_IdleColor;
			if (joined)
				diceColor = m_JoinedColor;

			SetWidgetColor(m_wDice, diceColor);
			SetWidgetColor(m_wCount, diceColor);
			return;
		}

		Color fillColor = m_FillColor;
		Color edgeColor = sideColor;
		Color badgeColor = sideColor;
		if (joined)
		{
			fillColor = m_JoinedColor;
			edgeColor = m_JoinedColor;
			badgeColor = m_JoinedBadgeColor;
		}

		SetWidgetColor(m_wRollBackground, fillColor);
		SetWidgetColor(m_wOutline, edgeColor);
		SetWidgetColor(m_wBadge, badgeColor);
		SetWidgetColor(m_wDice, m_ContentColor);
		SetWidgetColor(m_wCount, m_ContentColor);
	}

	//------------------------------------------------------------------------------------------------
	bool IsLabeled()
	{
		return m_bLabeled;
	}

//====================================================================================================================
//	 HELPERS
//====================================================================================================================

	//------------------------------------------------------------------------------------------------
	protected static void SetWidgetColor(Widget widget, Color color)
	{
		if (widget && color)
			widget.SetColor(color);
	}

//====================================================================================================================
//	 STATIC ACCESSORS
//====================================================================================================================

	//------------------------------------------------------------------------------------------------
	//! \param[in] name widget name
	//! \param[in] parent
	//! \param[in] searchAllChildren
	//! \return null if not found
	static COA_RollButtonComponent GetRollButton(string name, Widget parent, bool searchAllChildren = true)
	{
		return COA_RollButtonComponent.Cast(SCR_WLibComponentBase.GetComponent(COA_RollButtonComponent, name, parent, searchAllChildren));
	}
}
