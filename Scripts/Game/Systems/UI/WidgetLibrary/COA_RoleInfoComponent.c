//! A role's difficulty, recommended experience and description (COA_RoleInfo.layout); parts a role leaves unset are hidden
class COA_RoleInfoComponent : SCR_ScriptedWidgetComponent
{
//====================================================================================================================
//	 ATTRIBUTES
//====================================================================================================================

	protected const string RATINGS_WIDGET_NAME = "Ratings";
	protected const string DIFFICULTY_WIDGET_NAME = "Difficulty";
	protected const string DIFFICULTY_VALUE_WIDGET_NAME = "DifficultyValue";
	protected const string EXPERIENCE_WIDGET_NAME = "Experience";
	protected const string EXPERIENCE_VALUE_WIDGET_NAME = "ExperienceValue";
	protected const string DESCRIPTION_WIDGET_NAME = "Description";

	[Attribute("0.1070 0.5520 0.2159 1", UIWidgets.ColorPicker, "Easy / New (success)")]
	protected ref Color m_LowColor;

	[Attribute("0.8070 0.4020 0.0648 1", UIWidgets.ColorPicker, "Medium / Regular (warning)")]
	protected ref Color m_MidColor;

	[Attribute("0.8070 0.1170 0.1170 1", UIWidgets.ColorPicker, "Hard / Veteran (danger)")]
	protected ref Color m_HighColor;

//====================================================================================================================
//	 RUNTIME VARIABLES
//====================================================================================================================

	protected Widget m_wRatings;
	protected Widget m_wDifficulty;
	protected TextWidget m_wDifficultyValue;
	protected Widget m_wExperience;
	protected TextWidget m_wExperienceValue;
	protected TextWidget m_wDescription;

//====================================================================================================================
//	 INITIALIZATION
//====================================================================================================================

	//------------------------------------------------------------------------------------------------
	override void HandlerAttached(Widget w)
	{
		super.HandlerAttached(w);

		m_wRatings = w.FindAnyWidget(RATINGS_WIDGET_NAME);
		m_wDifficulty = w.FindAnyWidget(DIFFICULTY_WIDGET_NAME);
		m_wDifficultyValue = TextWidget.Cast(w.FindAnyWidget(DIFFICULTY_VALUE_WIDGET_NAME));
		m_wExperience = w.FindAnyWidget(EXPERIENCE_WIDGET_NAME);
		m_wExperienceValue = TextWidget.Cast(w.FindAnyWidget(EXPERIENCE_VALUE_WIDGET_NAME));
		m_wDescription = TextWidget.Cast(w.FindAnyWidget(DESCRIPTION_WIDGET_NAME));
		if (!m_wRatings || !m_wDifficulty || !m_wDifficultyValue || !m_wExperience || !m_wExperienceValue || !m_wDescription)
			Print("COA_RoleInfoComponent: " + w.GetName() + " is missing a widget", LogLevel.WARNING);

		if (!SCR_Global.IsEditMode())
			SetInfo(COA_ERoleDifficulty.UNSET, COA_ERoleExperience.UNSET, string.Empty);
	}

//====================================================================================================================
//	 PUBLIC METHODS
//====================================================================================================================

	//------------------------------------------------------------------------------------------------
	//! \param[in] config Role to show; null hides the piece
	//! \return Whether anything is shown
	bool SetRole(COA_RoleConfig config)
	{
		if (!config)
			return SetInfo(COA_ERoleDifficulty.UNSET, COA_ERoleExperience.UNSET, string.Empty);

		return SetInfo(config.m_eDifficulty, config.m_eExperience, config.m_sRoleDescription);
	}

	//------------------------------------------------------------------------------------------------
	//! \param[in] difficulty
	//! \param[in] experience
	//! \param[in] description
	//! \return Whether anything is shown
	bool SetInfo(COA_ERoleDifficulty difficulty, COA_ERoleExperience experience, string description)
	{
		bool difficultyShown = ShowRating(m_wDifficulty, m_wDifficultyValue, difficulty, typename.EnumToString(COA_ERoleDifficulty, difficulty));
		bool experienceShown = ShowRating(m_wExperience, m_wExperienceValue, experience, typename.EnumToString(COA_ERoleExperience, experience));
		if (m_wRatings)
			m_wRatings.SetVisible(difficultyShown || experienceShown);

		bool descriptionShown = !description.IsEmpty();
		if (m_wDescription)
		{
			m_wDescription.SetText(description);
			m_wDescription.SetVisible(descriptionShown);
		}

		bool shown = difficultyShown || experienceShown || descriptionShown;
		if (m_wRoot)
			m_wRoot.SetVisible(shown);

		return shown;
	}

//====================================================================================================================
//	 HELPERS
//====================================================================================================================

	//------------------------------------------------------------------------------------------------
	//! \param[in] group Label and value; hidden when level is 0
	//! \param[in] value
	//! \param[in] level 1 low, 2 mid, 3 high
	//! \param[in] text
	//! \return Whether the rating is shown
	protected bool ShowRating(Widget group, TextWidget value, int level, string text)
	{
		bool shown = level > 0;
		if (group)
			group.SetVisible(shown);

		if (!shown || !value)
			return shown;

		value.SetText(text);
		if (level == 1)
			value.SetColor(m_LowColor);
		else if (level == 2)
			value.SetColor(m_MidColor);
		else
			value.SetColor(m_HighColor);

		return shown;
	}

//====================================================================================================================
//	 STATIC ACCESSORS
//====================================================================================================================

	//------------------------------------------------------------------------------------------------
	static COA_RoleInfoComponent GetRoleInfo(string name, Widget parent, bool searchAllChildren = true)
	{
		return COA_RoleInfoComponent.Cast(SCR_ScriptedWidgetComponent.GetComponent(COA_RoleInfoComponent, name, parent, searchAllChildren));
	}
}
