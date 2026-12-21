class COA_SpectatorDamageReportEntry
{
	int m_iVictimPlayerId;
	string m_sVictimName;
	int m_iAttackerPlayerId;
	string m_sAttackerName;
	float m_fDamageValue;
	float m_fRangeMeters;
	string m_sDamageType;
	string m_sHitZone;
	string m_sBodyRegion;
	bool m_bFatal;
	int m_iWorldTime;
	string m_sWeaponName; // Gunshots only (the shooter's weapon, or the vehicle for a mounted gun), empty otherwise

	int m_iEventId;						// Server-assigned, unique per mission; 0 when unknown
	int m_iHitCount = 1;				// Hit zones merged into this event (one explosion = one event)
	ref array<float> m_aRegionDamage;	// Merged events only: damage per body region, see COA_SpectatorDamageReportStore.REGION_COUNT

	// Unconsciousness. A player knocked out and then shot dead has two events: the one that put them
	// down (m_bDowned, plus m_bKillCredit once they die without waking up) and the one that finished
	// them (m_bFatal + m_bFinish). The kill belongs to the first.
	bool m_bDowned;			// This hit knocked the victim unconscious
	bool m_bVictimDown;		// The victim was already unconscious when this hit landed
	bool m_bFinish;			// Fatal hit on a victim somebody else knocked out
	bool m_bKillCredit;		// The victim died without waking up after this hit knocked them out

	// Server only
	int m_iDamageType;
	float m_fWorstHitDamage;
	bool m_bSent;

	void COA_SpectatorDamageReportEntry(int victimPlayerId, string victimName, int attackerPlayerId, string attackerName, float damageValue, float rangeMeters, string damageType, string hitZone, string bodyRegion, bool fatal, int worldTime, string weaponName = "")
	{
		m_sWeaponName = weaponName;
		m_iVictimPlayerId = victimPlayerId;
		m_sVictimName = victimName;
		m_iAttackerPlayerId = attackerPlayerId;
		m_sAttackerName = attackerName;
		m_fDamageValue = damageValue;
		m_fWorstHitDamage = damageValue;
		m_fRangeMeters = rangeMeters;
		m_sDamageType = damageType;
		m_sHitZone = hitZone;
		m_sBodyRegion = bodyRegion;
		m_bFatal = fatal;
		m_iWorldTime = worldTime;
	}

	//------------------------------------------------------------------------------------------------
	//! The bools above as one number, for the network (COA_SpectatorDamageReportStore.FLAG_*)
	int GetFlags()
	{
		int flags;
		if (m_bFatal)
			flags |= COA_SpectatorDamageReportStore.FLAG_FATAL;

		if (m_bDowned)
			flags |= COA_SpectatorDamageReportStore.FLAG_DOWNED;

		if (m_bVictimDown)
			flags |= COA_SpectatorDamageReportStore.FLAG_VICTIM_DOWN;

		if (m_bFinish)
			flags |= COA_SpectatorDamageReportStore.FLAG_FINISH;

		if (m_bKillCredit)
			flags |= COA_SpectatorDamageReportStore.FLAG_KILL_CREDIT;

		return flags;
	}

	//------------------------------------------------------------------------------------------------
	//! Switch flags on (never off)
	void AddFlags(int flags)
	{
		if (flags & COA_SpectatorDamageReportStore.FLAG_FATAL)
			m_bFatal = true;

		if (flags & COA_SpectatorDamageReportStore.FLAG_DOWNED)
			m_bDowned = true;

		if (flags & COA_SpectatorDamageReportStore.FLAG_VICTIM_DOWN)
			m_bVictimDown = true;

		if (flags & COA_SpectatorDamageReportStore.FLAG_FINISH)
			m_bFinish = true;

		if (flags & COA_SpectatorDamageReportStore.FLAG_KILL_CREDIT)
			m_bKillCredit = true;
	}

	//------------------------------------------------------------------------------------------------
	//! Does this event count as a kill for its attacker? A finishing shot on somebody else's
	//! unconscious victim doesn't; knocking out a player who then dies does.
	bool IsKill()
	{
		return m_bKillCredit || (m_bFatal && !m_bFinish);
	}

	//------------------------------------------------------------------------------------------------
	//! Server: fold another hit zone of the same blast into this event. The event keeps the summed
	//! damage, names the worst-hit zone and remembers the damage per body region for the hit map.
	void AddHit(float damageValue, string hitZone, string bodyRegion)
	{
		if (!m_aRegionDamage)
		{
			m_aRegionDamage = {0, 0, 0, 0, 0, 0};
			COA_SpectatorDamageReportStore.AddRegionDamage(m_aRegionDamage, m_sBodyRegion, m_fDamageValue);
		}

		COA_SpectatorDamageReportStore.AddRegionDamage(m_aRegionDamage, bodyRegion, damageValue);
		m_fDamageValue += damageValue;
		m_iHitCount++;

		if (damageValue > m_fWorstHitDamage)
		{
			m_fWorstHitDamage = damageValue;
			m_sHitZone = hitZone;
			m_sBodyRegion = bodyRegion;
		}
	}
}

