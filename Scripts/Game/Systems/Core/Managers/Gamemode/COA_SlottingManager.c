class COA_SlottingManagerClass : ScriptComponentClass {}

//! One player's roll sign-up
class COA_RollSignUp
{
	int m_iPlayerId;
	int m_eKind;	//!< COA_ERollSignUpKind
	int m_iTarget;	//!< Slot ID, group ID or COA_EFactions value, by kind
}

class COA_SlottingManager : ScriptComponent
{
//=============================================================================================================================================================================================================================================================================================================================================================
//	 RUNTIME VARIABLES
//=============================================================================================================================================================================================================================================================================================================================================================

	// Slot data storage - uses ID-based system where IDs are generated in AddSlot
	protected ref map<int, ref COA_SlotData> m_mSlotsMap = new map<int, ref COA_SlotData>;
	
	// Latest Slot ID used
	protected int m_iLatestSlotID;
	
	// Invoker for slot updates (batch/structural: used by all consumers including AAR & spectator)
	protected ref ScriptInvoker m_OnSlottingUpdate = new ScriptInvoker;
	
	// Invoker for surgical per-slot player-ID changes (avoids full list rebuild on every click)
	protected int m_iLastChangedSlotId = -1;
	protected ref ScriptInvoker m_OnSlotChanged = new ScriptInvoker;
	
	// References to other managers
	protected COA_RplBroadcastManager m_RplBroadcastManager;

	protected ref map<int, ref COA_RollSignUp> m_mRollSignUps = new map<int, ref COA_RollSignUp>();	//!< Player ID -> sign-up
	protected ref set<int> m_RolledSquads = new set<int>();											//!< Group IDs rolled as a whole
	protected ref map<int, ref array<int>> m_mSquadOrder = new map<int, ref array<int>>();			//!< COA_EFactions -> group IDs, top first
	
//=============================================================================================================================================================================================================================================================================================================================================================
//	 MANAGER INITIALIZATION
//=============================================================================================================================================================================================================================================================================================================================================================

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);

		m_RplBroadcastManager = COA_RplBroadcastManager.GetInstance();
		
		// Need to call next frame due to race conditions if the faction manager hasn't fully initilized.
		GetGame().GetCallqueue().Call(InitilizeSlots);
	}
	
	//------------------------------------------------------------------------------------------------
	protected void InitilizeSlots()
	{
		COA_Gamemode gamemode = COA_Gamemode.GetInstance();
		
		array<FactionKey> factionKeys = {"BLUFOR", "OPFOR", "INDFOR", "CIV"};
		
		foreach(FactionKey facKey : factionKeys)
			InitilizeSlotsForFaction(facKey, gamemode.GetSlots(facKey));
	}
	
