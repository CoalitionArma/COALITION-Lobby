enum COA_EArsenalContentsCategory
{
	ALL,
	WEAPONS,
	AMMUNITION,
	ATTACHMENTS,
	EXPLOSIVES,
	MEDICAL,
	CLOTHING,
	EQUIPMENT,
}

//! Button of a list row; reports the row's item when clicked or hovered
class COA_ArsenalContentsRowButton : ScriptedWidgetComponent
{
	ResourceName m_sPrefab;
	ref ScriptInvoker m_OnClicked = new ScriptInvoker(); // (ResourceName prefab)
	ref ScriptInvoker m_OnHovered = new ScriptInvoker(); // (ResourceName prefab)

	//------------------------------------------------------------------------------------------------
	override bool OnMouseEnter(Widget w, int x, int y)
	{
		m_OnHovered.Invoke(m_sPrefab);
		return false;
	}

	//------------------------------------------------------------------------------------------------
	override bool OnClick(Widget w, int x, int y, int button)
	{
		if (button == 0)
			m_OnClicked.Invoke(m_sPrefab);

		return true;
	}
}

//! Button of the category rail
class COA_ArsenalContentsCategoryButton : ScriptedWidgetComponent
{
	[Attribute("0", uiwidget: UIWidgets.ComboBox, enums: ParamEnumArray.FromEnum(COA_EArsenalContentsCategory))]
	COA_EArsenalContentsCategory m_eCategory;

	ref ScriptInvoker m_OnClicked = new ScriptInvoker(); // (COA_EArsenalContentsCategory category)

	//------------------------------------------------------------------------------------------------
	override bool OnClick(Widget w, int x, int y, int button)
	{
		if (button == 0)
			m_OnClicked.Invoke(m_eCategory);

		return true;
	}
}

class COA_ArsenalContentsSearchBox : ScriptedWidgetComponent
{
	ref ScriptInvoker m_OnChanged = new ScriptInvoker();

	//------------------------------------------------------------------------------------------------
	override bool OnChange(Widget w, bool finished)
	{
		m_OnChanged.Invoke();
		return false;
	}
}

class COA_ArsenalContentsCatalogItem
{
	ResourceName m_sPrefab;
	string m_sName;
	string m_sSearchName; // Lower case
	COA_EArsenalContentsCategory m_eCategory;
}

//! Game Master dialog that picks the exact items an arsenal offers, each unlimited or limited to a
//! count. Opened in place of the attribute window when a single arsenal is edited (see the modded
//! SCR_AttributesManagerEditorComponent); "Properties" leads on to that window.
//! The left list holds every item with arsenal data from the item catalogs of all factions.
class COA_ArsenalContentsDialog : ChimeraMenuBase
{
	protected static const ResourceName CATALOG_ROW_LAYOUT = "{6C0A7E5A2B91D402}UI/layouts/Menus/ArsenalContents/COA_ArsenalContentsCatalogRow.layout";
	protected static const ResourceName CONTENT_ROW_LAYOUT = "{6C0A7E5A3F58E703}UI/layouts/Menus/ArsenalContents/COA_ArsenalContentsContentRow.layout";

	// A broad search could match thousands of items with large mod sets
	protected static const int MAX_CATALOG_ROWS = 80;

	protected static const int CATEGORY_COUNT = 8; // Values of COA_EArsenalContentsCategory, one rail button each
	protected static const float EMPTY_CATEGORY_OPACITY = 0.45;

	protected ref COA_MenuPolish m_UIPolish;

	// Stands in for the click invoker of a button missing from the layout
	protected ref ScriptInvoker m_Unbound = new ScriptInvoker();

	protected SCR_EditableEntityComponent m_Entity;
	protected SCR_ArsenalComponent m_Arsenal;

	protected ref array<ref COA_ArsenalContentsCatalogItem> m_aCatalog = {}; // Sorted by name
	protected ref map<ResourceName, COA_ArsenalContentsCatalogItem> m_mCatalog = new map<ResourceName, COA_ArsenalContentsCatalogItem>();
	protected COA_EArsenalContentsCategory m_eCategory;

