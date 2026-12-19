//------------------------------------------------------------------------------------------------
// Data structure for batched slot updates to reduce network traffic
// Using individual parameters instead of complex serialization to match Enfusion's simpler RPC pattern
//------------------------------------------------------------------------------------------------

class COA_PlayerRplToAuthorityManagerClass : ScriptComponentClass {}

class COA_PlayerRplToAuthorityManager : ScriptComponent
{	
//=============================================================================================================================================================================================================================================================================================================================================================
//	 RUNTIME VARIABLES
//=============================================================================================================================================================================================================================================================================================================================================================
	
	// Squad settings request option bits
	protected static const int SQUAD_LOCKED = 1;
	protected static const int SQUAD_HIDDEN = 2;
	protected static const int SQUAD_ROLLED = 4;
	
	// Manager references
	protected COA_Gamemode m_Gamemode;
	protected COA_MenuManager m_MenuManager;
	protected COA_RespawnManager m_RespawnManager;
	protected COA_PermissionManager m_PermissionManager;
	protected COA_SlottingManager m_SlottingManager;
	protected COA_SafestartManager m_SafestartManager;
	protected COA_AdminMenuManager m_AdminMenuManager;
	protected COA_GearscriptManager m_GearscriptManager;
	protected COA_RplBroadcastManager m_RplBroadcastManager;
	protected COA_BandwidthTelemetryManager m_TelemetryManager;
	protected SCR_GroupsManagerComponent m_GroupsManagerComponent;

	// How close (squared metres) a player must be to a rally point to destroy it. Generous compared
	// to the user-action range to allow for movement and latency.
	protected const float RALLYPOINT_INTERACT_DISTANCE_SQ = 100;

//=============================================================================================================================================================================================================================================================================================================================================================
//	 MANAGER INITIALIZATION
//=============================================================================================================================================================================================================================================================================================================================================================
	
	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{	
		super.OnPostInit(owner);
		
		if(!Replication.IsServer())
			return;
		
		InitializeManagerReferences();
	}
	
	//------------------------------------------------------------------------------------------------
	//! Initializes all manager references needed by this component
	protected void InitializeManagerReferences()
	{
		m_Gamemode = COA_Gamemode.GetInstance();
		m_MenuManager = COA_MenuManager.GetInstance();
		m_RespawnManager = COA_RespawnManager.GetInstance();
		m_PermissionManager = COA_PermissionManager.GetInstance();
		m_SlottingManager = COA_SlottingManager.GetInstance();
		m_SafestartManager = COA_SafestartManager.GetInstance();
		m_AdminMenuManager = COA_AdminMenuManager.GetInstance();
		m_GearscriptManager = COA_GearscriptManager.GetInstance();
		m_RplBroadcastManager = COA_RplBroadcastManager.GetInstance();
		m_TelemetryManager = COA_BandwidthTelemetryManager.GetInstance();
		m_GroupsManagerComponent = SCR_GroupsManagerComponent.GetInstance();
	}

	//------------------------------------------------------------------------------------------------
	//! The player who sent the RPC being handled. This component sits on each player's own
	//! controller, so this is server-authoritative, unlike a player ID passed in by the client.
	protected int GetCallerPlayerId()
	{
		PlayerController ownerController = PlayerController.Cast(GetOwner());
		if (!ownerController)
			return 0;

		return ownerController.GetPlayerId();
	}

	//------------------------------------------------------------------------------------------------
	//! Server-side permission check for admin/moderator-only requests. The client-side checks in the
	//! accessors above are only UI convenience; a modified client can call any RPC directly.
	protected bool IsCallerStaff()
	{
		int callerId = GetCallerPlayerId();
		if (callerId <= 0)
			return false;

		if (SCR_Global.IsAdmin(callerId))
			return true;

		return m_PermissionManager && m_PermissionManager.IsModerator(callerId);
	}

	//------------------------------------------------------------------------------------------------
	//! Creator of a custom VON channel, parsed from its name ("Name's Channel (PlayerID)|players...").
	//! \return the creator's player ID, or 0 if the channel is invalid or has no creator
	protected int GetChannelCreatorId(int channel)
	{
		if (!m_MenuManager || channel < 0 || channel >= m_MenuManager.m_aVONChannels.Count())
			return 0;

		array<string> channelSplit = {};
		m_MenuManager.m_aVONChannels[channel].Split("|", channelSplit, true);
		if (channelSplit.IsEmpty())
			return 0;

		string channelName = channelSplit[0];
		int openParen = channelName.IndexOf("(");
		int closeParen = channelName.IndexOf(")");
		if (openParen == -1 || closeParen == -1 || closeParen <= openParen)
			return 0;

		return channelName.Substring(openParen + 1, closeParen - openParen - 1).ToInt();
	}

	//------------------------------------------------------------------------------------------------
	//! Server-side check for admin-only requests (those the client UI gates on SCR_Global.IsAdmin()).
	protected bool IsCallerAdmin()
	{
		int callerId = GetCallerPlayerId();
		return callerId > 0 && SCR_Global.IsAdmin(callerId);
	}

	//------------------------------------------------------------------------------------------------
	//! Server-side check for requests a player may make for themselves, and staff for anyone.
	protected bool IsCallerSelfOrStaff(int playerId)
	{
		int callerId = GetCallerPlayerId();
		if (callerId <= 0)
			return false;

		return playerId == callerId || IsCallerStaff();
	}

	//------------------------------------------------------------------------------------------------
	//! Tell the requesting player their forward deploy was rejected. Uses the owner manager on this
	//! same controller - COA_PlayerRplToOwnerManager.GetInstance() is a different, arbitrary player
	//! on the server.
	protected void RejectForwardDeploy()
	{
		COA_PlayerRplToOwnerManager ownerManager = COA_PlayerRplToOwnerManager.Cast(GetOwner().FindComponent(COA_PlayerRplToOwnerManager));
		if (ownerManager)
			ownerManager.ForwardDeployRequestRejected();
	}
	
//=============================================================================================================================================================================================================================================================================================================================================================
//	 TELEMETRY
//=============================================================================================================================================================================================================================================================================================================================================================
	
	//------------------------------------------------------------------------------------------------
	//! Log RPC call to telemetry system (server-side only)
	protected void LogTelemetry(string rpcName, int estimatedBytes)
	{
		if (!Replication.IsServer())
			return;
			
		if (!m_TelemetryManager)
			m_TelemetryManager = COA_BandwidthTelemetryManager.GetInstance();
			
		if (m_TelemetryManager)
			m_TelemetryManager.LogRPC(rpcName, estimatedBytes);
	}

//=============================================================================================================================================================================================================================================================================================================================================================
//	 CLIENT/RPC METHODS (lobby-scoped: player init, gamemode/slotting phase, slot mutation, spawn, spectator cam, slot lottery, gear apply/hot-swap, VON channel join)
//=============================================================================================================================================================================================================================================================================================================================================================

	
//=============================================================================================================================================================================================================================================================================================================================================================
//	 CLIENT REPLICATION ACCESSORS
//=============================================================================================================================================================================================================================================================================================================================================================
	
	//------------------------------------------------------------------------------------------------
	//! \param[in] isMassJoinBatch Forwarded to COA_Gamemode.QueuePlayerInitialization - leave true for
	//! connect/round-start callers so they still get smoothed by the staggered batch queue; pass false
	//! only for a standalone request (e.g. a single mid-session slotting-menu confirm) that should run
	//! immediately instead of waiting behind that queue.
	void RequestInitilizePlayer(int playerId, bool isMassJoinBatch = true)
	{
		GetGame().GetMenuManager().OpenMenu(ChimeraMenuPreset.COA_CharacterLoading);
		Rpc(RpcAsk_RequestInitilizePlayer, playerId, isMassJoinBatch);
	}

	//------------------------------------------------------------------------------------------------
	void ToggleSideReady(string setReady, string playerName, bool adminForced)
	{
		Rpc(RpcAsk_ToggleSideReady, setReady, playerName, adminForced); 
	}
	
	//------------------------------------------------------------------------------------------------
	void RequestAdvanceGamemodeState(bool overriden, string winningFaction = "")
	{
		if (SCR_Global.IsAdmin())
			Rpc(RpcAsk_RequestAdvanceGamemodeState, overriden, winningFaction);
	}

	//------------------------------------------------------------------------------------------------
	void RequestAdvanceSlottingPhase()
	{
		if (SCR_Global.IsAdmin())
			Rpc(RpcAsk_RequestAdvanceSlottingPhase); 
	}

	//------------------------------------------------------------------------------------------------
	//! Sign up for a roll, or leave it by sending the same kind and target again
	//! \param[in] kind COA_ERollSignUpKind
	//! \param[in] target Slot ID, group ID or COA_EFactions value
	void RequestRollSignUp(int kind, int target)
	{
		Rpc(RpcAsk_RequestRollSignUp, kind, target);
	}

	//------------------------------------------------------------------------------------------------
	//! Admin: draws a side's rollable slots open in the current phase
	//! \param[in] factionKey
	void RequestRollNow(FactionKey factionKey)
	{
		if (SCR_Global.IsAdmin())
			Rpc(RpcAsk_RequestRollNow, factionKey);
	}

	//------------------------------------------------------------------------------------------------
	//! Admin: removes every sign-up on a side
	//! \param[in] factionKey
	void RequestClearRollSignUps(FactionKey factionKey)
	{
		if (SCR_Global.IsAdmin())
			Rpc(RpcAsk_RequestClearRollSignUps, factionKey);
	}

	//------------------------------------------------------------------------------------------------
	//! Admin: applies the Slot options popup for one side
	//! \param[in] factionKey
	//! \param[in] squadOrder
	//! \param[in] rollMode
	//! \param[in] rollSpecialties
	//! \param[in] rollOnPhaseOpen
	void RequestApplySlotOptions(FactionKey factionKey, array<int> squadOrder, int rollMode, bool rollSpecialties, bool rollOnPhaseOpen)
	{
		if (SCR_Global.IsAdmin())
			Rpc(RpcAsk_RequestApplySlotOptions, factionKey, squadOrder, rollMode, rollSpecialties, rollOnPhaseOpen);
	}

	//------------------------------------------------------------------------------------------------
	//! Admin: adds a squad from the template list (-1 = one Rifleman slot) to the bottom of a side
	//! \param[in] factionKey
	//! \param[in] templateIndex
	void RequestAddSquad(FactionKey factionKey, int templateIndex)
	{
		if (SCR_Global.IsAdmin())
			Rpc(RpcAsk_RequestAddSquad, factionKey, templateIndex);
	}

	//------------------------------------------------------------------------------------------------
	//! Admin: applies the Squad settings popup (see COA_SlottingManager.ApplySquadSettings)
	//! \param[in] group
	//! \param[in] callsign
	//! \param[in] flagType
	//! \param[in] respawnPoolType
	//! \param[in] sharedRespawns
	//! \param[in] locked
	//! \param[in] hidden
	//! \param[in] squadRolled
	//! \param[in] slotIds
	//! \param[in] roles
	//! \param[in] rolled
	//! \param[in] colors
	void RequestApplySquadSettings(RplId group, string callsign, int flagType, int respawnPoolType, int sharedRespawns, bool locked, bool hidden, bool squadRolled, notnull array<int> slotIds, notnull array<int> roles, notnull array<int> rolled, notnull array<int> colors)
	{
		if (!SCR_Global.IsAdmin())
			return;

		int options;
		if (locked)
			options |= SQUAD_LOCKED;

		if (hidden)
			options |= SQUAD_HIDDEN;

		if (squadRolled)
			options |= SQUAD_ROLLED;

		Rpc(RpcAsk_RequestApplySquadSettings, group, callsign, flagType, respawnPoolType, sharedRespawns, options, PackSquadSlots(slotIds, roles, rolled, colors));
	}

	//------------------------------------------------------------------------------------------------
	//! \param[in] slotIds
	//! \param[in] roles
	//! \param[in] rolled
	//! \param[in] colors
	//! \return slot ID, role, rolled and color of each slot in turn
	static array<int> PackSquadSlots(notnull array<int> slotIds, notnull array<int> roles, notnull array<int> rolled, notnull array<int> colors)
	{
		array<int> slots = {};
		foreach (int i, int slotId : slotIds)
		{
			slots.Insert(slotId);
			slots.Insert(roles[i]);
			slots.Insert(rolled[i]);
			slots.Insert(colors[i]);
		}

		return slots;
	}

