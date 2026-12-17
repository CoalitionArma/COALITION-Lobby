modded class SCR_BaseGameModeComponent
{
	//------------------------------------------------------------------------------------------------
	//! List the settings an admin can change while the mission runs (see COA_MissionSettings).
	//! Runs on every machine.
	void COA_GetMissionSettings(notnull COA_MissionSettings settings)
	{
	}

	//------------------------------------------------------------------------------------------------
	//! Set one of the listed settings. Runs on every machine, the server has already checked the value.
	//! \return false when this component has no such setting
	bool COA_SetMissionSetting(string name, float value)
	{
		return false;
	}
}
