//! One item of a Game Master defined arsenal item list (see the modded SCR_ArsenalComponent below).
//! Standalone, because vanilla's item request only accepts items from outside the arsenal faction's
//! catalog when they are SCR_ArsenalItemStandalone.
class COA_ArsenalContentItem : SCR_ArsenalItemStandalone
{
	int m_iCount;

	//------------------------------------------------------------------------------------------------
	//! Supply cost comes from whichever catalog lists the item
	override int GetSupplyCost(SCR_EArsenalSupplyCostType supplyCostType, bool addAdditionalCosts = true)
	{
		SCR_ArsenalItem source = FindCatalogItem(m_ItemResourceName);
		if (!source)
			return 0;

		return source.GetSupplyCost(supplyCostType, addAdditionalCosts);
	}

	//------------------------------------------------------------------------------------------------
	//! \return arsenal data of the prefab from any faction's item catalog, null when no catalog lists it
	static SCR_ArsenalItem FindCatalogItem(ResourceName prefab)
	{
		SCR_EntityCatalogManagerComponent catalogManager = SCR_EntityCatalogManagerComponent.GetInstance();
		if (!catalogManager)
			return null;

		SCR_EntityCatalogEntry entry = catalogManager.GetEntryWithPrefabFromAnyCatalog(EEntityCatalogType.ITEM, prefab);
		if (!entry)
			return null;

		return SCR_ArsenalItem.Cast(entry.GetEntityDataOfType(SCR_ArsenalItem));
	}

	//------------------------------------------------------------------------------------------------
	void COA_ArsenalContentItem(ResourceName prefab = ResourceName.Empty, int count = -1)
	{
		m_ItemResourceName = prefab;
		m_iCount = count;
	}
}

