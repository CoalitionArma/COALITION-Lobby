//! Dropdown (COA_ComboBox.layout): the field fills its box, text is cut off before the arrow
//! and the open list kept on screen
class COA_ComboBoxComponent : SCR_ComboBoxComponent
{
//====================================================================================================================
//	 CONSTANTS
//====================================================================================================================

	static const float LIST_MAX_HEIGHT = 320;		//!< Tallest open list
	static const float LIST_MIN_HEIGHT = 120;		//!< Shortest open list, even near the screen bottom
	static const float LIST_SCREEN_MARGIN = 24;		//!< Space kept below an open list

//====================================================================================================================
//	 OVERRIDES
//====================================================================================================================

	//------------------------------------------------------------------------------------------------
	override void OpenList()
	{
		FitListToScreen();
		super.OpenList();
	}

	//------------------------------------------------------------------------------------------------
	override protected void OnHandlerHovered()
	{
		FitListToScreen();
		super.OnHandlerHovered();
	}

	//------------------------------------------------------------------------------------------------
	override protected void OnHandlerFocus()
	{
		FitListToScreen();
		super.OnHandlerFocus();
	}

//====================================================================================================================
//	 PUBLIC METHODS
//====================================================================================================================

	//------------------------------------------------------------------------------------------------
	//! Caps the list at the screen space below the dropdown while it's closed
	void FitListToScreen()
	{
		if (IsOpened() || !m_wRoot)
			return;

		WorkspaceWidget workspace = GetGame().GetWorkspace();
		if (!workspace)
			return;

		float x, y, w, h;
		m_wRoot.GetScreenPos(x, y);
		m_wRoot.GetScreenSize(w, h);
		float below = workspace.DPIUnscale(workspace.GetHeight() - y - h) - LIST_SCREEN_MARGIN;
		m_fMaxListHeight = Math.Clamp(below, LIST_MIN_HEIGHT, LIST_MAX_HEIGHT);
	}

//====================================================================================================================
//	 STATIC METHODS
//====================================================================================================================

	//------------------------------------------------------------------------------------------------
	//! \param[in] comboBoxes
	//! \return true if any of them has its list open
	static bool IsAnyOpen(notnull array<COA_ComboBoxComponent> comboBoxes)
	{
		foreach (COA_ComboBoxComponent comboBox : comboBoxes)
		{
			if (comboBox && comboBox.IsOpened())
				return true;
		}

		return false;
	}

	//------------------------------------------------------------------------------------------------
	//! \param[in] name widget name
	//! \param[in] parent
	//! \param[in] searchAllChildren
	//! \return null if not found
	static COA_ComboBoxComponent GetComboBox(string name, Widget parent, bool searchAllChildren = true)
	{
		return COA_ComboBoxComponent.Cast(SCR_WLibComponentBase.GetComponent(COA_ComboBoxComponent, name, parent, searchAllChildren));
	}
}
