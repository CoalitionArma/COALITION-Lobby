//------------------------------------------------------------------------------------------------
//! Server side of the admin "Rearm vehicle" action. Does what a full supply truck would:
//! - fills the loaded belt or magazine of every mounted weapon (turrets, coax, door guns),
//! - reloads empty rocket pod barrels with the pod's default rocket,
//! - tops up every magazine stored in the vehicle,
//! - puts back spare magazines from the vehicle's starting inventory that are missing.
//! Crew and passengers are skipped, so their own gear is untouched.
//! Permission is checked by the caller (COA_PlayerRplToAuthorityManager.RpcAsk_AdminRearmVehicle).
class COA_VehicleRearmHelper
{
	//! How far from the player a vehicle may be when they are not inside one
	static const float NEARBY_RADIUS = 15;

	protected IEntity m_NearestVehicle;
	protected float m_fNearestDistanceSq;
	protected vector m_vSearchCenter;

	protected int m_iWeaponsFilled;
	protected int m_iRocketsLoaded;
	protected int m_iMagazinesFilled;
	protected int m_iMagazinesRestocked;
	protected int m_iRestockFailed;

	//! Set once a weapon or ammo storage is found, so "already full" can be told apart from "no weapons"
	protected bool m_bHasAmmo;

	//------------------------------------------------------------------------------------------------
	//! The vehicle the player is in, else the nearest one within NEARBY_RADIUS of them.
	static IEntity FindPlayerVehicle(int playerId)
	{
		IEntity playerEntity = GetGame().GetPlayerManager().GetPlayerControlledEntity(playerId);
		if (!playerEntity)
			return null;

		IEntity vehicle = SCR_CompartmentAccessComponent.GetVehicleIn(playerEntity);
		if (vehicle)
			return vehicle;

		COA_VehicleRearmHelper search = new COA_VehicleRearmHelper();
		search.m_vSearchCenter = playerEntity.GetOrigin();
		search.m_fNearestDistanceSq = NEARBY_RADIUS * NEARBY_RADIUS;
		GetGame().GetWorld().QueryEntitiesBySphere(search.m_vSearchCenter, NEARBY_RADIUS, search.OnVehicleFound, search.IsVehicle, EQueryEntitiesFlags.DYNAMIC);
		return search.m_NearestVehicle;
	}

