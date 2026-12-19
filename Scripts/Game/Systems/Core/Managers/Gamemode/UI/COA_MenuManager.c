class COA_MenuManagerClass : ScriptComponentClass {}

class COA_MenuManager : ScriptComponent
{	
	
//=============================================================================================================================================================================================================================================================================================================================================================
//	 VARIABLE
//=============================================================================================================================================================================================================================================================================================================================================================
	
	[RplProp()]
	ref array<string> m_aVONChannels = {"Deafen|", "Global|"};

	[RplProp()]
	int m_iChannelChanges = 0;
	
	ref array<int> m_aPlayersTalking = {};

	// Constants for better readability
	private const string CHANNEL_SEPARATOR = "|";
	private const string PLAYER_SEPARATOR = ",";
	private const int DEFAULT_CHANNEL_COUNT = 2; // Deafen and Global

	// Side channels ("BLUFOR Side", ...) belong to one faction: only its players may join them, and
	// they stay listed while empty. Recognised by name - see GetFactionChannelName.
	protected static const string FACTION_CHANNEL_SUFFIX = " Side";
	protected static const ref array<string> FACTION_KEYS = {"BLUFOR", "OPFOR", "INDFOR", "CIV"};

	// Fired client-side (via COA_RplBroadcastManager.RpcDo_UpdatePlayerChannelDelta) whenever a
	// single player moves between channels, so the spectator menu can patch just the affected rows
	// instead of reparsing/rebuilding the whole VON channel list.
	protected ref ScriptInvoker m_OnPlayerChannelChanged = new ScriptInvoker();
	ScriptInvoker GetOnPlayerChannelChanged()
	{
		return m_OnPlayerChannelChanged;
	}
	
//=============================================================================================================================================================================================================================================================================================================================================================
//	 CHANNEL MANAGEMENT
//=============================================================================================================================================================================================================================================================================================================================================================
	
	//------------------------------------------------------------------------------------------------
	void SetChannel(int index, string inputString, bool channelCreation)
	{
		if (index < 0 || index >= m_aVONChannels.Count())
			return;
			
		// Update the channel in the array
		m_aVONChannels.Set(index, inputString);
		
		// If this is not a channel creation operation, perform cleanup
		if (!channelCreation)
			CleanupEmptyChannels();
		
		// Increment change counter and notify replication
		m_iChannelChanges++;
		Replication.BumpMe();
	}
	
	//------------------------------------------------------------------------------------------------
	// Remove empty non-default channels
	private void CleanupEmptyChannels()
	{
		// Iterate in reverse to safely remove items
		for (int i = m_aVONChannels.Count() - 1; i >= DEFAULT_CHANNEL_COUNT; i--)
		{
			array<string> channelSplit = SplitChannel(m_aVONChannels[i]);

			// Side channels stay available to their faction while empty
			if (!GetFactionChannelOwner(m_aVONChannels[i]).IsEmpty())
				continue;
			
			// If channel has no players, remove it
			if (channelSplit.Count() == 1)
			{
				m_aVONChannels.RemoveOrdered(i);
			}
		}
	}

	//------------------------------------------------------------------------------------------------
	bool IsPlayerInAnyChannel(int playerId, out int channelId)
	{
		channelId = -1;
		string playerIdStr = playerId.ToString();
		
		for (int i = 0; i < m_aVONChannels.Count(); i++)
		{
			array<string> channelSplit = SplitChannel(m_aVONChannels[i]);
			
			// Skip channels with no player data
			if (channelSplit.Count() <= 1)
				continue;
			
			array<string> players = GetPlayersFromChannel(channelSplit);
			
			if (players.Contains(playerIdStr))
			{
				channelId = i;
				return true;
			}
		}
		
		return false;
	}

