//------------------------------------------------------------------------------------------------
//! Server side of the admin menu's Vehicles tab: finds room near a position and spawns the vehicle.
//! Permission is checked by the caller (COA_PlayerRplToAuthorityManager.RpcAsk_AdminSpawnVehicle).
class COA_AdminVehicleSpawner
{
	static const float MIN_RADIUS = 3;
	static const float MAX_RADIUS = 16;

	protected static const float SEARCH_DISTANCE = 30;
	protected static const float CLEARANCE_HEIGHT = 3;
	protected static const float SPAWN_LIFT = 0.5;
	protected static const float BOAT_DEPTH = 0.8;
	protected static const int MAX_POSITIONS = 60;

	//------------------------------------------------------------------------------------------------
	//! \param[in] radius horizontal size of the vehicle
	static IEntity Spawn(ResourceName prefab, vector center, float yaw, float radius, out string error)
	{
		if (!Replication.IsServer())
		{
			error = "Vehicles can only be spawned by the server.";
			return null;
		}

		// Kept in a variable: the prefab must stay loaded while it is spawned
		Resource resource = Resource.Load(prefab);
		if (!COA_VehicleCatalog.IsSpawnableVehicle(resource))
		{
			error = "The server can't spawn that vehicle.";
			return null;
		}

		radius = Math.Clamp(radius, MIN_RADIUS, MAX_RADIUS);

		vector position;
		bool onWater = IsBoat(prefab) && FindWaterPosition(center, radius, position);
		if (!onWater && !FindLandPosition(center, radius, position))
		{
			error = "There is no clear ground for that vehicle there.";
			return null;
		}

		EntitySpawnParams params = new EntitySpawnParams();
		params.TransformMode = ETransformMode.WORLD;

		vector transform[4];
		Math3D.AnglesToMatrix(Vector(yaw, 0, 0), transform);
		transform[3] = position;

		// Follow the slope, unless it stands on a bridge, a deck or a roof
		float groundY = GetGame().GetWorld().GetSurfaceY(position[0], position[2]);
		if (!onWater && position[1] - groundY < 0.5)
			SCR_TerrainHelper.OrientToTerrain(transform);

		transform[3] = position + Vector(0, SPAWN_LIFT, 0);
		params.Transform = transform;

		IEntity entity = GetGame().SpawnEntityPrefab(resource, GetGame().GetWorld(), params);
		if (!entity)
		{
			error = "The server could not spawn that vehicle.";
			return null;
		}

		Physics physics = entity.GetPhysics();
		if (physics)
		{
			// Awake and moving, so it settles on the server and clients are sent where it ends up
			physics.SetActive(ActiveState.ACTIVE);
			physics.SetVelocity("0 -1 0");
		}

		if (!onWater)
			SetHandBrake(entity);

		return entity;
	}

	//------------------------------------------------------------------------------------------------
	//! Cars use one of two unrelated controller classes
	protected static void SetHandBrake(notnull IEntity vehicle)
	{
		CarControllerComponent carController = CarControllerComponent.Cast(vehicle.FindComponent(CarControllerComponent));
		if (carController)
		{
			carController.SetPersistentHandBrake(true);
			return;
		}

		CarControllerComponent_B carControllerB = CarControllerComponent_B.Cast(vehicle.FindComponent(CarControllerComponent_B));
		if (carControllerB)
			carControllerB.SetPersistentHandBrake(true);
	}

	//------------------------------------------------------------------------------------------------
	//! Boats share the wheeled vehicles' components (and those float too), so go by where the prefab is kept
	protected static bool IsBoat(ResourceName prefab)
	{
		string path = prefab.GetPath();
		path.ToLower();
		return path.Contains("/naval/") || path.Contains("boat") || path.Contains("/ships/");
	}

	//------------------------------------------------------------------------------------------------
	protected static bool FindLandPosition(vector center, float radius, out vector position)
	{
		array<vector> positions = {};
		SCR_WorldTools.FindAllEmptyTerrainPositions(positions, center, radius * 2 + SEARCH_DISTANCE, radius, CLEARANCE_HEIGHT, MAX_POSITIONS);

		BaseWorld world = GetGame().GetWorld();
		float nearestDistance = float.MAX;
		foreach (vector candidate : positions)
		{
			float distance = vector.DistanceSqXZ(candidate, center);
			if (distance >= nearestDistance)
				continue;

			// The spot may be the bed of a river, or the surface of the sea
			if (ChimeraWorldUtils.TryGetWaterSurfaceSimple(world, candidate + Vector(0, 0.3, 0)) || ChimeraWorldUtils.TryGetWaterSurfaceSimple(world, candidate - Vector(0, 0.3, 0)))
				continue;

			nearestDistance = distance;
			position = candidate;
		}

		return nearestDistance < float.MAX;
	}

	//------------------------------------------------------------------------------------------------
	protected static bool FindWaterPosition(vector center, float radius, out vector position)
	{
		BaseWorld world = GetGame().GetWorld();
		for (float distance = radius + 2; distance <= radius * 2 + SEARCH_DISTANCE; distance += 6)
		{
			for (int angle = 0; angle < 360; angle += 30)
			{
				vector candidate = center + Vector(angle, 0, 0).AnglesToVector() * distance;
				candidate[1] = world.GetSurfaceY(candidate[0], candidate[2]) + BOAT_DEPTH;

				vector surface, obbExtents;
				vector waterTransform[4];
				EWaterSurfaceType waterType;
				if (!ChimeraWorldUtils.TryGetWaterSurface(world, candidate, surface, waterType, waterTransform, obbExtents))
					continue;

				candidate[1] = surface[1];
				if (!SCR_WorldTools.TraceCilinderUtil(candidate + Vector(0, CLEARANCE_HEIGHT * 0.5 + 0.2, 0), radius, CLEARANCE_HEIGHT, TraceFlags.ENTS, world))
					continue;

				position = candidate;
				return true;
			}
		}

		return false;
	}
}