	//------------------------------------------------------------------------------------------------
	//! Rearms the vehicle on the server.
	//! \param[out] summary what was refilled, for the admin log
	//! \return false if nothing on the vehicle could take ammo
	static bool Rearm(notnull IEntity vehicle, out string summary)
	{
		if (!Replication.IsServer())
			return false;

		COA_VehicleRearmHelper rearm = new COA_VehicleRearmHelper();
		rearm.RearmEntity(vehicle);

		array<string> parts = {};
		if (rearm.m_iWeaponsFilled > 0)
			parts.Insert(string.Format("%1 weapon(s) filled", rearm.m_iWeaponsFilled));

		if (rearm.m_iRocketsLoaded > 0)
			parts.Insert(string.Format("%1 rocket(s) loaded", rearm.m_iRocketsLoaded));

		if (rearm.m_iMagazinesFilled > 0)
			parts.Insert(string.Format("%1 stored magazine(s) topped up", rearm.m_iMagazinesFilled));

		if (rearm.m_iMagazinesRestocked > 0)
			parts.Insert(string.Format("%1 spare magazine(s) restocked", rearm.m_iMagazinesRestocked));

		if (rearm.m_iRestockFailed > 0)
			parts.Insert(string.Format("%1 spare magazine(s) did not fit", rearm.m_iRestockFailed));

		if (parts.IsEmpty())
		{
			summary = "already full";
			return rearm.m_bHasAmmo;
		}

		summary = SCR_StringHelper.Join(", ", parts);
		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! Rearms the entity and the entities attached to it (turrets, weapon racks), skipping characters.
	protected void RearmEntity(notnull IEntity entity)
	{
		if (ChimeraCharacter.Cast(entity))
			return;

		RefillMountedWeapons(entity);

		InventoryStorageManagerComponent storageManager = InventoryStorageManagerComponent.Cast(entity.FindComponent(InventoryStorageManagerComponent));
		if (storageManager)
			RestockStorage(entity, storageManager);

		IEntity child = entity.GetChildren();
		while (child)
		{
			RearmEntity(child);
			child = child.GetSibling();
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Weapons mounted on this entity's weapon slots. Weapons lying in a storage aren't in a slot,
	//! so a rifle left in the cargo is not refilled.
	protected void RefillMountedWeapons(notnull IEntity entity)
	{
		array<Managed> slots = {};
		entity.FindComponents(WeaponSlotComponent, slots);

		array<Managed> muzzles = {};
		foreach (Managed slotManaged : slots)
		{
			WeaponSlotComponent slot = WeaponSlotComponent.Cast(slotManaged);
			if (!slot)
				continue;

			IEntity weapon = slot.GetWeaponEntity();
			if (!weapon)
				continue;

			muzzles.Clear();
			weapon.FindComponents(BaseMuzzleComponent, muzzles);
			foreach (Managed muzzleManaged : muzzles)
			{
				SCR_RocketEjectorMuzzleComponent rocketMuzzle = SCR_RocketEjectorMuzzleComponent.Cast(muzzleManaged);
				if (rocketMuzzle)
				{
					ReloadRocketPod(rocketMuzzle);
					continue;
				}

				BaseMuzzleComponent muzzle = BaseMuzzleComponent.Cast(muzzleManaged);
				if (!muzzle)
					continue;

				BaseMagazineComponent magazine = muzzle.GetMagazine();
				if (!magazine)
					continue;

				m_bHasAmmo = true;
				if (magazine.GetAmmoCount() >= magazine.GetMaxAmmoCount())
					continue;

				magazine.SetAmmoCount(magazine.GetMaxAmmoCount());
				m_iWeaponsFilled++;
			}
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Same as vanilla's Zeus "Rearm rocket pods" (SCR_RearmRocketPodsContextAction)
	protected void ReloadRocketPod(notnull SCR_RocketEjectorMuzzleComponent rocketMuzzle)
	{
		ResourceName rocketPrefab = rocketMuzzle.GetDefaultRocketPrefab();
		if (rocketPrefab.IsEmpty())
			return;

		m_bHasAmmo = true;

		// Kept in a variable: the prefab must stay loaded while rockets are spawned from it
		Resource resource;
		for (int i, count = rocketMuzzle.GetBarrelsCount(); i < count; i++)
		{
			if (!rocketMuzzle.CanReloadBarrel(i))
				continue;

			if (!resource)
			{
				resource = Resource.Load(rocketPrefab);
				if (!resource.IsValid())
					return;
			}

			IEntity rocket = GetGame().SpawnEntityPrefab(resource);
			if (!rocket)
				return;

			rocketMuzzle.ReloadBarrel(i, rocket);
			m_iRocketsLoaded++;
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Tops up the magazines stored on this entity and puts back missing magazines from its
	//! prefab's starting inventory (InitialInventoryItems).
	protected void RestockStorage(notnull IEntity entity, notnull InventoryStorageManagerComponent storageManager)
	{
		array<IEntity> items = {};
		storageManager.GetItems(items);

		// How many of each magazine prefab are on board now
		map<ResourceName, int> onBoard = new map<ResourceName, int>();
		foreach (IEntity item : items)
		{
			if (!item)
				continue;

			BaseMagazineComponent magazine = BaseMagazineComponent.Cast(item.FindComponent(BaseMagazineComponent));
			if (!magazine)
				continue;

			m_bHasAmmo = true;
			if (magazine.GetAmmoCount() < magazine.GetMaxAmmoCount())
			{
				magazine.SetAmmoCount(magazine.GetMaxAmmoCount());
				m_iMagazinesFilled++;
			}

			EntityPrefabData prefabData = item.GetPrefabData();
			if (!prefabData)
				continue;

			ResourceName prefab = prefabData.GetPrefabName();
			onBoard.Set(prefab, onBoard.Get(prefab) + 1);
		}

		array<ResourceName> startingMagazines = {};
		GetStartingMagazines(entity, startingMagazines);
		if (startingMagazines.IsEmpty())
			return;

		m_bHasAmmo = true;

		// The starting list repeats a prefab once per copy: anything past what is on board is missing
		map<ResourceName, int> needed = new map<ResourceName, int>();
		foreach (ResourceName prefab : startingMagazines)
		{
			needed.Set(prefab, needed.Get(prefab) + 1);
		}

		foreach (ResourceName prefab, int count : needed)
		{
			for (int i = onBoard.Get(prefab); i < count; i++)
			{
				if (storageManager.TrySpawnPrefabToStorage(prefab))
					m_iMagazinesRestocked++;
				else
					m_iRestockFailed++;
			}
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Magazine prefabs in the entity prefab's starting inventory, once per copy.
	protected static void GetStartingMagazines(notnull IEntity entity, notnull array<ResourceName> outPrefabs)
	{
		EntityPrefabData prefabData = entity.GetPrefabData();
		if (!prefabData)
			return;

		ResourceName entityPrefab = prefabData.GetPrefabName();
		if (entityPrefab.IsEmpty())
			return;

		// Kept in a variable: the prefab must stay loaded while its components are read
		Resource entityResource = Resource.Load(entityPrefab);
		IEntityComponentSource managerSource = SCR_BaseContainerTools.FindComponentSource(entityResource, InventoryStorageManagerComponent);
		if (!managerSource)
			return;

		BaseContainerList initialItems = managerSource.GetObjectArray("InitialInventoryItems");
		if (!initialItems)
			return;

		array<ResourceName> prefabs = {};
		for (int i, count = initialItems.Count(); i < count; i++)
		{
			prefabs.Clear();
			if (!initialItems.Get(i).Get("PrefabsToSpawn", prefabs) || !prefabs)
				continue;

			foreach (ResourceName prefab : prefabs)
			{
				if (IsMagazinePrefab(prefab))
					outPrefabs.Insert(prefab);
			}
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Only ammo is restocked: tools, jerry cans and medical kits in the starting inventory are not.
	protected static bool IsMagazinePrefab(ResourceName prefab)
	{
		if (prefab.IsEmpty())
			return false;

		Resource resource = Resource.Load(prefab);
		return SCR_BaseContainerTools.FindComponentSource(resource, BaseMagazineComponent) != null;
	}

	//------------------------------------------------------------------------------------------------
	bool IsVehicle(IEntity entity)
	{
		return Vehicle.Cast(entity) != null;
	}

	//------------------------------------------------------------------------------------------------
	bool OnVehicleFound(IEntity entity)
	{
		float distanceSq = vector.DistanceSq(entity.GetOrigin(), m_vSearchCenter);
		if (distanceSq < m_fNearestDistanceSq)
		{
			m_fNearestDistanceSq = distanceSq;
			m_NearestVehicle = entity;
		}

		return true; // keep searching for a closer one
	}
}