	//------------------------------------------------------------------------------------------------
	//! Moves a player into channelIndex, leaving whatever channel they were previously in (if any).
	//! Adds to the target channel FIRST, then removes from the old one, rather than the reverse -
	//! removing first can trigger CleanupEmptyChannels() (via SetChannel), which deletes array
	//! entries and shifts every later index down. If that happened before we'd read channelIndex,
	//! a shifted channelIndex could silently add the player to the wrong channel (or go out of
	//! bounds) whenever the channel being left sits earlier in the array than the target - e.g.
	//! switching directly from one private room to a later one. Doing the target write first means
	//! channelIndex is only ever used while still guaranteed valid by the bounds check above.
	void AddPlayerToChannel(int playerId, int channelIndex, bool channelCreation)
	{
		if (channelIndex < 0 || channelIndex >= m_aVONChannels.Count())
			return;

		// Capture the player's current channel (if any) before mutating anything. A Set() call
		// doesn't reorder the array, so this index stays valid through the "add" step below.
		int previousChannelIndex;
		bool wasInChannel = IsPlayerInAnyChannel(playerId, previousChannelIndex);

		// Add to the target channel first, while channelIndex is still guaranteed valid.
		array<string> channelSplit = SplitChannel(m_aVONChannels[channelIndex]);
		array<string> players = GetPlayersFromChannel(channelSplit);

		if (!players.Contains(playerId.ToString()))
			players.Insert(playerId.ToString());

		m_aVONChannels.Set(channelIndex, UpdateChannelWithPlayers(channelSplit, players));

		// Then remove them from wherever they were before (if different) - safe even if this
		// shrinks/reorders the array, since we're done touching channelIndex by this point.
		if (wasInChannel && previousChannelIndex != channelIndex)
		{
			array<string> oldSplit = SplitChannel(m_aVONChannels[previousChannelIndex]);
			array<string> oldPlayers = GetPlayersFromChannel(oldSplit);

			int oldPlayerIdx = oldPlayers.Find(playerId.ToString());
			if (oldPlayerIdx >= 0)
				oldPlayers.RemoveOrdered(oldPlayerIdx);

			m_aVONChannels.Set(previousChannelIndex, UpdateChannelWithPlayers(oldSplit, oldPlayers));
		}

		m_iChannelChanges++;
		Replication.BumpMe();

		// CleanupEmptyChannels() can remove the player's old (now-empty) channel outright, which
		// shifts every later channel's index down by one. Run it first and compare the count so we
		// know whether that happened before deciding whether a surgical notification is safe to send:
		// if indices shifted, the client's per-channel row tracking would be patching the wrong
		// channel, so we fall back to the existing m_iChannelChanges poll (full rebuild) instead.
		int channelCountBeforeCleanup = m_aVONChannels.Count();
		if (!channelCreation)
			CleanupEmptyChannels();

		if (m_aVONChannels.Count() == channelCountBeforeCleanup)
		{
			// No channel was removed, so channelIndex/previousChannelIndex are still accurate -
			// notify clients which specific player moved so the spectator menu can patch just the
			// affected rows. This is a pure notification - the actual channel-membership data is
			// already covered by the [RplProp] replication of m_aVONChannels above.
			int notifiedOldIndex = -1;
			if (wasInChannel)
				notifiedOldIndex = previousChannelIndex;
			COA_RplBroadcastManager.GetInstance().UpdatePlayerChannelDelta(playerId, channelIndex, notifiedOldIndex);
		}
	}

	//------------------------------------------------------------------------------------------------
	void RemovePlayerFromAnyChannel(int playerId, bool channelCreation)
	{
		// Find which channel the player is in
		int channelIndex;
		if (!IsPlayerInAnyChannel(playerId, channelIndex))
			return;
		
		// Get the channel parts
		array<string> channelSplit = SplitChannel(m_aVONChannels[channelIndex]);
		
		// Get the players in the channel
		array<string> players = GetPlayersFromChannel(channelSplit);
		
		// Remove the player from the list
		int playerIndex = players.Find(playerId.ToString());
		if (playerIndex >= 0)
		{
			players.RemoveOrdered(playerIndex);
		}
		
		// Update the channel string
		string updatedChannel = UpdateChannelWithPlayers(channelSplit, players);
		
		// Update the channel in the list
		SetChannel(channelIndex, updatedChannel, channelCreation);
	}

	//------------------------------------------------------------------------------------------------
	bool IsPlayerInChannel(int playerId, int index)
	{
		if (index < 0 || index >= m_aVONChannels.Count())
			return false;
			
		// Split the channel string
		array<string> channelSplit = SplitChannel(m_aVONChannels[index]);
		
		// Check if the channel has player data
		if (channelSplit.Count() == 1)
			return false;
		
		// Get the players in the channel
		array<string> players = GetPlayersFromChannel(channelSplit);
		
		// Check if the player is in the channel
		return players.Contains(playerId.ToString());
	}

	//------------------------------------------------------------------------------------------------
	int CreateChannel(string name, int playerId)
	{
		string channelString = name + CHANNEL_SEPARATOR;
		int index = m_aVONChannels.Insert(channelString);
		AddPlayerToChannel(playerId, index, true);
		m_iChannelChanges++;
		Replication.BumpMe();
		return index;
	}