//! Server: what a character's damage manager remembers between hits (only made for player characters)
class COA_SpectatorDamageReportState
{
	ref COA_SpectatorDamageReportEntry m_Pending;	// Built this frame, broadcast on the next
	int m_iLastEventId;
	int m_iVictimPlayerId;
	bool m_bFatalReported;							// The death has its event - nothing after it is reported

	// Unconsciousness
	ref COA_SpectatorDamageReportEntry m_LastHit;		// Last hit taken while conscious
	ref COA_SpectatorDamageReportEntry m_LastOtherHit;	// Last hit taken while conscious that another player dealt
	ref COA_SpectatorDamageReportEntry m_DownedBy;		// Another player's hit that knocked this character out; null once awake again
	bool m_bUnconscious;
	int m_iDownedWorldTime;
}

class COA_SpectatorDamageReportStore
{
	static const int REGION_COUNT = 6; // head, torso, left arm, right arm, left leg, right leg

	// Event flags as sent over the network, see COA_SpectatorDamageReportEntry
	static const int FLAG_FATAL = 1;
	static const int FLAG_DOWNED = 2;
	static const int FLAG_VICTIM_DOWN = 4;
	static const int FLAG_FINISH = 8;
	static const int FLAG_KILL_CREDIT = 16;

	// Server: a player who passes out after an environment/self-inflicted hit (a fall, their own
	// grenade) was still knocked out by the last player to hit them, if that was this recent
	static const int DOWN_CREDIT_WINDOW_MS = 60000;

	protected const int MAX_DAMAGE_EVENTS = 1000;
	protected static ref array<ref COA_SpectatorDamageReportEntry> s_Lazy_s_aEntries;
	//! Created on first use: a static initialiser that runs code counts against the Game module's shared static-init budget
	protected static array<ref COA_SpectatorDamageReportEntry> s_aEntries()
	{
		if (!s_Lazy_s_aEntries)
		{
			s_Lazy_s_aEntries = new array<ref COA_SpectatorDamageReportEntry>();
		}
		return s_Lazy_s_aEntries;
	}
	protected static int s_iNextEventId;
	protected static ref ScriptInvoker s_OnPlayerDowned;

	//------------------------------------------------------------------------------------------------
	//! Server: invoked with (int victimPlayerId, int downerPlayerId) when a player is knocked
	//! unconscious. downerPlayerId is the player who gets the credit, 0 when nobody does (AI, a fall,
	//! their own grenade). Stats and recordings are kept by other mods; this is their hook.
	static ScriptInvoker GetOnPlayerDowned()
	{
		if (!s_OnPlayerDowned)
			s_OnPlayerDowned = new ScriptInvoker();

		return s_OnPlayerDowned;
	}

	//------------------------------------------------------------------------------------------------
	//! Forget everything - the store is static, so without this a new mission would show the last
	//! mission's hits against whoever holds the same player ids now
	static void Clear()
	{
		s_aEntries().Clear();
		s_iNextEventId = 0;
	}

