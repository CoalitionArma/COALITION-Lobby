modded class SCR_InventoryStorageManagerComponent : ScriptedInventoryStorageManagerComponent
{
	//------------------------------------------------------------------------------------------------
	//! Intercept clothing removal to enforce gearscript uniform locking.
	//! Only blocks removal when ALL of the following are true:
	//!  1. The local client is the one performing the action (not server authority).
	//!  2. The owner entity is the locally controlled character (not a body being looted).
	//!  3. The owner is not a spectator.
	//!  5. The item's prefab is listed in the faction gearscript clothing config.
	//! Note: TryRemoveItemFromStorage is proto external and cannot be overridden in script.
	//! TryRemoveItemFromInventory is the scripted entry-point that the inventory UI calls,
	//! and it internally calls TryRemoveItemFromStorage — so this is the correct intercept point.
	//! 
	//! \param[in] item Item to check
	override bool CanMoveItem(IEntity item)
	{
		if (COA_Gamemode.GetInstance().m_bEnableClothesSwapping)
			return super.CanMoveItem(item);
		
		// Block removal if the item is a gearscript-assigned clothing piece.
		if (COA_ClothingHelper.IsGearscriptClothingPiece(item))
		{
			Print("[CRF] Uniform lock: blocked removal of gearscript clothing " + item.GetPrefabData().GetPrefabName(), LogLevel.DEBUG);
			return false;
		}

		return super.CanMoveItem(item);
	}
	
	//------------------------------------------------------------------------------------------------
	//! Try to equip the item into the slot (cloth)
	//! \param[in] pOwnerEntity
	override void EquipCloth( IEntity pOwnerEntity )
	{
		if (COA_Gamemode.GetInstance().m_bEnableClothesSwapping)
			return super.EquipCloth(pOwnerEntity);
		
		// Block removal if the item is a gearscript-assigned clothing piece.
		if (COA_ClothingHelper.IsGearscriptClothingPiece(pOwnerEntity))
		{
			Print("[CRF] Uniform lock: blocked swapping of gearscript clothing " + pOwnerEntity.GetPrefabData().GetPrefabName(), LogLevel.DEBUG);
			return;
		}
		
		super.EquipCloth(pOwnerEntity);
	}
	
	//------------------------------------------------------------------------------------------------
	//! Give a supply or support station item (medkit, wrench, ...) the faction of the character carrying it.
	//! Vanilla prefabs are affiliated with vanilla factions (US, USSR, FIA), which never match COA factions,
	//! and SCR_SupplyInventorySlotUI.IsDraggable refuses items whose faction differs from the player's.
	//! The character is the owner of this manager; storageOwner is only the storage the item went into
	//! (a backpack or vest for gearscript items), which has no faction.
	//! \param[in] item The item that was added
	protected void AffiliateItemWithCarrier(IEntity item)
	{
		if (!item)
			return;

		if (!SCR_ResourceComponent.FindResourceComponent(item) && !item.FindComponent(SCR_BaseSupportStationComponent))
			return;

		FactionAffiliationComponent itemFacComp = FactionAffiliationComponent.Cast(item.FindComponent(FactionAffiliationComponent));
		if (!itemFacComp)
			return;

		SCR_ChimeraCharacter character = SCR_ChimeraCharacter.Cast(GetOwner());
		if (!character)
			return;

		Faction faction = character.GetFaction();
		if (faction && itemFacComp.GetAffiliatedFaction() != faction)
			itemFacComp.SetAffiliatedFaction(faction);
	}

	//------------------------------------------------------------------------------------------------
	//! Callback triggered when an item is added to storage
	//! This is executed locally after the server completes an Insert/Move operation
	//! Contains special handling for radio equipment based on faction
	//! 
	//! \param[in] storageOwner The storage component that owns the item
	//! \param[in] item The item entity that was added
	override protected void OnItemAdded(BaseInventoryStorageComponent storageOwner, IEntity item)
	{		
		// Call the parent implementation first
		super.OnItemAdded(storageOwner, item);
		
		// Certain items (medkits, wrenches, etc) need to have their faction affiliation comp set. so we do that here.
		// Done on the authority so the faction replicates to every client.
		if (Replication.IsServer())
			AffiliateItemWithCarrier(item);
		
		if (RplSession.Mode() != RplMode.Client)
			return;
		
		// Skip radio validation if espionage is allowed and not in client mode
		if (COA_Gamemode.GetInstance() && COA_Gamemode.GetInstance().m_bMissionAllowsEspionage)
			return;

		// Check if the item is a radio
		BaseRadioComponent radioComp = BaseRadioComponent.Cast(item.FindComponent(BaseRadioComponent));
		if (!radioComp)
			return;
		
		// Get the player entity that owns this storage
		IEntity player = storageOwner.GetOwner().GetRootParent().GetRootParent().GetRootParent().GetRootParent();
		if (!player)
			return;
		
		// Get the faction affiliation component from the player
		FactionAffiliationComponent facComp = FactionAffiliationComponent.Cast(player.FindComponent(FactionAffiliationComponent));
		if (!facComp)
			return;
		
		if (!CVON_VONGameModeComponent.GetInstance())
		{
			// Delete radio if its encryption key doesn't match the player's faction
			switch(true)
			{
				// BLUFOR players must use "chickenNuggets" encryption
				case(facComp.GetAffiliatedFactionKey() == "BLUFOR" && radioComp.GetEncryptionKey() != "chickenNuggets"): 
				{
					SCR_EntityHelper.DeleteEntityAndChildren(item); 
					break;
				}
				
				// OPFOR players must use "coldBorscht" encryption
				case(facComp.GetAffiliatedFactionKey() == "OPFOR" && radioComp.GetEncryptionKey() != "coldBorscht"):  
				{
					SCR_EntityHelper.DeleteEntityAndChildren(item); 
					break;
				}
				
				// INDFOR players must use "candleSauce" encryption
				case(facComp.GetAffiliatedFactionKey() == "INDFOR" && radioComp.GetEncryptionKey() != "candleSauce"):  
				{
					SCR_EntityHelper.DeleteEntityAndChildren(item); 
					break;
				}
			};
		}
		
	}
}