	//------------------------------------------------------------------------------------------------
	//! Server: replace every custom channel at once - e.g. the per-group channels the AAR builds.
	//! Deafen and Global are always kept first; anyone not listed in a channel falls back to Global.
	//! One replication update for the whole set, instead of one per AddPlayerToChannel call.
	//! \param[in] channelNames display names, parallel to channelPlayers
	//! \param[in] channelPlayers player IDs for each channel
	//! \param[in] sideChannelFactions factions that get an (initially empty) side channel, listed right
	//! under Global
	void SetAllChannels(notnull array<string> channelNames, notnull array<ref array<int>> channelPlayers, array<FactionKey> sideChannelFactions = null)
	{
		if (!Replication.IsServer())
			return;

		m_aVONChannels.Clear();
		m_aVONChannels.Insert("Deafen" + CHANNEL_SEPARATOR);
		m_aVONChannels.Insert("Global" + CHANNEL_SEPARATOR);

		if (sideChannelFactions)
		{
			foreach (FactionKey factionKey : sideChannelFactions)
				m_aVONChannels.Insert(GetFactionChannelName(factionKey) + CHANNEL_SEPARATOR);
		}

		int count = channelNames.Count();
		if (channelPlayers.Count() < count)
			count = channelPlayers.Count();

		for (int i = 0; i < count; i++)
		{
			array<string> players = {};
			foreach (int playerId : channelPlayers[i])
				players.Insert(playerId.ToString());

			if (players.IsEmpty())
				continue;

			m_aVONChannels.Insert(SanitizeChannelName(channelNames[i]) + CHANNEL_SEPARATOR + SCR_StringHelper.Join(PLAYER_SEPARATOR, players));
		}

		m_iChannelChanges++;
		Replication.BumpMe();
	}

	//------------------------------------------------------------------------------------------------
	//! Server: drop every side channel (when the round leaves the AAR). Their members fall back to Global.
	void RemoveFactionChannels()
	{
		if (!Replication.IsServer())
			return;

		bool removed = false;
		for (int i = m_aVONChannels.Count() - 1; i >= DEFAULT_CHANNEL_COUNT; i--)
		{
			if (GetFactionChannelOwner(m_aVONChannels[i]).IsEmpty())
				continue;

			m_aVONChannels.RemoveOrdered(i);
			removed = true;
		}

		if (!removed)
			return;

		m_iChannelChanges++;
		Replication.BumpMe();
	}

	//------------------------------------------------------------------------------------------------
	static string GetFactionChannelName(FactionKey factionKey)
	{
		return factionKey + FACTION_CHANNEL_SUFFIX;
	}

	//------------------------------------------------------------------------------------------------
	//! Faction a side channel belongs to, or empty for any other channel
	//! \param[in] channel A channel's name, or its full "Name|id,id" entry
	static FactionKey GetFactionChannelOwner(string channel)
	{
		string channelName = channel;
		int separator = channel.IndexOf(CHANNEL_SEPARATOR);
		if (separator >= 0)
			channelName = channel.Substring(0, separator);

		foreach (string factionKey : FACTION_KEYS)
		{
			if (channelName == GetFactionChannelName(factionKey))
				return factionKey;
		}

		return string.Empty;
	}

	//------------------------------------------------------------------------------------------------
	//! Faction a channel (by index) is restricted to, or empty if anyone may join it
	FactionKey GetChannelFaction(int index)
	{
		if (index < 0 || index >= m_aVONChannels.Count())
			return string.Empty;

		return GetFactionChannelOwner(m_aVONChannels[index]);
	}

	//------------------------------------------------------------------------------------------------
	//! Strips characters that would break the "Name|id,id" channel format, or the "(PlayerID)"
	//! creator suffix that player-created channels use for join requests.
	static string SanitizeChannelName(string name)
	{
		string sanitized = name;
		sanitized.Replace(CHANNEL_SEPARATOR, "/");
		sanitized.Replace(PLAYER_SEPARATOR, " ");
		sanitized.Replace("(", "[");
		sanitized.Replace(")", "]");
		sanitized.TrimInPlace();
		return sanitized;
	}

	//------------------------------------------------------------------------------------------------
	int GetChannel(int playerId)
	{
		int channelId;
		if (IsPlayerInAnyChannel(playerId, channelId))
			return channelId;
		
		// Default to channel 1 (Global) if player is not in any channel
		return 1;
	}

	//------------------------------------------------------------------------------------------------
	// Static variables for request throttling
	private static int s_lastRequestTime = 0;
	private static int s_lastRequestChannel = -1;
	private static int s_lastRequestId = -1;
	