//! Lets a Game Master replace the arsenal's contents with a list of specific items, each either
//! unlimited or limited to a count. An empty list keeps the vanilla, item type based contents.
//! Edited through COA_ArsenalContentsDialog.
modded class SCR_ArsenalComponent
{
	static const int COA_UNLIMITED = -1;
	static const int COA_MAX_CONTENT_ITEMS = 600; // "Add current" on a modded arsenal runs to several hundred
	static const int COA_CONTENTS_CHUNK = 25; // Items per RPC: a whole list in one RPC is too large to arrive reliably
	static const int COA_MAX_ITEM_COUNT = 9999;

	// Items at count 0 stay listed (hidden from players) so that returning one restocks it
	protected ref array<ref COA_ArsenalContentItem> m_aCOA_Contents = {};

	// A list arrives in several RPCs; it replaces m_aCOA_Contents once the last one is in
	protected int m_iCOA_ContentsSequence;
	protected int m_iCOA_PendingSequence = -1;
	protected ref array<string> m_aCOA_PendingPrefabs = {};
	protected ref array<int> m_aCOA_PendingCounts = {};

	//------------------------------------------------------------------------------------------------
	bool COA_HasCustomContents()
	{
		return !m_aCOA_Contents.IsEmpty();
	}

	//------------------------------------------------------------------------------------------------
	//! \param[out] prefabs items of the custom list, in list order
	//! \param[out] counts amount of each item, COA_UNLIMITED for no limit
	void COA_GetContents(notnull array<ResourceName> prefabs, notnull array<int> counts)
	{
		foreach (COA_ArsenalContentItem item : m_aCOA_Contents)
		{
			prefabs.Insert(item.GetItemResourceName());
			counts.Insert(item.m_iCount);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! \return how many of the item can still be taken: COA_UNLIMITED for vanilla contents and
	//! unlimited items, 0 for items missing from the custom list
	int COA_GetCount(ResourceName prefab)
	{
		if (m_aCOA_Contents.IsEmpty())
			return COA_UNLIMITED;

		int index = COA_FindContentIndex(prefab);
		if (index < 0)
			return 0;

		return m_aCOA_Contents[index].m_iCount;
	}

	//------------------------------------------------------------------------------------------------
	//! Server only. Replaces the custom list; prefabs unknown to every item catalog are dropped.
	//! \param[in] prefabs empty to return to the vanilla contents
	//! \param[in] counts amount per prefab, COA_UNLIMITED for no limit
	void COA_SetContents(notnull array<string> prefabs, notnull array<int> counts)
	{
		array<string> validPrefabs = {};
		array<int> validCounts = {};
		set<string> seen = new set<string>();

		int received = Math.Min(prefabs.Count(), counts.Count());
		int count = Math.Min(received, COA_MAX_CONTENT_ITEMS);
		int unknown;
		for (int i = 0; i < count; i++)
		{
			if (seen.Contains(prefabs[i]))
				continue;

			seen.Insert(prefabs[i]);
			if (!COA_ArsenalContentItem.FindCatalogItem(prefabs[i]))
			{
				unknown++;
				continue;
			}

			validPrefabs.Insert(prefabs[i]);
			validCounts.Insert(Math.ClampInt(counts[i], COA_UNLIMITED, COA_MAX_ITEM_COUNT));
		}

		if (unknown > 0 || received > count)
			Print(string.Format("[COA] Arsenal contents: %1 of %2 items kept (%3 in no item catalog, %4 over the limit of %5)", validPrefabs.Count(), received, unknown, received - count, COA_MAX_CONTENT_ITEMS), LogLevel.WARNING);

		COA_ApplyContents(validPrefabs, validCounts);

		// Clients get the list in chunks
		m_iCOA_ContentsSequence++;
		int total = validPrefabs.Count();
		int start = 0;
		bool sent = false;
		while (!sent)
		{
			int end = Math.Min(start + COA_CONTENTS_CHUNK, total);
			array<string> chunkPrefabs = {};
			array<int> chunkCounts = {};
			for (int j = start; j < end; j++)
			{
				chunkPrefabs.Insert(validPrefabs[j]);
				chunkCounts.Insert(validCounts[j]);
			}

			sent = end >= total;
			Rpc(COA_RpcDo_ContentsChunk, m_iCOA_ContentsSequence, start == 0, sent, chunkPrefabs, chunkCounts);
			start = end;
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Server only. Has no effect on unlimited items and on items outside the custom list.
	//! \param[in] change -1 when a player takes the item, 1 when one is returned
	void COA_ChangeCount(ResourceName prefab, int change)
	{
		int index = COA_FindContentIndex(prefab);
		if (index < 0 || m_aCOA_Contents[index].m_iCount == COA_UNLIMITED)
			return;

		int count = Math.ClampInt(m_aCOA_Contents[index].m_iCount + change, 0, COA_MAX_ITEM_COUNT);
		COA_RpcDo_SetCount(index, count);
		Rpc(COA_RpcDo_SetCount, index, count);
	}

	//------------------------------------------------------------------------------------------------
	//! One part of a new list. A client that streamed the arsenal in midway already has the whole
	//! list from RplLoad, and skips the parts of a sequence it did not see the start of.
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	protected void COA_RpcDo_ContentsChunk(int sequence, bool first, bool last, array<string> prefabs, array<int> counts)
	{
		if (first)
		{
			m_iCOA_PendingSequence = sequence;
			m_aCOA_PendingPrefabs.Clear();
			m_aCOA_PendingCounts.Clear();
		}
		else if (sequence != m_iCOA_PendingSequence)
		{
			return;
		}

		if (prefabs && counts)
		{
			int count = Math.Min(prefabs.Count(), counts.Count());
			for (int i = 0; i < count; i++)
			{
				m_aCOA_PendingPrefabs.Insert(prefabs[i]);
				m_aCOA_PendingCounts.Insert(counts[i]);
			}
		}

		if (!last)
			return;

		m_iCOA_PendingSequence = -1;
		COA_ApplyContents(m_aCOA_PendingPrefabs, m_aCOA_PendingCounts);
		m_aCOA_PendingPrefabs.Clear();
		m_aCOA_PendingCounts.Clear();
	}

	//------------------------------------------------------------------------------------------------
	protected void COA_ApplyContents(notnull array<string> prefabs, notnull array<int> counts)
	{
		m_aCOA_Contents.Clear();
		foreach (int i, string prefab : prefabs)
		{
			m_aCOA_Contents.Insert(new COA_ArsenalContentItem(prefab, counts[i]));
		}

		COA_OnContentsChanged();
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	protected void COA_RpcDo_SetCount(int index, int count)
	{
		if (!m_aCOA_Contents.IsIndexValid(index))
			return;

		m_aCOA_Contents[index].m_iCount = count;
		COA_OnContentsChanged();
	}

	//------------------------------------------------------------------------------------------------
	protected int COA_FindContentIndex(ResourceName prefab)
	{
		foreach (int i, COA_ArsenalContentItem item : m_aCOA_Contents)
		{
			if (item.GetItemResourceName() == prefab)
				return i;
		}

		return -1;
	}

	//------------------------------------------------------------------------------------------------
	//! Refreshes the arsenal's storage manager and any open inventory. Vanilla's RefreshArsenal
	//! cannot be used for this, it skips the update when the arsenal ends up empty.
	protected void COA_OnContentsChanged()
	{
		if (!m_OnArsenalUpdated)
			return;

		array<ResourceName> prefabs = {};
		GetAvailablePrefabs(prefabs);
		m_OnArsenalUpdated.Invoke(prefabs);
	}

	//------------------------------------------------------------------------------------------------
	override bool GetFilteredArsenalItems(out notnull array<SCR_ArsenalItem> filteredArsenalItems, EArsenalItemDisplayType requiresDisplayType = -1)
	{
		if (m_aCOA_Contents.IsEmpty())
			return super.GetFilteredArsenalItems(filteredArsenalItems, requiresDisplayType);

		return GetFilteredOverwriteArsenalItems(filteredArsenalItems, requiresDisplayType);
	}

	//------------------------------------------------------------------------------------------------
	//! Also what vanilla's item request validates against for items outside the arsenal faction's catalog
	override bool GetFilteredOverwriteArsenalItems(out notnull array<SCR_ArsenalItem> filteredArsenalItems, EArsenalItemDisplayType requiresDisplayType = -1)
	{
		if (m_aCOA_Contents.IsEmpty())
			return super.GetFilteredOverwriteArsenalItems(filteredArsenalItems, requiresDisplayType);

		if (!IsArsenalEnabled())
			return false;

		foreach (COA_ArsenalContentItem item : m_aCOA_Contents)
		{
			if (item.m_iCount != 0)
				filteredArsenalItems.Insert(item);
		}

		return !filteredArsenalItems.IsEmpty();
	}

	//------------------------------------------------------------------------------------------------
	override bool RplSave(ScriptBitWriter writer)
	{
		super.RplSave(writer);

		writer.WriteInt(m_aCOA_Contents.Count());
		foreach (COA_ArsenalContentItem item : m_aCOA_Contents)
		{
			writer.WriteResourceName(item.GetItemResourceName());
			writer.WriteInt(item.m_iCount);
		}

		return true;
	}

	//------------------------------------------------------------------------------------------------
	override bool RplLoad(ScriptBitReader reader)
	{
		super.RplLoad(reader);

		int itemCount, count;
		ResourceName prefab;
		reader.ReadInt(itemCount);

		m_aCOA_Contents.Clear();
		for (int i = 0; i < itemCount; i++)
		{
			reader.ReadResourceName(prefab);
			reader.ReadInt(count);
			m_aCOA_Contents.Insert(new COA_ArsenalContentItem(prefab, count));
		}

		return true;
	}
}

//! Limited items are kept out of magazine resupply, saved loadouts and AI rearming:
//! all three hand out items without going through the arsenal item request that counts them.
modded class SCR_ArsenalInventoryStorageManagerComponent
{
	protected SCR_ArsenalComponent m_COA_Arsenal;

	//------------------------------------------------------------------------------------------------
	override bool IsPrefabInArsenalStorage(ResourceName item)
	{
		if (!super.IsPrefabInArsenalStorage(item))
			return false;

		if (!m_COA_Arsenal)
			m_COA_Arsenal = SCR_ArsenalComponent.Cast(GetOwner().FindComponent(SCR_ArsenalComponent));

		return !m_COA_Arsenal || m_COA_Arsenal.COA_GetCount(item) == SCR_ArsenalComponent.COA_UNLIMITED;
	}
}

modded class SCR_ResourcePlayerControllerInventoryComponent
{
	//------------------------------------------------------------------------------------------------
	//! Vanilla only checks the item against the faction catalog, so the custom list is enforced here
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected override void RpcAsk_ArsenalRequestItem_(RplId resourceComponentRplId, RplId storageComponentRplId, ResourceName resourceNameItem, EResourceType resourceType)
	{
		SCR_ResourceComponent resourceComponent = SCR_ResourceComponent.Cast(Replication.FindItem(resourceComponentRplId));
		if (resourceComponent)
		{
			SCR_ArsenalComponent arsenal = SCR_ArsenalComponent.FindArsenalComponent(resourceComponent.GetOwner());
			if (arsenal && arsenal.COA_GetCount(resourceNameItem) == 0)
				return;
		}

		// Invoked by vanilla once the item has been handed out
		GetOnArsenalItemRequested().Insert(COA_OnArsenalItemGranted);
		super.RpcAsk_ArsenalRequestItem_(resourceComponentRplId, storageComponentRplId, resourceNameItem, resourceType);
		GetOnArsenalItemRequested().Remove(COA_OnArsenalItemGranted);
	}

	//------------------------------------------------------------------------------------------------
	protected void COA_OnArsenalItemGranted(SCR_ResourceComponent resourceComponent, ResourceName resourceName, IEntity requesterEntity, BaseInventoryStorageComponent inventoryStorageComponent, EResourceType resourceType, int resourceValue)
	{
		SCR_ArsenalComponent arsenal = SCR_ArsenalComponent.FindArsenalComponent(resourceComponent.GetOwner());
		if (arsenal)
			arsenal.COA_ChangeCount(resourceName, -1);
	}
}

modded class SCR_ArsenalManagerComponent
{
	//------------------------------------------------------------------------------------------------
	//! Returning a limited item to its arsenal restocks it
	override static void OnItemRefunded_S(notnull IEntity item, notnull PlayerController playerController, SCR_ArsenalComponent arsenal)
	{
		super.OnItemRefunded_S(item, playerController, arsenal);

		EntityPrefabData prefabData = item.GetPrefabData();
		if (arsenal && prefabData)
			arsenal.COA_ChangeCount(prefabData.GetPrefabName(), 1);
	}
}

//! Shows the remaining amount of limited items on their arsenal slot
modded class SCR_ArsenalInventorySlotUI
{
	//------------------------------------------------------------------------------------------------
	override void SetSlotVisible(bool bVisible)
	{
		super.SetSlotVisible(bVisible);

		if (!m_wStackNumber || !m_pItem || !m_pItem.GetOwner())
			return;

		BaseInventoryStorageComponent storage = GetStorageUI().GetCurrentNavigationStorage();
		if (!storage)
			return;

		SCR_ArsenalComponent arsenal = SCR_ArsenalComponent.Cast(storage.GetOwner().FindComponent(SCR_ArsenalComponent));
		if (!arsenal)
			return;

		int count = arsenal.COA_GetCount(m_pItem.GetOwner().GetPrefabData().GetPrefabName());
		if (count == SCR_ArsenalComponent.COA_UNLIMITED)
			return;

		m_wStackNumber.SetText(count.ToString());
		m_wStackNumber.SetVisible(true);
	}
}