//=============================================================================================================================================================================================================================================================================================================================================================
//	 SLOTTING UPDATE METHODS
//=============================================================================================================================================================================================================================================================================================================================================================

	//------------------------------------------------------------------------------------------------
	void UpdateSlotCharacter(int slotId, RplId charId)
	{
		COA_SlotData slotData = GetSlotData(slotId);
		
		if (slotData)
		{
			slotData.SetSlotCurrentCharacter(charId);
			m_RplBroadcastManager.UpdateSlotCharacterDelta(slotId, charId);
		};
	}
	
	//------------------------------------------------------------------------------------------------
	void UpdateSlotRole(int slotId, COA_EGearRole role)
	{
		COA_SlotData slotData = GetSlotData(slotId);
		
		if (slotData)
		{
			slotData.SetSlotRole(role);
			m_RplBroadcastManager.UpdateSlotRoleDelta(slotId, role);
			COA_TacticalCamera.RefreshAccess(slotData.GetSlotCurrentPlayerId());
		};
	}
	
	//------------------------------------------------------------------------------------------------
	void UpdateSlotGroup(int slotId, RplId group)
	{
		COA_SlotData slotData = GetSlotData(slotId);
		
		if (slotData)
		{
			slotData.SetSlotCurrentGroup(group);
			m_RplBroadcastManager.UpdateSlotGroupDelta(slotId, group);
		};
	}
	
	//------------------------------------------------------------------------------------------------
	void UpdateSlotPlayerID(int slotId, int playerId = -1)
	{	
		COA_SlotData slotData = GetSlotData(slotId);
		
		if (slotData)
		{
			// Server-side first-come-first-served guard:
			// If a player (playerId > 0) is trying to claim a slot that is already occupied
			// by a DIFFERENT player, reject the request silently.
			// playerId == 0 (kick/vacate) always proceeds; own-slot re-claim always proceeds.
			int currentOccupant = slotData.GetSlotCurrentPlayerId();
			if (playerId > 0 && currentOccupant > 0 && currentOccupant != playerId)
				return;
			
			slotData.SetSlotCurrentPlayerId(playerId);
			m_RplBroadcastManager.UpdateSlotPlayerIdDelta(slotId, playerId);

			// Tactical camera access follows the slot: update whoever took it and whoever left it
			COA_TacticalCamera.RefreshAccess(playerId);
			if (currentOccupant > 0 && currentOccupant != playerId)
				COA_TacticalCamera.RefreshAccess(currentOccupant);

			// A player who takes a slot no longer rolls
			if (playerId > 0)
				ClearRollSignUp(playerId);
		};
	}
	
	//------------------------------------------------------------------------------------------------
	//! Force-assigns a player to a slot for reconnect restoration.
	//! Bypasses the first-come-first-served guard so a reconnecting player (who may have a
	//! new numeric ID on a dedicated server) can reclaim the slot they held before disconnecting.
	//! Safe to call with newPlayerId > 0 — never triggers CleanupCharacterFromSlot.
	//! \param[in] slotId      Slot to restore
	//! \param[in] newPlayerId The reconnecting player's current numeric player ID
	void ForceUpdateSlotPlayerID(int slotId, int newPlayerId)
	{
		if (newPlayerId <= 0)
			return;
		
		COA_SlotData slotData = GetSlotData(slotId);
		if (!slotData)
			return;
		
		// SetSlotCurrentPlayerId only triggers CleanupCharacterFromSlot when playerId <= 0,
		// so calling it with newPlayerId > 0 is safe and will not delete the character entity.
		slotData.SetSlotCurrentPlayerId(newPlayerId);
		m_RplBroadcastManager.UpdateSlotPlayerIdDelta(slotId, newPlayerId);
	}
	
	//------------------------------------------------------------------------------------------------
	void UpdateSlotLockedState(int slotId, bool isLocked = false)
	{
		COA_SlotData slotData = GetSlotData(slotId);
		
		if (slotData)
		{
			slotData.SetIsLockedSlot(isLocked);
			if (isLocked)
				slotData.SetSlotCurrentPlayerId(0);
			
			m_RplBroadcastManager.UpdateSlotLockedDelta(slotId, isLocked);
		};
	}
	
	//------------------------------------------------------------------------------------------------
	void UpdateSlotDeathState(int slotId, bool input)
	{
		COA_SlotData slotData = GetSlotData(slotId);

		if (slotData)
		{
			slotData.SetIsDeadSlot(input);
			m_RplBroadcastManager.UpdateSlotDeathDelta(slotId, input);
			COA_TacticalCamera.RefreshAccess(slotData.GetSlotCurrentPlayerId());
		};
	}

	//------------------------------------------------------------------------------------------------
	//! Used by COA_RespawnManager when the mission is in COA_ERespawnMode.SLOT to update a slot's
	//! (or, for PER_GROUP pools, every slot in the group's) remaining respawn count.
	void UpdateSlotRespawnsRemaining(int slotId, int remaining)
	{
		COA_SlotData slotData = GetSlotData(slotId);

		if (slotData)
		{
			slotData.SetSlotRespawnsRemaining(remaining);
			m_RplBroadcastManager.UpdateSlotRespawnsRemainingDelta(slotId, remaining);
		};
	}
	
	//------------------------------------------------------------------------------------------------
	//! Stores the name of the player who killed this slot's occupant and replicates it to all clients.
	//! Called server-side immediately after death, where GetInstigatorPlayerID() is reliable.
	//! \param[in] slotId  The slot of the player who was killed
	//! \param[in] killerName  Display name of the killer (empty string = killed by AI/environment)
	void UpdateSlotKillerName(int slotId, string killerName)
	{
		COA_SlotData slotData = GetSlotData(slotId);
		
		if (slotData)
		{
			slotData.SetKillerName(killerName);
			m_RplBroadcastManager.UpdateSlotKillerNameDelta(slotId, killerName);
		}
	}

	//------------------------------------------------------------------------------------------------
	void UpdateSlotRollFlags(int slotId, int flags)
	{
		COA_SlotData slotData = GetSlotData(slotId);
		if (!slotData)
			return;

		slotData.SetRollFlags(flags);
		m_RplBroadcastManager.UpdateSlotIntFieldDelta(slotId, COA_ESlotUpdateField.ROLL_FLAGS, flags);
	}

	//------------------------------------------------------------------------------------------------
	void UpdateSlotOrder(int slotId, int order)
	{
		COA_SlotData slotData = GetSlotData(slotId);
		if (!slotData)
			return;

		slotData.SetSlotOrder(order);
		m_RplBroadcastManager.UpdateSlotIntFieldDelta(slotId, COA_ESlotUpdateField.ORDER, order);
	}

	//------------------------------------------------------------------------------------------------
	//! \param[in] slotId
	//! \param[in] colorTeam COA_EColorTeam, or -1 for the default color
	void UpdateSlotColorOverride(int slotId, int colorTeam)
	{
		COA_SlotData slotData = GetSlotData(slotId);
		if (!slotData)
			return;

		slotData.SetColorOverride(colorTeam);
		m_RplBroadcastManager.UpdateSlotIntFieldDelta(slotId, COA_ESlotUpdateField.COLOR_OVERRIDE, colorTeam);
	}

