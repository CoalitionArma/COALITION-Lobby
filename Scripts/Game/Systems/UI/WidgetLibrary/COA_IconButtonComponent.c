//! Square button with one icon (COA_IconButton.layout); active shows an accent fill and a white icon
class COA_IconButtonComponent : SCR_ButtonBaseComponent
{
//====================================================================================================================
//	 ATTRIBUTES
//====================================================================================================================

	protected const string SIZE_WIDGET_NAME = "Size";
	protected const string ICON_WIDGET_NAME = "Icon";

	[Attribute("", UIWidgets.ResourcePickerThumbnail, "Icon texture or imageset; empty keeps the layout's", "edds imageset")]
	protected ResourceName m_sTexture;

	[Attribute("", desc: "Image in the imageset")]
	protected string m_sImageName;

	[Attribute("20", desc: "Icon size")]
	protected float m_fIconSize;

	[Attribute("0", desc: "Fixed width, 0 = the slot's")]
	protected float m_fWidth;

	[Attribute("0", desc: "Fixed height, 0 = the slot's")]
	protected float m_fHeight;

	[Attribute("0", desc: "Hidden until SetShown(true); always shown in the layout editor")]
	protected bool m_bHiddenAtStart;

	[Attribute("0.03 0.035 0.045 1", UIWidgets.ColorPicker, "Fill (control)")]
	protected ref Color m_IdleColor;

	[Attribute("0.8632 0.8879 0.9301 1", UIWidgets.ColorPicker, "Icon (text)")]
	protected ref Color m_IdleIconColor;

	[Attribute("0.5841 0.0369 0.0369 1", UIWidgets.ColorPicker, "Fill while active (accent)")]
	protected ref Color m_ActiveColor;

	[Attribute("1 1 1 1", UIWidgets.ColorPicker, "Icon while active")]
	protected ref Color m_ActiveIconColor;

//====================================================================================================================
//	 RUNTIME VARIABLES
//====================================================================================================================

	protected ImageWidget m_wIcon;
	protected bool m_bActive;

//====================================================================================================================
//	 INITIALIZATION
//====================================================================================================================

	//------------------------------------------------------------------------------------------------
	override void HandlerAttached(Widget w)
	{
		super.HandlerAttached(w);

		m_wIcon = ImageWidget.Cast(w.FindAnyWidget(ICON_WIDGET_NAME));
		if (!m_wIcon)
			Print("COA_IconButtonComponent: " + w.GetName() + " has no " + ICON_WIDGET_NAME + " image", LogLevel.WARNING);
		else
		{
			if (!m_sTexture.IsEmpty() && !m_sImageName.IsEmpty())
				m_wIcon.LoadImageFromSet(0, m_sTexture, m_sImageName);
			else if (!m_sTexture.IsEmpty())
				m_wIcon.LoadImageTexture(0, m_sTexture);

			m_wIcon.SetSize(m_fIconSize, m_fIconSize);
		}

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

		SetActive(false);

		if (m_bHiddenAtStart && !SCR_Global.IsEditMode())
			w.SetVisible(false);
	}

//====================================================================================================================
//	 PUBLIC METHODS
//====================================================================================================================

	//------------------------------------------------------------------------------------------------
	void SetActive(bool active)
	{
		m_bActive = active;
		if (active)
		{
			m_wRoot.SetColor(m_ActiveColor);
			if (m_wIcon)
				m_wIcon.SetColor(m_ActiveIconColor);
		}
		else
		{
			m_wRoot.SetColor(m_IdleColor);
			if (m_wIcon)
				m_wIcon.SetColor(m_IdleIconColor);
		}
	}

	//------------------------------------------------------------------------------------------------
	bool IsActive()
	{
		return m_bActive;
	}

	//------------------------------------------------------------------------------------------------
	//! Shows another image of m_sTexture; does nothing without m_sTexture
	//! \param[in] imageName image name in m_sTexture
	void SetIcon(string imageName)
	{
		if (!m_wIcon || m_sTexture.IsEmpty())
			return;

		m_sImageName = imageName;
		m_wIcon.LoadImageFromSet(0, m_sTexture, imageName);
		m_wIcon.SetSize(m_fIconSize, m_fIconSize);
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
	static COA_IconButtonComponent GetIconButton(string name, Widget parent, bool searchAllChildren = true)
	{
		return COA_IconButtonComponent.Cast(SCR_WLibComponentBase.GetComponent(COA_IconButtonComponent, name, parent, searchAllChildren));
	}
}
