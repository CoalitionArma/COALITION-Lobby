class COA_SlottingManagerClass : ScriptComponentClass {}

//! One roll sign-up; a player can hold several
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
	protected ref ScriptInvoker m_OnRollSignUpsChanged = new ScriptInvoker;	//!< A roll sign-up was added or removed
	
	// References to other managers
	protected COA_RplBroadcastManager m_RplBroadcastManager;

	protected ref array<ref COA_RollSignUp> m_aRollSignUps = {};										//!< One per player, kind and target
	protected ref set<int> m_RolledSquads = new set<int>();											//!< Group IDs rolled as a whole
	protected ref map<int, ref array<int>> m_mSquadOrder = new map<int, ref array<int>>();			//!< COA_EFactions -> group IDs, top first
	protected ref array<int> m_aAddedCallsignFactions = {};												//!< COA_EFactions of each squad callsign added after init
	protected ref array<int> m_aAddedCallsignIndexes = {};												//!< Squad array index of each added callsign
	protected ref array<string> m_aAddedCallsigns = {};													//!< Each added callsign

	static const int SHARED_RESPAWNS_KEEP = -2;	//!< Squad settings: keep the squad's current shared respawn count

	[Attribute("{6B10A1C0D2E3F403}Configs/SlottingGroups/COA_SquadTemplates.conf", params: "conf class=COA_SquadTemplateList", desc: "Squad configs admins can add from the Slot options popup")]
	protected ResourceName m_sSquadTemplateList;

	protected ref array<ref COA_SlottingGroup> m_aSquadTemplates;										//!< Loaded on first use
	protected ref array<string> m_aSquadTemplateNames;
	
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

			// With auto-roll, a slot moved into an open phase is first come like the rest of it;
			// a slot moved to a phase not open yet rolls when that phase opens
			COA_Gamemode gamemode = COA_Gamemode.GetInstance();
			if (gamemode)
			{
				int flags = slotData.GetRollFlags();
				bool open = IsSlotTypeOpenInPhase(slotData.GetSlotType(), gamemode.m_SlottingState);
				if (open && gamemode.m_bRollOnPhaseOpen && !(flags & COA_SlotData.ROLL_DONE))
				{
					UpdateSlotRollFlags(slotId, flags | COA_SlotData.ROLL_DONE);
					ClearSignUpsFor(COA_ERollSignUpKind.SLOT, slotId);
				}
				else if (!open && (flags & COA_SlotData.ROLL_DONE))
				{
					UpdateSlotRollFlags(slotId, flags & ~COA_SlotData.ROLL_DONE);
				}
			}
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
		ClearRollSignUp(newPlayerId);
	}
	
	//------------------------------------------------------------------------------------------------
	void UpdateSlotLockedState(int slotId, bool isLocked = false)
	{
		COA_SlotData slotData = GetSlotData(slotId);
		
		if (slotData)
		{
			slotData.SetIsLockedSlot(isLocked);
			if (isLocked)
			{
				slotData.SetSlotCurrentPlayerId(0);

				// Locked slots are never rolled
				ClearSignUpsFor(COA_ERollSignUpKind.SLOT, slotId);
			}
			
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
	//! Server: removes sign-ups for slots that can't be rolled and squads that aren't rolled
	void ClearStaleSignUps()
	{
		if (!Replication.IsServer())
			return;

		array<ref COA_RollSignUp> cleared = {};
		foreach (COA_RollSignUp signUp : m_aRollSignUps)
		{
			if (signUp.m_eKind == COA_ERollSignUpKind.SLOT && !IsSlotRollable(GetSlotData(signUp.m_iTarget)))
				cleared.Insert(signUp);
			else if (signUp.m_eKind == COA_ERollSignUpKind.SQUAD && !IsSquadRolled(signUp.m_iTarget))
				cleared.Insert(signUp);
		}

		if (!cleared.IsEmpty())
			RemoveRollSignUps(cleared);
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
	//! Server: adds a sign-up and tells clients
	//! \param[in] playerId
	//! \param[in] kind COA_ERollSignUpKind
	//! \param[in] target Slot ID, group ID or COA_EFactions value
	void AddRollSignUp(int playerId, int kind, int target)
	{
		if (!Replication.IsServer() || kind == COA_ERollSignUpKind.NONE || HasRollSignUp(playerId, kind, target))
			return;

		SetRollSignUpLocal(playerId, kind, target, true);
		m_RplBroadcastManager.UpdateRollSignUp(playerId, kind, target, true);
	}

	//------------------------------------------------------------------------------------------------
	//! Server: removes one sign-up and tells clients
	//! \param[in] playerId
	//! \param[in] kind COA_ERollSignUpKind
	//! \param[in] target Slot ID, group ID or COA_EFactions value
	void RemoveRollSignUp(int playerId, int kind, int target)
	{
		if (!Replication.IsServer() || !HasRollSignUp(playerId, kind, target))
			return;

		SetRollSignUpLocal(playerId, kind, target, false);
		m_RplBroadcastManager.UpdateRollSignUp(playerId, kind, target, false);
	}

	//------------------------------------------------------------------------------------------------
	//! Server: removes the given sign-ups
	//! \param[in] signUps
	protected void RemoveRollSignUps(notnull array<ref COA_RollSignUp> signUps)
	{
		foreach (COA_RollSignUp signUp : signUps)
		{
			RemoveRollSignUp(signUp.m_iPlayerId, signUp.m_eKind, signUp.m_iTarget);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Adds or removes one sign-up; kind NONE removes all of the player's
	//! \param[in] playerId
	//! \param[in] kind COA_ERollSignUpKind
	//! \param[in] target
	//! \param[in] joined true to add
	void SetRollSignUpLocal(int playerId, int kind, int target, bool joined)
	{
		for (int i = m_aRollSignUps.Count() - 1; i >= 0; i--)
		{
			COA_RollSignUp existing = m_aRollSignUps[i];
			if (existing.m_iPlayerId != playerId)
				continue;

			if (kind == COA_ERollSignUpKind.NONE || (existing.m_eKind == kind && existing.m_iTarget == target))
				m_aRollSignUps.RemoveOrdered(i);
		}

		if (joined && kind != COA_ERollSignUpKind.NONE)
		{
			COA_RollSignUp signUp = new COA_RollSignUp();
			signUp.m_iPlayerId = playerId;
			signUp.m_eKind = kind;
			signUp.m_iTarget = target;
			m_aRollSignUps.Insert(signUp);
		}

		m_OnRollSignUpsChanged.Invoke();
	}

	//------------------------------------------------------------------------------------------------
	bool HasRollSignUp(int playerId, int kind, int target)
	{
		foreach (COA_RollSignUp signUp : m_aRollSignUps)
		{
			if (signUp.m_iPlayerId == playerId && signUp.m_eKind == kind && signUp.m_iTarget == target)
				return true;
		}

		return false;
	}

	//------------------------------------------------------------------------------------------------
	bool HasAnyRollSignUp(int playerId)
	{
		foreach (COA_RollSignUp signUp : m_aRollSignUps)
		{
			if (signUp.m_iPlayerId == playerId)
				return true;
		}

		return false;
	}

	//------------------------------------------------------------------------------------------------
	array<ref COA_RollSignUp> GetRollSignUps()
	{
		return m_aRollSignUps;
	}

	//------------------------------------------------------------------------------------------------
	int CountRollSignUps(int kind, int target)
	{
		int count;
		foreach (COA_RollSignUp signUp : m_aRollSignUps)
		{
			if (signUp.m_eKind == kind && signUp.m_iTarget == target)
				count++;
		}

		return count;
	}

	//------------------------------------------------------------------------------------------------
	//! \param[in] faction COA_EFactions
	//! \return how many players hold a sign-up for the side's slots, squads or the side itself
	int CountRollPlayersOnSide(int faction)
	{
		set<int> players = new set<int>();
		foreach (COA_RollSignUp signUp : m_aRollSignUps)
		{
			if (GetRollTargetFaction(signUp) == faction)
				players.Insert(signUp.m_iPlayerId);
		}

		return players.Count();
	}

	//------------------------------------------------------------------------------------------------
	//! Server: marks a squad as rolled as a whole and tells clients
	//! \param[in] groupId
	//! \param[in] rolled
	void SetSquadRolled(int groupId, bool rolled)
	{
		if (!Replication.IsServer())
			return;

		SetSquadRolledLocal(groupId, rolled);
		m_RplBroadcastManager.UpdateSquadRolled(groupId, rolled);

		if (!rolled)
			ClearSignUpsFor(COA_ERollSignUpKind.SQUAD, groupId);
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
	//! \param[in] faction
	//! \param[in] groupIds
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
	//! \param[in] faction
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
	//! \param[in] factionKey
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
		writer.WriteInt(m_aRollSignUps.Count());
		foreach (COA_RollSignUp signUp : m_aRollSignUps)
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
			m_aRollSignUps.Insert(signUp);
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
	ScriptInvoker GetOnRollSignUpsChanged()
	{
		return m_OnRollSignUpsChanged;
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
	//! The only side a spectator may see and follow under the mission's "Hide other sides from
	//! spectators" setting, or null when they may see every side: the setting is off, the player holds
	//! no slot (joined to spectate or never slotted), or they're an admin.
	//! Decided by the slot the player holds, never by a faction fallback: GetPlayerSlotFaction() calls
	//! slotless players CIV, which hid every player from them in missions without CIV slots. A player
	//! really slotted on CIV (hostages) is still limited to CIV.
	//! \param[in] playerId
	//! \return the side to limit the spectator to, or null for no limit
	Faction GetSpectatorSideFilter(int playerId)
	{
		COA_Gamemode gamemode = COA_Gamemode.GetInstance();
		if (!gamemode || !gamemode.m_bHideOtherSpectatorFactions)
			return null;

		if (SCR_Global.IsAdmin(playerId))
			return null;

		return GetPlayerSlotFaction(playerId, true);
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
		
		foreach (int i, COA_SlottingGroup slotGroup : factionSlots)
		{
			CreateSquad(factionKey, slotGroup, i);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Server: creates a squad and its slots from a template, at the bottom of its side
	//! \param[in] factionKey
	//! \param[in] slotGroup template
	//! \param[in] callsignIndex squad callsign index; -1 adds the template's callsign after every used one
	//! \return the new group, or null
	SCR_AIGroup CreateSquad(FactionKey factionKey, COA_SlottingGroup slotGroup, int callsignIndex = -1)
	{
		if (RplSession.Mode() == RplMode.Client || !slotGroup)
			return null;

		SCR_Faction scrFaction = SCR_Faction.Cast(GetGame().GetFactionManager().GetFactionByKey(factionKey));
		if (!scrFaction)
			return null;

		int factionEnum = GetFactionEnum(factionKey);
		if (callsignIndex < 0)
		{
			callsignIndex = GetNextSquadCallsignIndex(scrFaction);
			ApplySquadCallsign(factionEnum, callsignIndex, slotGroup.m_sCallsign);
			m_RplBroadcastManager.AddSquadCallsign(factionEnum, callsignIndex, slotGroup.m_sCallsign);
		}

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
		AssignSquadCallsign(group, scrFaction, callsignIndex);
		
		foreach(COA_EGearRole role : slotGroup.m_aSlots)
		{
			int respawns = slotGroup.GetRoleRespawnCount(role);
			if (slotGroup.m_eRespawnPoolType == COA_ERespawnPoolType.PER_GROUP)
				respawns = slotGroup.m_iGroupRespawns;

			AddSquadSlot(group, factionKey, role, slotGroup.m_eRespawnPoolType, respawns);
		}

		// Listed once its slots exist, so the slot lists count them
		AddToSquadOrder(factionEnum, group.GetGroupID());
		return group;
	}

	//------------------------------------------------------------------------------------------------
	//! Server: adds a slot to the bottom of a squad and tells clients
	//! \param[in] group
	//! \param[in] factionKey
	//! \param[in] role
	//! \param[in] respawnPoolType COA_ERespawnPoolType, used with Slot-Based respawns
	//! \param[in] respawns the slot's (or squad's shared) respawn count, -1 = unlimited
	//! \return the new slot ID, or 0 when the role isn't in the roles config
	protected int AddSquadSlot(SCR_AIGroup group, FactionKey factionKey, COA_EGearRole role, int respawnPoolType, int respawns)
	{
		COA_RolesConfig rolesConfig = COA_GearscriptManager.GetRolesConfig();
		if (!rolesConfig || !rolesConfig.FindRoleConfig(role))
			return 0;

		COA_SlotData slotData = new COA_SlotData;
		RplComponent groupRplComp = RplComponent.Cast(group.FindComponent(RplComponent));
		slotData.SetSlotCurrentGroup(groupRplComp.Id());
		slotData.SetSlotFactionKey(factionKey);
		slotData.SetSlotRole(role);

		// Seed the slot/group respawn pool when the mission is using Slot-Based respawns
		if (COA_Gamemode.GetInstance().m_eRespawnMode == COA_ERespawnMode.SLOT)
		{
			slotData.SetRespawnPoolType(respawnPoolType);
			slotData.SetSlotRespawnsRemaining(respawns);
		}

		// With auto-roll, a slot added after its phase opened is first come; without it, Roll now draws it
		COA_Gamemode gamemode = COA_Gamemode.GetInstance();
		if (gamemode.m_bRollOnPhaseOpen && IsSlotTypeOpenInPhase(slotData.GetSlotType(), gamemode.m_SlottingState))
			slotData.SetRollFlags(COA_SlotData.ROLL_DONE);

		m_iLatestSlotID++;
		slotData.SetSlotId(m_iLatestSlotID);
		slotData.SetSlotOrder(m_iLatestSlotID);
		m_mSlotsMap.Set(m_iLatestSlotID, slotData);
		m_RplBroadcastManager.UpdateSlotData(slotData);
		return m_iLatestSlotID;
	}

	//------------------------------------------------------------------------------------------------
	//! Server: sets a group's squad callsign index and keeps vanilla from giving it out again
	//! \param[in] group
	//! \param[in] faction
	//! \param[in] squadIndex
	protected void AssignSquadCallsign(SCR_AIGroup group, SCR_Faction faction, int squadIndex)
	{
		SCR_CallsignGroupComponent callsignComp = SCR_CallsignGroupComponent.Cast(group.FindComponent(SCR_CallsignGroupComponent));
		if (!callsignComp)
			return;

		callsignComp.DoAssignCallsign(0, 0, squadIndex);

		SCR_CallsignManagerComponent callsignManager = SCR_CallsignManagerComponent.Cast(GetGame().GetGameMode().FindComponent(SCR_CallsignManagerComponent));
		if (callsignManager)
			callsignManager.COA_ClaimGroupCallsign(faction, 0, 0, squadIndex);
	}

	//------------------------------------------------------------------------------------------------
	//! \param[in] faction
	//! \return a squad callsign index past the side's callsign names and every index its groups hold
	protected int GetNextSquadCallsignIndex(SCR_Faction faction)
	{
		array<ref SCR_CallsignInfo> squadNames = {};
		faction.GetCallsignInfo().GetSquadArray(squadNames);
		int next = squadNames.Count();

		foreach (SCR_AIGroup group : SCR_GroupsManagerComponent.GetInstance().GetPlayableGroupsByFaction(faction))
		{
			SCR_CallsignGroupComponent callsignComp = SCR_CallsignGroupComponent.Cast(group.FindComponent(SCR_CallsignGroupComponent));
			int company, platoon, squad;
			if (callsignComp && callsignComp.GetCallsignIndexes(company, platoon, squad) && squad >= next)
				next = squad + 1;
		}

		return next;
	}

	//------------------------------------------------------------------------------------------------
	//! All machines: names a squad callsign index of a side (kept for late joiners and re-init)
	//! \param[in] faction
	//! \param[in] index
	//! \param[in] callsign
	void ApplySquadCallsign(int faction, int index, string callsign)
	{
		bool known;
		foreach (int i, int addedIndex : m_aAddedCallsignIndexes)
		{
			if (addedIndex != index || m_aAddedCallsignFactions[i] != faction)
				continue;

			m_aAddedCallsigns[i] = callsign;
			known = true;
		}

		if (!known)
		{
			m_aAddedCallsignFactions.Insert(faction);
			m_aAddedCallsignIndexes.Insert(index);
			m_aAddedCallsigns.Insert(callsign);
		}

		SetSquadCallsignName(faction, index, callsign);
	}

	//------------------------------------------------------------------------------------------------
	//! Sets one squad callsign name, padding the array with vanilla's index-number names
	//! \param[in] faction
	//! \param[in] index
	//! \param[in] callsign
	protected void SetSquadCallsignName(int faction, int index, string callsign)
	{
		SCR_Faction scrFaction = SCR_Faction.Cast(GetGame().GetFactionManager().GetFactionByKey(typename.EnumToString(COA_EFactions, faction)));
		if (!scrFaction || !scrFaction.GetCallsignInfo())
			return;

		array<ref SCR_CallsignInfo> squadNames = {};
		scrFaction.GetCallsignInfo().GetSquadArray(squadNames);
		while (squadNames.Count() <= index)
		{
			SCR_CallsignInfo filler = new SCR_CallsignInfo();
			filler.SetCallsign(squadNames.Count().ToString());
			squadNames.Insert(filler);
		}

		SCR_CallsignInfo info = new SCR_CallsignInfo();
		info.SetCallsign(callsign);
		squadNames[index] = info;
		scrFaction.GetCallsignInfo().SetSquadArray(squadNames);
	}

	//------------------------------------------------------------------------------------------------
	protected void SaveAddedCallsigns(ScriptBitWriter writer)
	{
		writer.WriteInt(m_aAddedCallsigns.Count());
		foreach (int i, string callsign : m_aAddedCallsigns)
		{
			writer.WriteInt(m_aAddedCallsignFactions[i]);
			writer.WriteInt(m_aAddedCallsignIndexes[i]);
			writer.WriteString(callsign);
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void LoadAddedCallsigns(ScriptBitReader reader)
	{
		int count;
		reader.ReadInt(count);
		for (int i = 0; i < count; i++)
		{
			int faction, index;
			string callsign;
			reader.ReadInt(faction);
			reader.ReadInt(index);
			reader.ReadString(callsign);
			ApplySquadCallsign(faction, index, callsign);
		}
	}
	
	//------------------------------------------------------------------------------------------------
	//! Server: appends a group to the bottom of its side's squad order
	//! \param[in] faction
	//! \param[in] groupId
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

		int factionEnum = GetFactionEnum(factionKey);
		foreach (int i, string callsign : m_aAddedCallsigns)
		{
			if (m_aAddedCallsignFactions[i] == factionEnum)
				SetSquadCallsignName(factionEnum, m_aAddedCallsignIndexes[i], callsign);
		}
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
//	 SQUAD EDITING
//=============================================================================================================================================================================================================================================================================================================================================================

	//------------------------------------------------------------------------------------------------
	protected void LoadSquadTemplates()
	{
		if (m_aSquadTemplates)
			return;

		m_aSquadTemplates = {};
		m_aSquadTemplateNames = {};

		Resource listResource = BaseContainerTools.LoadContainer(m_sSquadTemplateList);
		if (!listResource || !listResource.IsValid())
			return;

		COA_SquadTemplateList list = COA_SquadTemplateList.Cast(BaseContainerTools.CreateInstanceFromContainer(listResource.GetResource().ToBaseContainer()));
		if (!list || !list.m_aTemplates)
			return;

		foreach (ResourceName templateName : list.m_aTemplates)
		{
			Resource resource = BaseContainerTools.LoadContainer(templateName);
			if (!resource || !resource.IsValid())
				continue;

			COA_SlottingGroup template = COA_SlottingGroup.Cast(BaseContainerTools.CreateInstanceFromContainer(resource.GetResource().ToBaseContainer()));
			if (!template)
				continue;

			m_aSquadTemplates.Insert(template);
			m_aSquadTemplateNames.Insert(GetTemplateDisplayName(templateName));
		}
	}

	//------------------------------------------------------------------------------------------------
	//! \param[in] templateName
	//! \return "Rifle Squad" for ".../COA_RifleSquad.conf"
	protected static string GetTemplateDisplayName(ResourceName templateName)
	{
		string file = FilePath.StripExtension(FilePath.StripPath(templateName.GetPath()));
		if (file.StartsWith("COA_"))
			file = file.Substring(4, file.Length() - 4);

		string upper = "ABCDEFGHIJKLMNOPQRSTUVWXYZ";
		string lower = "abcdefghijklmnopqrstuvwxyz";
		string name;
		for (int i = 0; i < file.Length(); i++)
		{
			string c = file.Get(i);
			if (i > 0 && upper.Contains(c) && lower.Contains(file.Get(i - 1)))
				name += " ";

			name += c;
		}

		return name;
	}

	//------------------------------------------------------------------------------------------------
	int GetSquadTemplateCount()
	{
		LoadSquadTemplates();
		return m_aSquadTemplates.Count();
	}

	//------------------------------------------------------------------------------------------------
	string GetSquadTemplateName(int index)
	{
		LoadSquadTemplates();
		if (!m_aSquadTemplateNames.IsIndexValid(index))
			return string.Empty;

		return m_aSquadTemplateNames[index];
	}

	//------------------------------------------------------------------------------------------------
	int GetSquadTemplateSlotCount(int index)
	{
		LoadSquadTemplates();
		if (!m_aSquadTemplates.IsIndexValid(index) || !m_aSquadTemplates[index].m_aSlots)
			return 0;

		return m_aSquadTemplates[index].m_aSlots.Count();
	}

	//------------------------------------------------------------------------------------------------
	//! Server: adds a squad to the bottom of a side
	//! \param[in] factionKey
	//! \param[in] templateIndex index in the template list; -1 = a squad with one Rifleman slot
	//! \return the new group, or null when refused
	SCR_AIGroup AddSquad(FactionKey factionKey, int templateIndex)
	{
		if (!Replication.IsServer() || GetFactionEnum(factionKey) < 0)
			return null;

		COA_SlottingGroup source;
		if (templateIndex >= 0)
		{
			LoadSquadTemplates();
			if (!m_aSquadTemplates.IsIndexValid(templateIndex))
				return null;

			source = m_aSquadTemplates[templateIndex];
		}
		else
		{
			source = new COA_SlottingGroup();
			source.m_sCallsign = "SQUAD";
			source.m_FlagType = COA_EFlagType.INFANTRY;
			source.m_aSlots = {COA_EGearRole.RIFLEMAN};
			source.m_iGroupRespawns = -1;
		}

		SCR_Faction faction = SCR_Faction.Cast(GetGame().GetFactionManager().GetFactionByKey(factionKey));
		if (!faction)
			return null;

		COA_SlottingGroup template = new COA_SlottingGroup();
		template.m_sCallsign = GetUniqueSquadCallsign(faction, source.m_sCallsign);
		template.m_FlagType = source.m_FlagType;
		template.m_aSlots = source.m_aSlots;
		template.m_eRespawnPoolType = source.m_eRespawnPoolType;
		template.m_iGroupRespawns = source.m_iGroupRespawns;
		template.m_aRoleRespawns = source.m_aRoleRespawns;

		return CreateSquad(factionKey, template);
	}

	//------------------------------------------------------------------------------------------------
	//! \param[in] faction
	//! \param[in] callsign
	//! \return callsign, or "callsign (N)" when a group of the side already uses it
	protected string GetUniqueSquadCallsign(SCR_Faction faction, string callsign)
	{
		set<string> used = new set<string>();
		foreach (SCR_AIGroup group : SCR_GroupsManagerComponent.GetInstance().GetPlayableGroupsByFaction(faction))
		{
			string company, platoon, squad, character, format;
			group.GetCallsigns(company, platoon, squad, character, format);
			used.Insert(squad);
		}

		string result = callsign;
		for (int n = 2; used.Contains(result); n++)
		{
			result = string.Format("%1 (%2)", callsign, n);
		}

		return result;
	}

	//------------------------------------------------------------------------------------------------
	//! Server: applies the Slot options popup for one side
	//! \param[in] factionKey
	//! \param[in] squadOrder every group ID of the side, top first
	//! \param[in] rollMode COA_ERollMode for the side
	//! \param[in] rollSpecialties all sides
	//! \param[in] rollOnPhaseOpen all sides
	//! \return false when refused (game running, unknown side or order not matching the side's squads)
	bool ApplySlotOptions(FactionKey factionKey, notnull array<int> squadOrder, int rollMode, bool rollSpecialties, bool rollOnPhaseOpen)
	{
		int faction = GetFactionEnum(factionKey);
		if (!Replication.IsServer() || faction < 0)
			return false;

		if (rollMode < COA_ERollMode.OFF || rollMode > COA_ERollMode.CHOSEN)
			return false;

		array<int> current = GetSquadOrder(faction);
		if (squadOrder.Count() != current.Count())
			return false;

		set<int> seen = new set<int>();
		foreach (int groupId : squadOrder)
		{
			if (current.Find(groupId) < 0 || seen.Contains(groupId))
				return false;

			seen.Insert(groupId);
		}

		SetSquadOrder(faction, squadOrder);

		COA_Gamemode gamemode = COA_Gamemode.GetInstance();
		gamemode.SetRollMode(factionKey, rollMode);
		gamemode.SetRollOptions(rollSpecialties, rollOnPhaseOpen);

		// Side sign-ups end when the side stops rolling every slot
		if (rollMode != COA_ERollMode.EVERY_SLOT)
		{
			array<ref COA_RollSignUp> cleared = {};
			foreach (COA_RollSignUp signUp : m_aRollSignUps)
			{
				if (signUp.m_eKind == COA_ERollSignUpKind.SIDE && signUp.m_iTarget == faction)
					cleared.Insert(signUp);
			}

			RemoveRollSignUps(cleared);
		}

		// With auto-roll on, the side's open slots are drawn with its new mode; Slot options sends one request per side
		if (rollOnPhaseOpen)
			gamemode.DrawPhase(gamemode.m_SlottingState, factionKey);

		ClearStaleSignUps();
		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! \param[in] playerId
	//! \param[in] groupId
	//! \return true when the player holds a Squad Leader slot in that group
	bool IsSquadLeaderOf(int playerId, int groupId)
	{
		COA_SlotData slotData = GetSlotData(GetPlayerSlotID(playerId));
		return slotData && slotData.GetSlotType() == COA_ESlotType.SQUAD_LEADER && GetSlotGroupId(slotData) == groupId;
	}

	//------------------------------------------------------------------------------------------------
	//! \param[in] playerId
	//! \param[in] isAdmin
	//! \param[in] groupId
	//! \return true when the player may change a squad's color teams (admins, or that squad's Squad Leader)
	bool CanSetSquadColors(int playerId, bool isAdmin, int groupId)
	{
		return isAdmin || IsSquadLeaderOf(playerId, groupId);
	}

	//------------------------------------------------------------------------------------------------
	//! Server: called after the Squad settings popup changes a squad
	//! \param[in] groupId
	protected void OnSquadSlotsChanged(int groupId)
	{
	}

	//------------------------------------------------------------------------------------------------
	//! Server: called after color picks change the color override of these slots
	//! \param[in] slotIds
	protected void OnSlotColorsChanged(notnull array<int> slotIds)
	{
	}

	//------------------------------------------------------------------------------------------------
	//! Server: removes every sign-up of a kind for one target
	//! \param[in] kind
	//! \param[in] target
	protected void ClearSignUpsFor(int kind, int target)
	{
		array<ref COA_RollSignUp> cleared = {};
		foreach (COA_RollSignUp signUp : m_aRollSignUps)
		{
			if (signUp.m_eKind == kind && signUp.m_iTarget == target)
				cleared.Insert(signUp);
		}

		RemoveRollSignUps(cleared);
	}

	//------------------------------------------------------------------------------------------------
	//! Server: empties a slot, drops its sign-ups and removes it
	//! \param[in] slotId
	protected void DeleteSlot(int slotId)
	{
		COA_SlotData slotData = GetSlotData(slotId);
		if (!slotData)
			return;

		if (slotData.GetSlotCurrentPlayerId() > 0)
			UpdateSlotPlayerID(slotId, 0);

		ClearSignUpsFor(COA_ERollSignUpKind.SLOT, slotId);
		RemoveSlot(slotId);
	}

	//------------------------------------------------------------------------------------------------
	//! Server: deletes a squad and its slots; its players lose their slot
	//! \param[in] group
	//! \return false when refused
	bool DeleteSquad(SCR_AIGroup group)
	{
		if (!Replication.IsServer() || !group)
			return false;

		RplComponent rpl = RplComponent.Cast(group.FindComponent(RplComponent));
		if (!rpl)
			return false;

		int groupId = group.GetGroupID();
		foreach (int slotId : GetAllSlotIDsForGroup(rpl.Id()))
		{
			DeleteSlot(slotId);
		}

		ClearSignUpsFor(COA_ERollSignUpKind.SQUAD, groupId);
		if (IsSquadRolled(groupId))
			SetSquadRolled(groupId, false);

		Faction faction = group.GetFaction();
		if (faction)
		{
			int factionEnum = GetFactionEnum(faction.GetFactionKey());
			array<int> order = GetSquadOrder(factionEnum);
			if (order.RemoveItemOrdered(groupId))
				SetSquadOrder(factionEnum, order);
		}

		SCR_GroupsManagerComponent.GetInstance().DeleteGroupDelayed(group);
		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! Server: applies the admin Squad settings popup
	//! \param[in] group
	//! \param[in] callsign display name; empty or the mission callsign clears the custom name
	//! \param[in] flagType COA_EFlagType, -1 keeps the flag
	//! \param[in] respawnPoolType COA_ERespawnPoolType
	//! \param[in] sharedRespawns the squad's shared respawns (PER_GROUP), -1 = unlimited, SHARED_RESPAWNS_KEEP = unchanged
	//! \param[in] locked every slot locked
	//! \param[in] hidden squad hidden from players (private group)
	//! \param[in] squadRolled the squad rolls as a whole
	//! \param[in] slotIds the squad's slots top first; 0 = a new slot
	//! \param[in] roles COA_EGearRole per entry
	//! \param[in] rolled 1 = the slot is chosen for rolling
	//! \param[in] colors color override per entry, -1 = default
	//! \return false when refused (nothing changes)
	bool ApplySquadSettings(SCR_AIGroup group, string callsign, int flagType, int respawnPoolType, int sharedRespawns, bool locked, bool hidden, bool squadRolled, notnull array<int> slotIds, notnull array<int> roles, notnull array<int> rolled, notnull array<int> colors)
	{
		if (!Replication.IsServer() || !group)
			return false;

		int count = slotIds.Count();
		if (count == 0 || roles.Count() != count || rolled.Count() != count || colors.Count() != count)
			return false;

		RplComponent rpl = RplComponent.Cast(group.FindComponent(RplComponent));
		Faction faction = group.GetFaction();
		COA_RolesConfig rolesConfig = COA_GearscriptManager.GetRolesConfig();
		if (!rpl || !faction || !rolesConfig)
			return false;

		array<int> current = GetAllSlotIDsForGroup(rpl.Id());
		set<int> listed = new set<int>();
		foreach (int i, int slotId : slotIds)
		{
			if (!rolesConfig.FindRoleConfig(roles[i]))
				return false;

			if (slotId == 0)
				continue;

			if (!current.Contains(slotId) || listed.Contains(slotId))
				return false;

			listed.Insert(slotId);
		}

		// Name and flag
		callsign.TrimInPlace();
		if (callsign == group.COA_GetMissionCallsign())
			callsign = string.Empty;

		if (callsign != group.GetCustomName())
			group.SetCustomName(callsign, 0);

		SCR_Faction scrFaction = SCR_Faction.Cast(faction);
		array<string> flagNames = {};
		if (scrFaction)
			scrFaction.GetFlagNames(flagNames);

		if (flagType >= 0 && flagType < flagNames.Count())
			group.SetGroupFlag(flagType, true);

		if (group.IsPrivate() != hidden)
		{
			group.SetPrivate(hidden);

			// Hidden squads are never rolled
			if (hidden)
			{
				ClearSignUpsFor(COA_ERollSignUpKind.SQUAD, group.GetGroupID());
				foreach (int slotId : current)
				{
					ClearSignUpsFor(COA_ERollSignUpKind.SLOT, slotId);
				}
			}
		}

		// Shared respawns left unchanged keep the squad's current pool, which may have been used meanwhile
		bool keepRespawns = respawnPoolType == COA_ERespawnPoolType.PER_GROUP && sharedRespawns == SHARED_RESPAWNS_KEEP;
		if (keepRespawns)
		{
			sharedRespawns = 0;
			if (!current.IsEmpty())
			{
				COA_SlotData firstSlot = GetSlotData(current[0]);
				respawnPoolType = firstSlot.GetRespawnPoolType();
				sharedRespawns = firstSlot.GetSlotRespawnsRemaining();
			}
		}

		// Kept slots in a new order, removed or added slots and roles change the squad's slots
		array<int> keptBefore = {};
		foreach (int slotId : current)
		{
			if (listed.Contains(slotId))
				keptBefore.Insert(slotId);
		}

		array<int> keptAfter = {};
		foreach (int slotId : slotIds)
		{
			if (slotId != 0)
				keptAfter.Insert(slotId);
		}

		bool slotsChanged = keptBefore.Count() != current.Count() || keptAfter.Count() != slotIds.Count();
		array<int> colorsChanged = {};
		foreach (int i, int slotId : keptBefore)
		{
			if (keptAfter[i] != slotId)
				slotsChanged = true;
		}

		// Slots left out are removed, new ones added at the bottom
		foreach (int slotId : current)
		{
			if (!listed.Contains(slotId))
				DeleteSlot(slotId);
		}

		FactionKey factionKey = faction.GetFactionKey();
		bool slotRespawns = COA_Gamemode.GetInstance().m_eRespawnMode == COA_ERespawnMode.SLOT;
		foreach (int i, int slotId : slotIds)
		{
			if (slotId == 0)
			{
				slotId = AddSquadSlot(group, factionKey, roles[i], respawnPoolType, sharedRespawns);
				if (slotId == 0)
					continue;
			}

			COA_SlotData slotData = GetSlotData(slotId);
			if (slotData.GetSlotRole() != roles[i])
			{
				UpdateSlotRole(slotId, roles[i]);
				slotsChanged = true;
			}

			if (slotData.GetSlotOrder() != i + 1)
				UpdateSlotOrder(slotId, i + 1);

			int flags = slotData.GetRollFlags() & ~COA_SlotData.ROLL_CHOSEN;
			if (rolled[i] != 0)
				flags |= COA_SlotData.ROLL_CHOSEN;

			if (flags != slotData.GetRollFlags())
				UpdateSlotRollFlags(slotId, flags);

			if (slotData.GetColorOverride() != colors[i])
			{
				UpdateSlotColorOverride(slotId, colors[i]);
				colorsChanged.Insert(slotId);
			}

			if (slotRespawns && !keepRespawns && (slotData.GetRespawnPoolType() != respawnPoolType || (respawnPoolType == COA_ERespawnPoolType.PER_GROUP && slotData.GetSlotRespawnsRemaining() != sharedRespawns)))
			{
				slotData.SetRespawnPoolType(respawnPoolType);
				if (respawnPoolType == COA_ERespawnPoolType.PER_GROUP)
					slotData.SetSlotRespawnsRemaining(sharedRespawns);

				m_RplBroadcastManager.UpdateSlotData(slotData);
			}
		}

		array<int> finalSlots = GetAllSlotIDsForGroup(rpl.Id());
		bool allLocked = true;
		foreach (int slotId : finalSlots)
		{
			if (!GetSlotData(slotId).GetIsLockedSlot())
				allLocked = false;
		}

		if (locked != allLocked)
		{
			foreach (int slotId : finalSlots)
			{
				UpdateSlotLockedState(slotId, locked);
			}
		}

		int groupId = group.GetGroupID();
		if (IsSquadRolled(groupId) != squadRolled)
			SetSquadRolled(groupId, squadRolled);

		ClearStaleSignUps();

		// Color picks alone reach only the players in those slots
		if (slotsChanged)
			OnSquadSlotsChanged(groupId);
		else if (!colorsChanged.IsEmpty())
			OnSlotColorsChanged(colorsChanged);

		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! Server: sets color overrides on a squad's slots (-1 = default)
	//! \param[in] group
	//! \param[in] slotIds
	//! \param[in] colors
	//! \return false when refused
	bool ApplySquadColors(SCR_AIGroup group, notnull array<int> slotIds, notnull array<int> colors)
	{
		if (!Replication.IsServer() || !group || slotIds.Count() != colors.Count())
			return false;

		RplComponent rpl = RplComponent.Cast(group.FindComponent(RplComponent));
		if (!rpl)
			return false;

		array<int> current = GetAllSlotIDsForGroup(rpl.Id());
		array<int> changed = {};
		foreach (int i, int slotId : slotIds)
		{
			if (!current.Contains(slotId) || GetSlotData(slotId).GetColorOverride() == colors[i])
				continue;

			UpdateSlotColorOverride(slotId, colors[i]);
			changed.Insert(slotId);
		}

		if (!changed.IsEmpty())
			OnSlotColorsChanged(changed);

		return true;
	}


//=============================================================================================================================================================================================================================================================================================================================================================
//	 ROLLING
//=============================================================================================================================================================================================================================================================================================================================================================

	//------------------------------------------------------------------------------------------------
	//! \param[in] slotData
	//! \return the slot's group ID, or -1
	int GetSlotGroupId(COA_SlotData slotData)
	{
		SCR_AIGroup group = COA_EntityHelper.GetGroupFromRplId(slotData.GetSlotCurrentGroup());
		if (!group)
			return -1;

		return group.GetGroupID();
	}

	//------------------------------------------------------------------------------------------------
	//! \param[in] slotData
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

		// Hidden squads are never drawn
		SCR_AIGroup group = COA_EntityHelper.GetGroupFromRplId(slotData.GetSlotCurrentGroup());
		if (group && group.IsPrivate())
			return false;

		// Zeus slots stay first come
		if (slotData.GetSlotRole() == COA_EGearRole.ZEUS)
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
		if (!Replication.IsServer() || !IsRollingOpen())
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

		array<ref COA_RollSignUp> signUps = {};
		foreach (COA_RollSignUp signUp : m_aRollSignUps)
		{
			if (!IsPlayerInASlot(signUp.m_iPlayerId))
				signUps.Insert(signUp);
		}

		// Side rolls end with the Everyone draw
		if (phase >= COA_ESlottingState.EVERYONE)
			ClearSignUpsFor(COA_ERollSignUpKind.SIDE, faction);

		if (slotIds.IsEmpty())
			return;

		map<int, int> winners = new map<int, int>();
		map<int, int> winKinds = new map<int, int>();
		COA_SlotRolling.Draw(slotIds, slotGroupIds, signUps, m_RolledSquads, faction, winners, winKinds);

		foreach (int slotId : slotIds)
		{
			UpdateSlotRollFlags(slotId, GetSlotData(slotId).GetRollFlags() | COA_SlotData.ROLL_DONE);

			int winner;
			if (winners.Find(slotId, winner))
			{
				int kind = winKinds.Get(slotId);

				// Taking the slot ends all of the winner's sign-ups
				UpdateSlotPlayerID(slotId, winner);

				COA_PlayerRplToOwnerManager ownerManager = COA_PlayerRplToOwnerManager.GetForPlayer(winner);
				if (ownerManager)
					ownerManager.ReceiveRollWon(slotId, kind);
			}
		}

		// Sign-ups for drawn slots end with the draw; other sign-ups of players who lost stay
		array<ref COA_RollSignUp> cleared = {};
		foreach (COA_RollSignUp signUp : m_aRollSignUps)
		{
			if (signUp.m_eKind == COA_ERollSignUpKind.SLOT && slotIds.Contains(signUp.m_iTarget))
				cleared.Insert(signUp);
		}

		RemoveRollSignUps(cleared);
	}

	//------------------------------------------------------------------------------------------------
	//! Server: adds a sign-up, or removes it when the player already has it; players can hold several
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

		if (HasRollSignUp(playerId, kind, target))
		{
			RemoveRollSignUp(playerId, kind, target);
			return true;
		}

		if (!IsRollTargetValid(kind, target))
			return false;

		AddRollSignUp(playerId, kind, target);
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
			return IsSideRollOpen(typename.EnumToString(COA_EFactions, target));

		return false;
	}

	//------------------------------------------------------------------------------------------------
	//! \param[in] factionKey
	//! \return true if the side rolls every slot and players can sign up for any of them, until the Everyone draw
	bool IsSideRollOpen(FactionKey factionKey)
	{
		COA_Gamemode gamemode = COA_Gamemode.GetInstance();
		if (!gamemode || gamemode.GetRollMode(factionKey) != COA_ERollMode.EVERY_SLOT)
			return false;

		// Without auto-roll the Everyone draw waits for an admin
		if (gamemode.m_bRollOnPhaseOpen && gamemode.m_SlottingState >= COA_ESlottingState.EVERYONE)
			return false;

		foreach (int slotId, COA_SlotData slotData : m_mSlotsMap)
		{
			if (slotData.GetSlotFactionKey() == factionKey && IsSlotRollable(slotData))
				return true;
		}

		return false;
	}

	//------------------------------------------------------------------------------------------------
	//! \return false once the mission has started, when rolls are over
	protected bool IsRollingOpen()
	{
		COA_Gamemode gamemode = COA_Gamemode.GetInstance();
		return gamemode && gamemode.m_GamemodeState < COA_EGamemodeState.GAME;
	}

	//------------------------------------------------------------------------------------------------
	//! Server: makes every slot open in a phase first come
	//! \param[in] phase COA_ESlottingState
	//! \param[in] factionKey only this side; empty = every side
	void MarkRollsDone(int phase, FactionKey factionKey = "")
	{
		if (!Replication.IsServer() || !IsRollingOpen())
			return;

		foreach (int slotId, COA_SlotData slotData : m_mSlotsMap)
		{
			if (!factionKey.IsEmpty() && slotData.GetSlotFactionKey() != factionKey)
				continue;

			int flags = slotData.GetRollFlags();
			if (!(flags & COA_SlotData.ROLL_DONE) && IsSlotTypeOpenInPhase(slotData.GetSlotType(), phase))
				UpdateSlotRollFlags(slotId, flags | COA_SlotData.ROLL_DONE);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Server: removes every sign-up for a side's slots, squads or the side itself
	//! \param[in] factionKey
	void ClearRollSignUps(FactionKey factionKey)
	{
		int faction = GetFactionEnum(factionKey);
		if (faction < 0)
			return;

		array<ref COA_RollSignUp> cleared = {};
		foreach (COA_RollSignUp signUp : m_aRollSignUps)
		{
			if (GetRollTargetFaction(signUp) == faction)
				cleared.Insert(signUp);
		}

		RemoveRollSignUps(cleared);
	}

	//------------------------------------------------------------------------------------------------
	//! \param[in] signUp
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
	//! Server: drops all of a player's sign-ups and tells clients
	//! \param[in] playerId
	void ClearRollSignUp(int playerId)
	{
		if (!Replication.IsServer() || !HasAnyRollSignUp(playerId))
			return;

		SetRollSignUpLocal(playerId, COA_ERollSignUpKind.NONE, 0, false);
		m_RplBroadcastManager.UpdateRollSignUp(playerId, COA_ERollSignUpKind.NONE, 0, false);
	}

	//------------------------------------------------------------------------------------------------
	//! Server: called when a player disconnects
	//! \param[in] playerId
	void OnPlayerLeft(int playerId)
	{
		ClearRollSignUp(playerId);
	}

//=============================================================================================================================================================================================================================================================================================================================================================
//	 SLOTTING PHASES
//=============================================================================================================================================================================================================================================================================================================================================================

	//------------------------------------------------------------------------------------------------
	//! \param[in] slotType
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
	//! \param[in] slotId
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
		SaveAddedCallsigns(writer);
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
		LoadAddedCallsigns(reader);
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