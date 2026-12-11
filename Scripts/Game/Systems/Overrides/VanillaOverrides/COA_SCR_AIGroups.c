modded class SCR_AIGroup
{
	//------------------------------------------------------------------------------------------------
	//! Forces a fresh replication snapshot of this group to already-connected clients. m_iGroupID is
	//! not an [RplProp] - it only ships as part of the group's full RplSave/RplLoad snapshot, which
	//! normally only goes out once, the first time a client observes the entity. Needed after
	//! SCR_GroupsManagerComponent.AssignGroupID() is called on an already-replicated GM-placed group
	//! (see COA_SlottingManager.RegisterGMPossessionGroup), so already-connected clients pick up the
	//! new ID - and therefore sort correctly in COA_SlottingMenu - without needing to reconnect.
	void COA_ForceResync()
	{
		Replication.BumpMe();
	}

	//------------------------------------------------------------------------------------------------
	//! Vanilla appends " ( <original callsign> )" to a group's custom name (see base
	//! SCR_AIGroup.GetCustomNameWithOriginal) so player-named squads still show their real callsign
	//! alongside a nickname. GM-placed groups never got a proper company/platoon/squad callsign
	//! assigned, so their "original" name is just a bare auto-numbered fallback (e.g. "13") - showing
	//! it after a GM-typed name is just noise, not a meaningful callsign. Skip the suffix entirely
	//! for those groups. COA_GMPossessionManager's list of them only exists on the server, so a client
	//! recognises one by what it can see: a Zeus-placed group (it has the editable group component,
	//! which the mission's slotting groups don't) carrying a name set by script.
	override string GetCustomNameWithOriginal()
	{
		if (m_iNameAuthorID <= 0 && !m_sCustomName.IsEmpty() && COA_IsEditorGroup())
			return m_sCustomName;

		// See GetCustomName - skip vanilla's SocialComponent.IsRestricted check for script-named groups
		if (m_iNameAuthorID <= 0)
		{
			string company, platoon, squad, character, format;
			GetCallsigns(company, platoon, squad, character, format);
			string originalName = string.Format(format, company, platoon, squad, character);

			if (m_sCustomName.IsEmpty())
				return originalName;

			return m_sCustomName + " ( " + originalName + " )";
		}

		return super.GetCustomNameWithOriginal();
	}

	//! -1 until looked up: names are asked for every frame (nametags, spectator icons)
	protected int m_iCOA_IsEditorGroup = -1;

	//------------------------------------------------------------------------------------------------
	//! Placed through Zeus, as opposed to one of the mission's own slotting groups
	protected bool COA_IsEditorGroup()
	{
		if (m_iCOA_IsEditorGroup < 0)
		{
			m_iCOA_IsEditorGroup = 0;
			if (FindComponent(SCR_EditableGroupComponent))
				m_iCOA_IsEditorGroup = 1;
		}

		return m_iCOA_IsEditorGroup == 1;
	}

	//------------------------------------------------------------------------------------------------
	//! Group names/descriptions set by script (slotting, GM possession) have no player author (ID <= 0).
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
