//------------------------------------------------------------------------------------------------
// Picks a role's clothing from the gearscript's random pools so that the kit still fits.
//
// Clothing pools are random per spawn, and some options hold far less than others (a palm cloak
// in a backpack pool next to field packs). A role with a big kit - a medic above all - then loses
// most of its items on an unlucky roll. This keeps the roll random wherever the kit fits anyway and
// only narrows a pool to its roomier options when the kit would otherwise not fit.
//
// Volumes are the same estimate the gear check uses (COA_GearCheckValidator / COA_GearPrefabHelper):
// prefab data only, nothing is spawned, results are cached for the session.
//------------------------------------------------------------------------------------------------
class COA_GearCapacityHelper
{
	//! Spare room asked for on top of the estimated kit volume. The estimate skips items without
	//! volume data and items do not pack perfectly across several small storages.
	protected static const float HEADROOM = 1.15;

	protected static ref map<string, float> s_Lazy_s_mNeededVolume;
	//! Created on first use: a static initialiser that runs code counts against the Game module's shared static-init budget
	protected static map<string, float> s_mNeededVolume()
	{
		if (!s_Lazy_s_mNeededVolume)
		{
			s_Lazy_s_mNeededVolume = new map<string, float>();
		}
		return s_Lazy_s_mNeededVolume;
	}

	//------------------------------------------------------------------------------------------------
	//! \param[in] gearScript Gearscript resource, used with faction and role as the cache key
	//! \param[out] picks Clothing type -> prefab to wear. Left empty when any roll fits (or nothing
	//! can be estimated): the caller then rolls each pool as usual.
	static void PickClothing(FactionKey faction, ResourceName gearScript, COA_GearScriptConfig gearConfig, COA_GearScriptContainer gearSettings, COA_EGearRole role, notnull map<int, ResourceName> picks)
	{
		picks.Clear();

		if (!gearConfig || !gearSettings)
			return;

		COA_RolesConfig rolesConfig = COA_GearscriptManager.GetRolesConfig();
		if (!rolesConfig)
			return;

		COA_RoleConfig roleConfig = rolesConfig.FindRoleConfig(role);
		if (!roleConfig)
			return;

		// Worn clothing per type: default clothing, then the role's custom clothing replaces types
		// (same order COA_GearscriptManager.ApplyClothing applies them in)
		array<int> types = {};
		array<ref array<ResourceName>> pools = {};
		if (gearConfig.m_DefaultClothing)
		{
			foreach (COA_Clothing clothing : gearConfig.m_DefaultClothing)
			{
				if (clothing != null)
					SetPool(types, pools, clothing.m_iClothingType, clothing.m_ClothingPrefabs);
			}
		}

		if (gearConfig.m_RolesToSetCustomSettings)
		{
			foreach (COA_Role_Custom_Gear customGear : gearConfig.m_RolesToSetCustomSettings)
			{
				if (!customGear || customGear.m_Role != role || !customGear.m_Clothing)
					continue;

				foreach (COA_Clothing customClothing : customGear.m_Clothing)
				{
					if (customClothing != null)
						SetPool(types, pools, customClothing.m_iClothingType, customClothing.m_ClothingPrefabs);
				}
			}
		}

		if (types.IsEmpty())
			return;

		// Smallest and largest capacity each pool can give
		array<float> highest = {};
		float minCapacity;
		float maxCapacity;
		foreach (array<ResourceName> pool : pools)
		{
			float low = -1;
			float high = 0;
			foreach (ResourceName option : pool)
			{
				float volume = GetCapacity(option);
				if (low < 0 || volume < low)
					low = volume;

				if (volume > high)
					high = volume;
			}

			highest.Insert(high);
			minCapacity += Math.Max(low, 0);
			maxCapacity += high;
		}

		if (maxCapacity <= 0)
			return;

		float needed = GetNeededVolume(faction, gearScript, gearConfig, gearSettings, roleConfig, role);
		if (needed <= 0)
			return;

		// Any roll fits: nothing to steer
		float target = needed * HEADROOM;
		if (target <= minCapacity)
			return;

		// More than the clothing can ever hold: the best that can be done is the roomiest of each
		if (target > maxCapacity)
			target = maxCapacity;

		// Roll pool by pool. An option is allowed while the target can still be reached with the
		// roomiest option of every pool still to come, so the largest option is always allowed.
		float remainingMax = maxCapacity;
		float chosen;
		array<ResourceName> allowed = {};
		for (int i = 0; i < types.Count(); i++)
		{
			remainingMax -= highest[i];

			allowed.Clear();
			foreach (ResourceName candidate : pools[i])
			{
				if (chosen + GetCapacity(candidate) + remainingMax >= target - 0.5)
					allowed.Insert(candidate);
			}

			ResourceName pick;
			if (allowed.IsEmpty())
				pick = pools[i].GetRandomElement();
			else
				pick = allowed.GetRandomElement();

			chosen += GetCapacity(pick);
			picks.Set(types[i], pick);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Later pools of the same clothing type replace earlier ones
	protected static void SetPool(notnull array<int> types, notnull array<ref array<ResourceName>> pools, int type, array<ResourceName> pool)
	{
		if (!pool || pool.IsEmpty())
			return;

		int index = types.Find(type);
		if (index == -1)
		{
			types.Insert(type);
			pools.Insert(pool);
			return;
		}

		pools[index] = pool;
	}

	//------------------------------------------------------------------------------------------------
	//! Storage volume of a clothing prefab, 0 for an empty option, an unloaded prefab or no data
	protected static float GetCapacity(ResourceName prefab)
	{
		if (prefab.IsEmpty() || !COA_GearPrefabHelper.IsValidPrefab(prefab))
			return 0;

		return Math.Max(COA_GearPrefabHelper.GetStorageVolume(prefab), 0);
	}

	//------------------------------------------------------------------------------------------------
	protected static float GetNeededVolume(FactionKey faction, ResourceName gearScript, COA_GearScriptConfig gearConfig, COA_GearScriptContainer gearSettings, COA_RoleConfig roleConfig, COA_EGearRole role)
	{
		string key = string.Format("%1|%2|%3", gearScript, faction, role);

		float needed;
		if (s_mNeededVolume().Find(key, needed))
			return needed;

		needed = COA_GearCheckValidator.GetRoleNeededVolume(gearConfig, gearSettings, roleConfig, role);
		s_mNeededVolume().Set(key, needed);
		return needed;
	}
}