	// Arsenal list being edited: row widgets by prefab, and their order
	protected ref map<ResourceName, Widget> m_mContentRows = new map<ResourceName, Widget>();
	protected ref array<ResourceName> m_aContentPrefabs = {};

	protected EditBoxWidget m_wSearch;
	protected ref array<Widget> m_aCategoryButtons = {}; // By COA_EArsenalContentsCategory, null when the layout lacks one
	protected ItemPreviewWidget m_wPreview;
	protected TextWidget m_wCatalogInfo;
	protected Widget m_wCatalogRows;
	protected Widget m_wContentRows;

	//------------------------------------------------------------------------------------------------
	//! \return true when the entity is an arsenal and the dialog opened for it
	static bool TryOpen(SCR_EditableEntityComponent entity)
	{
		if (!entity || !entity.GetOwner())
			return false;

		// Display racks show items physically, one per slot; counts make no sense there
		SCR_ArsenalComponent arsenal = SCR_ArsenalComponent.FindArsenalComponent(entity.GetOwner());
		if (!arsenal || SCR_ArsenalDisplayComponent.Cast(arsenal))
			return false;

		COA_ArsenalContentsDialog dialog = COA_ArsenalContentsDialog.Cast(GetGame().GetMenuManager().OpenMenu(ChimeraMenuPreset.COA_ArsenalContentsDialog));
		if (!dialog)
			return false;

		dialog.Init(entity, arsenal);
		return true;
	}

	//------------------------------------------------------------------------------------------------
	protected void Init(SCR_EditableEntityComponent entity, SCR_ArsenalComponent arsenal)
	{
		m_Entity = entity;
		m_Arsenal = arsenal;

		TextWidget title = TextWidget.Cast(GetRootWidget().FindAnyWidget("Title"));
		if (title)
			title.SetTextFormat("Arsenal contents - %1", entity.GetDisplayName());

		BuildCatalog();

		array<ResourceName> prefabs = {};
		array<int> counts = {};
		arsenal.COA_GetContents(prefabs, counts);
		foreach (int i, ResourceName prefab : prefabs)
		{
			AddContentRow(prefab, counts[i]);
		}

		RefreshCatalogRows();
	}

	//------------------------------------------------------------------------------------------------
	override void OnMenuOpen()
	{
		super.OnMenuOpen();

		Widget root = GetRootWidget();
		m_wSearch = EditBoxWidget.Cast(root.FindAnyWidget("Search"));
		m_wPreview = ItemPreviewWidget.Cast(root.FindAnyWidget("Preview"));
		m_wCatalogInfo = TextWidget.Cast(root.FindAnyWidget("CatalogInfo"));
		m_wCatalogRows = root.FindAnyWidget("CatalogRows");
		m_wContentRows = root.FindAnyWidget("ContentRows");

		if (m_wSearch)
		{
			COA_ArsenalContentsSearchBox search = COA_ArsenalContentsSearchBox.Cast(m_wSearch.FindHandler(COA_ArsenalContentsSearchBox));
			if (search)
				search.m_OnChanged.Insert(RefreshCatalogRows);
		}

		for (int i = 0; i < CATEGORY_COUNT; i++)
		{
			Widget categoryButton = root.FindAnyWidget("Category" + i);
			m_aCategoryButtons.Insert(categoryButton);
			if (!categoryButton)
				continue;

			COA_ArsenalContentsCategoryButton category = COA_ArsenalContentsCategoryButton.Cast(categoryButton.FindHandler(COA_ArsenalContentsCategoryButton));
			if (category)
				category.m_OnClicked.Insert(OnCategory);
		}

		GetButtonClicked("AddCurrent").Insert(OnAddCurrent);
		GetButtonClicked("Clear").Insert(OnClear);
		GetButtonClicked("Properties").Insert(OnProperties);
		GetButtonClicked("Cancel").Insert(OnCancel);
		GetButtonClicked("Apply").Insert(OnApply);

		m_UIPolish = new COA_MenuPolish(root, true);
	}

