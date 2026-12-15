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

	[Attribute("0", desc: "Freeze the group's AI in place once spawned")]
	bool m_bIsGarrisonGroup;

	protected static const int COA_SQUAD_LEADER_CHECK_INTERVAL_MS = 250;	//!< Wait between checks for the joining player's role body
	protected static const int COA_SQUAD_LEADER_CHECK_ATTEMPTS = 40;		//!< Gives up after 10 s

	//------------------------------------------------------------------------------------------------
	override void EOnInit(IEntity owner)
	{
		super.EOnInit(owner);

		if (m_bIsGarrisonGroup)
			GetGame().GetCallqueue().CallLater(COA_SetGarrison, 1000, false);
	}

	//------------------------------------------------------------------------------------------------
	//! Disables movement for every AI character in the group
	void COA_SetGarrison()
	{
		array<AIAgent> agents = {};
		GetAgents(agents);
		foreach (AIAgent agent : agents)
		{
			SCR_ChimeraCharacter character = SCR_ChimeraCharacter.Cast(agent.GetControlledEntity());
			if (!character)
				continue;

			CharacterControllerComponent characterController = character.GetCharacterController();
			if (characterController)
				characterController.SetDisableMovementControls(true);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Vanilla AddPlayer without the "joined your group" notification, then the squad-lead check
	override void AddPlayer(int playerID)
	{
		// Avoiding duplicate entries
		if (m_aPlayerIDs.Contains(playerID))
			return;

		// COA: no GROUPS_PLAYER_JOINED notification
		RPC_DoAddPlayer(playerID);
		Rpc(RPC_DoAddPlayer, playerID);

		// Start listening to disconnect events when we add the first player
		if (m_aPlayerIDs.Count() == 1)
		{
			SCR_BaseGameMode gameMode = SCR_BaseGameMode.Cast(GetGame().GetGameMode());
			if (gameMode)
			{
				// COA: never subscribe twice
				gameMode.GetOnPlayerDisconnected().Remove(OnPlayerDisconnected);
				gameMode.GetOnPlayerDisconnected().Insert(OnPlayerDisconnected);
			}
		}
		// Now we need the player character's agent
		IEntity controlledEntity = GetGame().GetPlayerManager().GetPlayerControlledEntity(playerID);
		if (!controlledEntity)
			QueueAddAgent(playerID);
		else
		{
			SCR_PlayerController scriptedController = SCR_PlayerController.Cast(GetGame().GetPlayerManager().GetPlayerController(playerID));
			if (!scriptedController || !scriptedController.IsPossessing())
				AddAgentFromControlledEntity(controlledEntity);
		}

		GetGame().GetCallqueue().CallLater(CheckForLeader, 0, false, playerID, false);

		// COA: squad-lead roles take over the group
		COA_CheckSquadLeaderJoin(playerID);
	}

	//------------------------------------------------------------------------------------------------
	//! Makes a joining squad-lead role the leader unless the current leader is one. Waits until the
	//! player controls their role body: the body is handed over a few frames after the group join.
	//! \param[in] playerID
	//! \param[in] attempt
	protected void COA_CheckSquadLeaderJoin(int playerID, int attempt = 0)
	{
		if (!IsPlayerInGroup(playerID))
			return;

		PlayerManager playerManager = GetGame().GetPlayerManager();
		IEntity player = playerManager.GetPlayerControlledEntity(playerID);
		if (!player || !player.GetPrefabData() || !COA_RoleHelper.IsValidGearscriptResource(player.GetPrefabData().GetPrefabName()))
		{
			if (attempt < COA_SQUAD_LEADER_CHECK_ATTEMPTS)
				GetGame().GetCallqueue().CallLater(COA_CheckSquadLeaderJoin, COA_SQUAD_LEADER_CHECK_INTERVAL_MS, false, playerID, attempt + 1);

			return;
		}

		if (!COA_RoleHelper.IsSquadLeaderRole(player))
			return;

		int leaderID = GetLeaderID();
		if (leaderID == playerID)
			return;

		IEntity currentLeaderEntity = playerManager.GetPlayerControlledEntity(leaderID);
		if (currentLeaderEntity && COA_RoleHelper.IsSquadLeaderRole(currentLeaderEntity))
			return;

		SCR_GroupsManagerComponent groupsManager = SCR_GroupsManagerComponent.GetInstance();
		if (groupsManager)
			groupsManager.SetGroupLeader(GetGroupID(), playerID);
	}

	//------------------------------------------------------------------------------------------------
	//! Vanilla SetGroupLeader without the "promoted to leader" notification
	override void SetGroupLeader(int playerID)
	{
		//reset custom name and description on leader change
		if (GetNameAuthorID() != playerID)
			SetCustomName("", 0);

		if (GetDescriptionAuthorID() != playerID)
			SetCustomDescription("", 0);

		// COA: no GROUPS_PLAYER_PROMOTED_LEADER notification
		RPC_SetLeaderID(playerID);
		Rpc(RPC_SetLeaderID, playerID);
	}

	//------------------------------------------------------------------------------------------------
	//! Vanilla RemovePlayer without the "left your group" notification, then hands lead to a team
	//! lead if the new leader isn't a squad-lead role
	override void RemovePlayer(int playerID)
	{
		if (!m_aPlayerIDs.Contains(playerID))
			return;

		//if player is last in group it doesnt matter as the group will get deleted
		if (playerID == m_iLeaderID && GetPlayerCount() > 1)
		{
			SetCustomName("", 0);
			SetCustomDescription("", 0);
		}

		RPC_DoRemovePlayer(playerID);
		Rpc(RPC_DoRemovePlayer, playerID);
		CheckForLeader(-1, false);
		RemovePlayerAgent(playerID);

		// COA: stop listening to disconnects once the group is empty; no GROUPS_PLAYER_LEFT notification
		if (m_aPlayerIDs.IsEmpty())
		{
			SCR_BaseGameMode gameMode = SCR_BaseGameMode.Cast(GetGame().GetGameMode());
			if (gameMode)
				gameMode.GetOnPlayerDisconnected().Remove(OnPlayerDisconnected);
		}

		// COA: hand lead to a team lead
		PlayerManager playerManager = GetGame().GetPlayerManager();
		if (!playerManager)
			return;

		IEntity currentLeaderEntity = playerManager.GetPlayerControlledEntity(GetLeaderID());
		if (!currentLeaderEntity || COA_RoleHelper.IsSquadLeaderRole(currentLeaderEntity))
			return;

		SCR_GroupsManagerComponent groupsManager = SCR_GroupsManagerComponent.GetInstance();
		if (!groupsManager)
			return;

		foreach (int member : GetPlayerIDs())
		{
			IEntity memberEntity = playerManager.GetPlayerControlledEntity(member);
			if (memberEntity && COA_RoleHelper.IsTeamLeaderRole(memberEntity))
			{
				groupsManager.SetGroupLeader(GetGroupID(), member);
				break;
			}
		}
	}

	//------------------------------------------------------------------------------------------------
	void ~SCR_AIGroup()
	{
		if (!GetGame())
			return;

		GetGame().GetCallqueue().Remove(COA_SetGarrison);
		GetGame().GetCallqueue().Remove(CheckForLeader);
		GetGame().GetCallqueue().Remove(COA_CheckSquadLeaderJoin);

		SCR_BaseGameMode gameMode = SCR_BaseGameMode.Cast(GetGame().GetGameMode());
		if (gameMode)
			gameMode.GetOnPlayerDisconnected().Remove(OnPlayerDisconnected);
	}
}
