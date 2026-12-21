class COA_RoleHelper
{	
	//------------------------------------------------------------------------------------------------
	//! Prefab -> the role prefab it is or inherits from (itself when it is neither), filled as prefabs are asked about
	protected static ref map<ResourceName, ResourceName> s_Lazy_s_mRoleResources;
	//! Created on first use: a static initialiser that runs code counts against the Game module's shared static-init budget
	protected static map<ResourceName, ResourceName> s_mRoleResources()
	{
		if (!s_Lazy_s_mRoleResources)
		{
			s_Lazy_s_mRoleResources = new map<ResourceName, ResourceName>();
		}
		return s_Lazy_s_mRoleResources;
	}

	//------------------------------------------------------------------------------------------------
	//! The registered role prefab a prefab stands for: itself, or the role prefab it inherits from.
	//! The per-faction Zeus units (GS_Characters_Zeus) inherit from the role prefabs, and so does
	//! anything else built on top of one. Returns the prefab unchanged when no role prefab is found.
	static ResourceName ResolveRoleResource(ResourceName resource)
	{
		COA_RolesConfig rolesConfig = COA_GearscriptManager.GetRolesConfig();
		if (resource.IsEmpty() || !rolesConfig)
			return resource;

		ResourceName resolved;
		if (s_mRoleResources().Find(resource, resolved))
			return resolved;

		resolved = resource;
		if (!IsRoleResource(rolesConfig, resource))
		{
			// The Resource has to outlive the walk up the ancestors
			Resource loaded = Resource.Load(resource);
			if (loaded && loaded.IsValid())
			{
				BaseContainer container = loaded.GetResource().ToBaseContainer();
				while (container)
				{
					container = container.GetAncestor();
					if (container && IsRoleResource(rolesConfig, container.GetResourceName()))
					{
						resolved = container.GetResourceName();
						break;
					}
				}
			}
		}

		s_mRoleResources().Set(resource, resolved);
		return resolved;
	}

	//------------------------------------------------------------------------------------------------
	protected static bool IsRoleResource(notnull COA_RolesConfig rolesConfig, ResourceName resource)
	{
		foreach (COA_RoleConfig roleConfig : rolesConfig.m_RoleConfigs)
			if (roleConfig.m_RoleResource == resource)
				return true;

		return false;
	}

	//------------------------------------------------------------------------------------------------
	static COA_EGearRole ResourceToRole(ResourceName roleResource)
	{
		roleResource = ResolveRoleResource(roleResource);

		foreach(COA_RoleConfig roleConfig : COA_GearscriptManager.GetRolesConfig().m_RoleConfigs)
			if (roleConfig.m_RoleResource == roleResource)
				return roleConfig.m_Role;

		return COA_EGearRole.RIFLEMAN;
	}

	//------------------------------------------------------------------------------------------------
	static ResourceName RoleToResource(COA_EGearRole role)
	{
		COA_RoleConfig roleConfig = COA_GearscriptManager.GetRolesConfig().FindRoleConfig(role);

		return roleConfig.m_RoleResource;
	}

	//------------------------------------------------------------------------------------------------
	//! Data-driven check for whether a resource is a registered gearscript role prefab.
	//! Checks against COA_RolesConfig.m_RoleResource rather than guessing from the folder
	//! path, so it keeps working if role prefabs are ever renamed/relocated.
	static bool IsValidGearscriptResource(ResourceName resource)
	{
		COA_RolesConfig rolesConfig = COA_GearscriptManager.GetRolesConfig();
		if (!rolesConfig)
			return false;

		return IsRoleResource(rolesConfig, ResolveRoleResource(resource));
	};

	// Pulled from the respawn manager, need to find a better solution eventually^tm.
	//------------------------------------------------------------------------------------------------
	static bool IsSquadLeaderRole(IEntity entity)
	{
		ref TIntArray roles = {COA_EGearRole.COMPANY_COMMANDER, COA_EGearRole.PLATOON_LEADER, COA_EGearRole.MEDICAL_OFFICER, COA_EGearRole.SQUAD_LEAD, COA_EGearRole.VEHICLE_LEAD, COA_EGearRole.INDIRECT_LEAD, COA_EGearRole.LOGI_LEAD};
		ResourceName prefab = entity.GetPrefabData().GetPrefabName();
		if (!IsValidGearscriptResource(prefab))
			return false;

		COA_EGearRole role = ResourceToRole(prefab);

		return roles.Contains(role);
	}

	// Pulled from the respawn manager, need to find a better solution eventually^tm.
	//------------------------------------------------------------------------------------------------
	static bool IsTeamLeaderRole(IEntity entity)
	{
		ResourceName prefab = entity.GetPrefabData().GetPrefabName();
		if (!IsValidGearscriptResource(prefab))
			return false;

		COA_EGearRole role = ResourceToRole(prefab);

		return (role == COA_EGearRole.TEAM_LEAD);
	}

	//------------------------------------------------------------------------------------------------
	static bool IsMedicRole(IEntity entity)
	{
		ResourceName prefab = entity.GetPrefabData().GetPrefabName();
		if (!IsValidGearscriptResource(prefab))
			return false;

		COA_EGearRole role = ResourceToRole(prefab);

		return (role == COA_EGearRole.MEDIC || role == COA_EGearRole.MEDICAL_OFFICER);
	}

	//------------------------------------------------------------------------------------------------
	static bool IsCombatEngineerRole(IEntity entity)
	{
		ResourceName prefab = entity.GetPrefabData().GetPrefabName();
		if (!IsValidGearscriptResource(prefab))
			return false;

		COA_EGearRole role = ResourceToRole(prefab);

		return (role == COA_EGearRole.COMBAT_ENGINEER);
	}
}