//=============================================================================================================================================================================================================================================================================================================================================================
//	 ROLL AND ORDER STATE
//=============================================================================================================================================================================================================================================================================================================================================================

	//------------------------------------------------------------------------------------------------
	//! Server: sets or (kind NONE) removes a player's sign-up and tells clients
	void SetRollSignUp(int playerId, int kind, int target)
	{
		if (!Replication.IsServer())
			return;

		SetRollSignUpLocal(playerId, kind, target);
		m_RplBroadcastManager.UpdateRollSignUp(playerId, kind, target);
	}

	//------------------------------------------------------------------------------------------------
	void SetRollSignUpLocal(int playerId, int kind, int target)
	{
		if (kind == COA_ERollSignUpKind.NONE)
		{
			m_mRollSignUps.Remove(playerId);
		}
		else
		{
			COA_RollSignUp signUp = new COA_RollSignUp();
			signUp.m_iPlayerId = playerId;
			signUp.m_eKind = kind;
			signUp.m_iTarget = target;
			m_mRollSignUps.Set(playerId, signUp);
		}

		m_OnSlottingUpdate.Invoke();
	}

	//------------------------------------------------------------------------------------------------
	COA_RollSignUp GetRollSignUp(int playerId)
	{
		return m_mRollSignUps.Get(playerId);
	}

	//------------------------------------------------------------------------------------------------
	map<int, ref COA_RollSignUp> GetRollSignUps()
	{
		return m_mRollSignUps;
	}

	//------------------------------------------------------------------------------------------------
	int CountRollSignUps(int kind, int target)
	{
		int count;
		foreach (int playerId, COA_RollSignUp signUp : m_mRollSignUps)
		{
			if (signUp.m_eKind == kind && signUp.m_iTarget == target)
				count++;
		}

		return count;
	}

	//------------------------------------------------------------------------------------------------
	//! Server: marks a squad as rolled as a whole and tells clients
	void SetSquadRolled(int groupId, bool rolled)
	{
		if (!Replication.IsServer())
			return;

		SetSquadRolledLocal(groupId, rolled);
		m_RplBroadcastManager.UpdateSquadRolled(groupId, rolled);
	}

	//------------------------------------------------------------------------------------------------
	void SetSquadRolledLocal(int groupId, bool rolled)
	{
		if (rolled)
			m_RolledSquads.Insert(groupId);
		else
			m_RolledSquads.RemoveItem(groupId);

		m_OnSlottingUpdate.Invoke();
	}

	//------------------------------------------------------------------------------------------------
	bool IsSquadRolled(int groupId)
	{
		return m_RolledSquads.Contains(groupId);
	}

	//------------------------------------------------------------------------------------------------
	//! Server: sets a side's squad order (group IDs, top first) and tells clients
	void SetSquadOrder(int faction, array<int> groupIds)
	{
		if (!Replication.IsServer())
			return;

		SetSquadOrderLocal(faction, groupIds);
		m_RplBroadcastManager.UpdateSquadOrder(faction, groupIds);
	}

	//------------------------------------------------------------------------------------------------
	void SetSquadOrderLocal(int faction, array<int> groupIds)
	{
		array<int> order = {};
		order.Copy(groupIds);
		m_mSquadOrder.Set(faction, order);
		m_OnSlottingUpdate.Invoke();
	}

	//------------------------------------------------------------------------------------------------
	//! \return group IDs of a side in slot-list order (empty when none is set)
	array<int> GetSquadOrder(int faction)
	{
		array<int> order = {};
		array<int> stored = m_mSquadOrder.Get(faction);
		if (stored)
			order.Copy(stored);

		return order;
	}

	//------------------------------------------------------------------------------------------------
	//! \return the COA_EFactions value of a faction key, or -1
	static int GetFactionEnum(FactionKey factionKey)
	{
		if (factionKey == "BLUFOR")
			return COA_EFactions.BLUFOR;
		if (factionKey == "OPFOR")
			return COA_EFactions.OPFOR;
		if (factionKey == "INDFOR")
			return COA_EFactions.INDFOR;
		if (factionKey == "CIV")
			return COA_EFactions.CIV;

		return -1;
	}

	//------------------------------------------------------------------------------------------------
	protected void SaveRollState(ScriptBitWriter writer)
	{
		writer.WriteInt(m_mRollSignUps.Count());
		foreach (int playerId, COA_RollSignUp signUp : m_mRollSignUps)
		{
			writer.WriteInt(signUp.m_iPlayerId);
			writer.WriteInt(signUp.m_eKind);
			writer.WriteInt(signUp.m_iTarget);
		}

		writer.WriteInt(m_RolledSquads.Count());
		foreach (int groupId : m_RolledSquads)
		{
			writer.WriteInt(groupId);
		}

		writer.WriteInt(m_mSquadOrder.Count());
		foreach (int faction, array<int> order : m_mSquadOrder)
		{
			writer.WriteInt(faction);
			writer.WriteInt(order.Count());
			foreach (int groupId : order)
			{
				writer.WriteInt(groupId);
			}
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void LoadRollState(ScriptBitReader reader)
	{
		int count;
		reader.ReadInt(count);
		for (int i = 0; i < count; i++)
		{
			COA_RollSignUp signUp = new COA_RollSignUp();
			reader.ReadInt(signUp.m_iPlayerId);
			reader.ReadInt(signUp.m_eKind);
			reader.ReadInt(signUp.m_iTarget);
			m_mRollSignUps.Set(signUp.m_iPlayerId, signUp);
		}

		reader.ReadInt(count);
		for (int i = 0; i < count; i++)
		{
			int groupId;
			reader.ReadInt(groupId);
			m_RolledSquads.Insert(groupId);
		}

		reader.ReadInt(count);
		for (int i = 0; i < count; i++)
		{
			int faction, orderCount;
			reader.ReadInt(faction);
			reader.ReadInt(orderCount);
			array<int> order = {};
			for (int j = 0; j < orderCount; j++)
			{
				int groupId;
				reader.ReadInt(groupId);
				order.Insert(groupId);
			}

			m_mSquadOrder.Set(faction, order);
		}
	}

//=============================================================================================================================================================================================================================================================================================================================================================
//	 MISC GETTERS
//=============================================================================================================================================================================================================================================================================================================================================================
	
	//------------------------------------------------------------------------------------------------
	ScriptInvoker GetOnSlottingUpdate()
	{
		return m_OnSlottingUpdate;
	}
	
	//------------------------------------------------------------------------------------------------
	//! Returns the invoker that fires when a single slot's player ID changes (surgical update path).
	ScriptInvoker GetOnSlotChanged()
	{
		return m_OnSlotChanged;
	}
	
	//------------------------------------------------------------------------------------------------
	//! Returns the slot ID that was most recently changed via NotifySlotPlayerIdChanged().
	int GetLastChangedSlotId()
	{
		return m_iLastChangedSlotId;
	}
	
	//------------------------------------------------------------------------------------------------
	//! Called by RpcDo_UpdateSlotPlayerIdDelta to fire the targeted slot-change invoker.
	//! Stores the slot ID so subscribers can retrieve it without invoice arguments.
	void NotifySlotPlayerIdChanged(int slotId)
	{
		m_iLastChangedSlotId = slotId;
		if (m_OnSlotChanged)
			m_OnSlotChanged.Invoke();
	}
	
	//------------------------------------------------------------------------------------------------
	COA_SlotData GetSlotData(int slotId)
	{
		return m_mSlotsMap.Get(slotId);
	}
	
	//------------------------------------------------------------------------------------------------
	map<int, ref COA_SlotData> GetSlotMap()
	{
		return m_mSlotsMap;
	}
	
	//------------------------------------------------------------------------------------------------
	array<int> GetAllSlotIds()
	{
		array<int> slotIds = {};
		
		foreach (int slotId, COA_SlotData slotData : m_mSlotsMap)
		{
			slotIds.Insert(slotId);
		}
		
		return slotIds;
	}

//=============================================================================================================================================================================================================================================================================================================================================================
//	 GROUP GETTERS
//=============================================================================================================================================================================================================================================================================================================================================================
	
	//------------------------------------------------------------------------------------------------
	array<SCR_AIGroup> GetAllGroups(FactionKey factionKey = "")
	{
		map<int, SCR_AIGroup> groupMap = new map<int, SCR_AIGroup>;
		array<SCR_AIGroup> outputArray = {};
		array<int> sortingArray = {};
		
		// Pre-allocate based on slot count (worst case: every slot has unique group)
		int slotCount = m_mSlotsMap.Count();
		sortingArray.Reserve(slotCount);
		outputArray.Reserve(slotCount);
		
		// Collect all relevant groups
		foreach (int slotId, COA_SlotData slotData : m_mSlotsMap)
		{
			if (!IsValidGroupInSlot(slotData))
				continue;
			
			// Check faction filter if provided
			if (!factionKey.IsEmpty() && slotData.GetSlotFactionKey() != factionKey)
				continue;
			
			SCR_AIGroup group = COA_EntityHelper.GetGroupFromRplId(slotData.GetSlotCurrentGroup());
			if (!group)
				continue;

			// Sort key: side, then position in the side's squad order (unlisted groups after, by group ID)
			int groupId = group.GetGroupID();
			int position = 100000 + groupId;
			array<int> order = m_mSquadOrder.Get(slotData.GetSlotFactionEnum());
			if (order && order.Find(groupId) >= 0)
				position = order.Find(groupId);

			int sortKey = slotData.GetSlotFactionEnum() * 1000000 + position;
			if (!groupMap.Contains(sortKey))
				groupMap.Set(sortKey, group);
		}
		
		foreach (int sortKey, SCR_AIGroup group : groupMap)
			sortingArray.Insert(sortKey);
		
		sortingArray.Sort(false);
		
		// Create output array in sorted order
		foreach (int sortKey : sortingArray)
			outputArray.Insert(groupMap.Get(sortKey));
		
		return outputArray;
	}
	
	//------------------------------------------------------------------------------------------------
	// Helper method to check if group in slot is valid
	protected bool IsValidGroupInSlot(COA_SlotData slotData)
	{
		if (!slotData)
			return false;
			
		RplId groupId = slotData.GetSlotCurrentGroup();
		if (groupId == RplId.Invalid())
			return false;
			
		if (!Replication.FindItem(groupId))
			return false;
			
		return true;
	}
	
	//------------------------------------------------------------------------------------------------
	//! \return the group's slot IDs by slot order, then slot ID
	array<int> GetAllSlotIDsForGroup(RplId rplId)
	{
		array<int> sortKeys = {};
		map<int, int> slotBySortKey = new map<int, int>();
		
		foreach (int slotID, COA_SlotData slotData : m_mSlotsMap)
		{
			if (slotData.GetSlotCurrentGroup() != rplId)
				continue;

			int sortKey = slotData.GetSlotOrder() * 100000 + slotID;
			sortKeys.Insert(sortKey);
			slotBySortKey.Set(sortKey, slotID);
		}
		
		sortKeys.Sort();

		array<int> outputArray = {};
		foreach (int sortKey : sortKeys)
			outputArray.Insert(slotBySortKey.Get(sortKey));
		
		return outputArray;
	}

//=============================================================================================================================================================================================================================================================================================================================================================
//	 CHRARACTER GETTERS
//=============================================================================================================================================================================================================================================================================================================================================================
	
	//------------------------------------------------------------------------------------------------
	COA_SlotData GetSlotDataFromCharacter(RplId rplId)
	{
		foreach (int slotID, COA_SlotData slotData : m_mSlotsMap)
		{
			if (slotData.GetSlotCurrentCharacter() == rplId)
				return slotData;
		}
		
		return null;
	}

	//------------------------------------------------------------------------------------------------
	int GetCharacterSlotID(IEntity entity)
	{
		if (!entity)
			return -1;
			
		RplComponent rplComp = RplComponent.Cast(entity.FindComponent(RplComponent));
		if (!rplComp)
			return -1;
			
		RplId rplId = rplComp.Id();
		
		foreach (int slotID, COA_SlotData slotData : m_mSlotsMap)
		{
			if (slotData.GetSlotCurrentCharacter() == rplId)
				return slotID;
		}
		
		return -1;
	}

//=============================================================================================================================================================================================================================================================================================================================================================
//	 PLAYER GETTERS
//=============================================================================================================================================================================================================================================================================================================================================================
	
	//------------------------------------------------------------------------------------------------
	int GetPlayerSlotID(int playerId)
	{
		foreach (int slotID, COA_SlotData slotData : m_mSlotsMap)
		{
			if (slotData.GetSlotCurrentPlayerId() == playerId)
				return slotID;
		}
		
		return -1;
	}
	
	//------------------------------------------------------------------------------------------------
	COA_SlotData GetPlayerSlotData(int playerId)
	{
		foreach (int slotID, COA_SlotData slotData : m_mSlotsMap)
		{
			if (slotData.GetSlotCurrentPlayerId() == playerId)
				return slotData;
		}
		
		return null;
	}
	
	//------------------------------------------------------------------------------------------------
	SCR_AIGroup GetPlayerSlotGroup(int playerId)
	{
		COA_SlotData slotData = GetPlayerSlotData(playerId);
		if (!slotData)
			return null;
			
		RplId groupId = slotData.GetSlotCurrentGroup();
		return COA_EntityHelper.GetGroupFromRplId(groupId);
	}
	
	//------------------------------------------------------------------------------------------------
	COA_PlayerCharacter GetPlayerSlotCharacter(int playerId)
	{
		COA_SlotData slotData = GetPlayerSlotData(playerId);
		if (!slotData)
			return null;
			
		RplId charId = slotData.GetSlotCurrentCharacter();
		return COA_PlayerCharacter.Cast(COA_EntityHelper.GetCharacterFromRplId(charId));
	}
	
	//------------------------------------------------------------------------------------------------
	Faction GetPlayerSlotFaction(int playerId, bool returnNull = false)
	{
		FactionManager factionManager = GetGame().GetFactionManager();
		
		COA_SlotData slotData = GetPlayerSlotData(playerId);
		
		if (!slotData && !returnNull)
			return factionManager.GetFactionByKey("CIV");
		else if (!slotData)
			return null;
			
		FactionKey factionKey = slotData.GetSlotFactionKey();
		
		if (factionKey.IsEmpty() && !returnNull)
			return factionManager.GetFactionByKey("CIV");
		else if (factionKey.IsEmpty())
			return null;
			
		return factionManager.GetFactionByKey(factionKey);
	}
	
	//------------------------------------------------------------------------------------------------
	ResourceName GetPlayerSlotResource(int playerId)
	{
		COA_SlotData slotData = GetPlayerSlotData(playerId);
		if (!slotData)
			return ResourceName.Empty;
			
		return slotData.GetSlotResource();
	}
	
//=============================================================================================================================================================================================================================================================================================================================================================
//	 STATE CHECKING
//=============================================================================================================================================================================================================================================================================================================================================================
	
	//------------------------------------------------------------------------------------------------
	//! Count how many players are slotted in a specific faction
	//! This counts SLOTTED players, not spawned players
	//! \param[in] factionKey The faction key to count (e.g. "BLUFOR", "OPFOR", "INDFOR", "CIV")
	//! \return Number of players slotted in that faction
	int GetSlottedPlayerCountByFaction(FactionKey factionKey)
	{
		int count = 0;
		
		foreach (int slotID, COA_SlotData slotData : m_mSlotsMap)
		{
			// Check if slot has a player and matches the faction
			if (slotData.GetSlotCurrentPlayerId() > 0 && slotData.GetSlotFactionKey() == factionKey)
				count++;
		}
		
		return count;
	}
	
	
	//------------------------------------------------------------------------------------------------
	bool IsFactionValid(FactionKey factionKey)
	{
		foreach (int slotID, COA_SlotData slotData : m_mSlotsMap)
		{
			if (slotData.GetSlotFactionKey() == factionKey)
				return true;
		}
		
		return false;
	}
	
	//------------------------------------------------------------------------------------------------
	bool IsPlayerInASlot(int playerId)
	{
		foreach (int slotID, COA_SlotData slotData : m_mSlotsMap)
		{
			if (slotData.GetSlotCurrentPlayerId() == playerId)
				return true;
		}
		
		return false;
	}
	
	//------------------------------------------------------------------------------------------------
	bool IsPlayerConsideredDead(int playerId)
	{
		COA_SlotData slotData = GetPlayerSlotData(playerId);
		if (!slotData)
			return false;
			
		return slotData.GetIsDeadSlot();
	}
	
	//------------------------------------------------------------------------------------------------
	//! Helper method to check if a group is empty
	protected bool IsEmptyGroup(SCR_AIGroup group)
	{
		if (!group)
			return true;
			
		RplComponent rplComp = RplComponent.Cast(group.FindComponent(RplComponent));
		if (!rplComp)
			return true;
			
		RplId groupId = rplComp.Id();
		
		foreach (int slotId, COA_SlotData slotData : m_mSlotsMap)
		{
			if (slotData.GetSlotCurrentGroup() != groupId)
				continue;
				
			if (slotData.GetSlotCurrentPlayerId() > 0)
				return false;
		}
		
		return true;
	}

//=============================================================================================================================================================================================================================================================================================================================================================
//	 FACTION INITIALIZATION
//=============================================================================================================================================================================================================================================================================================================================================================

	//------------------------------------------------------------------------------------------------
	void InitilizeSlotsForFaction(FactionKey factionKey, array <ref COA_SlottingGroup> factionSlots)
	{
		if (factionKey.IsEmpty() || factionSlots.IsEmpty())
			return;
		
		InitilizeGroupCallsignsForFaction(factionKey, factionSlots);
		
		if (RplSession.Mode() == RplMode.Client)
			return;
		
		Faction faction = GetGame().GetFactionManager().GetFactionByKey(factionKey);
		SCR_Faction scrFaction = SCR_Faction.Cast(faction);
		
		foreach (ref COA_SlottingGroup slotGroup : factionSlots)
		{	
			COA_EFlagType flagType = slotGroup.m_FlagType;
			
			if(scrFaction && scrFaction.GetFlagName(0))
			{
				TStringArray flagArray = {};
				scrFaction.GetFlagNames(flagArray);
				if((flagArray.Count() - 1) < flagType)
					flagType = COA_EFlagType.INFANTRY;
			};
			
			SCR_AIGroup group = SCR_GroupsManagerComponent.GetInstance().CreateNewPlayableGroup(scrFaction);
			group.SetFaction(scrFaction);
			group.SetGroupFlag(flagType, true);
			group.SetCanDeleteIfNoPlayer(false);
			group.SetDeleteWhenEmpty(false);
			group.SetMaxMembers(16);
			AddToSquadOrder(GetFactionEnum(factionKey), group.GetGroupID());
			
			foreach(COA_EGearRole role : slotGroup.m_aSlots)
			{
				COA_RolesConfig rolesConfig = COA_GearscriptManager.GetRolesConfig();
				COA_RoleConfig roleConfig = rolesConfig.FindRoleConfig(role);
				
				if (!roleConfig || !rolesConfig)
					return;
					
				// Create and configure new slot data
				COA_SlotData slotData = new COA_SlotData;
				
				// Set group and faction
				RplComponent groupRplComp = RplComponent.Cast(group.FindComponent(RplComponent));
				slotData.SetSlotCurrentGroup(groupRplComp.Id());
				slotData.SetSlotFactionKey(factionKey);
				
				// Set resource and character ID
				slotData.SetSlotRole(role);

				// Seed the slot/group respawn pool when the mission is using Slot-Based respawns
				if (COA_Gamemode.GetInstance().m_eRespawnMode == COA_ERespawnMode.SLOT)
				{
					slotData.SetRespawnPoolType(slotGroup.m_eRespawnPoolType);

					if (slotGroup.m_eRespawnPoolType == COA_ERespawnPoolType.PER_GROUP)
						slotData.SetSlotRespawnsRemaining(slotGroup.m_iGroupRespawns);
					else
						slotData.SetSlotRespawnsRemaining(slotGroup.GetRoleRespawnCount(role));
				}

				// Add to slots map
				m_iLatestSlotID++;
				slotData.SetSlotId(m_iLatestSlotID);
				slotData.SetSlotOrder(m_iLatestSlotID);
				m_mSlotsMap.Set(m_iLatestSlotID, slotData);
				
				// Broadcast new slot to all clients
				m_RplBroadcastManager.UpdateSlotData(slotData);
			}
		}
	}
	
	//------------------------------------------------------------------------------------------------
	//! Server: appends a group to the bottom of its side's squad order
	protected void AddToSquadOrder(int faction, int groupId)
	{
		array<int> order = GetSquadOrder(faction);
		if (order.Find(groupId) >= 0)
			return;

		order.Insert(groupId);
		SetSquadOrder(faction, order);
	}
	
	//------------------------------------------------------------------------------------------------
	protected void InitilizeGroupCallsignsForFaction(FactionKey factionKey, array <ref COA_SlottingGroup> factionSlots)
	{
		array<ref SCR_CallsignInfo> callsignArray = new array<ref SCR_CallsignInfo>;
		foreach (ref COA_SlottingGroup slotGroup : factionSlots)
		{
			ref SCR_CallsignInfo callsignInfo = new SCR_CallsignInfo;
			callsignInfo.SetCallsign(slotGroup.m_sCallsign);
			callsignArray.Insert(callsignInfo);
		}
		
		Faction faction = GetGame().GetFactionManager().GetFactionByKey(factionKey);
		SCR_Faction scrFaction = SCR_Faction.Cast(faction);
		
		scrFaction.GetCallsignInfo().SetSquadArray(callsignArray);
	}

//=============================================================================================================================================================================================================================================================================================================================================================
//	 HELPER METHODS
//=============================================================================================================================================================================================================================================================================================================================================================

	//------------------------------------------------------------------------------------------------
	void LockAllOpenSlots()
	{
		// Lock all empty slots
		foreach (int slotID, COA_SlotData slotData : m_mSlotsMap)
		{
			if (slotData.GetSlotCurrentPlayerId() <= 0)
				UpdateSlotLockedState(slotID, true);
		}
		
		// Process groups
		array<SCR_AIGroup> allGroups = GetAllGroups();
		foreach (SCR_AIGroup group : allGroups)
		{    
			// Skip already private groups
			if (group.IsPrivate())
				continue;
			
			if (IsEmptyGroup(group))
				group.SetPrivate(true);
		}
	}
	
	//------------------------------------------------------------------------------------------------
	void CleanupCharacterFromSlot(COA_SlotData slotData)
	{
		if (!slotData)
			return;
			
		RplId charId = slotData.GetSlotCurrentCharacter();
		if (charId == RplId.Invalid())
			return;
			
		RplComponent rplComp = RplComponent.Cast(Replication.FindItem(charId));
		if (!rplComp)
			return;
			
		SCR_ChimeraCharacter character = SCR_ChimeraCharacter.Cast(rplComp.GetEntity());
		if (character)
			SCR_EntityHelper.DeleteEntityAndChildren(character);
			
		slotData.SetSlotCurrentCharacter(RplId.Invalid());
	}

//=============================================================================================================================================================================================================================================================================================================================================================
//	 CLIENT SIDE REPLICATION METHODS
//=============================================================================================================================================================================================================================================================================================================================================================
	
	//------------------------------------------------------------------------------------------------
	//! Client-side: Update single slot from RPC (called by COA_RplBroadcastManager)
	//! Only updates if data actually changed (prevents unnecessary UI rebuilds)
	void UpdateSlotDataClient(COA_SlotData slotData)
	{
		if (Replication.IsServer())
			return;  // Server doesn't receive these, only sends
		
		int slotId = slotData.GetSlotId();
		COA_SlotData oldSlotData = m_mSlotsMap.Get(slotId);

		if(!oldSlotData)
			m_mSlotsMap.Set(slotId, slotData);
		else
			oldSlotData.DataUpdate(slotData);
				
		// Trigger UI update
		if (m_OnSlottingUpdate)
			m_OnSlottingUpdate.Invoke();
		
		Print(string.Format("[COA_SlottingManager] Client received slot %1 update", slotId), LogLevel.VERBOSE);
	}
	
	//------------------------------------------------------------------------------------------------
	//! Client-side: Remove slot from RPC (called by COA_RplBroadcastManager)
	void RemoveSlotClient(int slotId)
	{
		if (Replication.IsServer())
			return;
		
		m_mSlotsMap.Remove(slotId);
		
		if (m_OnSlottingUpdate)
			m_OnSlottingUpdate.Invoke();
		
		Print(string.Format("[COA_SlottingManager] Client removed slot %1", slotId), LogLevel.VERBOSE);
	}

//=============================================================================================================================================================================================================================================================================================================================================================
//	 ROLLING
//=============================================================================================================================================================================================================================================================================================================================================================

	//------------------------------------------------------------------------------------------------
	//! \return the slot's group ID, or -1
	int GetSlotGroupId(COA_SlotData slotData)
	{
		SCR_AIGroup group = COA_EntityHelper.GetGroupFromRplId(slotData.GetSlotCurrentGroup());
		if (!group)
			return -1;

		return group.GetGroupID();
	}

	//------------------------------------------------------------------------------------------------
	//! \return true if the slot is still drawn by roll instead of first come
	bool IsSlotRollable(COA_SlotData slotData)
	{
		if (!slotData || slotData.GetIsLockedSlot() || slotData.GetIsDeadSlot() || slotData.GetSlotCurrentPlayerId() > 0)
			return false;

		if (slotData.GetRollFlags() & COA_SlotData.ROLL_DONE)
			return false;

		// Rolls end when the mission starts
		COA_Gamemode gamemode = COA_Gamemode.GetInstance();
		if (!gamemode || gamemode.m_GamemodeState >= COA_EGamemodeState.GAME)
			return false;

		COA_ESlotType slotType = slotData.GetSlotType();
		if (gamemode.m_bRollSpecialties && (slotType == COA_ESlotType.SPECIALTY || slotType == COA_ESlotType.SPECIALTY_ASSISTANT))
			return true;

		int mode = gamemode.GetRollMode(slotData.GetSlotFactionKey());
		if (mode == COA_ERollMode.EVERY_SLOT)
			return true;

		if (mode == COA_ERollMode.CHOSEN)
			return (slotData.GetRollFlags() & COA_SlotData.ROLL_CHOSEN) || IsSquadRolled(GetSlotGroupId(slotData));

		return false;
	}

	//------------------------------------------------------------------------------------------------
	//! Server: draws every rollable slot of a side that is open in a phase. Drawn slots nobody won become first come.
	//! \param[in] factionKey
	//! \param[in] phase COA_ESlottingState
	void RunRoll(FactionKey factionKey, int phase)
	{
		if (!Replication.IsServer())
			return;

		int faction = GetFactionEnum(factionKey);
		if (faction < 0)
			return;

		map<int, RplId> groupRplIds = new map<int, RplId>();
		foreach (int slotId, COA_SlotData slotData : m_mSlotsMap)
		{
			int groupId = GetSlotGroupId(slotData);
			if (groupId >= 0)
				groupRplIds.Set(groupId, slotData.GetSlotCurrentGroup());
		}

		array<int> slotIds = {};
		map<int, int> slotGroupIds = new map<int, int>();
		foreach (SCR_AIGroup group : GetAllGroups(factionKey))
		{
			int groupId = group.GetGroupID();
			foreach (int slotId : GetAllSlotIDsForGroup(groupRplIds.Get(groupId)))
			{
				COA_SlotData slotData = GetSlotData(slotId);
				if (!IsSlotRollable(slotData) || !IsSlotTypeOpenInPhase(slotData.GetSlotType(), phase))
					continue;

				slotIds.Insert(slotId);
				slotGroupIds.Set(slotId, groupId);
			}
		}

		if (slotIds.IsEmpty())
			return;

		array<ref COA_RollSignUp> signUps = {};
		foreach (int playerId, COA_RollSignUp signUp : m_mRollSignUps)
		{
			if (!IsPlayerInASlot(playerId))
				signUps.Insert(signUp);
		}

		map<int, int> winners = new map<int, int>();
		COA_SlotRolling.Draw(slotIds, slotGroupIds, signUps, m_RolledSquads, faction, winners);

		foreach (int slotId : slotIds)
		{
			UpdateSlotRollFlags(slotId, GetSlotData(slotId).GetRollFlags() | COA_SlotData.ROLL_DONE);

			int winner;
			if (winners.Find(slotId, winner))
			{
				int kind = COA_ERollSignUpKind.SLOT;
				COA_RollSignUp winnerSignUp = GetRollSignUp(winner);
				if (winnerSignUp)
					kind = winnerSignUp.m_eKind;

				UpdateSlotPlayerID(slotId, winner);

				COA_PlayerRplToOwnerManager ownerManager = COA_PlayerRplToOwnerManager.GetForPlayer(winner);
				if (ownerManager)
					ownerManager.ReceiveRollWon(slotId, kind);
			}
		}

		// Slot sign-ups for drawn slots end with the draw; squad and side sign-ups that lost stay
		array<int> cleared = {};
		foreach (int playerId, COA_RollSignUp signUp : m_mRollSignUps)
		{
			if (signUp.m_eKind == COA_ERollSignUpKind.SLOT && slotIds.Contains(signUp.m_iTarget))
				cleared.Insert(playerId);
		}

		foreach (int playerId : cleared)
		{
			SetRollSignUp(playerId, COA_ERollSignUpKind.NONE, 0);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Server: signs a player up, or removes the sign-up when it is the same kind and target again
	//! \param[in] playerId
	//! \param[in] kind COA_ERollSignUpKind
	//! \param[in] target Slot ID, group ID or COA_EFactions value
	//! \return false if refused
	bool TrySignUp(int playerId, int kind, int target)
	{
		if (!Replication.IsServer() || playerId <= 0)
			return false;

		COA_Gamemode gamemode = COA_Gamemode.GetInstance();
		if (!gamemode || gamemode.m_GamemodeState >= COA_EGamemodeState.GAME || IsPlayerInASlot(playerId))
			return false;

		COA_RollSignUp existing = GetRollSignUp(playerId);
		if (existing && existing.m_eKind == kind && existing.m_iTarget == target)
		{
			SetRollSignUp(playerId, COA_ERollSignUpKind.NONE, 0);
			return true;
		}

		if (!IsRollTargetValid(kind, target))
			return false;

		SetRollSignUp(playerId, kind, target);
		return true;
	}

	//------------------------------------------------------------------------------------------------
	protected bool IsRollTargetValid(int kind, int target)
	{
		if (kind == COA_ERollSignUpKind.SLOT)
			return IsSlotRollable(GetSlotData(target));

		if (kind == COA_ERollSignUpKind.SQUAD)
			return IsSquadRolled(target);

		if (kind == COA_ERollSignUpKind.SIDE)
		{
			foreach (int slotId, COA_SlotData slotData : m_mSlotsMap)
			{
				if (slotData.GetSlotFactionEnum() == target && IsSlotRollable(slotData))
					return true;
			}
		}

		return false;
	}

	//------------------------------------------------------------------------------------------------
	//! Server: removes every sign-up for a side's slots, squads or the side itself
	void ClearRollSignUps(FactionKey factionKey)
	{
		int faction = GetFactionEnum(factionKey);
		if (faction < 0)
			return;

		array<int> cleared = {};
		foreach (int playerId, COA_RollSignUp signUp : m_mRollSignUps)
		{
			if (GetRollTargetFaction(signUp) == faction)
				cleared.Insert(playerId);
		}

		foreach (int playerId : cleared)
		{
			SetRollSignUp(playerId, COA_ERollSignUpKind.NONE, 0);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! \return the COA_EFactions value a sign-up targets, or -1
	int GetRollTargetFaction(COA_RollSignUp signUp)
	{
		if (signUp.m_eKind == COA_ERollSignUpKind.SIDE)
			return signUp.m_iTarget;

		if (signUp.m_eKind == COA_ERollSignUpKind.SLOT)
		{
			COA_SlotData slotData = GetSlotData(signUp.m_iTarget);
			if (slotData)
				return slotData.GetSlotFactionEnum();

			return -1;
		}

		foreach (int slotId, COA_SlotData slotData : m_mSlotsMap)
		{
			if (GetSlotGroupId(slotData) == signUp.m_iTarget)
				return slotData.GetSlotFactionEnum();
		}

		return -1;
	}

	//------------------------------------------------------------------------------------------------
	//! Server: drops a player's sign-up
	void ClearRollSignUp(int playerId)
	{
		if (m_mRollSignUps.Contains(playerId))
			SetRollSignUp(playerId, COA_ERollSignUpKind.NONE, 0);
	}

	//------------------------------------------------------------------------------------------------
	//! Server: called when a player disconnects
	void OnPlayerLeft(int playerId)
	{
		ClearRollSignUp(playerId);
	}

//=============================================================================================================================================================================================================================================================================================================================================================
//	 SLOTTING PHASES
//=============================================================================================================================================================================================================================================================================================================================================================

	//------------------------------------------------------------------------------------------------
	//! \return the first slotting phase in which non-admins may take a slot of this type
	static int GetSlotTypeOpenPhase(COA_ESlotType slotType)
	{
		if (slotType == COA_ESlotType.SQUAD_LEADER || slotType == COA_ESlotType.TEAM_LEADER || slotType == COA_ESlotType.MEDIC)
			return COA_ESlottingState.LEADERSANDMEDICS;

		if (slotType == COA_ESlotType.SPECIALTY || slotType == COA_ESlotType.SPECIALTY_ASSISTANT)
			return COA_ESlottingState.SPECIALTIES;

		return COA_ESlottingState.EVERYONE;
	}

	//------------------------------------------------------------------------------------------------
	static bool IsSlotTypeOpenInPhase(COA_ESlotType slotType, int phase)
	{
		return phase >= GetSlotTypeOpenPhase(slotType);
	}

//=============================================================================================================================================================================================================================================================================================================================================================
//	 SLOT REMOVAL
//=============================================================================================================================================================================================================================================================================================================================================================

	//------------------------------------------------------------------------------------------------
	//! Removes a slot on the server and tells clients (RemoveSlotClient).
	void RemoveSlot(int slotId)
	{
		if (!Replication.IsServer() || !m_mSlotsMap.Contains(slotId))
			return;

		m_mSlotsMap.Remove(slotId);
		m_RplBroadcastManager.RemoveSlot(slotId);
	}

//=============================================================================================================================================================================================================================================================================================================================================================
//	 REPLICATION
//=============================================================================================================================================================================================================================================================================================================================================================

	//------------------------------------------------------------------------------------------------
	override protected bool RplSave(ScriptBitWriter writer)
	{
		// Save slotData
		int slotsCount = m_mSlotsMap.Count();
		writer.WriteInt(slotsCount);
		foreach (int slotId, COA_SlotData slotData : m_mSlotsMap)
		{
			slotData.Save(writer);
		}

		SaveRollState(writer);
		return true;
	}

	//------------------------------------------------------------------------------------------------
	override protected bool RplLoad(ScriptBitReader reader)
	{
		// Load slotData
		int slotsCount;
		reader.ReadInt(slotsCount);
		for (int i = 0; i < slotsCount; i++)
		{
			COA_SlotData slotData = new COA_SlotData();
			slotData.Load(reader);
			UpdateSlotDataClient(slotData);
		}

		LoadRollState(reader);
		return true;
	}

//=============================================================================================================================================================================================================================================================================================================================================================
//	 STATIC ACCESSORS
//=============================================================================================================================================================================================================================================================================================================================================================
	
	//------------------------------------------------------------------------------------------------
	protected static COA_SlottingManager m_sInstance;
	void COA_SlottingManager(IEntityComponentSource src, IEntity ent, IEntity parent)
	{
		m_sInstance = this;
	}

	//------------------------------------------------------------------------------------------------
	void ~COA_SlottingManager()
	{
		if (m_sInstance == this)
			m_sInstance = null;
	}

	//------------------------------------------------------------------------------------------------
	static COA_SlottingManager GetInstance()
	{
		return m_sInstance;
	}
}