	//------------------------------------------------------------------------------------------------
	//! Reverses PackSquadSlots
	//! \param[in] slots
	//! \param[out] slotIds
	//! \param[out] roles
	//! \param[out] rolled
	//! \param[out] colors
	//! \return false when slots isn't a whole number of entries
	static bool UnpackSquadSlots(array<int> slots, out array<int> slotIds, out array<int> roles, out array<int> rolled, out array<int> colors)
	{
		slotIds = {};
		roles = {};
		rolled = {};
		colors = {};
		if (!slots || slots.Count() % 4 != 0)
			return false;

		for (int i = 0; i < slots.Count(); i += 4)
		{
			slotIds.Insert(slots[i]);
			roles.Insert(slots[i + 1]);
			rolled.Insert(slots[i + 2]);
			colors.Insert(slots[i + 3]);
		}

		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! Admin or the squad's Squad Leader: sets slot color overrides (-1 = default)
	//! \param[in] group
	//! \param[in] slotIds
	//! \param[in] colors
	void RequestApplySquadColors(RplId group, array<int> slotIds, array<int> colors)
	{
		Rpc(RpcAsk_RequestApplySquadColors, group, slotIds, colors);
	}

	//------------------------------------------------------------------------------------------------
	//! Admin: deletes a squad and its slots
	//! \param[in] group
	void RequestDeleteSquad(RplId group)
	{
		if (SCR_Global.IsAdmin())
			Rpc(RpcAsk_RequestDeleteSquad, group);
	}

	//------------------------------------------------------------------------------------------------
	void UpdateSlotPlayerID(int slotId, int playerId)
	{
		Rpc(RpcAsk_UpdateSlotPlayerID, slotId, playerId);
	}

	//------------------------------------------------------------------------------------------------
	void UpdateSlotLockedState(int slotId, bool input)
	{
		// Direct manager call if BatchUpdateSlot unavailable
		Rpc(RpcAsk_UpdateSlotLockedState, slotId, input);
	}

	//------------------------------------------------------------------------------------------------
	void UpdateGroupLockedState(RplId groupRplId, bool input)
	{
		// Group locking is not part of slot batching, use direct RPC
		Rpc(RpcAsk_UpdateGroupLockedState, groupRplId, input); 
	}

	//------------------------------------------------------------------------------------------------
	void UpdateSlotDeathState(int slotId, bool input)
	{
		// Direct manager call if BatchUpdateSlot unavailable
		Rpc(RpcAsk_UpdateSlotDeathState, slotId, input);
	}

	//------------------------------------------------------------------------------------------------
	void UpdateSlotRole(int slotId, COA_EGearRole role)
	{
		// Direct manager call if BatchUpdateSlot unavailable
		Rpc(RpcAsk_UpdateSlotRole, slotId, role);
	}

	//------------------------------------------------------------------------------------------------
	void UpdateSlotGroup(int slotId, RplId groupRplId)
	{
		// Direct manager call if BatchUpdateSlot unavailable
		Rpc(RpcAsk_UpdateSlotGroup, slotId, groupRplId);
	}

	//------------------------------------------------------------------------------------------------
	void UpdateSlotCharacter(int slotId, RplId charId)
	{
		// Direct manager call if BatchUpdateSlot unavailable
		Rpc(RpcAsk_UpdateSlotCharacter, slotId, charId);
	}

	//------------------------------------------------------------------------------------------------
	void RespawnPlayer(int playerId, int spawnPointID)
	{
		Rpc(RpcAsk_RespawnPlayer, playerId, spawnPointID); 
	}	

	//------------------------------------------------------------------------------------------------
	void RequestToJoinChannel(int channel, int requestId)
	{
		Rpc(RpcAsk_RequestToJoinChannel, channel, requestId); 
	}

	//------------------------------------------------------------------------------------------------
	void CheckVONRegister(int playerId)
	{
		Rpc(RpcAsk_CheckVONRegister, playerId); 
	}

	//------------------------------------------------------------------------------------------------
	void CreateChannel(int playerId)
	{
		Rpc(RpcAsk_CreateChannel, playerId); 
	}

	//------------------------------------------------------------------------------------------------
	void JoinChannel(int playerId, int channel)
	{
		Rpc(RpcAsk_JoinChannel, playerId, channel); 
	}

	//------------------------------------------------------------------------------------------------
	//! Staff only: mutes or unmutes a player's spectator channel voice
	//! \param[in] targetId
	//! \param[in] muted
	void SetSpectatorMuted(int targetId, bool muted)
	{
		Rpc(RpcAsk_SetSpectatorMuted, targetId, muted);
	}

	//------------------------------------------------------------------------------------------------
	void SpawnOnGroup(int playerId, int playerIDToSpawnOn, int groupID, bool logAction)
	{
		Rpc(RpcAsk_SpawnOnGroup, playerId, playerIDToSpawnOn, groupID, logAction); 
	}

	//------------------------------------------------------------------------------------------------
	void ResetGear(int playerId, ResourceName prefab, bool logAction)
	{
		Rpc(RpcAsk_ResetGear, playerId, prefab, logAction); 
	}

	//------------------------------------------------------------------------------------------------
	void UpdateGearSet(string faction, ResourceName path)
	{
		Rpc(RpcAsk_UpdateGearSet, faction, path); 
	}

	//------------------------------------------------------------------------------------------------
	void MoveSpecCamToSlot(int slotID, int playerID)
	{
		Rpc(RpcAsk_MoveSpecCamToSlot, slotID, playerID);
	}

	//------------------------------------------------------------------------------------------------
	void SendAdminMessage(string data, int playerID)
	{
		Rpc(RpcAsk_SendAdminMessage, data, playerID); 
	}

	//------------------------------------------------------------------------------------------------
	void ReplyAdminMessage(string data, int playerId, int adminID, bool logAction)
	{
		if (SCR_Global.IsAdmin() || m_PermissionManager.IsModerator())
			Rpc(RpcAsk_ReplyAdminMessage, data, playerId, adminID, logAction); 
	}

	//------------------------------------------------------------------------------------------------
	void CloseAdminTicket(int ticketID, int adminID, bool logAction)
	{
		Rpc(RpcAsk_CloseAdminTicket, ticketID, adminID, logAction); 
	}

	//------------------------------------------------------------------------------------------------
	void AssignAdminTicket(int ticketID, int adminID, bool logAction)
	{
		Rpc(RpcAsk_AssignAdminTicket, ticketID, adminID, logAction); 
	}

	//------------------------------------------------------------------------------------------------
	void GetOpenTickets(int playerID)
	{
		Rpc(RpcAsk_GetOpenTickets, playerID); 
	}

	//------------------------------------------------------------------------------------------------
	void GetTicketMessages(int playerID, int ticketID)
	{
		Rpc(RpcAsk_GetTicketMessages, playerID, ticketID); 
	}
	
	//------------------------------------------------------------------------------------------------
	void TeleportPlayers(int playerId1, int playerId2, bool logAction)
	{
		Rpc(RpcAsk_TeleportPlayers, playerId1, playerId2, logAction); 
	}

	//------------------------------------------------------------------------------------------------
	void SendHint(string data, int playerId = -1, string factionKey = "")
	{
		Rpc(RpcAsk_SendHint, data, playerId, factionKey);
	}

	//------------------------------------------------------------------------------------------------
	void Heal(int playerId, bool logAction, bool isVehicle = false)
	{
		Rpc(RpcAsk_Heal, playerId, logAction, isVehicle);
	}

	//------------------------------------------------------------------------------------------------
	//! Rearms the vehicle the player is in, or the nearest one to them (COA_VehicleRearmHelper)
	void AdminRearmVehicle(int playerId)
	{
		Rpc(RpcAsk_AdminRearmVehicle, playerId);
	}

	//------------------------------------------------------------------------------------------------
	void LogAdminAction(string data, int playerId, bool sendToPlayer, COA_EAdminLogLevel level)
	{
		Rpc(RpcAsk_LogAdminAction, data, playerId, sendToPlayer, level);
	}

	//------------------------------------------------------------------------------------------------
	//! Staff: bookmark something that happened (/incident) for the AAR timeline and the session report
	void MarkIncident(string note)
	{
		Rpc(RpcAsk_MarkIncident, note);
	}

	//------------------------------------------------------------------------------------------------
	void UpdateTimer(int delta) 
	{
		Rpc(RpcAsk_UpdateTimer, delta); 
	}	

	//------------------------------------------------------------------------------------------------
	void UpdateTicket(string action, FactionKey faction, int delta) 
	{
		Rpc(RpcAsk_UpdateTicket, action, faction, delta); 
	}
	
	//------------------------------------------------------------------------------------------------
	void RespawnFaction(FactionKey faction, bool logAction)
	{
		Rpc(RpcAsk_RespawnFaction, faction, logAction); 
	}

	//------------------------------------------------------------------------------------------------
	void AddItem(int playerId, string prefab, bool logAction)
	{
		Rpc(RpcAsk_AddItem, playerId, prefab, logAction); 
	}
	
	//------------------------------------------------------------------------------------------------
	void SetRespawnTime(int seconds)
	{
		Rpc(RpcAsk_SetRespawnTime, seconds);
	}
	
	//------------------------------------------------------------------------------------------------
	void CleanUpBodies()
	{
		Rpc(RpcAsk_CleanUpBodies);
	}
	
	//------------------------------------------------------------------------------------------------
	void ToggleWaveRespawn()
	{
		Rpc(RpcAsk_ToggleWaveRespawn);
	}
	
	//------------------------------------------------------------------------------------------------
	void ToggleRespawn()
	{
		Rpc(RpcAsk_ToggleRespawn);
	}

	//------------------------------------------------------------------------------------------------
	//! Admin menu > Game Mode > End with result: record the result, announce it, advance to the AAR
	//! \param[in] outcome Winning faction key (BLUFOR/OPFOR/INDFOR/CIV) or COA_MissionResultHelper.DRAW
	//! \param[in] resultNote Optional short result line, e.g. "Survivors extracted"
	void RequestEndMission(string outcome, string resultNote)
	{
		if (SCR_Global.IsAdmin())
			Rpc(RpcAsk_RequestEndMission, outcome, resultNote);
	}

	//------------------------------------------------------------------------------------------------
	//! Admin menu > Weather & Time: force one of the world's weather states
	//! \param[in] stateName WeatherState.GetStateName() from the world's weather state machine
	//! \param[in] transitionHours 0 = instant, else the in-game hours the change blends over
	void RequestSetWeather(string stateName, float transitionHours)
	{
		Rpc(RpcAsk_RequestSetWeather, stateName, transitionHours);
	}

	//------------------------------------------------------------------------------------------------
	//! Admin menu > Weather & Time: set the in-game time of day
	void RequestSetTimeOfDay(int hours, int minutes)
	{
		Rpc(RpcAsk_RequestSetTimeOfDay, hours, minutes);
	}

	//------------------------------------------------------------------------------------------------
	//! Admin menu > Hints > Countdown: put a countdown on players' screens
	//! \param[in] factionKey Empty for everyone, else only that faction
	void StartAdminCountdown(string label, int seconds, string factionKey)
	{
		Rpc(RpcAsk_StartAdminCountdown, label, seconds, factionKey);
	}

	//------------------------------------------------------------------------------------------------
	void CancelAdminCountdown()
	{
		Rpc(RpcAsk_CancelAdminCountdown);
	}

	//------------------------------------------------------------------------------------------------
	//! Admin menu > Gear Fix: current overrides and gear check results, sent back once
	void RequestGearFixData()
	{
		Rpc(RpcAsk_RequestGearFixData);
	}

	//------------------------------------------------------------------------------------------------
	//! Admin menu > Gear Fix: run the gearscript check again
	void RequestGearCheckRun()
	{
		Rpc(RpcAsk_RequestGearCheckRun);
	}

	//------------------------------------------------------------------------------------------------
	//! Admin menu > Gear Fix: set a session-wide override - see COA_GearFixManager.HandleApply
	void RequestGearOverride(string faction, int role, int slot, int action, ResourceName primary, ResourceName secondary, int count, int assistantCount, bool regear, array<string> attachments, ResourceName launcherAmmo, int launcherCount)
	{
		// Rpc() takes eight parameters at most
		array<int> values = {role, slot, action, count, assistantCount, launcherCount};
		Rpc(RpcAsk_RequestGearOverride, faction, values, primary, secondary, regear, attachments, launcherAmmo);
	}

	//------------------------------------------------------------------------------------------------
	//! Admin menu > Gear Fix: remove an override, optionally changing current holders back
	void RequestGearOverrideRevert(int overrideId, bool regear)
	{
		Rpc(RpcAsk_RequestGearOverrideRevert, overrideId, regear);
	}

	//------------------------------------------------------------------------------------------------
	void TogglePlayerListening(int playerId, bool input)
	{
		Rpc(RpcAsk_TogglePlayerLisntening, playerId, input);
	}
	
	//------------------------------------------------------------------------------------------------
	void BorderKill(int playerId)
	{
		Rpc(RpcAsk_BorderKill, playerId); 
	}
	
	//------------------------------------------------------------------------------------------------
	void RequestForwardDeploy(vector cursorWorldPos, string factionKey, int playerId)
	{
		Rpc(RpcAsk_RequestForwardDeploy, cursorWorldPos, factionKey, playerId);
	}

	//------------------------------------------------------------------------------------------------
	void RequestPlaceRallypoint(int playerId)
	{
		Rpc(RpcAsk_PlaceRallypoint, playerId);
	}

	//------------------------------------------------------------------------------------------------
	void RequestDestroyRallypoint(RplId rallyPointId)
	{
		Rpc(RpcAsk_DestroyRallypoint, rallyPointId);
	}

	//------------------------------------------------------------------------------------------------
	//! A dead body streamed in on this client without a ragdoll - ask the server to restart it
	//! (see COA_SCR_CharacterControllerComponent)
	void RequestBodyRagdoll(RplId bodyId)
	{
		Rpc(RpcAsk_RequestBodyRagdoll, bodyId);
	}

	//------------------------------------------------------------------------------------------------
	//! Player radial menu: alert the medics on the caller's faction
	//------------------------------------------------------------------------------------------------
	//! Tactical camera: give a friendly squad an order at a position (COA_TacticalOrderAction)
	void RequestTacticalOrder(RplId groupId, COA_ETacticalOrder order, vector position)
	{
		Rpc(RpcAsk_RequestTacticalOrder, groupId, order, position);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_RequestTacticalOrder(RplId groupId, COA_ETacticalOrder order, vector position)
	{
		LogTelemetry("RpcAsk_RequestTacticalOrder", COA_BandwidthTelemetryManager.EstimateSize_RplId() + COA_BandwidthTelemetryManager.EstimateSize_Int() + COA_BandwidthTelemetryManager.EstimateSize_Vector());

		int callerId = GetCallerPlayerId();
		if (!COA_TacticalCamera.PlayerQualifies(callerId) || !m_SlottingManager)
			return;

		SCR_AIGroup group = SCR_AIGroup.Cast(Replication.FindItem(groupId));
		if (!group)
			return;

		// Own faction only
		Faction callerFaction = m_SlottingManager.GetPlayerSlotFaction(callerId, true);
		if (!COA_TacticalCamera.IsSameSide(callerFaction, group.GetFaction()))
			return;

		string issuerName = GetGame().GetPlayerManager().GetPlayerName(callerId);

		// Only the squad leader gets the order (hint and map marker) and passes it on to the squad.
		// A squad without a leader gets it on every member instead, so the order isn't lost.
		array<int> recipientIds = {};
		int squadLeaderId = group.GetLeaderID();
		if (group.GetPlayerIDs().Contains(squadLeaderId))
			recipientIds.Insert(squadLeaderId);
		else
			recipientIds.Copy(group.GetPlayerIDs());

		int delivered;
		foreach (int recipientId : recipientIds)
		{
			COA_PlayerRplToOwnerManager ownerManager = COA_PlayerRplToOwnerManager.GetForPlayer(recipientId);
			if (!ownerManager)
				continue;

			ownerManager.ReceiveTacticalOrder(order, position, issuerName);
			delivered++;
		}

		if (delivered <= 0)
			return;

		if (m_RplBroadcastManager)
		{
			string sentTo;
			if (recipientIds.Count() == 1 && recipientIds[0] == squadLeaderId)
				sentTo = "squad leader " + GetGame().GetPlayerManager().GetPlayerName(squadLeaderId);
			else
				sentTo = string.Format("no squad leader - sent to all %1 players", delivered);

			m_RplBroadcastManager.SendHint(string.Format("%1 order sent to %2 (%3).", COA_TacticalCamera.GetOrderName(order), group.GetCustomNameWithOriginal(), sentTo), callerId);
		}

		// Every platoon leader / commander on the side keeps the order on their board, so the
		// Tactical Camera and their map show what each squad has been told
		array<int> playerIds = {};
		GetGame().GetPlayerManager().GetPlayers(playerIds);
		foreach (int leaderId : playerIds)
		{
			if (!COA_TacticalCamera.PlayerQualifies(leaderId))
				continue;

			if (!COA_TacticalCamera.IsSameSide(m_SlottingManager.GetPlayerSlotFaction(leaderId, true), callerFaction))
				continue;

			COA_PlayerRplToOwnerManager leaderManager = COA_PlayerRplToOwnerManager.GetForPlayer(leaderId);
			if (leaderManager)
				leaderManager.ReceiveTacticalOrderIssued(groupId, order, position, issuerName);
		}
	}

	//------------------------------------------------------------------------------------------------
	void RequestMedic()
	{
		Rpc(RpcAsk_RequestMedic);
	}
	
//=============================================================================================================================================================================================================================================================================================================================================================
//	 REPLICATION METHODS
//=============================================================================================================================================================================================================================================================================================================================================================
	
	//------------------------------------------------------------------------------------------------
	// Server: world time (ms) of each player's last medic request, for the cooldown
	protected static ref map<int, int> s_mLastMedicRequest = new map<int, int>();
	protected static const int MEDIC_REQUEST_COOLDOWN_MS = 30000;

	//------------------------------------------------------------------------------------------------
	//! Sends the caller's name, group and position to every living medic and medical officer slotted on their faction,
	//! and tells the caller how many were reached.
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_RequestMedic()
	{
		int playerId = GetCallerPlayerId();
		LogTelemetry("RpcAsk_RequestMedic", 0);

		COA_PlayerRplToOwnerManager callerOwnerManager = COA_PlayerRplToOwnerManager.GetForPlayer(playerId);
		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		if (!callerOwnerManager || !slottingManager)
			return;

		int now = GetGame().GetWorld().GetWorldTime();
		int lastRequest;
		if (s_mLastMedicRequest.Find(playerId, lastRequest) && now - lastRequest < MEDIC_REQUEST_COOLDOWN_MS)
		{
			callerOwnerManager.ReceiveMedicRequestResult(-1);
			return;
		}

		IEntity caller = GetGame().GetPlayerManager().GetPlayerControlledEntity(playerId);
		Faction callerFaction = slottingManager.GetPlayerSlotFaction(playerId, true);
		if (!caller || !callerFaction || !COA_DamageHelper.CheckIfEntityAlive(caller))
			return;

		s_mLastMedicRequest.Set(playerId, now);

		string groupName;
		SCR_AIGroup callerGroup = slottingManager.GetPlayerSlotGroup(playerId);
		if (callerGroup)
			groupName = callerGroup.GetCustomNameWithOriginal();

		string callerName = GetGame().GetPlayerManager().GetPlayerName(playerId);
		int medicsReached = 0;

		foreach (int slotId, COA_SlotData slotData : slottingManager.GetSlotMap())
		{
			if (!slotData || slotData.GetIsDeadSlot())
				continue;

			// Medical officers use the squad lead slot type, so match their role explicitly
			if (slotData.GetSlotType() != COA_ESlotType.MEDIC && slotData.GetSlotRole() != COA_EGearRole.MEDICAL_OFFICER)
				continue;

			int medicId = slotData.GetSlotCurrentPlayerId();
			if (medicId <= 0 || medicId == playerId)
				continue;

			if (slottingManager.GetPlayerSlotFaction(medicId, true) != callerFaction)
				continue;

			IEntity medic = GetGame().GetPlayerManager().GetPlayerControlledEntity(medicId);
			if (!medic || !COA_DamageHelper.CheckIfEntityAlive(medic))
				continue;

			COA_PlayerRplToOwnerManager medicOwnerManager = COA_PlayerRplToOwnerManager.GetForPlayer(medicId);
			if (!medicOwnerManager)
				continue;

			medicOwnerManager.ReceiveMedicRequest(callerName, groupName, caller.GetOrigin());
			medicsReached++;
		}

		callerOwnerManager.ReceiveMedicRequestResult(medicsReached);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	// Default parameter values aren't supported on RPCs - RequestInitilizePlayer (below) always passes
	// both arguments explicitly, so this method doesn't need one.
	protected void RpcAsk_RequestInitilizePlayer(int playerId, bool isMassJoinBatch)
	{
		playerId = GetCallerPlayerId(); // act on the sender, never a client-supplied ID

		// Telemetry: int, bool
		LogTelemetry("RpcAsk_RequestInitilizePlayer", COA_BandwidthTelemetryManager.EstimateSize_Int() + COA_BandwidthTelemetryManager.EstimateSize_Bool());

		// Use staggered initialization system to prevent server overload during connect/round-start
		// bursts; a standalone request (isMassJoinBatch = false) skips straight to InitilizePlayer.
		m_Gamemode.QueuePlayerInitialization(playerId, isMassJoinBatch);
	}

	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_ToggleSideReady(string setReady, string playerName, bool adminForced)
	{
		// Telemetry: 2 strings + bool
		int bytes = COA_BandwidthTelemetryManager.EstimateSize_String(setReady);
		bytes += COA_BandwidthTelemetryManager.EstimateSize_String(playerName);
		bytes += COA_BandwidthTelemetryManager.EstimateSize_Bool();
		LogTelemetry("RpcAsk_ToggleSideReady", bytes);

		// Mirror COA_PlayerKeybindManager's rules on the server: only admins may force-ready, and
		// otherwise only a group leader may toggle their OWN faction. The announced name is the
		// sender's real name, not a client-supplied string.
		int callerId = GetCallerPlayerId();
		if (callerId <= 0)
			return;

		playerName = GetGame().GetPlayerManager().GetPlayerName(callerId);

		if (adminForced)
		{
			if (!IsCallerAdmin())
				return;
		}
		else
		{
			SCR_AIGroup callerGroup;
			if (m_GroupsManagerComponent)
				callerGroup = m_GroupsManagerComponent.GetPlayerGroup(callerId);
			if (!callerGroup || !callerGroup.IsPlayerLeader(callerId))
				return;

			SCR_FactionManager factionManager = SCR_FactionManager.Cast(GetGame().GetFactionManager());
			if (!factionManager)
				return;

			Faction callerFaction = factionManager.GetPlayerFaction(callerId);
			if (!callerFaction || callerFaction.GetFactionKey() != setReady)
				return;
		}

		m_SafestartManager.ToggleSideReady(setReady, playerName, adminForced);
	}


	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_RequestAdvanceGamemodeState(bool overriden, string winningFaction)
	{
		if (!IsCallerAdmin())
			return;

		// Telemetry: bool
		LogTelemetry("RpcAsk_RequestAdvanceGamemodeState", COA_BandwidthTelemetryManager.EstimateSize_Bool());
		
		m_Gamemode.AdvanceGamemodeState(overriden);
	}

	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_RequestAdvanceSlottingPhase()
	{
		if (!IsCallerAdmin())
			return;

		// Telemetry: no parameters
		LogTelemetry("RpcAsk_RequestAdvanceSlottingPhase", 0);
		
		m_Gamemode.AdvanceSlottingState();
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_RequestRollSignUp(int kind, int target)
	{
		// Telemetry: 2 ints
		LogTelemetry("RpcAsk_RequestRollSignUp", COA_BandwidthTelemetryManager.EstimateSize_Int() * 2);

		m_SlottingManager.TrySignUp(GetCallerPlayerId(), kind, target);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_RequestRollNow(string factionKey)
	{
		if (!IsCallerAdmin())
			return;

		// Telemetry: 1 string
		LogTelemetry("RpcAsk_RequestRollNow", COA_BandwidthTelemetryManager.EstimateSize_String(factionKey));

		m_SlottingManager.RunRoll(factionKey, m_Gamemode.m_SlottingState);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_RequestClearRollSignUps(string factionKey)
	{
		if (!IsCallerAdmin())
			return;

		// Telemetry: 1 string
		LogTelemetry("RpcAsk_RequestClearRollSignUps", COA_BandwidthTelemetryManager.EstimateSize_String(factionKey));

		m_SlottingManager.ClearRollSignUps(factionKey);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_RequestApplySlotOptions(string factionKey, array<int> squadOrder, int rollMode, bool rollSpecialties, bool rollOnPhaseOpen)
	{
		if (!IsCallerAdmin() || !squadOrder)
			return;

		LogTelemetry("RpcAsk_RequestApplySlotOptions", COA_BandwidthTelemetryManager.EstimateSize_String(factionKey) + COA_BandwidthTelemetryManager.EstimateSize_IntArray(squadOrder) + COA_BandwidthTelemetryManager.EstimateSize_Int() + COA_BandwidthTelemetryManager.EstimateSize_Bool() * 2);

		m_SlottingManager.ApplySlotOptions(factionKey, squadOrder, rollMode, rollSpecialties, rollOnPhaseOpen);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_RequestAddSquad(string factionKey, int templateIndex)
	{
		if (!IsCallerAdmin())
			return;

		LogTelemetry("RpcAsk_RequestAddSquad", COA_BandwidthTelemetryManager.EstimateSize_String(factionKey) + COA_BandwidthTelemetryManager.EstimateSize_Int());

		m_SlottingManager.AddSquad(factionKey, templateIndex);
	}

	//------------------------------------------------------------------------------------------------
	protected SCR_AIGroup FindGroupByRplId(RplId groupRplId)
	{
		RplComponent rplComponent = RplComponent.Cast(Replication.FindItem(groupRplId));
		if (!rplComponent)
			return null;

		return SCR_AIGroup.Cast(rplComponent.GetEntity());
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_RequestApplySquadSettings(RplId group, string callsign, int flagType, int respawnPoolType, int sharedRespawns, int options, array<int> slots)
	{
		if (!IsCallerAdmin())
			return;

		if (slots)
			LogTelemetry("RpcAsk_RequestApplySquadSettings", COA_BandwidthTelemetryManager.EstimateSize_RplId() + COA_BandwidthTelemetryManager.EstimateSize_String(callsign) + COA_BandwidthTelemetryManager.EstimateSize_Int() * 4 + COA_BandwidthTelemetryManager.EstimateSize_IntArray(slots));

		array<int> slotIds, roles, rolled, colors;
		if (!UnpackSquadSlots(slots, slotIds, roles, rolled, colors))
			return;

		m_SlottingManager.ApplySquadSettings(FindGroupByRplId(group), callsign, flagType, respawnPoolType, sharedRespawns, (options & SQUAD_LOCKED) != 0, (options & SQUAD_HIDDEN) != 0, (options & SQUAD_ROLLED) != 0, slotIds, roles, rolled, colors);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_RequestApplySquadColors(RplId group, array<int> slotIds, array<int> colors)
	{
		SCR_AIGroup aiGroup = FindGroupByRplId(group);
		if (!aiGroup || !slotIds || !colors || !m_SlottingManager.CanSetSquadColors(GetCallerPlayerId(), IsCallerAdmin(), aiGroup.GetGroupID()))
			return;

		LogTelemetry("RpcAsk_RequestApplySquadColors", COA_BandwidthTelemetryManager.EstimateSize_RplId() + COA_BandwidthTelemetryManager.EstimateSize_IntArray(slotIds) * 2);

		m_SlottingManager.ApplySquadColors(aiGroup, slotIds, colors);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_RequestDeleteSquad(RplId group)
	{
		if (!IsCallerAdmin())
			return;

		LogTelemetry("RpcAsk_RequestDeleteSquad", COA_BandwidthTelemetryManager.EstimateSize_RplId());

		m_SlottingManager.DeleteSquad(FindGroupByRplId(group));
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_UpdateSlotPlayerID(int slotId, int playerId)
	{
		// Telemetry: 2 ints
		LogTelemetry("RpcAsk_UpdateSlotPlayerID", COA_BandwidthTelemetryManager.EstimateSize_Int() * 2);

		// Admins may slot/kick anyone (COA_SlottingMenu admin controls). Everyone else may only
		// claim an unlocked slot for themselves, or leave the slot they are currently in.
		if (!IsCallerAdmin())
		{
			int callerId = GetCallerPlayerId();
			COA_SlotData slotData = m_SlottingManager.GetSlotData(slotId);
			if (callerId <= 0 || !slotData)
				return;

			// Rolled slots go only by roll
			bool claimingForSelf = playerId == callerId && !slotData.GetIsLockedSlot() && !slotData.GetIsDeadSlot() && !m_SlottingManager.IsSlotRollable(slotData);
			bool leavingOwnSlot = playerId == 0 && slotData.GetSlotCurrentPlayerId() == callerId;
			if (!claimingForSelf && !leavingOwnSlot)
				return;
		}

		m_SlottingManager.UpdateSlotPlayerID(slotId, playerId);
	}

	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_UpdateSlotLockedState(int slotId, bool input)
	{
		if (!IsCallerAdmin())
			return;

		// Telemetry: int + bool
		int bytes = COA_BandwidthTelemetryManager.EstimateSize_Int();
		bytes += COA_BandwidthTelemetryManager.EstimateSize_Bool();
		LogTelemetry("RpcAsk_UpdateSlotLockedState", bytes);
		
		m_SlottingManager.UpdateSlotLockedState(slotId, input);
	}

	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	void RpcAsk_UpdateGroupLockedState(RplId groupRplId, bool input)
	{
		if (!IsCallerAdmin())
			return;

		// Telemetry: RplId + bool
		int bytes = COA_BandwidthTelemetryManager.EstimateSize_RplId();
		bytes += COA_BandwidthTelemetryManager.EstimateSize_Bool();
		LogTelemetry("RpcAsk_UpdateGroupLockedState", bytes);
		
		RplComponent rplComponent = RplComponent.Cast(Replication.FindItem(groupRplId));
		if (!rplComponent)
			return;
			
		SCR_AIGroup group = SCR_AIGroup.Cast(rplComponent.GetEntity());
		if (group)
			group.SetPrivate(input);
	}

	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_UpdateSlotDeathState(int slotId, bool input)
	{
		if (!IsCallerAdmin())
			return;

		// Telemetry: int + bool
		int bytes = COA_BandwidthTelemetryManager.EstimateSize_Int();
		bytes += COA_BandwidthTelemetryManager.EstimateSize_Bool();
		LogTelemetry("RpcAsk_UpdateSlotDeathState", bytes);
		
		m_SlottingManager.UpdateSlotDeathState(slotId, input); 
	}

	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_UpdateSlotRole(int slotId, COA_EGearRole role)
	{
		if (!IsCallerAdmin())
			return;

		// Telemetry: int + int
		int bytes = COA_BandwidthTelemetryManager.EstimateSize_Int();
		bytes += COA_BandwidthTelemetryManager.EstimateSize_Int();
		LogTelemetry("RpcAsk_UpdateSlotRole", bytes);
		
		m_SlottingManager.UpdateSlotRole(slotId, role); 
	}

	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_UpdateSlotGroup(int slotId, RplId groupRplId)
	{
		if (!IsCallerAdmin())
			return;

		// Telemetry: int + RplId
		int bytes = COA_BandwidthTelemetryManager.EstimateSize_Int();
		bytes += COA_BandwidthTelemetryManager.EstimateSize_RplId();
		LogTelemetry("RpcAsk_UpdateSlotGroup", bytes);
		
		m_SlottingManager.UpdateSlotGroup(slotId, groupRplId); 
	}

	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_UpdateSlotCharacter(int slotId, RplId charId)
	{
		if (!IsCallerAdmin())
			return;

		// Telemetry: int + RplId
		int bytes = COA_BandwidthTelemetryManager.EstimateSize_Int();
		bytes += COA_BandwidthTelemetryManager.EstimateSize_RplId();
		LogTelemetry("RpcAsk_UpdateSlotCharacter", bytes);
		
		m_SlottingManager.UpdateSlotCharacter(slotId, charId); 
	}

	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_RespawnPlayer(int playerId, int spawnPointID)
	{
		playerId = GetCallerPlayerId(); // act on the sender, never a client-supplied ID

		// Telemetry: int + int
		int bytes = COA_BandwidthTelemetryManager.EstimateSize_Int();
		bytes += COA_BandwidthTelemetryManager.EstimateSize_Int();
		LogTelemetry("RpcAsk_RespawnPlayer", bytes);
		
		m_RespawnManager.RespawnPlayer(playerId, spawnPointID);
	}

	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_RequestToJoinChannel(int channel, int requestId)
	{
		requestId = GetCallerPlayerId(); // act on the sender, never a client-supplied ID

		// Telemetry: 2 ints
		LogTelemetry("RpcAsk_RequestToJoinChannel", COA_BandwidthTelemetryManager.EstimateSize_Int() * 2);
		
		Print(string.Format("[VON] Server processing join request: channel=%1, requestId=%2", channel, requestId), LogLevel.NORMAL);
		
		// Instead of using BroadcastManager, handle the request directly on the server
		int creatorId = GetChannelCreatorId(channel);
		if (creatorId <= 0)
			return;

		// Don't send a request if the requester is the channel creator
		if (creatorId == requestId)
		{
			Print(string.Format("[VON] Player %1 tried to join their own channel %2, ignoring", requestId, channel), LogLevel.NORMAL);
			return;
		}
		
		// Send notification to the channel creator
		if (creatorId > 0)
		{
			Print(string.Format("[VON] Server sending join request notification to creator %1 from requester %2 for channel %3", creatorId, requestId, channel), LogLevel.NORMAL);
			m_RplBroadcastManager.NotifyChannelJoinRequest(creatorId, requestId, channel);
		}
	}


	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_CheckVONRegister(int playerId)
	{
		playerId = GetCallerPlayerId(); // act on the sender, never a client-supplied ID

		// Telemetry: int
		LogTelemetry("RpcAsk_CheckVONRegister", COA_BandwidthTelemetryManager.EstimateSize_Int());
		
		int channelIndex;
		if (!m_MenuManager.IsPlayerInAnyChannel(playerId, channelIndex))
		{
			m_MenuManager.AddPlayerToChannel(playerId, 1, false);
		}
	}


	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_CreateChannel(int playerId)
	{
		playerId = GetCallerPlayerId(); // act on the sender, never a client-supplied ID

		// Telemetry: int
		LogTelemetry("RpcAsk_CreateChannel", COA_BandwidthTelemetryManager.EstimateSize_Int());
		
		string playerName = GetGame().GetPlayerManager().GetPlayerName(playerId);
		// Include player ID in channel name to ensure uniqueness when players have same username
		string uniqueChannelName = playerName + "'s Channel (" + playerId + ")";
		int channelIndex = m_MenuManager.CreateChannel(uniqueChannelName, playerId);
	}


	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_JoinChannel(int playerId, int channel)
	{
		// Telemetry: 2 ints
		LogTelemetry("RpcAsk_JoinChannel", COA_BandwidthTelemetryManager.EstimateSize_Int() * 2);

		// A player may join Deafen/Global, a channel with no creator (e.g. AAR group channels) or
		// their own channel directly. Player-created channels otherwise go through a join request,
		// which the channel's creator accepts by adding the requester (COA_MenuManager.Accept).
		int callerId = GetCallerPlayerId();
		int creatorId = GetChannelCreatorId(channel);
		bool selfJoinAllowed = playerId == callerId && (channel <= 1 || creatorId <= 0 || creatorId == callerId);
		bool creatorAccepting = creatorId > 0 && creatorId == callerId;
		if (!selfJoinAllowed && !creatorAccepting && !IsCallerStaff())
			return;

		// Side channels are for their own faction only (staff may listen in)
		FactionKey channelFaction = m_MenuManager.GetChannelFaction(channel);
		if (!channelFaction.IsEmpty() && !IsCallerStaff())
		{
			COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
			Faction playerFaction;
			if (slottingManager)
				playerFaction = slottingManager.GetPlayerSlotFaction(playerId, true);

			if (!playerFaction || playerFaction.GetFactionKey() != channelFaction)
				return;
		}

		m_MenuManager.AddPlayerToChannel(playerId, channel, false);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_SetSpectatorMuted(int targetId, bool muted)
	{
		if (!IsCallerStaff())
			return;

		// Telemetry: int + bool
		int bytes = COA_BandwidthTelemetryManager.EstimateSize_Int();
		bytes += COA_BandwidthTelemetryManager.EstimateSize_Bool();
		LogTelemetry("RpcAsk_SetSpectatorMuted", bytes);

		if (m_MenuManager)
			m_MenuManager.SetSpectatorMuted_S(GetCallerPlayerId(), targetId, muted);
	}


	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_SpawnOnGroup(int playerId, int playerIDToSpawnOn, int groupID, bool logAction)
	{
		if (!IsCallerStaff())
			return;

		// Telemetry: 3 ints + bool
		int bytes = COA_BandwidthTelemetryManager.EstimateSize_Int() * 3;
		bytes += COA_BandwidthTelemetryManager.EstimateSize_Bool();
		LogTelemetry("RpcAsk_SpawnOnGroup", bytes);
		
		RplId entityRplID;
		
		if (playerIDToSpawnOn != -1)
		{
			// Use the player selected in the group as the spawn point
			COA_PlayerCharacter spawnEntity = COA_SlottingManager.GetInstance().GetPlayerSlotCharacter(playerIDToSpawnOn);
			if (!spawnEntity)
				return;
			
			entityRplID = spawnEntity.GetRplComponent().Id();
		}		
		else if (groupID != -1)
		{
			// Use the group leader as the spawn point
			SCR_AIGroup group = SCR_GroupsManagerComponent.GetInstance().FindGroup(groupID);
			if (!group)
				return;
			
			IEntity leaderEntity = group.GetLeaderEntity();
			if (!leaderEntity)
				return;
			
			RplComponent rplComp = RplComponent.Cast(leaderEntity.FindComponent(RplComponent));
			if (!rplComp)
				return;
			
			entityRplID = rplComp.Id();
		}
		else
			entityRplID = RplId.Invalid();
		
		m_RespawnManager.RespawnPlayer(playerId, -1, entityRplID);
		
		if (logAction)
		{
			SCR_AIGroup group = m_GroupsManagerComponent.FindGroup(groupID);
			if (group)
			{
				string playerName = GetGame().GetPlayerManager().GetPlayerName(playerId);
				string logMessage = string.Format("%1 Was Respawned To %2", playerName, group.m_faction);
				m_RplBroadcastManager.LogAdminAction(logMessage, playerId, true, COA_EAdminLogLevel.Medium);
			}
		}
	}


	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_ResetGear(int playerId, ResourceName prefab, bool logAction)
	{
		if (!IsCallerSelfOrStaff(playerId))
			return;

		// Telemetry: int + ResourceName + bool
		int bytes = COA_BandwidthTelemetryManager.EstimateSize_Int();
		bytes += COA_BandwidthTelemetryManager.EstimateSize_ResourceName(prefab);
		bytes += COA_BandwidthTelemetryManager.EstimateSize_Bool();
		LogTelemetry("RpcAsk_ResetGear", bytes);
		
		// Prevent stuck on map
		m_RplBroadcastManager.Closemap(playerId);
		
		// Prevent invisible gun 
		m_RplBroadcastManager.HolsterGun(playerId);
		
		IEntity entity = GetGame().GetPlayerManager().GetPlayerControlledEntity(playerId);
		if (!entity)
			return;

		// Schedule gear setup with appropriate delay
		GetGame().GetCallqueue().Call(
			m_GearscriptManager.SetEntityGear, 
			entity, 
			prefab
		);
		
		COA_RolesConfig rolesConfig = COA_GearscriptManager.GetRolesConfig();
		COA_EGearRole role = COA_RoleHelper.ResourceToRole(prefab);
		
		int slotId = m_SlottingManager.GetPlayerSlotID(playerId);
		COA_SlotData slotData = m_SlottingManager.GetSlotData(slotId);
		
		// Use delta updates for individual field changes (90%+ bandwidth savings)
		slotData.SetSlotRole(role);
		m_RplBroadcastManager.UpdateSlotRoleDelta(slotId, role);
		
		// Note: Name, Type, and Icon don't have delta updates as they rarely change
		// If they change frequently in the future, add delta methods for them too
		
		if (logAction)
		{
			string prefabName = prefab.Substring(prefab.LastIndexOf("/") + 1, prefab.LastIndexOf(".") - prefab.LastIndexOf("/") - 1);
			string playerName = GetGame().GetPlayerManager().GetPlayerName(playerId);
			string logMessage = string.Format("%1's Gear Was Set To %2", playerName, prefabName);
			m_RplBroadcastManager.LogAdminAction(logMessage, playerId, true, COA_EAdminLogLevel.Medium);
		}
	}

	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_UpdateGearSet(string faction, ResourceName path)
	{
		if (!IsCallerStaff())
			return;

		// Telemetry: string + ResourceName
		int bytes = COA_BandwidthTelemetryManager.EstimateSize_String(faction);
		bytes += COA_BandwidthTelemetryManager.EstimateSize_ResourceName(path);
		LogTelemetry("RpcAsk_UpdateGearSet", bytes);
		
		// Update gearscript in the gamemode
		COA_Gamemode.GetInstance().UpdateGearscriptResource(faction, path);

		// Load the AI world
		SCR_AIWorld aiWorld = SCR_AIWorld.Cast(GetGame().GetAIWorld());
		if (!aiWorld)
		{
			Print("[COA_PlayerRplToAuthorityManager] AIworld not found, can't update gear sets", LogLevel.ERROR);
			return;
		}
		
		array<AIAgent> aiAgents = {};
		array<IEntity> entities = {};
		int delayTime;
		int delay;

		//Get entities in the faction and store them
		aiWorld.GetAIAgents(aiAgents);
		foreach (AIAgent agent : aiAgents)
		{
			IEntity entity = agent.GetControlledEntity();
			if (!entity)
				continue;

			SCR_ChimeraCharacter character = SCR_ChimeraCharacter.Cast(entity);
			if (character && character.GetFactionKey() == faction)
				entities.Insert(character);
		}

		// Also gather connected human players in the faction, so their gear updates immediately instead of only on reinitialize
		array<int> playerIds = {};
		GetGame().GetPlayerManager().GetPlayers(playerIds);
		foreach (int playerId : playerIds)
		{
			IEntity playerEntity = GetGame().GetPlayerManager().GetPlayerControlledEntity(playerId);
			if (!playerEntity)
				continue;

			SCR_ChimeraCharacter playerCharacter = SCR_ChimeraCharacter.Cast(playerEntity);
			if (playerCharacter && playerCharacter.GetFactionKey() == faction && !entities.Contains(playerCharacter))
				entities.Insert(playerCharacter);
		}

		// SET GEAR SCRIPTS
		foreach (IEntity entity : entities)
		{
			if (entity)
			{
				EntityPrefabData prefabData = entity.GetPrefabData();
				if (prefabData)
				{
					ResourceName prefab = prefabData.GetPrefabName();
					if (COA_RoleHelper.IsValidGearscriptResource(prefab))
					{
						delay++;
						delayTime = (delay * 65); // need a delay to prevent massive lag spikes on mission load (and to see what role actually casued the error lol)
						GetGame().GetCallqueue().CallLater(UpdateGearSetQueue, delayTime, false, entity, prefab);
					}	
				};
			};
		}
		
		string logMessage = string.Format("%1 Was Changed To %2", faction, path);
		m_RplBroadcastManager.LogAdminAction(logMessage, -1 , false, COA_EAdminLogLevel.High)
	}

	
	//------------------------------------------------------------------------------------------------
	protected void UpdateGearSetQueue(IEntity entity, ResourceName prefab)
	{
		if (!entity || !COA_RoleHelper.IsValidGearscriptResource(prefab))
			return;
		
		// Prevent Lockup and invisible weapon if player
		int playerId = GetGame().GetPlayerManager().GetPlayerIdFromControlledEntity(entity);
		if (playerId)
		{
			m_RplBroadcastManager.Closemap(playerId);
			//Causes issues when trying to holster a weapon we are deleting.
			//m_RplBroadcastManager.HolsterGun(playerId);
		}
		
		COA_GearscriptManager gearscriptManager = COA_GearscriptManager.GetInstance();
		if (gearscriptManager)
			gearscriptManager.SetEntityGear(entity, prefab);
	}

	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_MoveSpecCamToSlot(int slotID, int playerId)
	{
		playerId = GetCallerPlayerId(); // act on the sender, never a client-supplied ID

		// Get slot data from the slotting manager
		COA_SlotData slotData = COA_SlottingManager.GetInstance().GetSlotData(slotID);
		if (!slotData)
			return;
		
		// Find the entity associated with the slot and set it as the spectator target
		RplComponent rplComponent = RplComponent.Cast(Replication.FindItem(slotData.GetSlotCurrentCharacter()));
		if (!rplComponent)
			return;
		
		// Get slot origin
		IEntity slotEntity = rplComponent.GetEntity();
		if (!slotEntity)
			return;

		vector slotPos = slotEntity.GetOrigin();
				
		m_RplBroadcastManager.MoveSpecCamToSlot(slotPos, playerId);
	}
	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_SendAdminMessage(string data, int playerID)
	{
		// Telemetry: string + int
		int bytes = COA_BandwidthTelemetryManager.EstimateSize_String(data);
		bytes += COA_BandwidthTelemetryManager.EstimateSize_Int();
		LogTelemetry("RpcAsk_SendAdminMessage", bytes);

		// A ticket is always from the player who sent it - never trust the client-supplied ID,
		// or a modified client could open tickets in someone else's name.
		playerID = GetCallerPlayerId();
		if (playerID <= 0)
			return;

		if (!m_AdminMenuManager || !m_RplBroadcastManager)
			return;

		// Send the new ticket/message to admins
		bool ticketExists = m_AdminMenuManager.TicketExists(playerID);
		m_RplBroadcastManager.SendAdminMessage(data, playerID, ticketExists);
		
		// Create a new ticket or/and add reply to existing ticket if not a admin/mod
		if (!SCR_Global.IsAdmin(playerID) && !m_PermissionManager.IsModerator(playerID))
		{
			m_AdminMenuManager.NewTicketMessage(playerID, playerID, data);
			if (!ticketExists)
				COA_SessionLog.Ticket("open", GetGame().GetPlayerManager().GetPlayerName(playerID), string.Empty);
		}
	}
	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_ReplyAdminMessage(string data, int playerId, int adminID, bool logAction)
	{
		// Telemetry: string + 2 ints + bool
		int bytes = COA_BandwidthTelemetryManager.EstimateSize_String(data);
		bytes += COA_BandwidthTelemetryManager.EstimateSize_Int() * 2;
		bytes += COA_BandwidthTelemetryManager.EstimateSize_Bool();
		LogTelemetry("RpcAsk_ReplyAdminMessage", bytes);

		if (!IsCallerStaff())
			return;
		adminID = GetCallerPlayerId();

		// A ticket ID is a player ID. Anything else (a stale menu selection sends -1) would open a
		// phantom ticket nobody can be found for.
		if (playerId <= 0 || !m_AdminMenuManager || !m_RplBroadcastManager)
			return;

		// Create a new ticket or/and add reply to existing ticket
		m_AdminMenuManager.NewTicketMessage(playerId, adminID, data);
		
		// Broadcast to the reply to the player
		m_RplBroadcastManager.ReplyAdminMessage(data, playerId, adminID, logAction);
	}

	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_CloseAdminTicket(int ticketID, int adminID, bool logAction)
	{
		// Telemetry: 2 ints + bool
		int bytes = COA_BandwidthTelemetryManager.EstimateSize_Int() * 2;
		bytes += COA_BandwidthTelemetryManager.EstimateSize_Bool();
		LogTelemetry("RpcAsk_CloseAdminTicket", bytes);

		if (!IsCallerStaff())
			return;
		adminID = GetCallerPlayerId();

		if (!m_AdminMenuManager || !m_RplBroadcastManager)
			return;

		// Already closed (two admins closing the same ticket, a double click, a stale menu): nothing
		// to do, and no second "closed" announcement or refresh round for every staff client
		if (!m_AdminMenuManager.TicketExists(ticketID))
			return;

		// The ticket ID is the requesting player's ID. They may have left: the name is then empty.
		PlayerManager playerManager = GetGame().GetPlayerManager();
		COA_SessionLog.Ticket("closed", playerManager.GetPlayerName(ticketID), playerManager.GetPlayerName(adminID));

		m_AdminMenuManager.CloseTicket(ticketID);

		// Broadcast to admins that ticket was clsoed
		m_RplBroadcastManager.CloseAdminTicket(ticketID, adminID, true);
	}

	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_AssignAdminTicket(int ticketID, int adminID, bool logAction)
	{
		// Telemetry: 2 ints + bool
		int bytes = COA_BandwidthTelemetryManager.EstimateSize_Int() * 2;
		bytes += COA_BandwidthTelemetryManager.EstimateSize_Bool();
		LogTelemetry("RpcAsk_AssignAdminTicket", bytes);

		if (!IsCallerStaff())
			return;
		adminID = GetCallerPlayerId();

		if (!m_AdminMenuManager)
			return;

		if (m_AdminMenuManager.TicketExists(ticketID))
		{
			PlayerManager playerManager = GetGame().GetPlayerManager();
			COA_SessionLog.Ticket("assigned", playerManager.GetPlayerName(ticketID), playerManager.GetPlayerName(adminID));
		}

		m_AdminMenuManager.AssignAdminTicket(ticketID, adminID);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_MarkIncident(string note)
	{
		LogTelemetry("RpcAsk_MarkIncident", COA_BandwidthTelemetryManager.EstimateSize_String(note));

		if (!IsCallerStaff())
			return;

		note = note.Trim();
		if (note.IsEmpty())
			return;

		// Keep log lines (and the website card) a sensible size
		if (note.Length() > 300)
			note = note.Substring(0, 300);

		string adminName = GetGame().GetPlayerManager().GetPlayerName(GetCallerPlayerId());
		COA_SessionLog.Incident(adminName, note);

		// Other staff see it in the admin log; nobody else is told
		m_RplBroadcastManager.LogAdminAction(string.Format("%1 marked an incident: %2", adminName, note), GetCallerPlayerId(), false, COA_EAdminLogLevel.Medium);
	}

	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_GetOpenTickets(int playerID)
	{
		if (!IsCallerStaff() || !m_RplBroadcastManager)
			return;

		m_RplBroadcastManager.GetOpenTickets(GetCallerPlayerId());
	}

	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_GetTicketMessages(int playerID, int ticketID)
	{
		if (!IsCallerStaff() || !m_RplBroadcastManager)
			return;

		m_RplBroadcastManager.GetTicketMessages(GetCallerPlayerId(), ticketID);
	}

	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_RespawnFaction(FactionKey faction, bool logAction)
	{
		if (!IsCallerStaff())
			return;

		// Telemetry: string (FactionKey) + bool
		int bytes = COA_BandwidthTelemetryManager.EstimateSize_String(faction);
		bytes += COA_BandwidthTelemetryManager.EstimateSize_Bool();
		LogTelemetry("RpcAsk_RespawnFaction", bytes);
		
		m_RespawnManager.RespawnSide(faction);
		
		if (logAction)
		{
			string logMessage = string.Format("%1 Was Respawned", faction);
			m_RplBroadcastManager.LogAdminAction(logMessage, -1, false, COA_EAdminLogLevel.High);
		}
	}

	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_AddItem(int playerId, string prefab, bool logAction)
	{
		if (!IsCallerStaff())
			return;

		// Telemetry: int + string + bool
		int bytes = COA_BandwidthTelemetryManager.EstimateSize_Int();
		bytes += COA_BandwidthTelemetryManager.EstimateSize_String(prefab);
		bytes += COA_BandwidthTelemetryManager.EstimateSize_Bool();
		LogTelemetry("RpcAsk_AddItem", bytes);
		
		if (playerId == 0 || prefab.IsEmpty())
			return;

		if (logAction)
		{
			string itemName = prefab.Substring(prefab.LastIndexOf("/") + 1, prefab.LastIndexOf(".") - prefab.LastIndexOf("/") - 1);
			string playerName = GetGame().GetPlayerManager().GetPlayerName(playerId);
			string logMessage = string.Format("%2 Was Added To %1's Inventory", playerName, itemName);
			m_RplBroadcastManager.LogAdminAction(logMessage, playerId, true, COA_EAdminLogLevel.Medium);
		}
		
		IEntity entity = GetGame().GetPlayerManager().GetPlayerControlledEntity(playerId);
		if (!entity)
			return;
			
		SCR_InventoryStorageManagerComponent entityInventoryManager = SCR_InventoryStorageManagerComponent.Cast(entity.FindComponent(SCR_InventoryStorageManagerComponent));
		if (!entityInventoryManager)
			return;
		
		EntitySpawnParams spawnParams = new EntitySpawnParams();
		spawnParams.TransformMode = ETransformMode.WORLD;
		spawnParams.Transform[3] = entity.GetOrigin();
		
		Resource resource = Resource.Load(prefab);
		IEntity resourceSpawned = GetGame().SpawnEntityPrefab(resource, GetGame().GetWorld(), spawnParams);
		if (!resourceSpawned)
			return;

		if (!entityInventoryManager.TryInsertItem(resourceSpawned))
		{
			SCR_EntityHelper.DeleteEntityAndChildren(resourceSpawned);
			return;
		}
		
		if (resourceSpawned)
			if (resourceSpawned.FindComponent(CVON_RadioComponent))
				GetGame().GetCallqueue().CallLater(InitializePlayerRadiosDelayed, 500, false, playerId);
	}

	//------------------------------------------------------------------------------------------------
	//! Same order as COA_GearscriptManager.InitializeCharacterRadios: rebuild the server's radio list
	//! first (tuning only touches radios in it, so the new one was skipped and kept its default
	//! frequency), then tune to the group's frequencies, then have the client rebuild its list.
	static void InitializePlayerRadiosDelayed(int playerId)
	{
		IEntity player = GetGame().GetPlayerManager().GetPlayerControlledEntity(playerId);
		if (!player)
			return;

		COA_PlayerController playerController = COA_PlayerController.Cast(GetGame().GetPlayerManager().GetPlayerController(playerId));
		if (playerController)
			playerController.InitializeRadios(player);

		SCR_GroupsManagerComponent groupsManager = SCR_GroupsManagerComponent.GetInstance();
		if (groupsManager)
			groupsManager.TuneFreqDelayWithPresets(playerId, player);

		COA_PlayerRplToOwnerManager ownerManager = COA_PlayerRplToOwnerManager.GetForPlayer(playerId);
		if (ownerManager && playerController)
			ownerManager.InitializeRadioFromServer();
	}
	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_TeleportPlayers(int playerId1, int playerId2, bool logAction)
	{
		if (!IsCallerStaff())
			return;

		// Telemetry: 2 ints + bool
		int bytes = COA_BandwidthTelemetryManager.EstimateSize_Int() * 2;
		bytes += COA_BandwidthTelemetryManager.EstimateSize_Bool();
		LogTelemetry("RpcAsk_TeleportPlayers", bytes);
		
		m_RplBroadcastManager.TeleportPlayers(playerId1, playerId2, logAction);
	}


	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_SendHint(string data, int playerId, string factionKey)
	{
		if (!IsCallerStaff())
			return;

		// Telemetry: 2 strings + int
		int bytes = COA_BandwidthTelemetryManager.EstimateSize_String(data);
		bytes += COA_BandwidthTelemetryManager.EstimateSize_String(factionKey);
		bytes += COA_BandwidthTelemetryManager.EstimateSize_Int();
		LogTelemetry("RpcAsk_SendHint", bytes);
		
		m_RplBroadcastManager.SendHint(data, playerId, factionKey);
	}


	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_Heal(int playerId, bool logAction, bool isVehicle)
	{
		if (!IsCallerStaff())
			return;

		// Telemetry: int + 2 bools
		int bytes = COA_BandwidthTelemetryManager.EstimateSize_Int();
		bytes += COA_BandwidthTelemetryManager.EstimateSize_Bool() * 2;
		LogTelemetry("RpcAsk_Heal", bytes);
		
		IEntity entityToFix = GetGame().GetPlayerManager().GetPlayerControlledEntity(playerId);
		if (!entityToFix)
			return;
		
		if (isVehicle)
		{
			entityToFix = SCR_CompartmentAccessComponent.GetVehicleIn(entityToFix);
			if (!entityToFix)
				return;
		}

		SCR_DamageManagerComponent damageComponent = SCR_DamageManagerComponent.Cast(entityToFix.FindComponent(SCR_DamageManagerComponent));
		if (!damageComponent)
			return;

		damageComponent.FullHeal();
		damageComponent.SetHealthScaled(1);

		if (logAction)
		{
			string playerName = GetGame().GetPlayerManager().GetPlayerName(playerId);
			string logMessage = string.Format("%1 Was Healed/Vehicle Repaired", playerName);
			m_RplBroadcastManager.LogAdminAction(logMessage, playerId, true, COA_EAdminLogLevel.Medium);
		}
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_AdminRearmVehicle(int playerId)
	{
		if (!IsCallerStaff())
			return;

		// Telemetry: int
		LogTelemetry("RpcAsk_AdminRearmVehicle", COA_BandwidthTelemetryManager.EstimateSize_Int());

		int callerId = GetCallerPlayerId();
		string playerName = GetGame().GetPlayerManager().GetPlayerName(playerId);

		IEntity vehicle = COA_VehicleRearmHelper.FindPlayerVehicle(playerId);
		if (!vehicle)
		{
			m_RplBroadcastManager.SendHint(string.Format("%1 is not in or near a vehicle.", playerName), callerId);
			return;
		}

		string summary;
		if (!COA_VehicleRearmHelper.Rearm(vehicle, summary))
		{
			m_RplBroadcastManager.SendHint(string.Format("The vehicle near %1 has no weapons to rearm.", playerName), callerId);
			return;
		}

		string logMessage = string.Format("%1's Vehicle Rearmed (%2)", playerName, summary);
		m_RplBroadcastManager.LogAdminAction(logMessage, playerId, true, COA_EAdminLogLevel.Medium);
	}
	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_LogAdminAction(string data, int playerId, bool sendToPlayer, COA_EAdminLogLevel level)
	{
		// Telemetry: string + int + bool
		int bytes = COA_BandwidthTelemetryManager.EstimateSize_String(data);
		bytes += COA_BandwidthTelemetryManager.EstimateSize_Int();
		bytes += COA_BandwidthTelemetryManager.EstimateSize_Bool();
		LogTelemetry("RpcAsk_LogAdminAction", bytes);
		
		// Regular players do log actions (e.g. taking arsenal items in CRF_SCR_InventoryMenuUI), but
		// only staff may push a log line into another player's chat.
		if (!IsCallerStaff())
			sendToPlayer = false;

		m_RplBroadcastManager.LogAdminAction(data, playerId, sendToPlayer, level);
	}
	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_UpdateTimer(int delta)
	{
		if (!IsCallerStaff())
			return;

		// Telemetry: int
		LogTelemetry("RpcAsk_UpdateTimer", COA_BandwidthTelemetryManager.EstimateSize_Int());
		
		// The mission timer starts when safestart ends: until then it is safestart's countdown that moves
		if (m_SafestartManager.GetSafestartStatus())
		{
			string error;
			if (m_SafestartManager.AddCountdownTime(delta / 1000, error))
				m_RplBroadcastManager.LogAdminAction(string.Format("Safestart Timer Adjusted By %1 Mins", delta / 60000), -1, false, COA_EAdminLogLevel.High);
			else
				m_RplBroadcastManager.SendHint(error, GetCallerPlayerId());

			return;
		}

		// Get current end time
		int currentEndTime = COA_GameTimerManager.GetInstance().m_iTimeMissionEnds;
		if ((currentEndTime + delta) < 0)
			return;

		// Set the new time, broadcast is handled by rplprop
		COA_GameTimerManager.GetInstance().m_iTimeMissionEnds = currentEndTime + delta;
		
		string logMessage = string.Format("Game Timer Adjusted By %1 Mins", delta/60000);
		m_RplBroadcastManager.LogAdminAction(logMessage, -1, false, COA_EAdminLogLevel.High);
	}

	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_UpdateTicket(string action, FactionKey faction, int delta)
	{
		if (!IsCallerStaff())
			return;

		// Telemetry: 2 strings + int
		int bytes = COA_BandwidthTelemetryManager.EstimateSize_String(action);
		bytes += COA_BandwidthTelemetryManager.EstimateSize_String(faction);
		bytes += COA_BandwidthTelemetryManager.EstimateSize_Int();
		LogTelemetry("RpcAsk_UpdateTicket", bytes);
		
		if (action == "Add")
			m_RespawnManager.AddTicket(faction, delta, true);
		else if (action == "Subtract")
			m_RespawnManager.SubtractTicket(faction, delta, true);
		
		string logMessage = string.Format("%1 Tickets Was %3ed For %2", delta, faction, action);
		m_RplBroadcastManager.LogAdminAction(logMessage, -1, false, COA_EAdminLogLevel.High);
	}
	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_ToggleWaveRespawn()
	{
		if (!IsCallerStaff())
			return;

		// Telemetry: no parameters
		LogTelemetry("RpcAsk_ToggleWaveRespawn", 0);
		
		COA_RespawnManager.GetInstance().ToggleRespawnWave();
	}

	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_ToggleRespawn()
	{
		if (!IsCallerStaff())
			return;

		// Telemetry: no parameters
		LogTelemetry("RpcAsk_ToggleRespawn", 0);
		
		COA_RespawnManager.GetInstance().ToggleRespawn();
	}
	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_SetRespawnTime(int seconds)
	{
		if (!IsCallerStaff())
			return;

		// Telemetry: int
		LogTelemetry("RpcAsk_SetRespawnTime", COA_BandwidthTelemetryManager.EstimateSize_Int());
		
		COA_RespawnManager.GetInstance().SetRespawnTime(seconds);
	}

	//------------------------------------------------------------------------------------------------
	//! End the running mission with a winner or a draw (admin menu > Game Mode > End with result).
	//! Same route as /aar <faction>: the result is recorded first (CRF: CRF_LoggingManager, which the
	//! AAR transition's stats flush and outro read), then the gamemode advances to the AAR.
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_RequestEndMission(string outcome, string resultNote)
	{
		if (!IsCallerAdmin())
			return;

		// Telemetry: 2 strings
		int bytes = COA_BandwidthTelemetryManager.EstimateSize_String(outcome);
		bytes += COA_BandwidthTelemetryManager.EstimateSize_String(resultNote);
		LogTelemetry("RpcAsk_RequestEndMission", bytes);

		// Only a running mission - from slotting, AdvanceGamemodeState would start it instead
		if (!m_Gamemode || m_Gamemode.m_GamemodeState != COA_EGamemodeState.GAME)
			return;

		outcome.ToUpper();
		if (!COA_MissionResultHelper.IsValidOutcome(outcome))
			return;

		resultNote = COA_MissionResultHelper.SanitizeNote(resultNote);
		string resultLine = COA_MissionResultHelper.GetResultLine(outcome, resultNote);

		RecordMissionResult(outcome, resultNote);

		// A HUD countdown has nothing left to count down to
		if (m_AdminMenuManager)
			m_AdminMenuManager.CancelCountdown();

		if (m_RplBroadcastManager)
		{
			m_RplBroadcastManager.SetPendingOutroResult(outcome, resultNote);
			m_RplBroadcastManager.SendHint("[Mission Over] " + resultLine);

			string adminName = GetGame().GetPlayerManager().GetPlayerName(GetCallerPlayerId());
			m_RplBroadcastManager.LogAdminAction(string.Format("%1 Ended The Mission: %2", adminName, resultLine), -1, false, COA_EAdminLogLevel.High);
		}

		m_Gamemode.AdvanceGamemodeState(true);
	}

	//------------------------------------------------------------------------------------------------
	//! Server: store an admin-chosen mission result before the AAR starts. Nothing to store in the
	//! Lobby on its own; CRF overrides this to log the winner/draw for the website and the stats.
	//! \param[in] outcome Faction key or COA_MissionResultHelper.DRAW (validated)
	//! \param[in] resultNote Sanitized result line, may be empty
	protected void RecordMissionResult(string outcome, string resultNote)
	{
	}

	//------------------------------------------------------------------------------------------------
	//! \return the world's time and weather manager, or null
	protected TimeAndWeatherManagerEntity FindTimeAndWeatherManager()
	{
		ChimeraWorld world = ChimeraWorld.CastFrom(GetGame().GetWorld());
		if (!world)
			return null;

		return world.GetTimeAndWeatherManager();
	}

	//------------------------------------------------------------------------------------------------
	//! Force a weather state. Only names the world's own state machine has are accepted (on the
	//! server that's the Atmospheric Weather Mod's WeatherStates.conf override, not vanilla's 4).
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_RequestSetWeather(string stateName, float transitionHours)
	{
		if (!IsCallerStaff())
			return;

		// Telemetry: string + float
		int bytes = COA_BandwidthTelemetryManager.EstimateSize_String(stateName);
		bytes += COA_BandwidthTelemetryManager.EstimateSize_Float();
		LogTelemetry("RpcAsk_RequestSetWeather", bytes);

		TimeAndWeatherManagerEntity weatherManager = FindTimeAndWeatherManager();
		if (!weatherManager)
			return;

		array<ref WeatherState> weatherStates = {};
		weatherManager.GetWeatherStatesList(weatherStates);

		bool stateExists;
		foreach (WeatherState weatherState : weatherStates)
		{
			if (weatherState != null && weatherState.GetStateName() == stateName)
			{
				stateExists = true;
				break;
			}
		}

		if (!stateExists)
			return;

		transitionHours = Math.Clamp(transitionHours, 0, 2);

		// Looping: the new state holds instead of the state machine moving straight on from it (as Game
		// Master's weather attribute does). Player ID 0: no Game Master notification.
		weatherManager.ForceWeatherTo(true, stateName, transitionHours);

		string how = "instantly";
		if (transitionHours > 0)
		{
			int transitionMinutes = Math.Round(transitionHours * 60);
			how = string.Format("over %1 in-game min", transitionMinutes);
		}

		string adminName = GetGame().GetPlayerManager().GetPlayerName(GetCallerPlayerId());
		m_RplBroadcastManager.LogAdminAction(string.Format("%1 Set The Weather To %2 (%3)", adminName, stateName, how), -1, false, COA_EAdminLogLevel.Medium);
	}

	//------------------------------------------------------------------------------------------------
	//! Set the in-game time of day - the time and weather manager replicates it to everyone
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_RequestSetTimeOfDay(int hours, int minutes)
	{
		if (!IsCallerStaff())
			return;

		// Telemetry: 2 ints
		LogTelemetry("RpcAsk_RequestSetTimeOfDay", COA_BandwidthTelemetryManager.EstimateSize_Int() * 2);

		if (hours < 0 || hours > 23 || minutes < 0 || minutes > 59)
			return;

		TimeAndWeatherManagerEntity weatherManager = FindTimeAndWeatherManager();
		if (!weatherManager)
			return;

		if (!weatherManager.SetHoursMinutesSeconds(hours, minutes, 0))
			return;

		string adminName = GetGame().GetPlayerManager().GetPlayerName(GetCallerPlayerId());
		m_RplBroadcastManager.LogAdminAction(string.Format("%1 Set The Time Of Day To %2:%3", adminName, hours.ToString(2), minutes.ToString(2)), -1, false, COA_EAdminLogLevel.Medium);
	}

	//------------------------------------------------------------------------------------------------
	//! Start (or replace) the HUD countdown. Replicated once through COA_AdminMenuManager's RplProps.
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_StartAdminCountdown(string label, int seconds, string factionKey)
	{
		if (!IsCallerStaff())
			return;

		// Telemetry: 2 strings + int
		int bytes = COA_BandwidthTelemetryManager.EstimateSize_String(label);
		bytes += COA_BandwidthTelemetryManager.EstimateSize_String(factionKey);
		bytes += COA_BandwidthTelemetryManager.EstimateSize_Int();
		LogTelemetry("RpcAsk_StartAdminCountdown", bytes);

		if (!m_AdminMenuManager || seconds <= 0)
			return;

		string target = "Everyone";
		if (!factionKey.IsEmpty())
		{
			FactionManager factionManager = GetGame().GetFactionManager();
			if (!factionManager || !factionManager.GetFactionByKey(factionKey))
				return;

			target = factionKey;
		}

		seconds = Math.ClampInt(seconds, 1, COA_AdminMenuManager.COUNTDOWN_MAX_SECONDS);
		label = COA_AdminMenuManager.SanitizeCountdownLabel(label);
		m_AdminMenuManager.StartCountdown(label, seconds, factionKey);

		string adminName = GetGame().GetPlayerManager().GetPlayerName(GetCallerPlayerId());
		string logMessage = string.Format("%1 Started A Countdown: %2 (%3, %4)", adminName, label, COA_AdminCountdownDisplay.FormatRemaining(seconds * 1000), target);
		m_RplBroadcastManager.LogAdminAction(logMessage, -1, false, COA_EAdminLogLevel.Medium);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_CancelAdminCountdown()
	{
		if (!IsCallerStaff())
			return;

		// Telemetry: no parameters
		LogTelemetry("RpcAsk_CancelAdminCountdown", 0);

		if (!m_AdminMenuManager || !m_AdminMenuManager.CancelCountdown())
			return;

		string adminName = GetGame().GetPlayerManager().GetPlayerName(GetCallerPlayerId());
		m_RplBroadcastManager.LogAdminAction(string.Format("%1 Cancelled The Countdown", adminName), -1, false, COA_EAdminLogLevel.Medium);
	}

	
	//------------------------------------------------------------------------------------------------
	//! Staff only, resolved from this controller's owner rather than anything the client sends
	protected COA_GearFixManager GetGearFixManagerForCaller()
	{
		if (!IsCallerStaff())
			return null;

		return COA_GearFixManager.GetInstance();
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_RequestGearFixData()
	{
		COA_GearFixManager manager = GetGearFixManagerForCaller();
		if (manager)
			manager.HandleDataRequest(GetCallerPlayerId());
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_RequestGearCheckRun()
	{
		COA_GearFixManager manager = GetGearFixManagerForCaller();
		if (manager)
			manager.HandleRunCheck(GetCallerPlayerId());
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_RequestGearOverride(string faction, array<int> values, ResourceName primary, ResourceName secondary, bool regear, array<string> attachments, ResourceName launcherAmmo)
	{
		if (!values || values.Count() < 6)
			return;

		COA_GearFixManager manager = GetGearFixManagerForCaller();
		if (manager)
			manager.HandleApply(GetCallerPlayerId(), faction, values[0], values[1], values[2], primary, secondary, values[3], values[4], regear, attachments, launcherAmmo, values[5]);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_RequestGearOverrideRevert(int overrideId, bool regear)
	{
		COA_GearFixManager manager = GetGearFixManagerForCaller();
		if (manager)
			manager.HandleRevert(GetCallerPlayerId(), overrideId, regear);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_CleanUpBodies()
	{
		if (!IsCallerStaff() && !GetGame().GetPlayerManager().HasPlayerRole(GetCallerPlayerId(), EPlayerRole.GAME_MASTER))
			return;

		// Telemetry: no parameters
		LogTelemetry("RpcAsk_CleanUpBodies", 0);
		
		COA_GarbageManager.GetInstance().CleanUpBodies();
	}
	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_TogglePlayerLisntening(int playerId, bool input)
	{
		playerId = GetCallerPlayerId(); // act on the sender, never a client-supplied ID

		// Telemetry: int + bool
		int bytes = COA_BandwidthTelemetryManager.EstimateSize_Int();
		bytes += COA_BandwidthTelemetryManager.EstimateSize_Bool();
		LogTelemetry("RpcAsk_TogglePlayerLisntening", bytes);
		
		CVON_VONGameModeComponent cvon = CVON_VONGameModeComponent.GetInstance();
		if (cvon)
			cvon.TogglePlayerListening(playerId, input);
	}
	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_BorderKill(int playerId)
	{
		playerId = GetCallerPlayerId(); // act on the sender, never a client-supplied ID

		// Telemetry: int + 2 bools
		int bytes = COA_BandwidthTelemetryManager.EstimateSize_Int();
		LogTelemetry("RpcAsk_BorderKill", bytes);
		
		IEntity playerEntity = GetGame().GetPlayerManager().GetPlayerControlledEntity(playerId);
		if (!playerEntity)
			return;

		// Never kill a spectator: borders don't apply to them, and the spectator character has its
		// physics switched off (COA_SpectatorCharacter.DisablePhysicsAndDamage) - its death crashed the
		// 1.9 server in the next physics step. A late request from a client whose countdown outlived
		// the player's death lands here, so the client-side check isn't enough on its own.
		if (COA_EntityHelper.IsSpectator(playerEntity))
			return;

		SCR_DamageManagerComponent damageManager = SCR_DamageManagerComponent.Cast(playerEntity.FindComponent(SCR_DamageManagerComponent));
		if (!damageManager || damageManager.GetState() == EDamageState.DESTROYED)
			return;
		damageManager.SetHealthScaled(0);

		string playerName = GetGame().GetPlayerManager().GetPlayerName(playerId);
		string logMessage = string.Format("%1 Was Killed By A Game Border", playerName);
		m_RplBroadcastManager.LogAdminAction(logMessage, playerId, true, COA_EAdminLogLevel.High);
	}
	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_RequestForwardDeploy(vector cursorWorldPos, string factionKey, int playerId)
	{
		playerId = GetCallerPlayerId(); // act on the sender, never a client-supplied ID

		LogTelemetry("RpcAsk_RequestForwardDeploy", COA_BandwidthTelemetryManager.EstimateSize_Vector() + COA_BandwidthTelemetryManager.EstimateSize_String(factionKey) + COA_BandwidthTelemetryManager.EstimateSize_Int());
		IEntity GameBorder;
		cursorWorldPos[1] = SCR_TerrainHelper.GetTerrainY(cursorWorldPos);
		foreach (IEntity zone: COA_ForwardDeployManager.GetInstance().GetForwardDeployZones())
		{
			COA_GameBorder border = COA_GameBorder.Cast(zone);
			
			if (!border || !border.IsInsidePolygon(Vector(cursorWorldPos[0], 0, cursorWorldPos[2])) || !border.m_aVisibleForFactions.Contains(factionKey))
				continue;
			
			GameBorder = border;
			break;
		}
		
		if (!GameBorder)
		{
			RejectForwardDeploy();
			return;
		}
		
		array<IEntity> entities = {};

		SCR_GroupsManagerComponent groupMan = SCR_GroupsManagerComponent.GetInstance();
		SCR_AIGroup playerGroup = groupMan.GetPlayerGroup(playerId);
		if (!playerGroup)
		{
		    RejectForwardDeploy();
		    return;
		}

		//Only the group's leader (see CanLeadForwardDeploy) may forward deploy, and only while SafeStart
		//is active - re-validated here since the client-side menu option is just a UI convenience.
		if (!COA_ForwardDeployManager.CanLeadForwardDeploy(playerId, playerGroup) || !m_SafestartManager || !m_SafestartManager.GetSafestartStatus())
		{
		    RejectForwardDeploy();
		    return;
		}

		//SCR_AIGroup.GetAgents() only yields AI-controlled members, human players have to be found via the player manager.
		array<int> groupPlayerIds = {};
		GetGame().GetPlayerManager().GetPlayers(groupPlayerIds);
		foreach (int groupMemberId : groupPlayerIds)
		{
			if (groupMan.GetPlayerGroup(groupMemberId) != playerGroup)
				continue;

			IEntity entity = GetGame().GetPlayerManager().GetPlayerControlledEntity(groupMemberId);
			if (!entity)
				continue;

			if (!SCR_ChimeraCharacter.Cast(entity))
				continue;

			entities.Insert(entity);
		}

		array<AIAgent> aiAgents = {};
		playerGroup.GetAgents(aiAgents);
		foreach (AIAgent agent : aiAgents)
		{
			IEntity entity = agent.GetControlledEntity();
			if (!entity)
				continue;

			SCR_ChimeraCharacter character = SCR_ChimeraCharacter.Cast(entity);
			if (!character)
				continue;

			entities.Insert(entity);
		}
		foreach (IEntity entity: entities)
		{
			int currentPlayerId = GetGame().GetPlayerManager().GetPlayerIdFromControlledEntity(entity);
			if (currentPlayerId <= 0)
				continue;
			SCR_CompartmentAccessComponent compartmentAccess = SCR_CompartmentAccessComponent.Cast(entity.FindComponent(SCR_CompartmentAccessComponent));
			if (compartmentAccess)
			{
				IEntity vehicle = compartmentAccess.GetVehicle();

				if (vehicle)
				{
					SCR_BaseCompartmentManagerComponent compartmentMan = SCR_BaseCompartmentManagerComponent.Cast(vehicle.FindComponent(SCR_BaseCompartmentManagerComponent));
					array<BaseCompartmentSlot> slots = {};
					compartmentMan.GetCompartments(slots);
					//Check if majority of the vic is the same group, if not don't teleport.
					int amountInGroup = 0;
					int amountNotInGroup = 0;
					foreach (BaseCompartmentSlot slot: slots)
					{
						if (!slot.IsOccupied())
							continue;

						if (!slot.GetOccupant().FindComponent(FactionAffiliationComponent))
							continue;

						if (entities.Contains(slot.GetOccupant()))
							amountInGroup++;
						else
							amountNotInGroup++;
					}
					if (amountInGroup < amountNotInGroup)
						continue;
					COA_ForwardDeployManager.GetInstance().CreateForwardDeployRequest(currentPlayerId, cursorWorldPos);
					continue;
				}
			}
			COA_ForwardDeployManager.GetInstance().CreateForwardDeployRequest(currentPlayerId, cursorWorldPos);
		}
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_PlaceRallypoint(int playerId)
	{
		playerId = GetCallerPlayerId(); // act on the sender, never a client-supplied ID

		ResourceName rallyPrefabName;

		IEntity character = GetGame().GetPlayerManager().GetPlayerControlledEntity(playerId);
		if (!character)
			return;

		if (!COA_RoleHelper.IsSquadLeaderRole(character))
			return;

		Faction faction = COA_SlottingManager.GetInstance().GetPlayerSlotFaction(playerId);
		if (!faction)
			return;

		switch(faction.GetFactionKey())
		{
			case SCR_Enum.GetEnumName(COA_EFactions, 0): rallyPrefabName = m_Gamemode.m_rBLUFORRallyPrefab; break;
			case SCR_Enum.GetEnumName(COA_EFactions, 1): rallyPrefabName = m_Gamemode.m_rOPFORRallyPrefab; break;
			case SCR_Enum.GetEnumName(COA_EFactions, 2): rallyPrefabName = m_Gamemode.m_rINDFORRallyPrefab; break;
			case SCR_Enum.GetEnumName(COA_EFactions, 3): rallyPrefabName = m_Gamemode.m_rCIVILIANRallyPrefab; break;
		}

		Resource rallyPrefab = Resource.Load(rallyPrefabName);
		if (!rallyPrefab)
			return;

		EntitySpawnParams spawnParams = new EntitySpawnParams();
		spawnParams.TransformMode = ETransformMode.WORLD;

		COA_EntityHelper.GetSafeSpawnTransform(character, 2, true, true, spawnParams.Transform);

		IEntity rallyEntity = GetGame().SpawnEntityPrefab(rallyPrefab, GetGame().GetWorld(), spawnParams);
		if (!rallyEntity)
			return;
		
		COA_RallyPoint rallyPoint = COA_RallyPoint.Cast(rallyEntity);
		if (!rallyPoint)
			return;

		rallyPoint.SetupRallyPoint(playerId);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_DestroyRallypoint(RplId rallyPointId)
	{
		IEntity rallyPoint = COA_EntityHelper.GetEntityFromRplId(rallyPointId);
		if (!rallyPoint)
			return;

		// Anyone may destroy a rally point (COA_DestroyRallypointAction), but only by interacting
		// with it - so the sender must actually be standing near it.
		if (!IsCallerStaff())
		{
			IEntity callerEntity = GetGame().GetPlayerManager().GetPlayerControlledEntity(GetCallerPlayerId());
			if (!callerEntity || vector.DistanceSq(callerEntity.GetOrigin(), rallyPoint.GetOrigin()) > RALLYPOINT_INTERACT_DISTANCE_SQ)
				return;
		}

		COA_RallyPoint rallyPointComponent = COA_RallyPoint.Cast(rallyPoint);
		if (!rallyPointComponent)
			return;

		rallyPointComponent.DestroyRallPoint();
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_RequestBodyRagdoll(RplId bodyId)
	{
		LogTelemetry("RpcAsk_RequestBodyRagdoll", COA_BandwidthTelemetryManager.EstimateSize_RplId());

		SCR_ChimeraCharacter body = COA_EntityHelper.GetCharacterFromRplId(bodyId);
		if (!body)
			return;

		SCR_CharacterControllerComponent controller = SCR_CharacterControllerComponent.Cast(body.GetCharacterController());
		if (controller)
			controller.COA_RestartBodyRagdoll(); // dead-only and rate limited per body
	}

	//------------------------------------------------------------------------------------------------
	//! Admin menu, Vehicles tab: spawn a vehicle next to a player
	//! \param[in] targetPlayerId player to spawn it at, 0 for the caller's own position
	//! \param[in] ownPosition where the caller is looking from, used when they have no body in the world
	//! \param[in] radius horizontal size of the vehicle, measured on its preview
	void RequestAdminSpawnVehicle(ResourceName prefab, int targetPlayerId, vector ownPosition, float radius)
	{
		Rpc(RpcAsk_AdminSpawnVehicle, prefab, targetPlayerId, ownPosition, radius);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_AdminSpawnVehicle(ResourceName prefab, int targetPlayerId, vector ownPosition, float radius)
	{
		if (!IsCallerStaff())
			return;

		int bytes = COA_BandwidthTelemetryManager.EstimateSize_ResourceName(prefab);
		bytes += COA_BandwidthTelemetryManager.EstimateSize_Int();
		bytes += COA_BandwidthTelemetryManager.EstimateSize_Float();
		bytes += COA_BandwidthTelemetryManager.EstimateSize_Vector();
		LogTelemetry("RpcAsk_AdminSpawnVehicle", bytes);

		int callerId = GetCallerPlayerId();
		bool atCaller = targetPlayerId <= 0 || targetPlayerId == callerId;
		if (atCaller)
			targetPlayerId = callerId;

		vector position;
		float yaw;

		IEntity target = GetGame().GetPlayerManager().GetPlayerControlledEntity(targetPlayerId);
		if (target && !COA_EntityHelper.IsSpectator(target))
		{
			position = target.GetOrigin();
			yaw = target.GetYawPitchRoll()[0];
		}
		else if (atCaller)
		{
			position = ownPosition;
			position[1] = GetGame().GetWorld().GetSurfaceY(position[0], position[2]) + 0.5;
		}
		else
		{
			m_RplBroadcastManager.SendHint("That player isn't in the world right now. No vehicle was spawned.", callerId);
			return;
		}

		string error;
		if (!COA_AdminVehicleSpawner.Spawn(prefab, position, yaw, radius, error))
		{
			m_RplBroadcastManager.SendHint(error, callerId);
			return;
		}

		string vehicleName = FilePath.StripExtension(FilePath.StripPath(prefab.GetPath()));
		PlayerManager playerManager = GetGame().GetPlayerManager();
		string place = "their own position";
		if (!atCaller)
			place = playerManager.GetPlayerName(targetPlayerId);

		m_RplBroadcastManager.LogAdminAction(string.Format("%1 spawned %2 at %3", playerManager.GetPlayerName(callerId), vehicleName, place), targetPlayerId, false, COA_EAdminLogLevel.Medium);
		m_RplBroadcastManager.SendHint(string.Format("Spawned %1.", vehicleName), callerId);
	}

	//------------------------------------------------------------------------------------------------
	//! Admin menu, Mission Settings tab: change one setting for everyone
	//! \param[in] settingId COA_MissionSetting.m_sId
	void RequestChangeMissionSetting(string settingId, float value)
	{
		Rpc(RpcAsk_ChangeMissionSetting, settingId, value);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_ChangeMissionSetting(string settingId, float value)
	{
		if (!IsCallerStaff())
			return;

		int bytes = COA_BandwidthTelemetryManager.EstimateSize_String(settingId);
		bytes += COA_BandwidthTelemetryManager.EstimateSize_Float();
		LogTelemetry("RpcAsk_ChangeMissionSetting", bytes);

		COA_Gamemode gamemode = COA_Gamemode.GetInstance();
		if (!gamemode)
			return;

		int callerId = GetCallerPlayerId();
		COA_MissionSetting setting = gamemode.GetMissionSettings().FindSetting(settingId);
		if (!setting)
		{
			m_RplBroadcastManager.SendHint("The server doesn't know that setting. Nothing was changed.", callerId);
			return;
		}

		string oldValue = setting.FormatValue(setting.m_fValue);
		string error;
		if (!gamemode.ChangeMissionSetting(setting, value, error))
		{
			m_RplBroadcastManager.SendHint(error, callerId);
			return;
		}

		string newValue = setting.FormatValue(setting.m_fValue);
		if (newValue == oldValue)
			return;

		string adminName = GetGame().GetPlayerManager().GetPlayerName(callerId);
		m_RplBroadcastManager.LogAdminAction(string.Format("%1 changed %2 - %3 from %4 to %5", adminName, setting.m_sGroup, setting.m_sLabel, oldValue, newValue), callerId, false, COA_EAdminLogLevel.Medium);
	}

//=============================================================================================================================================================================================================================================================================================================================================================
//	 STATIC ACCESSORS
//=============================================================================================================================================================================================================================================================================================================================================================

	protected static COA_PlayerRplToAuthorityManager m_sInstance;
	void COA_PlayerRplToAuthorityManager(IEntityComponentSource src, IEntity ent, IEntity parent)
	{
		m_sInstance = this;
	}

	//------------------------------------------------------------------------------------------------
	void ~COA_PlayerRplToAuthorityManager()
	{
		if (m_sInstance == this)
			m_sInstance = null;
	}

	//------------------------------------------------------------------------------------------------
	static COA_PlayerRplToAuthorityManager GetInstance()
	{
		return m_sInstance;
	}
};
