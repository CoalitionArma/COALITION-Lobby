class COA_RplBroadcastManagerClass : ScriptComponentClass {}

//------------------------------------------------------------------------------------------------
// Container for queued slot update
//------------------------------------------------------------------------------------------------
class COA_SlotUpdateBatch
{
	int m_iSlotId;
	COA_ESlotUpdateField m_eFieldType;
	int m_iIntValue;
	RplId m_RplIdValue;
	bool m_bBoolValue;
	
	//------------------------------------------------------------------------------------------------
	void COA_SlotUpdateBatch(int slotId, COA_ESlotUpdateField fieldType)
	{
		m_iSlotId = slotId;
		m_eFieldType = fieldType;
	}
}

//------------------------------------------------------------------------------------------------
// Broadcast Manager responsible for handling server-client communications (lobby-scoped: slotting, spawn points, vehicle supply cost, spectator damage reports/cam, VON channel requests, gear-swap admin log)
//------------------------------------------------------------------------------------------------
class COA_RplBroadcastManager : ScriptComponent
{
//=============================================================================================================================================================================================================================================================================================================================================================
//	 RUNTIME VARIABLES
//=============================================================================================================================================================================================================================================================================================================================================================
	
	// Manager references
	protected COA_PermissionManager m_PermissionManager;
	protected COA_RespawnManager m_RespawnManager;
	protected COA_MenuManager m_MenuManager;
	protected COA_AdminMenuManager m_AdminMenuManager;
	protected COA_BandwidthTelemetryManager m_TelemetryManager;
	
	// Batching system for slot updates
	protected ref array<ref COA_SlotUpdateBatch> m_aPendingSlotUpdates = new array<ref COA_SlotUpdateBatch>();
	protected bool m_bBatchingEnabled = true;
	protected bool m_bFlushScheduled = false;
	
	// AAR outro — winning faction received from the server (set in RpcDo_BroadcastOutro)
	string m_sOutroWinningFaction = "";

	// AAR outro — the admin's optional result line ("Survivors extracted"), see COA_MissionResultHelper
	string m_sOutroResultNote = "";

	// Server: result an admin ended the mission with (admin menu > End with result), sent with the next outro
	protected string m_sPendingOutroOutcome;
	protected string m_sPendingOutroNote;

	// Thrown grenades: hooks throws on the server, keeps the live ones on clients for the spectator
	protected ref COA_GrenadeTracker m_GrenadeTracker;
	
//=============================================================================================================================================================================================================================================================================================================================================================
//	 MANAGER INITIALIZATION
//=============================================================================================================================================================================================================================================================================================================================================================
	
	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		InitializeManagerReferences();
		m_GrenadeTracker = new COA_GrenadeTracker();
	}
	
	//------------------------------------------------------------------------------------------------
	//! Initialize references to other manager systems
	protected void InitializeManagerReferences()
	{
		// Cache all manager references to avoid repeated GetInstance() calls
		m_PermissionManager = COA_PermissionManager.GetInstance();
		m_RespawnManager = COA_RespawnManager.GetInstance();
		m_MenuManager = COA_MenuManager.GetInstance();
		m_AdminMenuManager = COA_AdminMenuManager.GetInstance();
		m_TelemetryManager = COA_BandwidthTelemetryManager.GetInstance();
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
			
		// Ensure telemetry manager is cached
		if (!m_TelemetryManager)
			m_TelemetryManager = COA_BandwidthTelemetryManager.GetInstance();
			
		if (m_TelemetryManager)
			m_TelemetryManager.LogRPC(rpcName, estimatedBytes);
	}

	//------------------------------------------------------------------------------------------------
	//! Check if current player matches target player ID
	protected bool IsLocalPlayer(int playerId)
	{
		return SCR_PlayerController.GetLocalPlayerId() == playerId;
	}

	//------------------------------------------------------------------------------------------------
	//! Helper method to get chat component
	protected SCR_ChatComponent GetLocalChatComponent()
	{
		PlayerController playerController = GetGame().GetPlayerController();
		if (!playerController)
			return null;

		return SCR_ChatComponent.Cast(playerController.FindComponent(SCR_ChatComponent));
	}

//=============================================================================================================================================================================================================================================================================================================================================================
//	 BATCHING METHODS
//=============================================================================================================================================================================================================================================================================================================================================================
	
	//------------------------------------------------------------------------------------------------
	//! Queue a slot update for batching
	protected void QueueSlotUpdate(COA_SlotUpdateBatch batch)
	{
		if (!Replication.IsServer())
			return;
		
		// Check if we already have a pending update for this slot+field combination
		// If so, replace it (latest value wins)
		for (int i = m_aPendingSlotUpdates.Count() - 1; i >= 0; i--)
		{
			COA_SlotUpdateBatch existing = m_aPendingSlotUpdates[i];
			if (existing.m_iSlotId == batch.m_iSlotId && existing.m_eFieldType == batch.m_eFieldType)
			{
				m_aPendingSlotUpdates.Remove(i);
				break;
			}
		}
		
		m_aPendingSlotUpdates.Insert(batch);
		
		// Schedule flush if not already scheduled
		if (!m_bFlushScheduled)
		{
			m_bFlushScheduled = true;
			GetGame().GetCallqueue().CallLater(FlushSlotUpdates, 1, false); // Flush next frame
		}
	}

	
	//------------------------------------------------------------------------------------------------
	//! Flush all pending slot updates
	protected void FlushSlotUpdates()
	{
		if (!Replication.IsServer())
			return;
		
		m_bFlushScheduled = false;
		
		if (m_aPendingSlotUpdates.Count() == 0)
			return;

		// Roll flags go out in one RPC, so a phase opening doesn't send one per slot
		array<int> rollSlotIds = {};
		array<int> rollFlags = {};
		foreach (COA_SlotUpdateBatch batch : m_aPendingSlotUpdates)
		{
			if (batch.m_eFieldType != COA_ESlotUpdateField.ROLL_FLAGS)
				continue;

			rollSlotIds.Insert(batch.m_iSlotId);
			rollFlags.Insert(batch.m_iIntValue);
		}

		if (!rollSlotIds.IsEmpty())
			SendSlotRollFlagsBatch(rollSlotIds, rollFlags);

		// Process all pending updates
		foreach (COA_SlotUpdateBatch batch : m_aPendingSlotUpdates)
		{
			switch (batch.m_eFieldType)
			{
				case COA_ESlotUpdateField.PLAYER_ID:
					SendSlotPlayerIdUpdate(batch.m_iSlotId, batch.m_iIntValue);
					break;
				
				case COA_ESlotUpdateField.CHARACTER:
					SendSlotCharacterUpdate(batch.m_iSlotId, batch.m_RplIdValue);
					break;
				
				case COA_ESlotUpdateField.GROUP:
					SendSlotGroupUpdate(batch.m_iSlotId, batch.m_RplIdValue);
					break;
				
				case COA_ESlotUpdateField.LOCKED:
					SendSlotLockedUpdate(batch.m_iSlotId, batch.m_bBoolValue);
					break;
				
				case COA_ESlotUpdateField.DEATH:
					SendSlotDeathUpdate(batch.m_iSlotId, batch.m_bBoolValue);
					break;
				
				case COA_ESlotUpdateField.ROLE:
					SendSlotRoleUpdate(batch.m_iSlotId, batch.m_iIntValue);
					break;

				case COA_ESlotUpdateField.RESPAWNS_REMAINING:
					SendSlotRespawnsRemainingUpdate(batch.m_iSlotId, batch.m_iIntValue);
					break;

				case COA_ESlotUpdateField.ORDER:
					SendSlotIntFieldUpdate(batch.m_iSlotId, batch.m_eFieldType, batch.m_iIntValue);
					break;

				case COA_ESlotUpdateField.COLOR_OVERRIDE:
					SendSlotIntFieldUpdate(batch.m_iSlotId, batch.m_eFieldType, batch.m_iIntValue);
					break;
			}
		}

		// Clear the queue
		m_aPendingSlotUpdates.Clear();
	}

	
	//------------------------------------------------------------------------------------------------
	protected void SendSlotPlayerIdUpdate(int slotId, int playerId)
	{
		LogTelemetry("UpdateSlotPlayerIdDelta", 8);
		#ifdef WORKBENCH
		RpcDo_UpdateSlotPlayerIdDelta(slotId, playerId);
		#else
		Rpc(RpcDo_UpdateSlotPlayerIdDelta, slotId, playerId);
		#endif
	}

	
	//------------------------------------------------------------------------------------------------
	protected void SendSlotCharacterUpdate(int slotId, RplId characterId)
	{
		LogTelemetry("UpdateSlotCharacterDelta", 8);
		#ifdef WORKBENCH
		RpcDo_UpdateSlotCharacterDelta(slotId, characterId);
		#else
		Rpc(RpcDo_UpdateSlotCharacterDelta, slotId, characterId);
		#endif
	}

	
	//------------------------------------------------------------------------------------------------
	protected void SendSlotGroupUpdate(int slotId, RplId groupId)
	{
		LogTelemetry("UpdateSlotGroupDelta", 8);
		#ifdef WORKBENCH
		RpcDo_UpdateSlotGroupDelta(slotId, groupId);
		#else
		Rpc(RpcDo_UpdateSlotGroupDelta, slotId, groupId);
		#endif
	}

	
	//------------------------------------------------------------------------------------------------
	protected void SendSlotLockedUpdate(int slotId, bool isLocked)
	{
		LogTelemetry("UpdateSlotLockedDelta", 5);
		#ifdef WORKBENCH
		RpcDo_UpdateSlotLockedDelta(slotId, isLocked);
		#else
		Rpc(RpcDo_UpdateSlotLockedDelta, slotId, isLocked);
		#endif
	}

	
	//------------------------------------------------------------------------------------------------
	protected void SendSlotDeathUpdate(int slotId, bool isDead)
	{
		LogTelemetry("UpdateSlotDeathDelta", 5);
		#ifdef WORKBENCH
		RpcDo_UpdateSlotDeathDelta(slotId, isDead);
		#else
		Rpc(RpcDo_UpdateSlotDeathDelta, slotId, isDead);
		#endif
	}

	
	//------------------------------------------------------------------------------------------------
	protected void SendSlotRoleUpdate(int slotId, COA_EGearRole role)
	{
		LogTelemetry("UpdateSlotRoleDelta", 8);
		#ifdef WORKBENCH
		RpcDo_UpdateSlotRoleDelta(slotId, role);
		#else
		Rpc(RpcDo_UpdateSlotRoleDelta, slotId, role);
		#endif
	}


	//------------------------------------------------------------------------------------------------
	protected void SendSlotRespawnsRemainingUpdate(int slotId, int remaining)
	{
		LogTelemetry("UpdateSlotRespawnsRemainingDelta", 8);
		#ifdef WORKBENCH
		RpcDo_UpdateSlotRespawnsRemainingDelta(slotId, remaining);
		#else
		Rpc(RpcDo_UpdateSlotRespawnsRemainingDelta, slotId, remaining);
		#endif
	}


	//------------------------------------------------------------------------------------------------
	protected void SendSlotIntFieldUpdate(int slotId, COA_ESlotUpdateField field, int value)
	{
		LogTelemetry("UpdateSlotIntFieldDelta", 12);
		#ifdef WORKBENCH
		RpcDo_UpdateSlotIntFieldDelta(slotId, field, value);
		#else
		Rpc(RpcDo_UpdateSlotIntFieldDelta, slotId, field, value);
		#endif
	}


	//------------------------------------------------------------------------------------------------
	//! Enable/disable batching (useful for debugging or critical updates)
	void SetBatchingEnabled(bool enabled)
	{
		m_bBatchingEnabled = enabled;
		
		// If disabling, flush any pending updates immediately
		if (!enabled && m_aPendingSlotUpdates.Count() > 0)
			FlushSlotUpdates();
	}

	
	//------------------------------------------------------------------------------------------------
	bool IsBatchingEnabled()
	{
		return m_bBatchingEnabled;
	}
	
