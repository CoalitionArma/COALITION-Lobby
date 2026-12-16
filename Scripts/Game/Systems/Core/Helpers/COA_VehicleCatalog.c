//------------------------------------------------------------------------------------------------
class COA_VehicleCatalogEntry : Managed
{
	ResourceName m_sPrefab;
	string m_sName;
	string m_sFileName;
	string m_sModTitle;
	string m_sRowText;
	string m_sSearchText;
}

//------------------------------------------------------------------------------------------------
//! Client: every vehicle prefab of every loaded addon, for the admin menu's Vehicles tab.
//!
//! The resource database is searched per addon for prefabs inside a "Vehicles" folder (where the game
//! and all vehicle mods keep them), and each is then loaded to check it is a replicated Vehicle and not
//! a wheel or a window. That is thousands of prefabs, so it is done in short slices on the call queue,
//! once, the first time the tab is opened.
class COA_VehicleCatalog
{
	protected static const int SLICE_MS = 8;
	protected static const int SLICE_INTERVAL_MS = 15;

	protected static ref COA_VehicleCatalog s_Instance;

	protected ref array<ref COA_VehicleCatalogEntry> m_aEntries = {};
	protected ref array<ResourceName> m_aCandidates = {};
	protected ref array<string> m_aCandidateMods = {};
	protected ref set<ResourceName> m_FoundPrefabs = new set<ResourceName>();
	protected string m_sSearchedMod;
	protected int m_iNextCandidate;
	protected bool m_bSearched;
	protected bool m_bReady;

	//------------------------------------------------------------------------------------------------
	static COA_VehicleCatalog GetInstance()
	{
		if (!s_Instance)
			s_Instance = new COA_VehicleCatalog();

		return s_Instance;
	}

	//------------------------------------------------------------------------------------------------
	//! Start building the list, or carry on if a world change dropped the queued work. Does nothing once ready.
	void Build()
	{
		if (m_bReady)
			return;

		if (!m_bSearched)
			SearchAddons();

		GetGame().GetCallqueue().Remove(ProcessSlice);
		GetGame().GetCallqueue().CallLater(ProcessSlice, SLICE_INTERVAL_MS, true);
	}

	//------------------------------------------------------------------------------------------------
	bool IsReady()
	{
		return m_bReady;
	}

	//------------------------------------------------------------------------------------------------
	int GetProgress()
	{
		if (m_bReady || m_aCandidates.IsEmpty())
			return 100;

		return m_iNextCandidate * 100 / m_aCandidates.Count();
	}