	//------------------------------------------------------------------------------------------------
	//! \return click invoker of the named button, m_Unbound when the layout lacks it
	protected ScriptInvoker GetButtonClicked(string name)
	{
		SCR_ButtonTextComponent button = SCR_ButtonTextComponent.GetButtonText(name, GetRootWidget());
		if (button)
			return button.m_OnClicked;

		return m_Unbound;
	}

	//------------------------------------------------------------------------------------------------
	protected void BuildCatalog()
	{
		SCR_EntityCatalogManagerComponent catalogManager = SCR_EntityCatalogManagerComponent.GetInstance();
		if (!catalogManager)
			return;

		array<SCR_EntityCatalog> catalogs = {};
		SCR_EntityCatalog catalog = catalogManager.GetEntityCatalogOfType(EEntityCatalogType.ITEM, false);
		if (catalog)
			catalogs.Insert(catalog);

		array<Faction> factions = {};
		FactionManager factionManager = GetGame().GetFactionManager();
		if (factionManager)
			factionManager.GetFactionsList(factions);

		foreach (Faction faction : factions)
		{
			SCR_Faction scrFaction = SCR_Faction.Cast(faction);
			if (!scrFaction)
				continue;

			catalog = scrFaction.GetFactionEntityCatalogOfType(EEntityCatalogType.ITEM, false);
			if (catalog)
				catalogs.Insert(catalog);
		}

		// Sorted through unique keys, name first
		array<string> sortKeys = {};
		map<string, ref COA_ArsenalContentsCatalogItem> itemsByKey = new map<string, ref COA_ArsenalContentsCatalogItem>();
		array<SCR_EntityCatalogEntry> entries = {};

		foreach (SCR_EntityCatalog itemCatalog : catalogs)
		{
			itemCatalog.GetEntityList(entries);
			foreach (SCR_EntityCatalogEntry entry : entries)
			{
				ResourceName prefab = entry.GetPrefab();
				if (m_mCatalog.Contains(prefab))
					continue;

				SCR_ArsenalItem arsenalItem = SCR_ArsenalItem.Cast(entry.GetEntityDataOfType(SCR_ArsenalItem));
				if (!arsenalItem)
					continue;

				COA_ArsenalContentsCatalogItem item = new COA_ArsenalContentsCatalogItem();
				item.m_sPrefab = prefab;
				item.m_sName = WidgetManager.Translate(entry.GetEntityName());
				if (item.m_sName.IsEmpty())
					item.m_sName = FilePath.StripExtension(FilePath.StripPath(prefab));

				item.m_sSearchName = item.m_sName;
				item.m_sSearchName.ToLower();
				item.m_eCategory = GetCategory(arsenalItem);

				string key = item.m_sSearchName + prefab;
				sortKeys.Insert(key);
				itemsByKey.Insert(key, item);
				m_mCatalog.Insert(prefab, item);
			}
		}

		sortKeys.Sort();
		foreach (string sortKey : sortKeys)
		{
			m_aCatalog.Insert(itemsByKey.Get(sortKey));
		}
	}

