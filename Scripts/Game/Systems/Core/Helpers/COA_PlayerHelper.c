class COA_PlayerHelper
{
	//------------------------------------------------------------------------------------------------
	//! Remove player from their current group if any
	//! \param[in] playerId ID of the player to remove from group
	static void RemovePlayerFromCurrentGroup(int playerId)
	{
		SCR_AIGroup currentGroup = SCR_GroupsManagerComponent.GetInstance().GetPlayerGroup(playerId);
		if (currentGroup)
			currentGroup.RemovePlayer(playerId);
	}
	
	//------------------------------------------------------------------------------------------------
	//! Assign faction to player controller
	//! \param[in] playerController Player controller to assign faction to
	//! \param[in] faction Faction to assign
	static void AssignFactionToPlayer(SCR_PlayerController playerController, Faction faction)
	{
		if (!faction || !playerController)
			return;
			
		SCR_PlayerFactionAffiliationComponent affiliationComponent = SCR_PlayerFactionAffiliationComponent.Cast(
			playerController.FindComponent(SCR_PlayerFactionAffiliationComponent)
		);
		
		if (affiliationComponent)
			affiliationComponent.RequestFaction(faction);
	}
	
	//------------------------------------------------------------------------------------------------
	//! Assign character entity to player controller.
	//!
	//! Routes through vanilla's possess-spawn pipeline where possible, because that is the only path
	//! that reaches SCR_BaseGameMode.OnPlayerSpawnFinalize_S - which is in turn the only place
	//! m_OnPlayerSpawned is ever invoked, and the only place every registered SCR_BaseGameModeComponent
	//! gets its OnPlayerSpawnFinalize_S callback. Calling SetInitialMainEntity() directly possesses
	//! the entity correctly but silently skips all of that, so ~20 vanilla listeners (callsigns,
	//! commanding, SCR_AIGroup's gadget-loaded hook, seizing) and 9 vanilla components (spawn
	//! protection, XP, data collector, wave respawn timer, perceived faction, notifications) never
	//! fire - along with any third-party mod hooking either.
	//!
	//! The earlier attempt at RequestSpawn failed because of the guard in
	//! SCR_SpawnHandlerComponent.AssignEntity_S:
	//!     IEntity previous = playerController.GetControlledEntity();
	//!     if (previous == entity) return false;   // "Already controlling!"
	//! On a reconnect or re-initialization the player already controls the target entity, so the
	//! request aborted and finalization never ran - which is the stats-tracking failure that was
	//! observed. That case is now detected up front and skipped rather than requested, so the guard
	//! is never hit.
	//!
	//! Callers are always responsible for calling NotifyPlayerSpawned after this method returns.
	//! \param[in] playerController Player Controller to assign character to
	//! \param[in] character Character to assign to player
	static void AssignCharacterToPlayer(SCR_PlayerController playerController, COA_PlayerCharacter character)
	{
		if (!playerController || !character)
			return;

		// Already controlling this exact entity: there is nothing to assign, and requesting a spawn
		// would trip the AssignEntity_S guard above. Fall through to the direct call, which is
		// effectively idempotent here (re-transfers ownership, re-invokes m_OnPossessed) and matches
		// the behaviour this path has always had on re-init.
		if (playerController.GetControlledEntity() != character && RequestPossessSpawn(playerController, character))
		{
			// RequestSpawn returning true only means the request was sent. The authority can still drop
			// or refuse it with nothing logged, which leaves the player on their dead body with a frozen
			// camera, and the respawn screen can't help them either (#1754, deaths in aircraft).
			RplComponent characterRpl = RplComponent.Cast(character.FindComponent(RplComponent));
			if (characterRpl)
				GetGame().GetCallqueue().CallLater(VerifyPossession, POSSESSION_CHECK_MS, false, playerController.GetPlayerId(), characterRpl.Id());

			return;
		}

		playerController.SetInitialMainEntity(character);
	}

	protected static const int POSSESSION_CHECK_MS = 2000; //!< Possession is done within a few frames; this is far past that

	//------------------------------------------------------------------------------------------------
	//! Server: if the possess-spawn for a character has not happened and the player is still on a dead
	//! (or no) body, hand the character over directly and tell the client again.
	//! \param[in] playerId
	//! \param[in] characterId the character AssignCharacterToPlayer asked to give the player
	protected static void VerifyPossession(int playerId, RplId characterId)
	{
		PlayerManager playerManager = GetGame().GetPlayerManager();
		if (!playerManager.IsPlayerConnected(playerId))
			return;

		SCR_PlayerController playerController = SCR_PlayerController.Cast(playerManager.GetPlayerController(playerId));
		IEntity character = COA_EntityHelper.GetEntityFromRplId(characterId);
		if (!playerController || !character || character.IsDeleted())
			return;

		IEntity current = playerController.GetControlledEntity();
		if (current == character)
			return;

		// Only a player left without a living body, or a spectator whose respawn into their slot's
		// character didn't happen. One who has another living entity was given it on purpose since
		// (a later respawn, Zeus) and keeps it.
		if (current && !IsDeadCharacter(current) && !(COA_EntityHelper.IsSpectator(current) && IsPlayerSlotCharacter(playerId, characterId)))
			return;

		// The character has to still be free for the player
		if (IsDeadCharacter(character) || playerManager.GetPlayerIdFromControlledEntity(character) != 0)
			return;

		IEntity vehicle;
		if (current)
			vehicle = CompartmentAccessComponent.GetVehicleIn(current);

		Print(string.Format("[Coalition Lobby] WARNING: possess-spawn of %1 for player %2 did not happen (player still on %3, in vehicle %4) - assigning it directly",
			character, playerId, current, vehicle), LogLevel.WARNING);

		playerController.SetInitialMainEntity(character);

		if (playerController.GetControlledEntity() != character)
		{
			Print(string.Format("[Coalition Lobby] ERROR: player %1 could not be given control of %2 (still on %3, in vehicle %4)",
				playerId, character, playerController.GetControlledEntity(), vehicle), LogLevel.ERROR);
			return;
		}

		// The client's set-up for this character gives up after a few seconds when the character never
		// streams in, and one the player doesn't control may not, so send it again now that they do
		COA_RplBroadcastManager broadcastManager = COA_RplBroadcastManager.GetInstance();
		if (broadcastManager)
			broadcastManager.InitilizePlayerBroadcast(playerId, characterId);
	}

	//------------------------------------------------------------------------------------------------
	protected static bool IsPlayerSlotCharacter(int playerId, RplId characterId)
	{
		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		if (!slottingManager)
			return false;

		COA_SlotData slotData = slottingManager.GetPlayerSlotData(playerId);
		return slotData && slotData.GetSlotCurrentCharacter() == characterId;
	}

	//------------------------------------------------------------------------------------------------
	protected static bool IsDeadCharacter(IEntity entity)
	{
		ChimeraCharacter chimera = ChimeraCharacter.Cast(entity);
		if (!chimera)
			return false;

		CharacterControllerComponent controller = chimera.GetCharacterController();
		return controller && controller.IsDead();
	}

	//------------------------------------------------------------------------------------------------
	//! Hand the character over via SCR_PossessSpawnData, the vanilla path for "this entity already
	//! exists, give it to the player". This is the same call SCR_SpawnLogic and the Game Master make
	//! server-side (SCR_SpawnLogic.c:433, SCR_PlacingEditorComponent.c:916), and RequestRespawn is
	//! sealed and authority-aware, so it is safe to call from the server.
	//! \return true if the request was accepted; false if the caller should fall back to a direct
	//!         SetInitialMainEntity (respawn component missing, spawn lock held, handler unresolved)
	protected static bool RequestPossessSpawn(notnull SCR_PlayerController playerController, notnull COA_PlayerCharacter character)
	{
		SCR_RespawnComponent respawnComponent = SCR_RespawnComponent.Cast(playerController.FindComponent(SCR_RespawnComponent));
		if (!respawnComponent)
			return false;

		SCR_PossessSpawnData spawnData = SCR_PossessSpawnData.FromEntity(character);
		if (!spawnData || !spawnData.IsValid())
			return false;

		// The entity is already spawned and streamed, so there is nothing to preload - the Game
		// Master sets this for the same reason when possessing an entity it just placed.
		spawnData.SetSkipPreload(true);

		return respawnComponent.RequestSpawn(spawnData);
	}
}