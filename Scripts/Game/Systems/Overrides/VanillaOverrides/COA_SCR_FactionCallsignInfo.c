[BaseContainerProps()]
modded class SCR_FactionCallsignInfo
{
	//------------------------------------------------------------------------------------------------
	void SetSquadArray(array<ref SCR_CallsignInfo> names)
	{
		m_aSquadNames = names;
	}
}

[BaseContainerProps(), SCR_BaseContainerCustomTitleField("m_sCallsign")]
modded class SCR_CallsignInfo
{
	//------------------------------------------------------------------------------------------------
	void SetCallsign(LocalizedString callsign)
	{
		m_sCallsign = callsign;
	}
};

modded class SCR_CallsignManagerComponent
{
	//------------------------------------------------------------------------------------------------
	//! Server: marks a group callsign as taken so vanilla never hands it to another group
	//! \param[in] faction
	//! \param[in] companyIndex
	//! \param[in] platoonIndex
	//! \param[in] squadIndex
	void COA_ClaimGroupCallsign(Faction faction, int companyIndex, int platoonIndex, int squadIndex)
	{
		RemoveAvailableGroupCallsign(faction, companyIndex, platoonIndex, squadIndex);
	}
}