	//------------------------------------------------------------------------------------------------
	protected COA_EArsenalContentsCategory GetCategory(notnull SCR_ArsenalItem item)
	{
		SCR_EArsenalItemType type = item.GetItemType();
		SCR_EArsenalItemMode mode = item.GetItemMode();

		// Magazines carry the item type of their weapon, so the mode decides first
		if (mode == SCR_EArsenalItemMode.AMMUNITION)
			return COA_EArsenalContentsCategory.AMMUNITION;

		if (mode == SCR_EArsenalItemMode.ATTACHMENT || type == SCR_EArsenalItemType.WEAPON_ATTACHMENT)
			return COA_EArsenalContentsCategory.ATTACHMENTS;

		if (type & (SCR_EArsenalItemType.LETHAL_THROWABLE | SCR_EArsenalItemType.NON_LETHAL_THROWABLE | SCR_EArsenalItemType.EXPLOSIVES))
			return COA_EArsenalContentsCategory.EXPLOSIVES;

		if (type & (SCR_EArsenalItemType.RIFLE | SCR_EArsenalItemType.PISTOL | SCR_EArsenalItemType.ROCKET_LAUNCHER | SCR_EArsenalItemType.MACHINE_GUN | SCR_EArsenalItemType.SNIPER_RIFLE | SCR_EArsenalItemType.MORTARS))
			return COA_EArsenalContentsCategory.WEAPONS;

		if (type == SCR_EArsenalItemType.HEAL)
			return COA_EArsenalContentsCategory.MEDICAL;

		if (type & (SCR_EArsenalItemType.HEADWEAR | SCR_EArsenalItemType.TORSO | SCR_EArsenalItemType.VEST_AND_WAIST | SCR_EArsenalItemType.LEGS | SCR_EArsenalItemType.FOOTWEAR | SCR_EArsenalItemType.HANDWEAR | SCR_EArsenalItemType.BACKPACK))
			return COA_EArsenalContentsCategory.CLOTHING;

		return COA_EArsenalContentsCategory.EQUIPMENT;
	}

	//------------------------------------------------------------------------------------------------
	//! Rebuilds the left list from search text and category, leaving out items already in the arsenal list.
	//! Every category's count follows the search, so the rail shows where the matches are.
	protected void RefreshCatalogRows()
	{
		if (!m_wCatalogRows)
			return;

		ClearRows(m_wCatalogRows);

		string search;
		if (m_wSearch)
			search = m_wSearch.GetText();

		search.ToLower();

		array<int> categoryCounts = {};
		categoryCounts.Resize(CATEGORY_COUNT);

		WorkspaceWidget workspace = GetGame().GetWorkspace();
		int matches;
		foreach (COA_ArsenalContentsCatalogItem item : m_aCatalog)
		{
			if (!search.IsEmpty() && !item.m_sSearchName.Contains(search))
				continue;

			if (m_mContentRows.Contains(item.m_sPrefab))
				continue;

			categoryCounts[COA_EArsenalContentsCategory.ALL] = categoryCounts[COA_EArsenalContentsCategory.ALL] + 1;
			categoryCounts[item.m_eCategory] = categoryCounts[item.m_eCategory] + 1;

			if (m_eCategory != COA_EArsenalContentsCategory.ALL && item.m_eCategory != m_eCategory)
				continue;

			matches++;
			if (matches > MAX_CATALOG_ROWS)
				continue;

			Widget row = workspace.CreateWidgets(CATALOG_ROW_LAYOUT, m_wCatalogRows);
			if (!row)
				break;

			SetRowName(row, item.m_sName);

			COA_ArsenalContentsRowButton button = COA_ArsenalContentsRowButton.Cast(row.FindHandler(COA_ArsenalContentsRowButton));
			if (!button)
				continue;

			button.m_sPrefab = item.m_sPrefab;
			button.m_OnClicked.Insert(OnAddItem);
			button.m_OnHovered.Insert(ShowPreview);
		}

		RefreshCategoryButtons(categoryCounts);

		if (!m_wCatalogInfo)
			return;

		if (matches > MAX_CATALOG_ROWS)
			m_wCatalogInfo.SetTextFormat("Showing %1 of %2 items. Search to narrow the list.", MAX_CATALOG_ROWS, matches);
		else
			m_wCatalogInfo.SetTextFormat("%1 items", matches);
	}