	//------------------------------------------------------------------------------------------------
	void Find(string searchText, notnull out array<COA_VehicleCatalogEntry> outEntries)
	{
		outEntries.Clear();
		searchText.TrimInPlace();
		searchText.ToLower();

		foreach (COA_VehicleCatalogEntry entry : m_aEntries)
		{
			if (searchText.IsEmpty() || entry.m_sSearchText.Contains(searchText))
				outEntries.Insert(entry);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Is this prefab a vehicle that clients will see when the server spawns it
	//! \param[in] resource the loaded prefab - the caller keeps it while using anything read from it
	static bool IsSpawnableVehicle(Resource resource)
	{
		if (!resource || !resource.IsValid())
			return false;

		typename entityType = SCR_BaseContainerTools.GetContainerClassName(resource).ToType();
		if (!entityType || !entityType.IsInherited(Vehicle))
			return false;

		return SCR_BaseContainerTools.FindComponentSource(resource, RplComponent) != null;
	}

	//------------------------------------------------------------------------------------------------
	protected void SearchAddons()
	{
		m_bSearched = true;

		array<string> addons = {};
		GameProject.GetLoadedAddons(addons);

		// Vanilla first: a mod that changes a vanilla vehicle contains the same prefab again, and the
		// first addon found keeps it
		foreach (string vanillaAddon : addons)
		{
			if (GameProject.IsVanillaAddon(vanillaAddon))
				SearchAddon(vanillaAddon);
		}

		foreach (string addon : addons)
		{
			if (!GameProject.IsVanillaAddon(addon))
				SearchAddon(addon);
		}

		m_FoundPrefabs.Clear();
	}

	//------------------------------------------------------------------------------------------------
	protected void SearchAddon(string addonGuid)
	{
		m_sSearchedMod = GameProject.GetAddonTitle(addonGuid);
		if (m_sSearchedMod.IsEmpty())
			m_sSearchedMod = GameProject.GetAddonID(addonGuid);

		SearchResourcesFilter filter = new SearchResourcesFilter();
		filter.fileExtensions = {"et"};
		filter.recursive = true;
		filter.rootPath = string.Format("$%1:Prefabs", GameProject.GetAddonID(addonGuid));
		ResourceDatabase.SearchResources(filter, OnPrefabFound);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnPrefabFound(ResourceName resourceName, string exactPath = "")
	{
		if (resourceName.IsEmpty())
			return;

		string path = resourceName.GetPath();
		path.ToLower();
		if (!path.Contains("/vehicles/"))
			return;

		// Parts, and the base prefabs that only exist to be inherited from
		if (path.Contains("/vehparts/") || path.Contains("/dst/") || path.Contains("/lights/") || path.EndsWith("_base.et"))
			return;

		if (!m_FoundPrefabs.Insert(resourceName))
			return;

		m_aCandidates.Insert(resourceName);
		m_aCandidateMods.Insert(m_sSearchedMod);
	}

	//------------------------------------------------------------------------------------------------
	protected void ProcessSlice()
	{
		int start = System.GetTickCount();
		int count = m_aCandidates.Count();
		while (m_iNextCandidate < count)
		{
			AddCandidate(m_aCandidates[m_iNextCandidate], m_aCandidateMods[m_iNextCandidate]);
			m_iNextCandidate++;

			if (System.GetTickCount() - start >= SLICE_MS)
				return;
		}

		GetGame().GetCallqueue().Remove(ProcessSlice);
		Finish();
	}

	//------------------------------------------------------------------------------------------------
	protected void AddCandidate(ResourceName prefab, string modTitle)
	{
		// Kept in a variable: everything read from the prefab is gone once the resource is released
		Resource resource = Resource.Load(prefab);
		if (!IsSpawnableVehicle(resource))
			return;

		COA_VehicleCatalogEntry entry = new COA_VehicleCatalogEntry();
		entry.m_sPrefab = prefab;
		entry.m_sModTitle = modTitle;
		entry.m_sFileName = FilePath.StripExtension(FilePath.StripPath(prefab.GetPath()));

		IEntityComponentSource editableSource = SCR_BaseContainerTools.FindComponentSource(resource, SCR_EditableEntityComponent);
		if (editableSource)
		{
			BaseContainer info = editableSource.GetObject("m_UIInfo");
			string name;
			if (info && info.Get("Name", name) && !name.IsEmpty())
				entry.m_sName = WidgetManager.Translate(name);
		}

		if (entry.m_sName.IsEmpty())
			entry.m_sName = entry.m_sFileName;

		m_aEntries.Insert(entry);
	}

	//------------------------------------------------------------------------------------------------
	protected void Finish()
	{
		map<string, int> nameCounts = new map<string, int>();
		map<string, ref COA_VehicleCatalogEntry> entriesByKey = new map<string, ref COA_VehicleCatalogEntry>();
		array<string> keys = {};

		foreach (COA_VehicleCatalogEntry entry : m_aEntries)
		{
			nameCounts.Set(entry.m_sName, nameCounts.Get(entry.m_sName) + 1);

			string key = entry.m_sName + "|" + entry.m_sFileName + "|" + entry.m_sPrefab;
			key.ToLower();
			keys.Insert(key);
			entriesByKey.Set(key, entry);
		}

		keys.Sort();

		array<ref COA_VehicleCatalogEntry> sorted = {};
		foreach (string sortedKey : keys)
		{
			COA_VehicleCatalogEntry sortedEntry = entriesByKey.Get(sortedKey);

			sortedEntry.m_sRowText = sortedEntry.m_sName;
			if (nameCounts.Get(sortedEntry.m_sName) > 1 && sortedEntry.m_sName != sortedEntry.m_sFileName)
				sortedEntry.m_sRowText = string.Format("%1  (%2)", sortedEntry.m_sName, sortedEntry.m_sFileName);

			string searchText = sortedEntry.m_sName + " " + sortedEntry.m_sFileName + " " + sortedEntry.m_sModTitle;
			searchText.ToLower();
			sortedEntry.m_sSearchText = searchText;

			sorted.Insert(sortedEntry);
		}

		m_aEntries = sorted;
		m_bReady = true;

		PrintFormat("[COA] Vehicle catalog: %1 vehicles out of %2 prefabs", m_aEntries.Count(), m_aCandidates.Count());
		m_aCandidates.Clear();
		m_aCandidateMods.Clear();
	}
}