//=============================================================================================================================================================================================================================================================================================================================================================
//	 AUTHORITY REPLICATION ACCESSORS
//=============================================================================================================================================================================================================================================================================================================================================================
	
	//------------------------------------------------------------------------------------------------
	void PopUpNotification(float life, string titleText, string subtitleText = "", string sound = "", string titleTextParam1 = "", string titleTextParam2 = "")
	{
		// Telemetry: float + 5 strings
		int bytes = COA_BandwidthTelemetryManager.EstimateSize_Float();
		bytes += COA_BandwidthTelemetryManager.EstimateSize_String(titleText);
		bytes += COA_BandwidthTelemetryManager.EstimateSize_String(subtitleText);
		bytes += COA_BandwidthTelemetryManager.EstimateSize_String(sound);
		bytes += COA_BandwidthTelemetryManager.EstimateSize_String(titleTextParam1);
		bytes += COA_BandwidthTelemetryManager.EstimateSize_String(titleTextParam2);
		LogTelemetry("PopUpNotification", bytes);
		
		#ifdef WORKBENCH
		RpcDo_PopUpNotification(life, titleText, subtitleText, sound, titleTextParam1, titleTextParam2);
		#else
		Rpc(RpcDo_PopUpNotification, life, titleText, subtitleText, sound, titleTextParam1, titleTextParam2);
		#endif
	}
	
	//------------------------------------------------------------------------------------------------
	void SendAdminMessage(string data, int playerID, bool ticketExists)
	{
		// Telemetry: string + int
		int bytes = COA_BandwidthTelemetryManager.EstimateSize_String(data);
		bytes += COA_BandwidthTelemetryManager.EstimateSize_Int();
		LogTelemetry("SendAdminMessage", bytes);

		// Ticket text goes to staff only, not to every client
		array<int> recipients = {};
		CollectAdminRecipients(recipients);
		foreach (int recipientId : recipients)
		{
			COA_PlayerRplToOwnerManager ownerManager = COA_PlayerRplToOwnerManager.GetForPlayer(recipientId);
			if (ownerManager)
				ownerManager.ReceiveAdminMessage(data, playerID, ticketExists);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Server: send the open ticket list to the requesting admin only
	void GetOpenTickets(int playerID)
	{
		COA_PlayerRplToOwnerManager ownerManager = COA_PlayerRplToOwnerManager.GetForPlayer(playerID);
		if (ownerManager)
			ownerManager.ReceiveOpenTickets(playerID, COA_AdminMenuManager.GetInstance().GetOpenTickets());
	}

	//------------------------------------------------------------------------------------------------
	//! Server: send a ticket's message history to the requesting admin only
	void GetTicketMessages(int playerID, int ticketID)
	{
		COA_PlayerRplToOwnerManager ownerManager = COA_PlayerRplToOwnerManager.GetForPlayer(playerID);
		if (ownerManager)
			ownerManager.ReceiveTicketMessages(playerID, COA_AdminMenuManager.GetInstance().GetTicketMessages(ticketID));
	}

	//------------------------------------------------------------------------------------------------
	//! Server: collect the connected players allowed to receive admin traffic - admins and
	//! moderators, plus optionally one extra player (e.g. the player a ticket reply is for).
	protected void CollectAdminRecipients(notnull array<int> recipients, int extraPlayerId = -1)
	{
		array<int> players = {};
		GetGame().GetPlayerManager().GetPlayers(players);

		COA_PermissionManager permissionManager = COA_PermissionManager.GetInstance();
		foreach (int playerId : players)
		{
			if (playerId == extraPlayerId
				|| SCR_Global.IsAdmin(playerId)
				|| (permissionManager && permissionManager.IsModerator(playerId)))
				recipients.Insert(playerId);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Several handlers below (ReplyAdminMessage, CloseAdminTicket, NotifiyTicketAssigned,
	//! TeleportPlayers) call this as a same-class helper. Also duplicated on the lobby-side
	//! broadcast manager for its own slotting/gear-swap admin logging.
	void LogAdminAction(string data, int playerId, bool sendToPlayer, COA_EAdminLogLevel level)
	{
		// Telemetry: string + int + bool
		int bytes = COA_BandwidthTelemetryManager.EstimateSize_String(data);
		bytes += COA_BandwidthTelemetryManager.EstimateSize_Int();
		bytes += COA_BandwidthTelemetryManager.EstimateSize_Bool();
		LogTelemetry("LogAdminAction", bytes);

		if (!Replication.IsServer())
		{
			// Unchanged legacy path for the few callers that run client-side
			#ifdef WORKBENCH
			RpcDo_LogAdminAction(data, playerId, sendToPlayer, level);
			#else
			Rpc(RpcDo_LogAdminAction, data, playerId, sendToPlayer, level);
			#endif
			return;
		}

		// Server log for the website's session report
		COA_SessionLog.AdminAction(data, level);

		// Admin logs go to staff only (plus the affected player when sendToPlayer is set)
		int extraPlayerId = -1;
		if (sendToPlayer)
			extraPlayerId = playerId;

		array<int> recipients = {};
		CollectAdminRecipients(recipients, extraPlayerId);
		foreach (int recipientId : recipients)
		{
			COA_PlayerRplToOwnerManager ownerManager = COA_PlayerRplToOwnerManager.GetForPlayer(recipientId);
			if (ownerManager)
				ownerManager.ReceiveAdminLog(data, playerId, sendToPlayer, level);
		}
	}

	//------------------------------------------------------------------------------------------------
	void ReplyAdminMessage(string data, int playerId, int adminID, bool logAction)
	{
		// Telemetry: string + 2 ints + bool
		int bytes = COA_BandwidthTelemetryManager.EstimateSize_String(data);
		bytes += COA_BandwidthTelemetryManager.EstimateSize_Int() * 2;
		bytes += COA_BandwidthTelemetryManager.EstimateSize_Bool();
		LogTelemetry("ReplyAdminMessage", bytes);

		// Log once here on the server rather than having every recipient re-log it
		if (logAction)
			LogAdminAction(string.Format("Reply to %1: %2", GetGame().GetPlayerManager().GetPlayerName(playerId), data), playerId, false, COA_EAdminLogLevel.Low);

		// The reply goes to staff and the player it is for, not to every client
		array<int> recipients = {};
		CollectAdminRecipients(recipients, playerId);
		foreach (int recipientId : recipients)
		{
			COA_PlayerRplToOwnerManager ownerManager = COA_PlayerRplToOwnerManager.GetForPlayer(recipientId);
			if (ownerManager)
				ownerManager.ReceiveAdminReply(data, playerId, adminID);
		}
	}

	
	//------------------------------------------------------------------------------------------------
	void CloseAdminTicket(int ticketID, int adminID, bool logAction)
	{
		// Telemetry: 2 ints + bool
		int bytes = COA_BandwidthTelemetryManager.EstimateSize_Int() * 2;
		bytes += COA_BandwidthTelemetryManager.EstimateSize_Bool();
		LogTelemetry("CloseAdminTicket", bytes);
		
		#ifdef WORKBENCH
		RpcDo_CloseAdminTicket(ticketID, adminID, logAction);
		#else
		Rpc(RpcDo_CloseAdminTicket, ticketID, adminID, logAction);
		#endif
	}

	
	//------------------------------------------------------------------------------------------------
	void NotifiyTicketAssigned(int ticketID, int adminID, bool logAction)
	{
		// Telemetry: 2 ints + bool
		int bytes = COA_BandwidthTelemetryManager.EstimateSize_Int() * 2;
		bytes += COA_BandwidthTelemetryManager.EstimateSize_Bool();
		LogTelemetry("NotifiyTicketAssigned", bytes);
		
		#ifdef WORKBENCH
		RpcDo_NotifiyTicketAssigned(ticketID, adminID, logAction);
		#else
		Rpc(RpcDo_NotifiyTicketAssigned, ticketID, adminID, logAction);
		#endif
	}

	//------------------------------------------------------------------------------------------------
	void RefreshAdminMenuLists()
	{
		#ifdef WORKBENCH
		RpcDo_RefreshAdminMenuLists();
		#else
		Rpc(RpcDo_RefreshAdminMenuLists);
		#endif
	}
	
	//------------------------------------------------------------------------------------------------
	void InitilizePlayerBroadcast(int playerId, RplId playerCharID)
	{
		// Telemetry: int + RplId
		int bytes = COA_BandwidthTelemetryManager.EstimateSize_Int();
		bytes += COA_BandwidthTelemetryManager.EstimateSize_RplId();
		LogTelemetry("InitilizePlayerBroadcast", bytes);
		
		#ifdef WORKBENCH
		RpcDo_InitilizePlayerBroadcast(playerId, playerCharID);
		#else
		Rpc(RpcDo_InitilizePlayerBroadcast, playerId, playerCharID);
		#endif
	}

	//------------------------------------------------------------------------------------------------
	void SendHint(string data, int playerId = -1, string factionKey = "")
	{
		// Telemetry: 2 strings + int
		int bytes = COA_BandwidthTelemetryManager.EstimateSize_String(data);
		bytes += COA_BandwidthTelemetryManager.EstimateSize_String(factionKey);
		bytes += COA_BandwidthTelemetryManager.EstimateSize_Int();
		LogTelemetry("SendHint", bytes);
		
		#ifdef WORKBENCH
		RpcDo_SendHint(data, playerId, factionKey);
		#else
		Rpc(RpcDo_SendHint, data, playerId, factionKey);
		#endif
	}
	
	//------------------------------------------------------------------------------------------------
	void TeleportPlayers(int playerId1, int playerId2, bool logAction)
	{
		IEntity player2Char = GetGame().GetPlayerManager().GetPlayerControlledEntity(playerId2);
		
		if(player2Char)
		{
			vector player2Origin = player2Char.GetOrigin();
			
			// Telemetry: 2 ints + vector + bool
			int bytes = COA_BandwidthTelemetryManager.EstimateSize_Int() * 2;
			bytes += COA_BandwidthTelemetryManager.EstimateSize_Vector();
			bytes += COA_BandwidthTelemetryManager.EstimateSize_Bool();
			LogTelemetry("TeleportPlayers", bytes);
		
			#ifdef WORKBENCH
			RpcDo_TeleportPlayers(playerId1, playerId2, player2Origin, logAction);
			#else
			Rpc(RpcDo_TeleportPlayers, playerId1, playerId2, player2Origin, logAction);
			#endif
		};
	}

	
	//------------------------------------------------------------------------------------------------
	void Closemap(int playerID)
	{
		// Telemetry: int
		LogTelemetry("Closemap", COA_BandwidthTelemetryManager.EstimateSize_Int());
		
		#ifdef WORKBENCH
		RpcDo_Closemap(playerID);
		#else
		Rpc(RpcDo_Closemap, playerID);
		#endif
	}

	
	//------------------------------------------------------------------------------------------------
	void HolsterGun(int playerID)
	{
		// Telemetry: int
		LogTelemetry("HolsterGun", COA_BandwidthTelemetryManager.EstimateSize_Int());
		
		#ifdef WORKBENCH
		RpcDo_HolsterGun(playerID);
		#else
		Rpc(RpcDo_HolsterGun, playerID);
		#endif
	}

	
	//------------------------------------------------------------------------------------------------
	void NotifyChannelJoinRequest(int targetPlayerId, int requesterId, int channel)
	{
		Print(string.Format("[VON] Server notifying player %1 of join request from player %2 for channel %3", targetPlayerId, requesterId, channel), LogLevel.NORMAL);

		// Telemetry: 3 ints
		LogTelemetry("NotifyChannelJoinRequest", COA_BandwidthTelemetryManager.EstimateSize_Int() * 3);

		#ifdef WORKBENCH
		RpcDo_NotifyChannelJoinRequest(targetPlayerId, requesterId, channel);
		#else
		Rpc(RpcDo_NotifyChannelJoinRequest, targetPlayerId, requesterId, channel);
		#endif
	}

	//------------------------------------------------------------------------------------------------
	//! Pure notification (carries no channel-membership data of its own - that's already covered by
	//! the [RplProp] replication of COA_MenuManager.m_aVONChannels) telling clients which single
	//! player moved channels, so the spectator menu can patch just the affected rows instead of
	//! reparsing/rebuilding the whole VON channel list. Only called by COA_MenuManager.AddPlayerToChannel
	//! when no channel was removed by CleanupEmptyChannels() in the same call - see the comment there.
	void UpdatePlayerChannelDelta(int playerId, int newChannelIndex, int oldChannelIndex)
	{
		// Telemetry: 3 ints
		LogTelemetry("UpdatePlayerChannelDelta", COA_BandwidthTelemetryManager.EstimateSize_Int() * 3);

		#ifdef WORKBENCH
		RpcDo_UpdatePlayerChannelDelta(playerId, newChannelIndex, oldChannelIndex);
		#else
		Rpc(RpcDo_UpdatePlayerChannelDelta, playerId, newChannelIndex, oldChannelIndex);
		#endif
	}

	
	//------------------------------------------------------------------------------------------------
	void Deny(int playerId, int requestId)
	{
		// Telemetry: 2 ints
		LogTelemetry("Deny", COA_BandwidthTelemetryManager.EstimateSize_Int() * 2);
		
		#ifdef WORKBENCH
		RpcDo_Deny(playerId, requestId);
		#else
		Rpc(RpcDo_Deny, playerId, requestId);
		#endif
	}

	
	//------------------------------------------------------------------------------------------------
	void NotifyRequestAccepted(int requesterId)
	{
		// Telemetry: int
		LogTelemetry("NotifyRequestAccepted", COA_BandwidthTelemetryManager.EstimateSize_Int());
		
		#ifdef WORKBENCH
		RpcDo_NotifyRequestAccepted(requesterId);
		#else
		Rpc(RpcDo_NotifyRequestAccepted, requesterId);
		#endif
	}

	
	//------------------------------------------------------------------------------------------------
	void NotifyRequestDenied(int requesterId)
	{
		// Telemetry: int
		LogTelemetry("NotifyRequestDenied", COA_BandwidthTelemetryManager.EstimateSize_Int());
		
		#ifdef WORKBENCH
		RpcDo_NotifyRequestDenied(requesterId);
		#else
		Rpc(RpcDo_NotifyRequestDenied, requesterId);
		#endif
	}

	
	//------------------------------------------------------------------------------------------------
	void MoveSpecCamToSlot(vector slotPos, int playerId)
	{
		// Telemetry: vector + int
		int bytes = COA_BandwidthTelemetryManager.EstimateSize_Vector();
		bytes += COA_BandwidthTelemetryManager.EstimateSize_Int();
		LogTelemetry("MoveSpecCamToSlot", bytes);
		
		#ifdef WORKBENCH
		RpcDo_MoveSpecCamToSlot(slotPos, playerId);
		#else
		Rpc(RpcDo_MoveSpecCamToSlot, slotPos, playerId);
		#endif
	}

	//================================================================================================
	// SLOTTING DELTA UPDATES - OPTIMIZED BANDWIDTH
	// Individual field updates instead of full container broadcast
	// Reduces bandwidth by 90%+ compared to UpdateSlotData
	// Uses batching system to collect and send multiple updates together
	//================================================================================================
	
	//------------------------------------------------------------------------------------------------
	//! SlottingManager: Update slot player ID only (~8 bytes)
	void UpdateSlotPlayerIdDelta(int slotId, int playerId)
	{
		if (!Replication.IsServer())
			return;
		
		if (m_bBatchingEnabled)
		{
			COA_SlotUpdateBatch batch = new COA_SlotUpdateBatch(slotId, COA_ESlotUpdateField.PLAYER_ID);
			batch.m_iIntValue = playerId;
			QueueSlotUpdate(batch);
		}
		else
		{
			SendSlotPlayerIdUpdate(slotId, playerId);
		}
	}

	
	//------------------------------------------------------------------------------------------------
	//! SlottingManager: Update slot character only (~8 bytes)
	void UpdateSlotCharacterDelta(int slotId, RplId characterId)
	{
		if (!Replication.IsServer())
			return;
		
		if (m_bBatchingEnabled)
		{
			COA_SlotUpdateBatch batch = new COA_SlotUpdateBatch(slotId, COA_ESlotUpdateField.CHARACTER);
			batch.m_RplIdValue = characterId;
			QueueSlotUpdate(batch);
		}
		else
		{
			SendSlotCharacterUpdate(slotId, characterId);
		}
	}

	
	//------------------------------------------------------------------------------------------------
	//! SlottingManager: Update slot group only (~8 bytes)
	void UpdateSlotGroupDelta(int slotId, RplId groupId)
	{
		if (!Replication.IsServer())
			return;
		
		if (m_bBatchingEnabled)
		{
			COA_SlotUpdateBatch batch = new COA_SlotUpdateBatch(slotId, COA_ESlotUpdateField.GROUP);
			batch.m_RplIdValue = groupId;
			QueueSlotUpdate(batch);
		}
		else
		{
			SendSlotGroupUpdate(slotId, groupId);
		}
	}

	
	//------------------------------------------------------------------------------------------------
	//! SlottingManager: Update slot locked state only (~5 bytes)
	void UpdateSlotLockedDelta(int slotId, bool isLocked)
	{
		if (!Replication.IsServer())
			return;
		
		if (m_bBatchingEnabled)
		{
			COA_SlotUpdateBatch batch = new COA_SlotUpdateBatch(slotId, COA_ESlotUpdateField.LOCKED);
			batch.m_bBoolValue = isLocked;
			QueueSlotUpdate(batch);
		}
		else
		{
			SendSlotLockedUpdate(slotId, isLocked);
		}
	}

	
	//------------------------------------------------------------------------------------------------
	//! SlottingManager: Update slot locked state only (~5 bytes)
	void UpdateSlotDeathDelta(int slotId, bool isDead)
	{
		if (!Replication.IsServer())
			return;
		
		if (m_bBatchingEnabled)
		{
			COA_SlotUpdateBatch batch = new COA_SlotUpdateBatch(slotId, COA_ESlotUpdateField.DEATH);
			batch.m_bBoolValue = isDead;
			QueueSlotUpdate(batch);
		}
		else
		{
			SendSlotDeathUpdate(slotId, isDead);
		}
	}

	
	//------------------------------------------------------------------------------------------------
	//! SlottingManager: Replicate the name of the player who killed this slot's occupant to all clients.
	//! Sent as an immediate RPC (not batched) because it always accompanies a death event.
	//! \param[in] slotId      Slot of the player who was killed
	//! \param[in] killerName  Display name of the killer (empty = AI/environment)
	void UpdateSlotKillerNameDelta(int slotId, string killerName)
	{
		if (!Replication.IsServer())
			return;
		
		LogTelemetry("UpdateSlotKillerNameDelta", 8 + killerName.Length());
		#ifdef WORKBENCH
		RpcDo_UpdateSlotKillerNameDelta(slotId, killerName);
		#else
		Rpc(RpcDo_UpdateSlotKillerNameDelta, slotId, killerName);
		#endif
	}

	
	
	//------------------------------------------------------------------------------------------------
	//! SlottingManager: Update slot role (~8 bytes)
	void UpdateSlotRoleDelta(int slotId, COA_EGearRole role)
	{
		if (!Replication.IsServer())
			return;

		if (m_bBatchingEnabled)
		{
			COA_SlotUpdateBatch batch = new COA_SlotUpdateBatch(slotId, COA_ESlotUpdateField.ROLE);
			batch.m_iIntValue = role;
			QueueSlotUpdate(batch);
		}
		else
		{
			SendSlotRoleUpdate(slotId, role);
		}
	}


	//------------------------------------------------------------------------------------------------
	//! RespawnManager: Update slot respawns remaining only (~8 bytes)
	void UpdateSlotRespawnsRemainingDelta(int slotId, int remaining)
	{
		if (!Replication.IsServer())
			return;

		if (m_bBatchingEnabled)
		{
			COA_SlotUpdateBatch batch = new COA_SlotUpdateBatch(slotId, COA_ESlotUpdateField.RESPAWNS_REMAINING);
			batch.m_iIntValue = remaining;
			QueueSlotUpdate(batch);
		}
		else
		{
			SendSlotRespawnsRemainingUpdate(slotId, remaining);
		}
	}

	
	//------------------------------------------------------------------------------------------------
	protected void SendSlotRollFlagsBatch(array<int> slotIds, array<int> flags)
	{
		LogTelemetry("UpdateSlotRollFlagsBatch", COA_BandwidthTelemetryManager.EstimateSize_IntArray(slotIds) * 2);
		#ifdef WORKBENCH
		RpcDo_UpdateSlotRollFlagsBatch(slotIds, flags);
		#else
		Rpc(RpcDo_UpdateSlotRollFlagsBatch, slotIds, flags);
		#endif
	}

	//------------------------------------------------------------------------------------------------
	//! SlottingManager: update a slot's roll flags, order or color override (~12 bytes)
	//! \param[in] slotId
	//! \param[in] field ROLL_FLAGS, ORDER or COLOR_OVERRIDE
	//! \param[in] value
	void UpdateSlotIntFieldDelta(int slotId, COA_ESlotUpdateField field, int value)
	{
		if (!Replication.IsServer())
			return;

		if (m_bBatchingEnabled)
		{
			COA_SlotUpdateBatch batch = new COA_SlotUpdateBatch(slotId, field);
			batch.m_iIntValue = value;
			QueueSlotUpdate(batch);
		}
		else
		{
			SendSlotIntFieldUpdate(slotId, field, value);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! SlottingManager: a roll sign-up was added or removed (kind NONE removes all of the player's)
	//! \param[in] playerId
	//! \param[in] kind
	//! \param[in] target
	//! \param[in] joined true when added
	void UpdateRollSignUp(int playerId, int kind, int target, bool joined)
	{
		if (!Replication.IsServer())
			return;

		LogTelemetry("UpdateRollSignUp", 13);
		#ifdef WORKBENCH
		RpcDo_UpdateRollSignUp(playerId, kind, target, joined);
		#else
		Rpc(RpcDo_UpdateRollSignUp, playerId, kind, target, joined);
		#endif
	}

	//------------------------------------------------------------------------------------------------
	//! SlottingManager: a squad's roll flag changed
	//! \param[in] groupId
	//! \param[in] rolled
	void UpdateSquadRolled(int groupId, bool rolled)
	{
		if (!Replication.IsServer())
			return;

		LogTelemetry("UpdateSquadRolled", 5);
		#ifdef WORKBENCH
		RpcDo_UpdateSquadRolled(groupId, rolled);
		#else
		Rpc(RpcDo_UpdateSquadRolled, groupId, rolled);
		#endif
	}

	//------------------------------------------------------------------------------------------------
	//! SlottingManager: a squad callsign name was added to a side
	//! \param[in] faction
	//! \param[in] index
	//! \param[in] callsign
	void AddSquadCallsign(int faction, int index, string callsign)
	{
		if (!Replication.IsServer())
			return;

		LogTelemetry("AddSquadCallsign", 8 + callsign.Length());
		#ifdef WORKBENCH
		RpcDo_AddSquadCallsign(faction, index, callsign);
		#else
		Rpc(RpcDo_AddSquadCallsign, faction, index, callsign);
		#endif
	}

	//------------------------------------------------------------------------------------------------
	//! SlottingManager: a side's squad order changed
	//! \param[in] faction
	//! \param[in] groupIds
	void UpdateSquadOrder(int faction, array<int> groupIds)
	{
		if (!Replication.IsServer())
			return;

		LogTelemetry("UpdateSquadOrder", 4 + 4 * groupIds.Count());
		#ifdef WORKBENCH
		RpcDo_UpdateSquadOrder(faction, groupIds);
		#else
		Rpc(RpcDo_UpdateSquadOrder, faction, groupIds);
		#endif
	}

	//------------------------------------------------------------------------------------------------
	void UpdateSlotData(COA_SlotData slotData)
	{
		if (!Replication.IsServer())
			return;
		
		// Estimate bandwidth: slot data (~64 bytes avg)
		LogTelemetry("UpdateSlotData", 64);
		
		RpcDo_UpdateSlotData(slotData);
		Rpc(RpcDo_UpdateSlotData, slotData);
	}

	
	//------------------------------------------------------------------------------------------------
	//! SlottingManager: Remove slot from all clients
	void RemoveSlot(int slotId)
	{
		if (!Replication.IsServer())
			return;
		
		// Bandwidth: Just slotId (4 bytes)
		LogTelemetry("RemoveSlot", 4);
		
		RpcDo_RemoveSlot(slotId);
		Rpc(RpcDo_RemoveSlot, slotId);
	}

	
	//------------------------------------------------------------------------------------------------
	void UpdateSpawnPointData(COA_SpawnPointData spawnPointData)
	{
		if (!Replication.IsServer())
			return;
		
		// Estimate bandwidth: slot data (~32 bytes avg)
		LogTelemetry("UpdateSpawnPointData", 32);
		
		RpcDo_UpdateSpawnPointData(spawnPointData);
		Rpc(RpcDo_UpdateSpawnPointData, spawnPointData);
	}

	
	//------------------------------------------------------------------------------------------------
	void RemoveSpawnPoint(int spawnPointId)
	{
		if (!Replication.IsServer())
			return;
		
		// Bandwidth: Just spawnPointId (4 bytes)
		LogTelemetry("RemoveSpawnPoint", 4);
		
		RpcDo_RemoveSpawnPoint(spawnPointId);
		Rpc(RpcDo_RemoveSpawnPoint, spawnPointId);
	}

	
	//------------------------------------------------------------------------------------------------
	//! SlottingManager: Notify all clients that slotting phase changed (triggers UI refresh)
	void NotifySlottingPhaseChanged()
	{
		if (!Replication.IsServer())
			return;
		
		// Bandwidth: No parameters (0 bytes, just RPC overhead)
		LogTelemetry("NotifySlottingPhaseChanged", 0);
		
		#ifdef WORKBENCH
		RpcDo_NotifySlottingPhaseChanged();
		#else
		Rpc(RpcDo_NotifySlottingPhaseChanged);
		#endif
	}

	//------------------------------------------------------------------------------------------------
	//! COA_Gamemode: Display the respawn screen to a specific player after their respawn timer starts
	void SendRespawnScreen(int playerId)
	{
		// Telemetry: int
		LogTelemetry("SendRespawnScreen", COA_BandwidthTelemetryManager.EstimateSize_Int());

		#ifdef WORKBENCH
		RpcDo_SendRespawnScreen(playerId);
		#else
		Rpc(RpcDo_SendRespawnScreen, playerId);
		#endif
	}

	//------------------------------------------------------------------------------------------------
	void BroadcastSpectatorDamageReport(int victimPlayerId, string victimName, int attackerPlayerId, string attackerName, float damageValue, float rangeMeters, string damageType, string hitZone, string bodyRegion, bool fatal, int worldTime, string weaponName = "")
	{
		string packedData = PackSpectatorDamageReportStrings(victimName, attackerName, damageType, hitZone, bodyRegion, weaponName);

		#ifdef WORKBENCH
		RpcDo_BroadcastSpectatorDamageReport(victimPlayerId, attackerPlayerId, damageValue, rangeMeters, fatal, worldTime, packedData);
		#else
		Rpc(RpcDo_BroadcastSpectatorDamageReport, victimPlayerId, attackerPlayerId, damageValue, rangeMeters, fatal, worldTime, packedData);
		#endif
	}


	//------------------------------------------------------------------------------------------------
	void BroadcastSpectatorDamageReportFatal(int victimPlayerId)
	{
		#ifdef WORKBENCH
		RpcDo_MarkSpectatorDamageReportFatal(victimPlayerId);
		#else
		Rpc(RpcDo_MarkSpectatorDamageReportFatal, victimPlayerId);
		#endif
	}

	//------------------------------------------------------------------------------------------------
	protected string PackSpectatorDamageReportStrings(string victimName, string attackerName, string damageType, string hitZone, string bodyRegion, string weaponName)
	{
		victimName.Replace("|", "/");
		attackerName.Replace("|", "/");
		damageType.Replace("|", "/");
		hitZone.Replace("|", "/");
		bodyRegion.Replace("|", "/");
		weaponName.Replace("|", "/");

		return string.Format("%1|%2|%3|%4|%5|%6", victimName, attackerName, damageType, hitZone, bodyRegion, weaponName);
	}

	//------------------------------------------------------------------------------------------------
	protected string GetSpectatorDamageReportPart(array<string> parts, int index, string fallback)
	{
		if (!parts || parts.Count() <= index)
			return fallback;

		string value = parts.Get(index);
		if (value.IsEmpty())
			return fallback;

		return value;
	}
	
	//------------------------------------------------------------------------------------------------
	//! FactionManager: Update SR radio channels
	void UpdateFactionChannelsSR(string factionId, array<string> channels)
	{
		// Telemetry: factionId string + array of strings
		int bytes = COA_BandwidthTelemetryManager.EstimateSize_String(factionId);
		bytes += COA_BandwidthTelemetryManager.EstimateSize_StringArray(channels);
		LogTelemetry("UpdateFactionChannelsSR", bytes);
		
		#ifdef WORKBENCH
		RpcDo_UpdateFactionChannelsSR(factionId, channels);
		#else
		Rpc(RpcDo_UpdateFactionChannelsSR, factionId, channels);
		#endif
	}

	
	//------------------------------------------------------------------------------------------------
	//! FactionManager: Update LR radio channels
	void UpdateFactionChannelsLR(string factionId, array<string> channels)
	{
		// Telemetry: factionId string + array of strings
		int bytes = COA_BandwidthTelemetryManager.EstimateSize_String(factionId);
		bytes += COA_BandwidthTelemetryManager.EstimateSize_StringArray(channels);
		LogTelemetry("UpdateFactionChannelsLR", bytes);
		
		#ifdef WORKBENCH
		RpcDo_UpdateFactionChannelsLR(factionId, channels);
		#else
		Rpc(RpcDo_UpdateFactionChannelsLR, factionId, channels);
		#endif
	}
	
	//------------------------------------------------------------------------------------------------
	void CreateGroupLeaderMarker(int playerId, string groupName)
	{
		// Telemetry: int + string
		int bytes = COA_BandwidthTelemetryManager.EstimateSize_Int();
		bytes += COA_BandwidthTelemetryManager.EstimateSize_String(groupName);
		LogTelemetry("CreateGroupLeaderMarker", bytes);
		
		#ifdef WORKBENCH
		RpcDo_CreateGroupLeaderMarker(playerId, groupName);
		#else
		Rpc(RpcDo_CreateGroupLeaderMarker, playerId, groupName);
		#endif
	}
	
	//------------------------------------------------------------------------------------------------
	void RemoveGroupLeaderMarker(int playerId)
	{
		// Telemetry: int
		LogTelemetry("RemoveGroupLeaderMarker", COA_BandwidthTelemetryManager.EstimateSize_Int());
		
		#ifdef WORKBENCH
		RpcDo_RemoveGroupLeaderMarker(playerId);
		#else
		Rpc(RpcDo_RemoveGroupLeaderMarker, playerId);
		#endif
	}
	
	//------------------------------------------------------------------------------------------------
	void ClearAllGroupLeaderMarkers()
	{
		// Telemetry: no parameters
		LogTelemetry("ClearAllGroupLeaderMarkers", 0);
		
		#ifdef WORKBENCH
		RpcDo_ClearAllGroupLeaderMarkers();
		#else
		Rpc(RpcDo_ClearAllGroupLeaderMarkers);
		#endif
	}
	
	//------------------------------------------------------------------------------------------------
	void RequestGroupLeaderMarkerState()
	{
		// Telemetry: int
		LogTelemetry("RequestGroupLeaderMarkerState", COA_BandwidthTelemetryManager.EstimateSize_Int());
		
		#ifdef WORKBENCH
		RpcDo_RequestGroupLeaderMarkerState(SCR_PlayerController.GetLocalPlayerId());
		#else
		Rpc(RpcDo_RequestGroupLeaderMarkerState, SCR_PlayerController.GetLocalPlayerId());
		#endif
	}
	
	//------------------------------------------------------------------------------------------------
	void CreateGroupLeaderMarkerForPlayer(int targetPlayerId, int leaderPlayerId, string groupName)
	{
		// Telemetry: 2 ints + string
		int bytes = COA_BandwidthTelemetryManager.EstimateSize_Int() * 2;
		bytes += COA_BandwidthTelemetryManager.EstimateSize_String(groupName);
		LogTelemetry("CreateGroupLeaderMarkerForPlayer", bytes);
		
		#ifdef WORKBENCH
		RpcDo_CreateGroupLeaderMarkerForPlayer(targetPlayerId, leaderPlayerId, groupName);
		#else
		Rpc(RpcDo_CreateGroupLeaderMarkerForPlayer, targetPlayerId, leaderPlayerId, groupName);
		#endif
	}
	
	//------------------------------------------------------------------------------------------------
	void ForwardDeployUpdate(vector pos, int playerId)
	{
		Rpc(RpcDo_ForwardDeployUpdate, pos, playerId);
	}

	//------------------------------------------------------------------------------------------------
	void SpawnPointBlockChanged(int spawnPointID, bool block)
	{
		#ifdef WORKBENCH
		RpcDo_SpawnPointBlockChanged(spawnPointID, block);
		#else
		Rpc(RpcDo_SpawnPointBlockChanged, spawnPointID, block);
		#endif
	}
	
	//------------------------------------------------------------------------------------------------
	void BroadcastOutro(string winningFaction = "")
	{
		// An admin's End with result: its line always goes along, and its outcome is used when the
		// caller has none (Lobby-only, or CRF without a logged winner)
		string resultNote = m_sPendingOutroNote;
		if (winningFaction.IsEmpty())
			winningFaction = m_sPendingOutroOutcome;

		m_sPendingOutroOutcome = string.Empty;
		m_sPendingOutroNote = string.Empty;

		#ifdef WORKBENCH
		RpcDo_BroadcastOutro(winningFaction, resultNote);
		#else
		Rpc(RpcDo_BroadcastOutro, winningFaction, resultNote);
		#endif
	}

	//------------------------------------------------------------------------------------------------
	//! Server: remember the result an admin ended the mission with, for the outro that follows
	//! \param[in] outcome Faction key or COA_MissionResultHelper.DRAW
	//! \param[in] resultNote Optional result line, already sanitized
	void SetPendingOutroResult(string outcome, string resultNote)
	{
		m_sPendingOutroOutcome = outcome;
		m_sPendingOutroNote = resultNote;
	}

	//------------------------------------------------------------------------------------------------
	//! Safe start countdown sound for everyone: a tick with secondsLeft > 0, the end tone at 0 (game live)
	void SafestartCountdownCue(int secondsLeft)
	{
		LogTelemetry("SafestartCountdownCue", COA_BandwidthTelemetryManager.EstimateSize_Int());

		#ifdef WORKBENCH
		RpcDo_SafestartCountdownCue(secondsLeft);
		#else
		Rpc(RpcDo_SafestartCountdownCue, secondsLeft);
		#endif
	}
	
//=============================================================================================================================================================================================================================================================================================================================================================
//	 REPLICATION METHODS
//=============================================================================================================================================================================================================================================================================================================================================================

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	void RpcDo_PopUpNotification(float life, string titleText, string subtitleText, string sound, string titleTextParam1, string titleTextParam2)
	{
		if (!sound.IsEmpty())
			AudioSystem.PlaySound(sound);
	
		SCR_PopUpNotification.GetInstance().PopupMsg(string.Format(titleText, titleTextParam1, titleTextParam2), life, subtitleText);
	}


	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	void RpcDo_SendAdminMessage(string data, int playerID, bool ticketExists)
	{
		if (!SCR_Global.IsAdmin() && !m_PermissionManager.IsModerator())
			return;
		
		string playerName = GetGame().GetPlayerManager().GetPlayerName(playerID);
		SCR_ChatComponent chatComponent = GetLocalChatComponent();
		if (!chatComponent)
			return;

		// If it's an admin just show the message in chat
		if (SCR_Global.IsAdmin(playerID) || m_PermissionManager.IsModerator(playerID))
		{
			// Don't double show message
			if (GetGame().GetPlayerController().GetPlayerId() == playerID)
				return;
			
			chatComponent.ShowMessage(string.Format("Admin - %1: %2", playerName, data));
		} else {
			// Check if it's a new ticket and let admins know
			if (!ticketExists)
				chatComponent.ShowMessage(string.Format("%1 Has Created A Ticket", playerName));
			
			// Show the player's message in admin chat
			chatComponent.ShowMessage(string.Format("%1: %2", playerName, data));
		}
	}

	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	void RpcDo_GetOpenTickets(int playerID, array<int> tickets)
	{
		if (!IsLocalPlayer(playerID))
			return;
		
		// Check if the top menu is the admin menu
		MenuBase topMenu = GetGame().GetMenuManager().GetTopMenu();
		if (!topMenu)
			return;
			
		if (!topMenu.IsInherited(COA_AdminMenu))
			return;
			
		// Repopulate menu components
		COA_AdminMenu adminMenu = COA_AdminMenu.Cast(topMenu);
		if (adminMenu.GetCurrentOpenTab() == "Tickets")
		{
			adminMenu.PopulateOpenTicketList(tickets);
		}
		
	}

	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	void RpcDo_GetTicketMessages(int playerID, array<ref COA_TicketMessageData> messages)
	{
		if (!IsLocalPlayer(playerID))
			return;
		
		// Check if the top menu is the admin menu
		MenuBase topMenu = GetGame().GetMenuManager().GetTopMenu();
		if (!topMenu)
			return;
			
		if (!topMenu.IsInherited(COA_AdminMenu))
			return;
			
		// Repopulate menu components
		COA_AdminMenu adminMenu = COA_AdminMenu.Cast(topMenu);
		if (adminMenu.GetCurrentOpenTab() == "Tickets")
		{
			adminMenu.PopulateTicketMessages(messages);
		}
	}

	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	void RpcDo_LogAdminAction(string data, int playerId, bool sendToPlayer, COA_EAdminLogLevel level)
	{

		SCR_ChatComponent chatComponent = GetLocalChatComponent();
			if (!chatComponent)
				return;

		// Add the log to the admin menu logs
		if (SCR_Global.IsAdmin() || m_PermissionManager.IsModerator())
		{
			m_AdminMenuManager.StoreAdminLogs(data, level);

			if (level == COA_EAdminLogLevel.High)
				chatComponent.ShowMessage(data);
		}

		// Only send the log to target player if required
		if (sendToPlayer)
		{
			if (!IsLocalPlayer(playerId))
				return;

			// Show the target player the log messages
			chatComponent.ShowMessage(data);
		}
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	void RpcDo_ReplyAdminMessage(string data, int playerId, int adminID, bool logAction)
	{
		if (logAction)
			LogAdminAction(string.Format("Reply to %1: %2",
				GetGame().GetPlayerManager().GetPlayerName(playerId), data),
				playerId,
				false,
				COA_EAdminLogLevel.Low);

		SCR_ChatComponent chatComponent = GetLocalChatComponent();
		if (!chatComponent)
			return;

		// Show the reply to other admins/mods too, so ticket responses stay visible to the whole team
		if ((SCR_Global.IsAdmin() || m_PermissionManager.IsModerator()) && !IsLocalPlayer(playerId))
			chatComponent.ShowMessage(string.Format("Reply to %1: %2", GetGame().GetPlayerManager().GetPlayerName(playerId), data));

		if (!IsLocalPlayer(playerId))
			return;

		chatComponent.ShowMessage(string.Format("Admin: %1", data));
	}

	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	void RpcDo_CloseAdminTicket(int ticketID, int adminID, bool logAction)
	{
		string adminName = GetGame().GetPlayerManager().GetPlayerName(adminID);
		string playerName = GetGame().GetPlayerManager().GetPlayerName(ticketID);
		
		if (logAction)
			LogAdminAction(string.Format("%1 Closed %2's Ticket", adminName, playerName), -1, false, COA_EAdminLogLevel.Low);
		
		if (!SCR_Global.IsAdmin() && !m_PermissionManager.IsModerator())
			return;
		
		SCR_ChatComponent chatComponent = GetLocalChatComponent();
		if (!chatComponent)
			return;
		
		// Display an admin closed a ticket
		chatComponent.ShowMessage(string.Format("%1 Closed %2's Ticket", adminName, playerName));
	}

	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	void RpcDo_NotifiyTicketAssigned(int ticketID, int adminID, bool logAction)
	{
		string adminName = GetGame().GetPlayerManager().GetPlayerName(adminID);
		string playerName = GetGame().GetPlayerManager().GetPlayerName(ticketID);
		
		if (logAction)
			LogAdminAction(string.Format("%1 Assigned To %2's Ticket", adminName, playerName), -1, false, COA_EAdminLogLevel.Low);
		
		if (!SCR_Global.IsAdmin() && !m_PermissionManager.IsModerator())
			return;
		
		SCR_ChatComponent chatComponent = GetLocalChatComponent();
		if (!chatComponent)
			return;

		// Display an admin assigned them self to the ticket
		chatComponent.ShowMessage(string.Format("%1 Assigned To %2's Ticket", adminName, playerName));
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	void RpcDo_RefreshAdminMenuLists()
	{
		if (!SCR_Global.IsAdmin() && !m_PermissionManager.IsModerator())
			return;
		
		m_AdminMenuManager.GetInstance().RefreshLists();
	}
	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	void RpcDo_Closemap(int playerId)
	{	
		// Check if this close is for this specific player
		if (playerId != -1 && !IsLocalPlayer(playerId))
			return;
		
		// Close the map if open
		MenuBase topMenu = GetGame().GetMenuManager().GetTopMenu();
		if (topMenu)
			if (topMenu.IsInherited(SCR_MapMenuUI))
				topMenu.Close();
	}

	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	void RpcDo_HolsterGun(int playerId)
	{	
		// Check if this holster is for this specific player
		if (playerId != -1 && !IsLocalPlayer(playerId))
			return;
		
		IEntity controlledEntity = GetGame().GetPlayerController().GetControlledEntity();
		if (!controlledEntity)
			return;
		
		CharacterControllerComponent characterController = CharacterControllerComponent.Cast(controlledEntity.FindComponent(CharacterControllerComponent));
		if (!characterController)
			return;

		// Force player to holster gun
		characterController.SelectWeapon(null);
	}
	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	void RpcDo_Deny(int playerId, int requestId)
	{
		if (!IsLocalPlayer(playerId))
			return;

		COA_SpectatorMenu specMenu = COA_SpectatorMenu.Cast(GetGame().GetMenuManager().GetTopMenu());
		if (!specMenu)
			return;

		// Find and mark the request for deletion
		foreach (Widget request : specMenu.m_aRequest)
		{
			COA_ListBoxElementComponent comp = COA_ListBoxElementComponent.Cast(request.FindHandler(COA_ListBoxElementComponent));
			if (!comp)
				continue;

			if (requestId == comp.m_iPlayerId)
			{
				comp.GetAccept().m_OnClicked.Clear();
				comp.GetDeny().m_OnClicked.Clear();
				comp.m_bDeleteRequest = true;
				return;
			}
		}
	}

	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	void RpcDo_NotifyRequestAccepted(int requesterId)
	{
		if (!IsLocalPlayer(requesterId))
			return;
			
		// Play acceptance sound using UI sound system - more reliable
		SCR_UISoundEntity.SoundEvent(SCR_SoundEvent.SOUND_DEPLOYED_RADIO_ENTER_ZONE);
		
		// Show notification - PERFORMANCE OPTIMIZATION: cache GetInstance()
		SCR_PopUpNotification popupNotification = SCR_PopUpNotification.GetInstance();
		if (popupNotification)
			popupNotification.PopupMsg("Request Accepted", 3.0);
	}	

	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	void RpcDo_NotifyRequestDenied(int requesterId)
	{
		if (!IsLocalPlayer(requesterId))
			return;
			
		// Play denial sound using UI sound system - more reliable
		SCR_UISoundEntity.SoundEvent(SCR_SoundEvent.SOUND_INV_DROP_ERROR);
		
		// Show notification - PERFORMANCE OPTIMIZATION: cache GetInstance()
		SCR_PopUpNotification popupNotification = SCR_PopUpNotification.GetInstance();
		if (popupNotification)
			popupNotification.PopupMsg("Request Denied", 3.0);
	}	

	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	void RpcDo_NotifyChannelJoinRequest(int targetPlayerId, int requesterId, int channel)
	{
		int localPlayerId = SCR_PlayerController.GetLocalPlayerId();
		Print(string.Format("[VON] RpcDo_NotifyChannelJoinRequest received: targetPlayerId=%1, requesterId=%2, channel=%3, localPlayerId=%4", targetPlayerId, requesterId, channel, localPlayerId), LogLevel.NORMAL);
		
		// Only show the request popup for the intended recipient (channel creator)
		if (!IsLocalPlayer(targetPlayerId))
		{
			Print(string.Format("[VON] Not target player, ignoring request (target=%1, local=%2)", targetPlayerId, localPlayerId), LogLevel.NORMAL);
			return;
		}

		Print(string.Format("[VON] Processing join request for local player (channel creator)"), LogLevel.NORMAL);

		// Check if spectator menu is available
		MenuBase topMenu = GetGame().GetMenuManager().GetTopMenu();
		Print(string.Format("[VON] Top menu: %1", topMenu), LogLevel.NORMAL);

		// Try to get the spectator menu with retry logic
		COA_SpectatorMenu specMenu = COA_SpectatorMenu.Cast(topMenu);
		if (!specMenu)
		{
			Print(string.Format("[VON] Spectator menu not available (topMenu=%1), retrying in 100ms", topMenu), LogLevel.NORMAL);
			// If spectator menu isn't available immediately, try again after a short delay
			GetGame().GetCallqueue().CallLater(RpcDo_NotifyChannelJoinRequest, 100, false, targetPlayerId, requesterId, channel);
			return;
		}
		
		Print(string.Format("[VON] Found spectator menu: %1", specMenu), LogLevel.NORMAL);
		
		// Find the Requests widget container
		Widget requestsContainer = specMenu.m_wRoot.FindAnyWidget("Requests");
		if (!requestsContainer)
		{
			Print(string.Format("[VON] Requests container not found, skipping request"), LogLevel.WARNING);
			return;
		}
			
		// Create request widget
		Widget compWidget = GetGame().GetWorkspace().CreateWidgets(
			"{49490337615BA9B8}UI/Listbox/VONChannelRequestListBox.layout",
			requestsContainer
		);
		
		if (!compWidget)
		{
			Print(string.Format("[VON] Failed to create request widget"), LogLevel.ERROR);
			return;
		}
		
		specMenu.m_aRequest.Insert(compWidget);
		
		// Configure the request component
		COA_ListBoxElementComponent comp = COA_ListBoxElementComponent.Cast(compWidget.FindHandler(COA_ListBoxElementComponent));
		if (!comp)
		{
			Print(string.Format("[VON] Failed to get list box component"), LogLevel.ERROR);
			return;
		}
			
		comp.m_iPlayerId = requesterId;
		comp.m_iChannelId = channel;
		comp.GetAccept().m_OnClicked.Insert(m_MenuManager.Accept);
		comp.GetDeny().m_OnClicked.Insert(m_MenuManager.Deny);
		
		// Get requester's name for the popup
		string requesterName = GetGame().GetPlayerManager().GetPlayerName(requesterId);
		comp.SetPlayerText(requesterName + " requested to join");

		Print(string.Format("[VON] Successfully created join request popup for %1", requesterName), LogLevel.NORMAL);
	}


	//------------------------------------------------------------------------------------------------
	//! Client handler for UpdatePlayerChannelDelta - just forwards to COA_MenuManager's invoker so
	//! any open COA_SpectatorMenu can patch its VON channel rows surgically.
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	void RpcDo_UpdatePlayerChannelDelta(int playerId, int newChannelIndex, int oldChannelIndex)
	{
		COA_MenuManager menuManager = COA_MenuManager.GetInstance();
		if (menuManager)
			menuManager.GetOnPlayerChannelChanged().Invoke(playerId, newChannelIndex, oldChannelIndex);
	}


	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	void RpcDo_MoveSpecCamToSlot(vector slotPos, int targetPlayerId)
	{		
		if (!IsLocalPlayer(targetPlayerId))
			return;
		
		// Get the current camera
		SCR_ManualCamera camera = SCR_ManualCamera.Cast(GetGame().GetCameraManager().CurrentCamera());
		if (!camera)
			return;

		// Find the teleport component and use it to move the camera
		SCR_TeleportToCursorManualCameraComponent teleportComponent = SCR_TeleportToCursorManualCameraComponent.Cast(
			camera.FindCameraComponent(SCR_TeleportToCursorManualCameraComponent)
		);
		
		if (teleportComponent)
		{
			teleportComponent.TeleportCamera(slotPos, true, false);
		}
		
		// Try attach spec cam again
		MenuBase topMenu = GetGame().GetMenuManager().GetTopMenu();
		if (!topMenu)
			return;
			
		if (!topMenu.IsInherited(COA_SpectatorMenu))
			return;
			
		COA_SpectatorMenu spectatorMenu = COA_SpectatorMenu.Cast(topMenu);
		spectatorMenu.SelectSpec();
	}

	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	void RpcDo_UpdateSlotData(COA_SlotData slotData)
	{
		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		if (slottingManager)
			slottingManager.UpdateSlotDataClient(slotData);
	}

	
	//================================================================================================
	// SLOTTING DELTA UPDATE RPC HANDLERS
	// Client-side handlers for optimized field-specific updates
	//================================================================================================
	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	void RpcDo_UpdateSlotPlayerIdDelta(int slotId, int playerId)
	{
		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		if (!slottingManager)
			return;
		
		COA_SlotData slotData = slottingManager.GetSlotData(slotId);
		if (slotData)
		{
			slotData.SetSlotCurrentPlayerId(playerId);
			slotData.GetOnDataUpdate().Invoke();
			
			// Fire the targeted slot-change invoker so the slotting menu can do a
			// surgical in-place update instead of a full Clear+rebuild.
			// AAR/Spectator also subscribe to this invoker for their own UpdateSlots call.
			slottingManager.NotifySlotPlayerIdChanged(slotId);
		}
	}

	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	void RpcDo_UpdateSlotCharacterDelta(int slotId, RplId characterId)
	{
		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		if (!slottingManager)
			return;
		
		COA_SlotData slotData = slottingManager.GetSlotData(slotId);
		if (slotData)
		{
			slotData.SetSlotCurrentCharacter(characterId);
			slotData.GetOnDataUpdate().Invoke();
			
			// Trigger global slotting update for UI refresh
			ScriptInvoker invoker = slottingManager.GetOnSlottingUpdate();
			if (invoker)
				invoker.Invoke();
		}
	}

	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	void RpcDo_UpdateSlotGroupDelta(int slotId, RplId groupId)
	{
		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		if (!slottingManager)
			return;
		
		COA_SlotData slotData = slottingManager.GetSlotData(slotId);
		if (slotData)
		{
			slotData.SetSlotCurrentGroup(groupId);
			slotData.GetOnDataUpdate().Invoke();
			
			// Trigger global slotting update for UI refresh
			ScriptInvoker invoker = slottingManager.GetOnSlottingUpdate();
			if (invoker)
				invoker.Invoke();
		}
	}

	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	void RpcDo_UpdateSlotRoleDelta(int slotId, COA_EGearRole role)
	{
		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		if (!slottingManager)
			return;
		
		COA_SlotData slotData = slottingManager.GetSlotData(slotId);
		if (slotData)
		{
			slotData.SetSlotRole(role);
			slotData.GetOnDataUpdate().Invoke();
			
			// Trigger global slotting update for UI refresh
			ScriptInvoker invoker = slottingManager.GetOnSlottingUpdate();
			if (invoker)
				invoker.Invoke();
		}
	}

	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	void RpcDo_UpdateSlotLockedDelta(int slotId, bool isLocked)
	{
		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		if (!slottingManager)
			return;
		
		COA_SlotData slotData = slottingManager.GetSlotData(slotId);
		if (slotData)
		{
			slotData.SetIsLockedSlot(isLocked);
			slotData.GetOnDataUpdate().Invoke();
			
			// Trigger global slotting update for UI refresh
			ScriptInvoker invoker = slottingManager.GetOnSlottingUpdate();
			if (invoker)
				invoker.Invoke();
		}
	}

	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	void RpcDo_UpdateSlotDeathDelta(int slotId, bool isDead)
	{
		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		if (!slottingManager)
			return;

		COA_SlotData slotData = slottingManager.GetSlotData(slotId);
		if (slotData)
		{
			slotData.SetIsDeadSlot(isDead);
			slotData.GetOnDataUpdate().Invoke();

			// Trigger global slotting update for UI refresh
			ScriptInvoker invoker = slottingManager.GetOnSlottingUpdate();
			if (invoker)
				invoker.Invoke();
		}
	}


	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	void RpcDo_UpdateSlotRespawnsRemainingDelta(int slotId, int remaining)
	{
		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		if (!slottingManager)
			return;

		COA_SlotData slotData = slottingManager.GetSlotData(slotId);
		if (slotData)
		{
			slotData.SetSlotRespawnsRemaining(remaining);
			slotData.GetOnDataUpdate().Invoke();

			// Trigger global slotting update for UI refresh
			ScriptInvoker invoker = slottingManager.GetOnSlottingUpdate();
			if (invoker)
				invoker.Invoke();
		}
	}

	
	//------------------------------------------------------------------------------------------------
	//! Client handler: cache the killer name in the victim slot's data for spectator display.
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	void RpcDo_UpdateSlotKillerNameDelta(int slotId, string killerName)
	{
		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		if (!slottingManager)
			return;
		
		COA_SlotData slotData = slottingManager.GetSlotData(slotId);
		if (slotData)
			slotData.SetKillerName(killerName);
	}

	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	void RpcDo_UpdateSlotIntFieldDelta(int slotId, int field, int value)
	{
		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		if (!slottingManager)
			return;

		COA_SlotData slotData = slottingManager.GetSlotData(slotId);
		if (!slotData)
			return;

		switch (field)
		{
			case COA_ESlotUpdateField.ROLL_FLAGS: slotData.SetRollFlags(value); break;
			case COA_ESlotUpdateField.ORDER: slotData.SetSlotOrder(value); break;
			case COA_ESlotUpdateField.COLOR_OVERRIDE: slotData.SetColorOverride(value); break;
		}

		slotData.GetOnDataUpdate().Invoke();
		slottingManager.GetOnSlottingUpdate().Invoke();
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	void RpcDo_UpdateSlotRollFlagsBatch(array<int> slotIds, array<int> flags)
	{
		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		if (!slottingManager || !slotIds || !flags || slotIds.Count() != flags.Count())
			return;

		foreach (int i, int slotId : slotIds)
		{
			COA_SlotData slotData = slottingManager.GetSlotData(slotId);
			if (!slotData)
				continue;

			slotData.SetRollFlags(flags[i]);
			slotData.GetOnDataUpdate().Invoke();
		}

		slottingManager.GetOnSlottingUpdate().Invoke();
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	void RpcDo_UpdateRollSignUp(int playerId, int kind, int target, bool joined)
	{
		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		if (slottingManager)
			slottingManager.SetRollSignUpLocal(playerId, kind, target, joined);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	void RpcDo_UpdateSquadRolled(int groupId, bool rolled)
	{
		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		if (slottingManager)
			slottingManager.SetSquadRolledLocal(groupId, rolled);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	void RpcDo_AddSquadCallsign(int faction, int index, string callsign)
	{
		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		if (slottingManager)
			slottingManager.ApplySquadCallsign(faction, index, callsign);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	void RpcDo_UpdateSquadOrder(int faction, array<int> groupIds)
	{
		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		if (slottingManager)
			slottingManager.SetSquadOrderLocal(faction, groupIds);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	void RpcDo_RemoveSlot(int slotId)
	{
		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		if (slottingManager)
			slottingManager.RemoveSlotClient(slotId);
	}

	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	void RpcDo_UpdateSpawnPointData(COA_SpawnPointData spawnPointData)
	{
		COA_RespawnManager respawnManager = COA_RespawnManager.GetInstance();
		if (respawnManager)
			respawnManager.UpdateSpawnPointDataClient(spawnPointData);
	}

	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	void RpcDo_RemoveSpawnPoint(int spawnPointId)
	{
		COA_RespawnManager respawnManager = COA_RespawnManager.GetInstance();
		if (respawnManager)
			respawnManager.RemoveSpawnPointClient(spawnPointId);
	}

	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	void RpcDo_NotifySlottingPhaseChanged()
	{
		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		if (!slottingManager)
			return;
		
		// Trigger global slotting update for UI refresh
		ScriptInvoker invoker = slottingManager.GetOnSlottingUpdate();
		if (invoker)
			invoker.Invoke();
		
		Print("[COA_RplBroadcastManager] Slotting phase changed - UI updated", LogLevel.VERBOSE);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	void RpcDo_SendRespawnScreen(int playerId)
	{
		if (!IsLocalPlayer(playerId))
			return;

		// Close any open menus
		MenuBase topMenu = GetGame().GetMenuManager().GetTopMenu();
		if (topMenu)
		{
			topMenu.Close();
		}

		GetGame().GetMenuManager().CloseAllMenus();

		// Open respawn menu
		GetGame().GetMenuManager().OpenMenu(ChimeraMenuPreset.COA_RespawnMenu);

		// Set up respawn timers
		m_RespawnManager.m_iLocalTimeToRespawn = m_RespawnManager.m_iCurrentTimeToRespawn;
		m_RespawnManager.m_fRespawnTimer = m_RespawnManager.GetCurrentWaveTimer();
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	void RpcDo_BroadcastSpectatorDamageReport(int victimPlayerId, int attackerPlayerId, float damageValue, float rangeMeters, bool fatal, int worldTime, string packedData)
	{
		array<string> parts = {};
		packedData.Split("|", parts, false);

		string victimName = GetSpectatorDamageReportPart(parts, 0, "Unknown");
		string attackerName = GetSpectatorDamageReportPart(parts, 1, "Environment");
		string damageType = GetSpectatorDamageReportPart(parts, 2, "Unknown");
		string hitZone = GetSpectatorDamageReportPart(parts, 3, "Unknown");
		string bodyRegion = GetSpectatorDamageReportPart(parts, 4, "Unknown");
		string weaponName = GetSpectatorDamageReportPart(parts, 5, "");

		COA_SpectatorDamageReportStore.InsertEvent(victimPlayerId, victimName, attackerPlayerId, attackerName, damageValue, rangeMeters, damageType, hitZone, bodyRegion, fatal, worldTime, weaponName);

		COA_SpectatorMenu spectatorMenu = COA_SpectatorMenu.Cast(GetGame().GetMenuManager().GetTopMenu());
		if (spectatorMenu)
			spectatorMenu.RefreshDamageReport();

		if (fatal)
			COA_KilledByCard.OnFatalEvent(victimPlayerId);
	}


	//------------------------------------------------------------------------------------------------
	//! Server: a grenade was thrown - clients follow it for the spectator (COA_GrenadeTracker)
	void BroadcastGrenadeThrown(RplId grenadeId, int grenadeType, string factionKey)
	{
		#ifdef WORKBENCH
		RpcDo_BroadcastGrenadeThrown(grenadeId, grenadeType, factionKey);
		#else
		Rpc(RpcDo_BroadcastGrenadeThrown, grenadeId, grenadeType, factionKey);
		#endif
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	void RpcDo_BroadcastGrenadeThrown(RplId grenadeId, int grenadeType, string factionKey)
	{
		COA_GrenadeTracker tracker = COA_GrenadeTracker.GetInstance();
		if (tracker)
			tracker.ReceiveThrown(grenadeId, grenadeType, factionKey);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	void RpcDo_MarkSpectatorDamageReportFatal(int victimPlayerId)
	{
		COA_SpectatorDamageReportStore.MarkLatestVictimEventFatal(victimPlayerId);

		COA_SpectatorMenu spectatorMenu = COA_SpectatorMenu.Cast(GetGame().GetMenuManager().GetTopMenu());
		if (spectatorMenu)
			spectatorMenu.RefreshDamageReport();

		COA_KilledByCard.OnFatalEvent(victimPlayerId);
	}
	
	//------------------------------------------------------------------------------------------------
	// FactionManager: Update SR channels on all clients
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	void RpcDo_UpdateFactionChannelsSR(string factionId, array<string> channels)
	{
		SCR_FactionManager factionManager = SCR_FactionManager.Cast(GetGame().GetFactionManager());
		if (factionManager)
			factionManager.UpdateChannelsSRClient(factionId, channels);
	}

	
	//------------------------------------------------------------------------------------------------
	// FactionManager: Update LR channels on all clients
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	void RpcDo_UpdateFactionChannelsLR(string factionId, array<string> channels)
	{
		SCR_FactionManager factionManager = SCR_FactionManager.Cast(GetGame().GetFactionManager());
		if (factionManager)
			factionManager.UpdateChannelsLRClient(factionId, channels);
	}
	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	void RpcDo_TeleportPlayers(int playerId1, int playerId2, vector player2Origin, bool logAction)
	{
		if (logAction)
		{
			string player1Name = GetGame().GetPlayerManager().GetPlayerName(playerId1);
			string player2Name = GetGame().GetPlayerManager().GetPlayerName(playerId2);
			LogAdminAction(string.Format("%1 Was Teleported To %2", player1Name, player2Name), playerId1, true, COA_EAdminLogLevel.Medium);
		}
		
		if (!IsLocalPlayer(playerId1))
			return;
	
		// Find a safe spot near the destination
		vector finalSpawnLocation = vector.Zero;
		SCR_WorldTools.FindEmptyTerrainPosition(finalSpawnLocation, player2Origin, 3);
		
		// Perform the teleportation
		SCR_Global.TeleportLocalPlayer(finalSpawnLocation, SCR_EPlayerTeleportedReason.FAST_TRAVEL);
	}


	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	void RpcDo_SendHint(string data, int playerId, string factionKey)
	{
		// Check if this hint is for this specific player
		if (playerId != -1 && !IsLocalPlayer(playerId))
			return;
		
		// Check player faction — if no faction is set yet (e.g. Workbench startup)
		// only skip the hint when a specific faction filter was requested.
		SCR_Faction localFaction = SCR_Faction.Cast(SCR_FactionManager.SGetLocalPlayerFaction());

		// Check if hint is for specific faction
		if (!factionKey.IsEmpty())
		{
			if (!localFaction || localFaction.GetFactionKey() != factionKey)
				return;
		}

		ShowLocalHint(data, 8000);
	}

	//------------------------------------------------------------------------------------------------
	//! Shows a hint on this machine only, replacing the one up now. "[Title] text" sets the card's title.
	void ShowLocalHint(string data, float durationMs)
	{
		// Create hint widget
		Widget widget = GetGame().GetWorkspace().CreateWidgets("{43FC66BA3D85E9C7}UI/layouts/Hint/hint.layout");
		if (!widget)
			return;
		
		// Update player controller with hint
		COA_PlayerControllerManager playerControllerComp = COA_PlayerControllerManager.GetInstance();
		if (!playerControllerComp)
		{
			delete widget;
			return;
		}

		if (playerControllerComp.m_wSavedHintWidget)
		{
			COA_Hint previousHint = COA_Hint.Cast(playerControllerComp.m_wSavedHintWidget.FindHandler(COA_Hint));
			if (previousHint)
				previousHint.DestroyHint();
			else
				delete playerControllerComp.m_wSavedHintWidget;
		}

		playerControllerComp.m_wSavedHintWidget = widget;

		// Display the hint
		COA_Hint hint = COA_Hint.Cast(widget.FindHandler(COA_Hint));
		if (!hint)
		{
			playerControllerComp.m_wSavedHintWidget = null;
			delete widget;
			return;
		}

		hint.ShowHint(data, durationMs);
	}	

	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	void RpcDo_InitilizePlayerBroadcast(int playerId, RplId playerCharID)
	{
		if (!IsLocalPlayer(playerId))
			return;

		COA_PlayerControllerManager.GetInstance().InitilizePlayerClient(playerCharID);
	}
	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	void RpcDo_CreateGroupLeaderMarker(int playerId, string groupName)
	{
		COA_GroupLeaderMarkerManager markerManager = COA_GroupLeaderMarkerManager.GetInstance();
		if (markerManager)
		{
			markerManager.CreateMarkerForPlayerRPC(playerId, groupName);
		}
	}
	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	void RpcDo_RemoveGroupLeaderMarker(int playerId)
	{
		COA_GroupLeaderMarkerManager markerManager = COA_GroupLeaderMarkerManager.GetInstance();
		if (markerManager)
		{
			markerManager.RemoveMarkerForPlayerRPC(playerId);
		}
	}
	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	void RpcDo_ClearAllGroupLeaderMarkers()
	{
		COA_GroupLeaderMarkerManager markerManager = COA_GroupLeaderMarkerManager.GetInstance();
		if (markerManager)
		{
			markerManager.ClearAllMarkersRPC();
		}
	}
	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	void RpcDo_RequestGroupLeaderMarkerState(int requestingPlayerId)
	{
		COA_GroupLeaderMarkerManager markerManager = COA_GroupLeaderMarkerManager.GetInstance();
		if (markerManager)
		{
			markerManager.SendCurrentStateToClient(requestingPlayerId);
		}
	}
	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	void RpcDo_CreateGroupLeaderMarkerForPlayer(int targetPlayerId, int leaderPlayerId, string groupName)
	{
		// Only create marker for the target player
		if (SCR_PlayerController.GetLocalPlayerId() != targetPlayerId)
			return;
		
		COA_GroupLeaderMarkerManager markerManager = COA_GroupLeaderMarkerManager.GetInstance();
		if (markerManager)
		{
			markerManager.CreateMarkerForPlayerRPC(leaderPlayerId, groupName);
		}
	}
	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	void RpcDo_ForwardDeployUpdate(vector pos, int playerId)
	{
		if (SCR_PlayerController.GetLocalPlayerId() != playerId)
			return;
		
		SCR_Global.TeleportPlayer(playerId, pos, SCR_EPlayerTeleportedReason.NONE);
		
		if (COA_BorderCheckSystem.GetInstance())
			GetGame().GetCallqueue().CallLater(COA_BorderCheckSystem.GetInstance().ForceStopTimer, 1250, false);// Force the border timer off after the maximum time has elapsed for it to detect we left the zone
		
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	void RpcDo_SpawnPointBlockChanged(int spawnPointID, bool block)
	{
		COA_SpawnPointData spawnPoint = m_RespawnManager.GetInstance().GetSpawnPoint(spawnPointID);
		if (!spawnPoint)
			return;

		spawnPoint.SetSpawnPointBlocked(block);
		
		m_RespawnManager.ForceSpawnPointsUpdated();
	}
	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	void RpcDo_BroadcastOutro(string winningFaction, string resultNote)
	{
		m_sOutroWinningFaction = winningFaction;
		m_sOutroResultNote = resultNote;
		AudioSystem.PlaySound("{3D7F63CCD32B2F17}Sounds/Intro/outroCrescendo.wav");
		GetGame().GetCallqueue().CallLater(OpenOutro, 2831, false);
	}

	//------------------------------------------------------------------------------------------------
	//! The vanilla respawn countdown sounds - players already know them as "deploying in..."
	//! The tick's volume comes from UI_Respawn.sig: it fades in from silent at maxCountdownValue to full at 0,
	//! with both inputs clamped to 10. Fed the seconds left, every tick from 10 seconds up was silent and
	//! the rest barely audible - so every tick is sent as 0 of 10, full volume.
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	void RpcDo_SafestartCountdownCue(int secondsLeft)
	{
		if (secondsLeft <= 0)
		{
			SCR_UISoundEntity.SoundEvent(SCR_SoundEvent.SOUND_RESPAWN_COUNTDOWN_END);
			return;
		}

		SCR_UISoundEntity.SetSignalValueStr("countdownValue", 0);
		SCR_UISoundEntity.SetSignalValueStr("maxCountdownValue", 10);
		SCR_UISoundEntity.SoundEvent(SCR_SoundEvent.SOUND_RESPAWN_COUNTDOWN);
	}
	
	//------------------------------------------------------------------------------------------------
	void OpenOutro()
	{
		GetGame().GetMenuManager().OpenMenu(ChimeraMenuPreset.COA_Outro);
	}

//=============================================================================================================================================================================================================================================================================================================================================================
//	 STATIC ACCESSORS
//=============================================================================================================================================================================================================================================================================================================================================================

	protected static COA_RplBroadcastManager m_sInstance;
	void COA_RplBroadcastManager(IEntityComponentSource src, IEntity ent, IEntity parent)
	{
		m_sInstance = this;
	}

	//------------------------------------------------------------------------------------------------
	void ~COA_RplBroadcastManager()
	{
		if (m_sInstance == this)
			m_sInstance = null;
	}

	//------------------------------------------------------------------------------------------------
	static COA_RplBroadcastManager GetInstance()
	{
		return m_sInstance;
	}
};