	//------------------------------------------------------------------------------------------------
	//! \param[in] counts matching items per COA_EArsenalContentsCategory
	protected void RefreshCategoryButtons(notnull array<int> counts)
	{
		foreach (int category, Widget button : m_aCategoryButtons)
		{
			if (!button)
				continue;

			bool active = category == m_eCategory;

			Widget activeBG = button.FindAnyWidget("ActiveBG");
			if (activeBG)
				activeBG.SetVisible(active);

			TextWidget countText = TextWidget.Cast(button.FindAnyWidget("CategoryCount"));
			if (countText)
				countText.SetText(counts[category].ToString());

			Widget overlay = button.FindAnyWidget("CategoryOverlay");
			if (!overlay)
				continue;

			if (active || counts[category] > 0)
				overlay.SetOpacity(1);
			else
				overlay.SetOpacity(EMPTY_CATEGORY_OPACITY);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Renders the hovered item in the strip below the item list; it stays until another item is hovered
	protected void ShowPreview(ResourceName prefab)
	{
		if (!m_wPreview)
			return;

		ChimeraWorld world = GetGame().GetWorld();
		if (!world)
			return;

		ItemPreviewManagerEntity previewManager = world.GetItemPreviewManager();
		if (previewManager)
			previewManager.SetPreviewItemFromPrefab(m_wPreview, prefab);
	}

	//------------------------------------------------------------------------------------------------
	//! \param[in] count amount offered, SCR_ArsenalComponent.COA_UNLIMITED for no limit
	protected void AddContentRow(ResourceName prefab, int count)
	{
		if (!m_wContentRows || m_mContentRows.Contains(prefab))
			return;

		Widget row = GetGame().GetWorkspace().CreateWidgets(CONTENT_ROW_LAYOUT, m_wContentRows);
		if (!row)
			return;

		COA_ArsenalContentsCatalogItem item = m_mCatalog.Get(prefab);
		if (item)
			SetRowName(row, item.m_sName);
		else
			SetRowName(row, FilePath.StripExtension(FilePath.StripPath(prefab)));

		// An empty count box means unlimited
		EditBoxWidget countBox = EditBoxWidget.Cast(row.FindAnyWidget("Count"));
		if (countBox && count != SCR_ArsenalComponent.COA_UNLIMITED)
			countBox.SetText(count.ToString());

		GetRowButtonClicked(row.FindAnyWidget("Remove"), prefab).Insert(OnRemoveItem);

		m_mContentRows.Insert(prefab, row);
		m_aContentPrefabs.Insert(prefab);
	}

	//------------------------------------------------------------------------------------------------
	protected void SetRowName(notnull Widget row, string name)
	{
		TextWidget text = TextWidget.Cast(row.FindAnyWidget("NameText"));
		if (text)
			text.SetText(name);
	}

	//------------------------------------------------------------------------------------------------
	//! Assigns the item to a row button
	//! \return its click invoker, m_Unbound when the widget has no row button
	protected ScriptInvoker GetRowButtonClicked(Widget buttonWidget, ResourceName prefab)
	{
		if (!buttonWidget)
			return m_Unbound;

		COA_ArsenalContentsRowButton button = COA_ArsenalContentsRowButton.Cast(buttonWidget.FindHandler(COA_ArsenalContentsRowButton));
		if (!button)
			return m_Unbound;

		button.m_sPrefab = prefab;
		return button.m_OnClicked;
	}

	//------------------------------------------------------------------------------------------------
	protected void ClearRows(notnull Widget list)
	{
		Widget row = list.GetChildren();
		while (row)
		{
			Widget next = row.GetSibling();
			row.RemoveFromHierarchy();
			row = next;
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void OnAddItem(ResourceName prefab)
	{
		AddContentRow(prefab, SCR_ArsenalComponent.COA_UNLIMITED);
		RefreshCatalogRows();
	}

	//------------------------------------------------------------------------------------------------
	protected void OnRemoveItem(ResourceName prefab)
	{
		Widget row = m_mContentRows.Get(prefab);
		if (row)
			row.RemoveFromHierarchy();

		m_mContentRows.Remove(prefab);
		m_aContentPrefabs.RemoveItemOrdered(prefab);
		RefreshCatalogRows();
	}

	//------------------------------------------------------------------------------------------------
	protected void OnCategory(COA_EArsenalContentsCategory category)
	{
		m_eCategory = category;
		RefreshCatalogRows();
	}

	//------------------------------------------------------------------------------------------------
	//! Adds everything players can currently take from the arsenal, as a starting point to trim down
	protected void OnAddCurrent()
	{
		if (!m_Arsenal)
			return;

		array<ResourceName> prefabs = {};
		m_Arsenal.GetAvailablePrefabs(prefabs);
		foreach (ResourceName prefab : prefabs)
		{
			AddContentRow(prefab, m_Arsenal.COA_GetCount(prefab));
		}

		RefreshCatalogRows();
	}

	//------------------------------------------------------------------------------------------------
	protected void OnClear()
	{
		if (m_wContentRows)
			ClearRows(m_wContentRows);

		m_mContentRows.Clear();
		m_aContentPrefabs.Clear();
		RefreshCatalogRows();
	}

	//------------------------------------------------------------------------------------------------
	protected void OnProperties()
	{
		SCR_AttributesManagerEditorComponent attributesManager = SCR_AttributesManagerEditorComponent.Cast(SCR_AttributesManagerEditorComponent.GetInstance(SCR_AttributesManagerEditorComponent));
		SCR_EditableEntityComponent entity = m_Entity;
		Close();

		if (attributesManager && entity)
			attributesManager.COA_StartEditingAttributes(entity);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnCancel()
	{
		Close();
	}

	//------------------------------------------------------------------------------------------------
	protected void OnApply()
	{
		SCR_AttributesManagerEditorComponent attributesManager = SCR_AttributesManagerEditorComponent.Cast(SCR_AttributesManagerEditorComponent.GetInstance(SCR_AttributesManagerEditorComponent));
		if (m_Arsenal && attributesManager)
		{
			// The server keeps no more than this; say so instead of saving a cut-off list
			if (m_aContentPrefabs.Count() > SCR_ArsenalComponent.COA_MAX_CONTENT_ITEMS)
			{
				if (m_wCatalogInfo)
					m_wCatalogInfo.SetTextFormat("The list holds %1 items, the limit is %2. Remove some, then save again.", m_aContentPrefabs.Count(), SCR_ArsenalComponent.COA_MAX_CONTENT_ITEMS);

				return;
			}

			array<string> prefabs = {};
			array<int> counts = {};
			foreach (ResourceName prefab : m_aContentPrefabs)
			{
				prefabs.Insert(prefab);
				counts.Insert(ReadCount(m_mContentRows.Get(prefab)));
			}

			attributesManager.COA_RequestSetArsenalContents(Replication.FindItemId(m_Arsenal), prefabs, counts);
		}

		Close();
	}

	//------------------------------------------------------------------------------------------------
	//! \return the row's typed count; unlimited when the box is empty or holds no number
	protected int ReadCount(Widget row)
	{
		EditBoxWidget countBox;
		if (row)
			countBox = EditBoxWidget.Cast(row.FindAnyWidget("Count"));

		if (!countBox)
			return SCR_ArsenalComponent.COA_UNLIMITED;

		string text = countBox.GetText();
		text.TrimInPlace();

		// ToInt throws on an empty string
		if (text.IsEmpty())
			return SCR_ArsenalComponent.COA_UNLIMITED;

		return Math.Max(text.ToInt(SCR_ArsenalComponent.COA_UNLIMITED), SCR_ArsenalComponent.COA_UNLIMITED);
	}

	//------------------------------------------------------------------------------------------------
	override void OnMenuUpdate(float tDelta)
	{
		super.OnMenuUpdate(tDelta);

		if (m_UIPolish)
			m_UIPolish.Update(tDelta);
	}

	//------------------------------------------------------------------------------------------------
	override void OnMenuClose()
	{
		super.OnMenuClose();

		if (m_UIPolish)
		{
			m_UIPolish.Cleanup();
			m_UIPolish = null;
		}
	}
}