	//------------------------------------------------------------------------------------------------
	//! Server: id for a new event
	static int NextEventId()
	{
		s_iNextEventId++;
		return s_iNextEventId;
	}

	//------------------------------------------------------------------------------------------------
	//! Server: send an event built by a damage manager (called directly, or a frame later from the callqueue)
	static void BroadcastPending(COA_SpectatorDamageReportEntry entry)
	{
		if (!entry || entry.m_bSent)
			return;

		entry.m_bSent = true;

		COA_RplBroadcastManager broadcastManager = COA_RplBroadcastManager.GetInstance();
		if (broadcastManager)
			broadcastManager.BroadcastSpectatorDamageReport(entry);
	}

	//------------------------------------------------------------------------------------------------
	//! Add damage to a per-region array (REGION_COUNT long). "Arm"/"Leg" without a side count for both.
	static void AddRegionDamage(notnull array<float> damage, string region, float value)
	{
		switch (region)
		{
			case "Head": { damage[0] = damage[0] + value; break; }
			case "Torso": { damage[1] = damage[1] + value; break; }
			case "Left Arm": { damage[2] = damage[2] + value; break; }
			case "Right Arm": { damage[3] = damage[3] + value; break; }
			case "Left Leg": { damage[4] = damage[4] + value; break; }
			case "Right Leg": { damage[5] = damage[5] + value; break; }
			case "Arm": { damage[2] = damage[2] + value; damage[3] = damage[3] + value; break; }
			case "Leg": { damage[4] = damage[4] + value; damage[5] = damage[5] + value; break; }
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Add an event's damage to a per-region array, spread over every region a merged event hit
	static void AddEntryRegionDamage(notnull array<float> damage, notnull COA_SpectatorDamageReportEntry entry)
	{
		if (!entry.m_aRegionDamage || entry.m_aRegionDamage.Count() != REGION_COUNT)
		{
			AddRegionDamage(damage, entry.m_sBodyRegion, entry.m_fDamageValue);
			return;
		}

		foreach (int i, float value : entry.m_aRegionDamage)
		{
			damage[i] = damage[i] + value;
		}
	}

	static void InsertEvent(int victimPlayerId, string victimName, int attackerPlayerId, string attackerName, float damageValue, float rangeMeters, string damageType, string hitZone, string bodyRegion, bool fatal, int worldTime, string weaponName = "", int eventId = 0, int hitCount = 1, array<float> regionDamage = null, int flags = 0)
	{
		if (victimPlayerId <= 0)
			return;

		if (victimName.IsEmpty())
			victimName = "Unknown";

		if (attackerName.IsEmpty())
			attackerName = "Environment";

		if (damageType.IsEmpty())
			damageType = "Unknown";

		if (hitZone.IsEmpty())
			hitZone = "Unknown";

		if (bodyRegion.IsEmpty())
			bodyRegion = "Unknown";

		COA_SpectatorDamageReportEntry entry = new COA_SpectatorDamageReportEntry(victimPlayerId, victimName, attackerPlayerId, attackerName, damageValue, rangeMeters, damageType, hitZone, bodyRegion, fatal, worldTime, weaponName);
		entry.m_iEventId = eventId;
		entry.m_iHitCount = Math.Max(1, hitCount);
		entry.AddFlags(flags);
		if (regionDamage && regionDamage.Count() == REGION_COUNT)
		{
			entry.m_aRegionDamage = {};
			entry.m_aRegionDamage.Copy(regionDamage);
		}

		s_aEntries().Insert(entry);

		while (s_aEntries().Count() > MAX_DAMAGE_EVENTS)
			s_aEntries().RemoveOrdered(0);
	}

	static void GetEventsForPlayer(int playerId, notnull array<ref COA_SpectatorDamageReportEntry> outEntries)
	{
		outEntries.Clear();

		if (playerId <= 0)
			return;

		foreach (COA_SpectatorDamageReportEntry entry : s_aEntries())
		{
			if (entry.m_iVictimPlayerId == playerId || entry.m_iAttackerPlayerId == playerId)
				outEntries.Insert(entry);
		}
	}

	static string GetFatalBodyRegion(int playerId)
	{
		for (int i = s_aEntries().Count() - 1; i >= 0; i--)
		{
			COA_SpectatorDamageReportEntry entry = s_aEntries()[i];
			if (entry.m_iVictimPlayerId == playerId && entry.m_bFatal)
				return entry.m_sBodyRegion;
		}

		return string.Empty;
	}

	//! Most recent fatal event for a victim, or null
	static COA_SpectatorDamageReportEntry GetLatestFatalEntry(int playerId)
	{
		for (int i = s_aEntries().Count() - 1; i >= 0; i--)
		{
			COA_SpectatorDamageReportEntry entry = s_aEntries()[i];
			if (entry.m_iVictimPlayerId == playerId && entry.m_bFatal)
				return entry;
		}

		return null;
	}

	//! The kill-credit event of a victim's latest death: the hit that knocked them out before somebody
	//! else finished them. Null when that death had no such hit.
	static COA_SpectatorDamageReportEntry GetLatestKillCreditEntry(int playerId)
	{
		bool fatalSeen;
		for (int i = s_aEntries().Count() - 1; i >= 0; i--)
		{
			COA_SpectatorDamageReportEntry entry = s_aEntries()[i];
			if (entry.m_iVictimPlayerId != playerId)
				continue;

			if (entry.m_bKillCredit)
				return entry;

			// Reached an earlier death without finding one
			if (entry.m_bFatal)
			{
				if (fatalSeen)
					return null;

				fatalSeen = true;
			}
		}

		return null;
	}

	//! The server found out something about an already sent event: it was the one the victim died
	//! of, it knocked them out, ... (FLAG_*)
	//! \return true when the event is (still) in the store
	static bool MarkEventFlags(int victimPlayerId, int eventId, int flags)
	{
		if (victimPlayerId <= 0 || eventId <= 0)
			return false;

		for (int i = s_aEntries().Count() - 1; i >= 0; i--)
		{
			COA_SpectatorDamageReportEntry entry = s_aEntries()[i];
			if (entry.m_iEventId != eventId)
				continue;

			if (entry.m_iVictimPlayerId != victimPlayerId)
				return false;

			entry.AddFlags(flags);
			return true;
		}

		return false;
	}
}

modded class SCR_DamageManagerComponent
{
	// Only player characters get one, on their first reported hit
	protected ref COA_SpectatorDamageReportState m_COA_SpectatorDamageReportState;

	//------------------------------------------------------------------------------------------------
	override protected void OnDamage(notnull BaseDamageContext damageContext)
	{
		super.OnDamage(damageContext);

		if (damageContext.damageValue <= 0)
			return;

		// Only characters are reported - vehicles, buildings and props stop here
		if (!SCR_CharacterDamageManagerComponent.Cast(this))
			return;

		#ifndef WORKBENCH
		if (RplSession.Mode() == RplMode.Client)
			return;
		#endif

		COA_ReportSpectatorDamage(damageContext);
	}

	//------------------------------------------------------------------------------------------------
	//! Server: turn a hit on a player's character into a damage report event.
	//! The event is broadcast a frame later so that everything one blast does to a character (a grenade
	//! damages every hit zone it reaches, a fall several) goes out as one event, and so the death can
	//! still be attached to it whichever way round the engine reports the hit and the death.
	protected void COA_ReportSpectatorDamage(notnull BaseDamageContext damageContext)
	{
		if (!COA_ShouldReportSpectatorDamage(damageContext))
			return;

		IEntity victimEntity = GetOwner();
		PlayerManager playerManager = GetGame().GetPlayerManager();
		if (!victimEntity || !playerManager)
			return;

		bool destroyed = GetState() == EDamageState.DESTROYED;
		int worldTime = GetGame().GetWorld().GetWorldTime();
		COA_SpectatorDamageReportState state = m_COA_SpectatorDamageReportState;

		// Hits on a body whose death is already reported are not the player's damage any more
		if (state && state.m_bFatalReported)
			return;

		int victimPlayerId = playerManager.GetPlayerIdFromControlledEntity(victimEntity);
		if (victimPlayerId <= 0)
		{
			// The killing blow can arrive just after the player was taken off the character
			if (!state || !destroyed)
				return;

			victimPlayerId = state.m_iVictimPlayerId;
		}

		if (!state)
		{
			state = new COA_SpectatorDamageReportState();
			m_COA_SpectatorDamageReportState = state;
		}

		state.m_iVictimPlayerId = victimPlayerId;
		if (destroyed)
			state.m_bFatalReported = true;

		// The hit that knocks a character out can be reported just after the life state changed, in
		// the same frame - only later hits land on an unconscious victim
		bool victimDown = state.m_bUnconscious && worldTime > state.m_iDownedWorldTime;

		int attackerPlayerId;
		IEntity attackerEntity;
		if (damageContext.instigator)
		{
			attackerPlayerId = damageContext.instigator.GetInstigatorPlayerID();
			attackerEntity = damageContext.instigator.GetInstigatorEntity();
		}

		if (!attackerEntity && attackerPlayerId > 0)
			attackerEntity = playerManager.GetPlayerControlledEntity(attackerPlayerId);

		EDamageType damageType = damageContext.damageType;
		string hitZoneName = GetDamageReportHitZoneName(damageContext);
		string bodyRegion = GetDamageReportBodyRegion(victimEntity, damageContext, hitZoneName);

		// Same blast, another hit zone: add it to the event that is waiting to go out.
		// Bullets and melee stay one event per hit.
		COA_SpectatorDamageReportEntry pending = state.m_Pending;
		if (pending && !pending.m_bSent && damageType != EDamageType.KINETIC && damageType != EDamageType.MELEE
			&& pending.m_iWorldTime == worldTime && pending.m_iDamageType == damageType && pending.m_iAttackerPlayerId == attackerPlayerId)
		{
			pending.AddHit(damageContext.damageValue, hitZoneName, bodyRegion);
			if (destroyed)
				COA_SetSpectatorDamageReportFatal(state, pending);

			return;
		}

		// Keep the order: whatever was waiting goes first
		COA_SpectatorDamageReportStore.BroadcastPending(pending);

		string attackerName = "Environment";
		if (attackerPlayerId > 0)
			attackerName = playerManager.GetPlayerName(attackerPlayerId);
		else if (attackerEntity != victimEntity && ChimeraCharacter.Cast(attackerEntity))
			attackerName = "AI";

		float rangeMeters = -1;
		if (attackerEntity)
			rangeMeters = vector.Distance(victimEntity.GetOrigin(), attackerEntity.GetOrigin());

		// The shooter's weapon. Only gunshots: for grenades and explosives the held weapon isn't what did it.
		string weaponName;
		if (damageType == EDamageType.KINETIC)
			weaponName = GetDamageReportWeaponName(attackerEntity);

		COA_SpectatorDamageReportEntry entry = new COA_SpectatorDamageReportEntry(victimPlayerId, playerManager.GetPlayerName(victimPlayerId), attackerPlayerId, attackerName,
			damageContext.damageValue, rangeMeters, COA_DamageHelper.GetDamageTypeString(damageType), hitZoneName, bodyRegion, false, worldTime, weaponName);
		entry.m_iEventId = COA_SpectatorDamageReportStore.NextEventId();
		entry.m_iDamageType = damageType;
		entry.m_bVictimDown = victimDown;

		state.m_Pending = entry;
		state.m_iLastEventId = entry.m_iEventId;

		// Who gets the credit if this character now passes out
		if (!victimDown)
		{
			state.m_LastHit = entry;
			if (attackerPlayerId > 0 && attackerPlayerId != victimPlayerId)
				state.m_LastOtherHit = entry;
		}

		if (destroyed)
			COA_SetSpectatorDamageReportFatal(state, entry);

		GetGame().GetCallqueue().Call(COA_SpectatorDamageReportStore.BroadcastPending, entry);
	}

	//------------------------------------------------------------------------------------------------
	protected string GetDamageReportWeaponName(IEntity attackerEntity)
	{
		ChimeraCharacter attacker = ChimeraCharacter.Cast(attackerEntity);
		if (!attacker)
			return string.Empty;

		// Mounted guns: the gunner's own weapon manager doesn't hold the turret weapon, so name the vehicle.
		// Passengers firing their own rifles fall through to the normal case.
		CompartmentAccessComponent compartmentAccess = attacker.GetCompartmentAccessComponent();
		if (compartmentAccess && TurretCompartmentSlot.Cast(compartmentAccess.GetCompartment()))
		{
			IEntity vehicle = compartmentAccess.GetVehicleCompartmentManagerOwner();
			if (vehicle && vehicle.GetPrefabData())
				return COA_LoadoutPreviewHelper.GetDisplayName(vehicle.GetPrefabData().GetPrefabName());
		}

		BaseWeaponManagerComponent weaponManager = attacker.GetWeaponManager();
		if (!weaponManager || !weaponManager.GetCurrentWeapon())
			return string.Empty;

		IEntity weapon = weaponManager.GetCurrentWeapon().GetOwner();
		if (!weapon || !weapon.GetPrefabData())
			return string.Empty;

		return COA_LoadoutPreviewHelper.GetDisplayName(weapon.GetPrefabData().GetPrefabName());
	}

	//------------------------------------------------------------------------------------------------
	//! The character died (called from SCR_CharacterDamageManagerComponent.OnDamageStateChanged).
	//! The hit that did it may not have reached OnDamage yet, so which event was fatal is settled a
	//! frame later.
	protected void COA_MarkLatestSpectatorDamageReportFatal()
	{
		// The damage state also changes on clients, where a broadcast RPC would just run locally
		#ifndef WORKBENCH
		if (RplSession.Mode() == RplMode.Client)
			return;
		#endif

		if (!m_COA_SpectatorDamageReportState || m_COA_SpectatorDamageReportState.m_bFatalReported)
			return;

		GetGame().GetCallqueue().Call(COA_ResolveSpectatorDamageReportFatal);
	}

	//------------------------------------------------------------------------------------------------
	//! Server: no hit was reported as the fatal one (bleeding out, a delayed death, a hit that arrived
	//! before the death did) - the last hit this character took becomes the fatal one
	protected void COA_ResolveSpectatorDamageReportFatal()
	{
		COA_SpectatorDamageReportState state = m_COA_SpectatorDamageReportState;
		if (!state || state.m_bFatalReported)
			return;

		state.m_bFatalReported = true;

		if (state.m_Pending)
			COA_SetSpectatorDamageReportFatal(state, state.m_Pending);
	}

	//------------------------------------------------------------------------------------------------
	//! Server: this event is the one the character died of. If another player had knocked the
	//! character out and it never woke up, the kill is theirs and this event is only the finish.
	protected void COA_SetSpectatorDamageReportFatal(notnull COA_SpectatorDamageReportState state, notnull COA_SpectatorDamageReportEntry entry)
	{
		int flags = COA_SpectatorDamageReportStore.FLAG_FATAL;

		COA_SpectatorDamageReportEntry downedBy = state.m_DownedBy;
		if (downedBy && downedBy != entry && downedBy.m_iAttackerPlayerId != entry.m_iAttackerPlayerId)
		{
			flags |= COA_SpectatorDamageReportStore.FLAG_FINISH;

			// First, so clients know whose kill it is by the time the fatal event arrives
			COA_AddSpectatorDamageReportFlags(state, downedBy, COA_SpectatorDamageReportStore.FLAG_KILL_CREDIT);
		}

		COA_AddSpectatorDamageReportFlags(state, entry, flags);
	}

	//------------------------------------------------------------------------------------------------
	//! Server: flag an event. One that hasn't gone out yet takes the flags with it, one that has is
	//! corrected on the clients.
	protected void COA_AddSpectatorDamageReportFlags(notnull COA_SpectatorDamageReportState state, notnull COA_SpectatorDamageReportEntry entry, int flags)
	{
		entry.AddFlags(flags);
		if (!entry.m_bSent)
			return;

		COA_RplBroadcastManager broadcastManager = COA_RplBroadcastManager.GetInstance();
		if (broadcastManager && entry.m_iEventId > 0)
			broadcastManager.BroadcastSpectatorDamageReportFlags(state.m_iVictimPlayerId, entry.m_iEventId, flags);
	}

	//------------------------------------------------------------------------------------------------
	//! The character passed out, woke up or died (called from SCR_CharacterDamageManagerComponent.OnLifeStateChanged)
	protected void COA_OnSpectatorDamageReportLifeState(ECharacterLifeState previousLifeState, ECharacterLifeState newLifeState)
	{
		// The life state also changes on clients
		#ifndef WORKBENCH
		if (RplSession.Mode() == RplMode.Client)
			return;
		#endif

		// Never hit as a player's character: nothing to attribute
		COA_SpectatorDamageReportState state = m_COA_SpectatorDamageReportState;
		if (!state)
			return;

		if (newLifeState == ECharacterLifeState.ALIVE)
		{
			// Back on their feet: whoever knocked them out has no claim on a later death
			state.m_bUnconscious = false;
			state.m_DownedBy = null;
			return;
		}

		if (newLifeState != ECharacterLifeState.INCAPACITATED || state.m_bUnconscious)
			return;

		state.m_bUnconscious = true;
		state.m_iDownedWorldTime = GetGame().GetWorld().GetWorldTime();

		// The hit that did it may not have reached OnDamage yet, so who did it is settled a frame later
		GetGame().GetCallqueue().Call(COA_ResolveSpectatorDamageReportDowned);
	}

	//------------------------------------------------------------------------------------------------
	//! Server: work out which hit knocked this character out and who gets the credit for it
	protected void COA_ResolveSpectatorDamageReportDowned()
	{
		COA_SpectatorDamageReportState state = m_COA_SpectatorDamageReportState;
		if (!state || !state.m_bUnconscious || state.m_DownedBy)
			return;

		COA_SpectatorDamageReportEntry lastHit = state.m_LastHit;
		if (!lastHit)
			return;

		// The last hit taken while conscious, when another player dealt it. When it was the character's
		// own doing or the environment (a fall, bleeding into a faint after a grenade of their own), the
		// last player to hit them shortly before. An AI's hit is nobody's credit.
		COA_SpectatorDamageReportEntry downedBy;
		if (lastHit == state.m_LastOtherHit)
			downedBy = lastHit;
		else if (state.m_LastOtherHit && lastHit.m_sAttackerName != "AI" && state.m_iDownedWorldTime - state.m_LastOtherHit.m_iWorldTime <= COA_SpectatorDamageReportStore.DOWN_CREDIT_WINDOW_MS)
			downedBy = state.m_LastOtherHit;

		if (!downedBy)
		{
			// Nobody's credit, but the log still shows which hit put them down
			COA_AddSpectatorDamageReportFlags(state, lastHit, COA_SpectatorDamageReportStore.FLAG_DOWNED);
			COA_SpectatorDamageReportStore.GetOnPlayerDowned().Invoke(state.m_iVictimPlayerId, 0);
			return;
		}

		state.m_DownedBy = downedBy;
		COA_AddSpectatorDamageReportFlags(state, downedBy, COA_SpectatorDamageReportStore.FLAG_DOWNED);

		COA_SpectatorDamageReportStore.GetOnPlayerDowned().Invoke(state.m_iVictimPlayerId, downedBy.m_iAttackerPlayerId);
	}

	//------------------------------------------------------------------------------------------------
	//! Server: the hit by another player that knocked this character out, as long as it hasn't woken
	//! up since - still set on a body that died unconscious. Null otherwise.
	COA_SpectatorDamageReportEntry COA_GetDownedByEntry()
	{
		if (!m_COA_SpectatorDamageReportState)
			return null;

		return m_COA_SpectatorDamageReportState.m_DownedBy;
	}

	//------------------------------------------------------------------------------------------------
	//! Server: player id of whoever knocked this character out (see COA_GetDownedByEntry), 0 for nobody
	int COA_GetDownedByPlayerId()
	{
		COA_SpectatorDamageReportEntry downedBy = COA_GetDownedByEntry();
		if (!downedBy)
			return 0;

		return downedBy.m_iAttackerPlayerId;
	}

	//------------------------------------------------------------------------------------------------
	//! Only hits on hit zones with colliders count; damage passed on to virtual hit zones (health,
	//! blood, resilience, ACE organs) would otherwise be reported a second time
	protected bool COA_ShouldReportSpectatorDamage(notnull BaseDamageContext damageContext)
	{
		if (!damageContext.struckHitZone)
			return true;

		return damageContext.struckHitZone.HasColliderNodes();
	}

	//------------------------------------------------------------------------------------------------
	protected string GetDamageReportHitZoneName(notnull BaseDamageContext damageContext)
	{
		if (!damageContext.struckHitZone)
			return "Unknown";

		string hitZoneName = damageContext.struckHitZone.GetName();
		if (hitZoneName.IsEmpty())
			return "Unknown";

		return hitZoneName;
	}

	//------------------------------------------------------------------------------------------------
	protected string GetDamageReportBodyRegion(IEntity victimEntity, notnull BaseDamageContext damageContext, string hitZoneName)
	{
		// Character hit zones say which limb they belong to. Their names don't: "LArm", "RThigh"
		// and "LCalf" carry the side as one letter.
		SCR_CharacterHitZone characterHitZone = SCR_CharacterHitZone.Cast(damageContext.struckHitZone);
		if (characterHitZone)
		{
			switch (characterHitZone.GetHitZoneGroup())
			{
				case ECharacterHitZoneGroup.HEAD: return "Head";
				case ECharacterHitZoneGroup.UPPERTORSO: return "Torso";
				case ECharacterHitZoneGroup.LOWERTORSO: return "Torso";
				case ECharacterHitZoneGroup.LEFTARM: return "Left Arm";
				case ECharacterHitZoneGroup.RIGHTARM: return "Right Arm";
				case ECharacterHitZoneGroup.LEFTLEG: return "Left Leg";
				case ECharacterHitZoneGroup.RIGHTLEG: return "Right Leg";
			}
		}

		string lowerHitZone = hitZoneName;
		lowerHitZone.ToLower();

		if (lowerHitZone.Contains("head") || lowerHitZone.Contains("neck"))
			return "Head";

		if (lowerHitZone.Contains("arm") || lowerHitZone.Contains("hand") || lowerHitZone.Contains("shoulder"))
		{
			if (lowerHitZone.Contains("left") || lowerHitZone.Contains("l_"))
				return "Left Arm";

			if (lowerHitZone.Contains("right") || lowerHitZone.Contains("r_"))
				return "Right Arm";

			return "Arm";
		}

		if (lowerHitZone.Contains("leg") || lowerHitZone.Contains("foot") || lowerHitZone.Contains("thigh") || lowerHitZone.Contains("calf"))
		{
			if (lowerHitZone.Contains("left") || lowerHitZone.Contains("l_"))
				return "Left Leg";

			if (lowerHitZone.Contains("right") || lowerHitZone.Contains("r_"))
				return "Right Leg";

			return "Leg";
		}

		if (lowerHitZone.Contains("torso") || lowerHitZone.Contains("spine") || lowerHitZone.Contains("chest") || lowerHitZone.Contains("abdomen") || lowerHitZone.Contains("pelvis") || lowerHitZone.Contains("hips") || lowerHitZone.Contains("body"))
			return "Torso";

		if (victimEntity)
		{
			vector localHit = victimEntity.CoordToLocal(damageContext.hitPosition);
			if (localHit[1] > 1.45)
				return "Head";

			if (localHit[1] > 0.85)
				return "Torso";

			return "Leg";
		}

		return "Unknown";
	}
}
