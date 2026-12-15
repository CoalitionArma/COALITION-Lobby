modded class SCR_AIGroup
{
	//------------------------------------------------------------------------------------------------
	//! Script-named groups: "<custom name> ( <callsign> )", or the callsign alone
	override string GetCustomNameWithOriginal()
	{
		// See GetCustomName - skip vanilla's SocialComponent.IsRestricted check for script-named groups
		if (m_iNameAuthorID <= 0)
		{
			string originalName = COA_GetMissionCallsign();
			if (m_sCustomName.IsEmpty())
				return originalName;

			return m_sCustomName + " ( " + originalName + " )";
		}

		return super.GetCustomNameWithOriginal();
	}

	//------------------------------------------------------------------------------------------------
	//! \return the mission callsign alone, without a custom name (radios and spawn points key on it)
	string COA_GetMissionCallsign()
	{
		string company, platoon, squad, character, format;
		GetCallsigns(company, platoon, squad, character, format);
		return string.Format(format, company, platoon, squad, character);
	}

	//------------------------------------------------------------------------------------------------
	//! Group names/descriptions set by script (slotting) have no player author (ID <= 0).
	//! Vanilla still asks SocialComponent.IsRestricted about that author, which logs
	//! "SocialComponent::IsRestricted: Invalid otherPlayerID." on every call - and nametags and spectator
	//! group icons call these every frame (millions of client log lines per session). A non-player author
	//! can never be restricted, so return the text directly.
	override string GetCustomName()
	{
		if (m_iNameAuthorID <= 0)
			return m_sCustomName;

		return super.GetCustomName();
	}

	//------------------------------------------------------------------------------------------------
	override string GetCustomDescription()
	{
		if (m_iDescriptionAuthorID <= 0)
			return m_sCustomDescription;

		return super.GetCustomDescription();
	}
}
