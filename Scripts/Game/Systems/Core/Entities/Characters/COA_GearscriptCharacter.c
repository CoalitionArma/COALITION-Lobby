class COA_GearscriptCharacterClass : COA_PlayerCharacterClass
{
}

class COA_GearscriptCharacter : COA_PlayerCharacter
{
	protected COA_EGearRole m_GearRole;

	//! Set once a gearscript has been applied to this character, so the deferred EOnInit pass cannot
	//! wipe and rebuild a loadout that some other path (arsenal, gear reset) already applied.
	protected bool m_bGearApplied;

	//! Owner side: the weapon slot the server asked to have drawn, while its weapon is still arriving
	protected static const int SELECT_SLOT_RETRY_MS = 250;
	protected static const int SELECT_SLOT_ATTEMPTS = 20;
	protected int m_iPendingSelectSlot = -1;
	protected RplId m_PendingSelectWeaponId = RplId.Invalid();
	protected int m_iPendingSelectAttempts;

//=============================================================================================================================================================================================================================================================================================================================================================
//	 CHARACTER INITIALIZATION
//=============================================================================================================================================================================================================================================================================================================================================================
	
	//------------------------------------------------------------------------------------------------
	override void EOnInit(IEntity owner)
	{
		super.EOnInit(owner);
		
		COA_GearscriptManager gearscriptManager = COA_GearscriptManager.GetInstance();
		
		if (!GetGame().InPlayMode() || !gearscriptManager)
			return;

		// Identity (face, body, voice) is picked on the server only and replicated from there. Not on
		// clients: this runs again whenever a client streams the character in - a late joiner, or the
		// body leaving and re-entering the replication bubble - and rebuilding the head and body of a
		// corpse there throws away its ragdoll pose (the A-posed bodies), besides giving every client
		// its own random face.
		if (RplSession.Mode() != RplMode.Client)
			GetGame().GetCallqueue().Call(gearscriptManager.SetEntityIdentity, owner);

		// Apply gearscript if not on client.
		//
		// Deferred to end of frame on purpose. COA_GamemodeManager.InitilizePlayer() spawns this
		// character and hands it to the player synchronously, so this call lands AFTER the player
		// owns the entity. Equipping an unowned character leaves the player unable to reload, so do
		// not be tempted to make this synchronous or move it earlier.
		if (RplSession.Mode() != RplMode.Client)
			GetGame().GetCallqueue().Call(ApplyDeferredGear);
	}

	//------------------------------------------------------------------------------------------------
	//! End-of-frame gearscript pass, skipped if the gear was already applied synchronously.
	protected void ApplyDeferredGear()
	{
		if (m_bGearApplied)
			return;

		COA_GearscriptManager gearscriptManager = COA_GearscriptManager.GetInstance();
		if (!gearscriptManager)
			return;

		gearscriptManager.SetEntityGear(this, GetPrefabData().GetPrefabName());
	}

	//------------------------------------------------------------------------------------------------
	//! Called by COA_GearscriptManager.SetEntityGear once a loadout has actually been applied.
	void MarkGearApplied()
	{
		m_bGearApplied = true;
	}

	//------------------------------------------------------------------------------------------------
	bool IsGearApplied()
	{
		return m_bGearApplied;
	}
	
//=============================================================================================================================================================================================================================================================================================================================================================
//	 GEAR ROLE GETTER/SETTER METHODS
//=============================================================================================================================================================================================================================================================================================================================================================

	//------------------------------------------------------------------------------------------------
	void SetGearRole(COA_EGearRole role)
	{
		m_GearRole = role;
	}
	
	//------------------------------------------------------------------------------------------------
	COA_EGearRole GetGearRole()
	{
		return m_GearRole;
	}
	
//=============================================================================================================================================================================================================================================================================================================================================================
//	 WEAPON SELECTION METHODS
//=============================================================================================================================================================================================================================================================================================================================================================
	
	//------------------------------------------------------------------------------------------------
	//! RPC up to the owner to select the primary weapon (should only be executed on characters that a player is controlling)
	void SelectPrimaryWeapon()
	{
		Rpc(RpcDo_SelectPrimaryWeapon);
	}
	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	void RpcDo_SelectPrimaryWeapon()
	{
		IEntity entity = SCR_PlayerController.GetLocalControlledEntity();
		if (!entity)
			return;
		
		// Use the shared weapon selection logic from helper
		COA_WeaponHelper.SelectPrimaryWeaponForEntity(entity);
	}

	//------------------------------------------------------------------------------------------------
	//! Put the weapon in a specific weapon slot in the character's hands: on the owner for a player
	//! (the owner drives weapon selection), directly for AI. An owner RPC doesn't run on the machine
	//! that sends it, so a host's own character (Workbench) is handled directly as well.
	//! \param[in] slotIndex weapon slot to draw from
	//! \param[in] weaponId RplId of the weapon expected in that slot. A weapon the server has only
	//! just spawned reaches the owner a moment after this RPC, so the owner waits for exactly that
	//! weapon instead of drawing nothing (or whatever the slot still held). Invalid = any weapon.
	void SelectWeaponSlot(int slotIndex, RplId weaponId)
	{
		int playerId = GetGame().GetPlayerManager().GetPlayerIdFromControlledEntity(this);
		if (playerId > 0 && playerId != SCR_PlayerController.GetLocalPlayerId())
			Rpc(RpcDo_SelectWeaponSlot, slotIndex, weaponId);
		else
			RpcDo_SelectWeaponSlot(slotIndex, weaponId);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	void RpcDo_SelectWeaponSlot(int slotIndex, RplId weaponId)
	{
		// A newer request replaces one still waiting for its weapon
		GetGame().GetCallqueue().Remove(TrySelectWeaponSlot);
		m_iPendingSelectSlot = slotIndex;
		m_PendingSelectWeaponId = weaponId;
		m_iPendingSelectAttempts = SELECT_SLOT_ATTEMPTS;
		TrySelectWeaponSlot();
	}

	//------------------------------------------------------------------------------------------------
	//! Draws the slot's weapon once it has arrived, checking again every SELECT_SLOT_RETRY_MS until then
	protected void TrySelectWeaponSlot()
	{
		int slotIndex = m_iPendingSelectSlot;
		RplId weaponId = m_PendingSelectWeaponId;

		BaseWeaponManagerComponent weaponManager = GetWeaponManager();
		CharacterControllerComponent controller = GetCharacterController();
		if (!weaponManager || !controller || controller.GetLifeState() == ECharacterLifeState.DEAD)
			return;

		IEntity expected;
		if (weaponId.IsValid())
		{
			RplComponent rplComponent = RplComponent.Cast(Replication.FindItem(weaponId));
			if (rplComponent)
				expected = rplComponent.GetEntity();
		}

		array<WeaponSlotComponent> slots = {};
		weaponManager.GetWeaponsSlots(slots);
		foreach (WeaponSlotComponent slot : slots)
		{
			if (slot.GetWeaponSlotIndex() != slotIndex)
				continue;

			IEntity weapon = slot.GetWeaponEntity();
			if (!weapon)
				break;

			if (weaponId.IsValid() && weapon != expected)
				break;

			// Refused while the previous weapon is still being put away: try again
			if (controller.SelectWeapon(slot))
				return;

			break;
		}

		m_iPendingSelectAttempts--;
		if (m_iPendingSelectAttempts > 0)
			GetGame().GetCallqueue().CallLater(TrySelectWeaponSlot, SELECT_SLOT_RETRY_MS, false);
	}
}