	//------------------------------------------------------------------------------------------------
	void RequestToJoinChannel(int channel, int requestId)
	{
		// This method is now called on the server side
		// The logic has been moved to COA_PlayerRplToAuthorityManager.RpcAsk_RequestToJoinChannel
		// to handle the request properly in the client-server architecture
		Print(string.Format("[VON] RequestToJoinChannel called on server: channel=%1, requestId=%2", channel, requestId), LogLevel.NORMAL);
	}

	//------------------------------------------------------------------------------------------------
	void Accept()
	{
		COA_ListBoxElementComponent comp = GetComponentFromWidgetHierarchy();
		if (!comp)
			return;
			
		// Join the requester to the channel
		COA_PlayerRplToAuthorityManager.GetInstance().JoinChannel(comp.m_iPlayerId, comp.m_iChannelId);
		
		// Send acceptance notification with sound to the requester
		COA_RplBroadcastManager.GetInstance().NotifyRequestAccepted(comp.m_iPlayerId);
	}

	//------------------------------------------------------------------------------------------------
	void Deny()
	{
		COA_ListBoxElementComponent comp = GetComponentFromWidgetHierarchy();
		if (!comp)
			return;
		
		// Send denial notification with sound to the requester
		COA_RplBroadcastManager.GetInstance().NotifyRequestDenied(comp.m_iPlayerId);
		
		// Send deny notification to players in the channel
		array<int> players = {};
		GetGame().GetPlayerManager().GetAllPlayers(players);
		
		foreach (int player : players)
		{
			if (IsPlayerInChannel(player, comp.m_iChannelId))
			{
				COA_RplBroadcastManager.GetInstance().Deny(player, comp.m_iPlayerId);
			}
		}
	}
	
//=============================================================================================================================================================================================================================================================================================================================================================
//	 SPECTATOR MUTE
//=============================================================================================================================================================================================================================================================================================================================================================

	[RplProp(onRplName: "OnSpectatorMutesReplicated")]
	protected ref array<int> m_aSpectatorMutedPlayers = {};				//!< Muted players' IDs, read by every client

	protected ref set<string> m_MutedIdentities = new set<string>();		//!< Server: muted accounts, kept across reconnects
	protected ref ScriptInvoker m_OnSpectatorMutesChanged = new ScriptInvoker();	//!< Fired on every machine when the muted list changes

	//------------------------------------------------------------------------------------------------
	//! True when the player's spectator channel voice is muted for everyone
	//! \param[in] playerId
	//! \return
	bool IsSpectatorMuted(int playerId)
	{
		return m_aSpectatorMutedPlayers.Contains(playerId);
	}

	//------------------------------------------------------------------------------------------------
	//! Fired on every machine when the muted list changes
	ScriptInvoker GetOnSpectatorMutesChanged()
	{
		return m_OnSpectatorMutesChanged;
	}

	//------------------------------------------------------------------------------------------------
	//! Mutes or unmutes a player's spectator channel voice and logs it to staff
	//! \param[in] staffId player who asked
	//! \param[in] targetId
	//! \param[in] muted
	//! \return false when refused: the target isn't connected, is already in that state, or is staff (mute only)
	bool SetSpectatorMuted_S(int staffId, int targetId, bool muted)
	{
		if (!Replication.IsServer())
			return false;

		PlayerManager playerManager = GetGame().GetPlayerManager();
		if (!playerManager.IsPlayerConnected(targetId) || IsSpectatorMuted(targetId) == muted)
			return false;

		COA_PermissionManager permissionManager = COA_PermissionManager.GetInstance();
		if (muted && (SCR_Global.IsAdmin(targetId) || (permissionManager && permissionManager.IsModerator(targetId))))
			return false;

		ApplySpectatorMute_S(targetId, SCR_PlayerIdentityUtils.GetPlayerIdentityId(targetId), muted);

		string verb = "Unmuted";
		if (muted)
			verb = "Muted";

		COA_RplBroadcastManager broadcastManager = COA_RplBroadcastManager.GetInstance();
		if (broadcastManager)
			broadcastManager.LogAdminAction(string.Format("%1 %2 %3 In Spectator Voice", playerManager.GetPlayerName(staffId), verb, playerManager.GetPlayerName(targetId)), targetId, true, COA_EAdminLogLevel.High);

		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! Mutes a muted account again under its new player ID
	//! \param[in] playerId
	//! \param[in] identityId
	void OnPlayerJoined_S(int playerId, string identityId)
	{
		if (identityId.IsEmpty() || !m_MutedIdentities.Contains(identityId) || IsSpectatorMuted(playerId))
			return;

		m_aSpectatorMutedPlayers.Insert(playerId);
		OnSpectatorMutesChanged_S();
	}

	//------------------------------------------------------------------------------------------------
	//! Drops the player ID from the list; the account stays muted
	//! \param[in] playerId
	void OnPlayerLeft_S(int playerId)
	{
		if (!IsSpectatorMuted(playerId))
			return;

		m_aSpectatorMutedPlayers.RemoveItem(playerId);
		OnSpectatorMutesChanged_S();
	}

	//------------------------------------------------------------------------------------------------
	//! \param[in] playerId
	//! \param[in] identityId empty: muted by player ID for this connection only
	//! \param[in] muted
	protected void ApplySpectatorMute_S(int playerId, string identityId, bool muted)
	{
		if (muted)
		{
			if (!identityId.IsEmpty())
				m_MutedIdentities.Insert(identityId);

			if (!IsSpectatorMuted(playerId))
				m_aSpectatorMutedPlayers.Insert(playerId);
		}
		else
		{
			if (!identityId.IsEmpty())
				m_MutedIdentities.RemoveItem(identityId);

			m_aSpectatorMutedPlayers.RemoveItem(playerId);
		}

		OnSpectatorMutesChanged_S();
	}

	//------------------------------------------------------------------------------------------------
	//! Replicates the list; the server fires the invoker itself, as the RplProp callback runs only on clients
	protected void OnSpectatorMutesChanged_S()
	{
		Replication.BumpMe();
		m_OnSpectatorMutesChanged.Invoke();
	}

	//------------------------------------------------------------------------------------------------
	protected void OnSpectatorMutesReplicated()
	{
		m_OnSpectatorMutesChanged.Invoke();
	}

//=============================================================================================================================================================================================================================================================================================================================================================
//	 HELPER METHODS
//=============================================================================================================================================================================================================================================================================================================================================================
	
	//------------------------------------------------------------------------------------------------
	private array<string> SplitChannel(string channel)
	{
		array<string> channelSplit = {};
		channel.Split(CHANNEL_SEPARATOR, channelSplit, true);
		return channelSplit;
	}
	
	//------------------------------------------------------------------------------------------------
	private array<string> GetPlayersFromChannel(array<string> channelSplit)
	{
		array<string> players = {};
		
		if (channelSplit.Count() > 1)
		{
			channelSplit.Get(1).Split(PLAYER_SEPARATOR, players, true);
			
			// Remove empty entries
			for (int i = players.Count() - 1; i >= 0; i--)
			{
				if (players[i] == "")
					players.RemoveOrdered(i);
			}
		}
		
		return players;
	}
	
	//------------------------------------------------------------------------------------------------
	private string UpdateChannelWithPlayers(array<string> channelSplit, array<string> players)
	{
		string playersStr = SCR_StringHelper.Join(PLAYER_SEPARATOR, players);
		
		if (channelSplit.Count() > 1)
		{
			channelSplit.Set(1, playersStr);
		}
		else
		{
			channelSplit.Insert(playersStr);
		}
		
		return SCR_StringHelper.Join(CHANNEL_SEPARATOR, channelSplit);
	}
	
	//------------------------------------------------------------------------------------------------
	private COA_ListBoxElementComponent GetComponentFromWidgetHierarchy()
	{
		// Get the widget under cursor
		Widget widget = WidgetManager.GetWidgetUnderCursor();
		if (!widget)
			return null;
		
		// Navigate up to the 5th parent
		Widget parent = widget;
		for (int i = 0; i < 5; i++)
		{
			parent = parent.GetParent();
			if (!parent)
				return null;
		}
		
		// Return the component
		return COA_ListBoxElementComponent.Cast(parent.FindHandler(COA_ListBoxElementComponent));
	}
	
//=============================================================================================================================================================================================================================================================================================================================================================
//	 STATIC ACCESSORS
//=============================================================================================================================================================================================================================================================================================================================================================
	
	//------------------------------------------------------------------------------------------------
	protected static COA_MenuManager m_sInstance;
	void COA_MenuManager(IEntityComponentSource src, IEntity ent, IEntity parent)
	{
		m_sInstance = this;
	}

	//------------------------------------------------------------------------------------------------
	void ~COA_MenuManager()
	{
		if (m_sInstance == this)
			m_sInstance = null;
	}

	//------------------------------------------------------------------------------------------------
	static COA_MenuManager GetInstance()
	{
		return m_sInstance;
	}
}
