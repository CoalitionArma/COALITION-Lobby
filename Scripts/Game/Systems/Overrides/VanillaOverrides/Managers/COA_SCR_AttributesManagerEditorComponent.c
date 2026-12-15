//! Editing a single arsenal (double click included) opens COA_ArsenalContentsDialog first.
//! The dialog's "Properties" button continues to the attribute window.
modded class SCR_AttributesManagerEditorComponent
{
	protected bool m_bCOA_SkipArsenalContents;

	// Arsenal contents request: numbered by the sender, gathered chunk by chunk on the server
	protected int m_iCOA_ContentsRequest;
	protected int m_iCOA_PendingContentsRequest = -1;
	protected ref array<string> m_aCOA_PendingPrefabs = {};
	protected ref array<int> m_aCOA_PendingCounts = {};

	//------------------------------------------------------------------------------------------------
	override void StartEditing(notnull array<Managed> items, bool onlyServer = true)
	{
		if (!m_bCOA_SkipArsenalContents && items.Count() == 1 && COA_ArsenalContentsDialog.TryOpen(SCR_EditableEntityComponent.Cast(items[0])))
			return;

		super.StartEditing(items, onlyServer);
	}

	//------------------------------------------------------------------------------------------------
	//! Opens the attribute window of an arsenal
	void COA_StartEditingAttributes(notnull SCR_EditableEntityComponent entity)
	{
		array<Managed> items = {entity};

		m_bCOA_SkipArsenalContents = true;
		StartEditing(items);
		m_bCOA_SkipArsenalContents = false;
	}

	//------------------------------------------------------------------------------------------------
	//! Sent from here, as the attribute window's own edits are, so it works with any player controller.
	//! See SCR_ArsenalComponent.COA_SetContents.
	//! Sent in chunks: a whole list in one RPC is too large to arrive reliably.
	void COA_RequestSetArsenalContents(RplId arsenalId, notnull array<string> prefabs, notnull array<int> counts)
	{
		m_iCOA_ContentsRequest++;

		int total = Math.Min(prefabs.Count(), counts.Count());
		int start = 0;
		bool sent = false;
		while (!sent)
		{
			int end = Math.Min(start + SCR_ArsenalComponent.COA_CONTENTS_CHUNK, total);
			array<string> chunkPrefabs = {};
			array<int> chunkCounts = {};
			for (int i = start; i < end; i++)
			{
				chunkPrefabs.Insert(prefabs[i]);
				chunkCounts.Insert(counts[i]);
			}

			sent = end >= total;
			Rpc(COA_RpcAsk_SetArsenalContentsChunk, arsenalId, m_iCOA_ContentsRequest, start == 0, sent, chunkPrefabs, chunkCounts);
			start = end;
		}
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void COA_RpcAsk_SetArsenalContentsChunk(RplId arsenalId, int request, bool first, bool last, array<string> prefabs, array<int> counts)
	{
		if (first)
		{
			m_iCOA_PendingContentsRequest = request;
			m_aCOA_PendingPrefabs.Clear();
			m_aCOA_PendingCounts.Clear();
		}
		else if (request != m_iCOA_PendingContentsRequest)
		{
			return;
		}

		if (prefabs && counts)
		{
			int count = Math.Min(prefabs.Count(), counts.Count());
			for (int i = 0; i < count; i++)
			{
				// Past the limit nothing more is kept; the arsenal reports the overflow
				if (m_aCOA_PendingPrefabs.Count() > SCR_ArsenalComponent.COA_MAX_CONTENT_ITEMS)
					break;

				m_aCOA_PendingPrefabs.Insert(prefabs[i]);
				m_aCOA_PendingCounts.Insert(counts[i]);
			}
		}

		if (!last)
			return;

		m_iCOA_PendingContentsRequest = -1;
		COA_SetArsenalContents(arsenalId, m_aCOA_PendingPrefabs, m_aCOA_PendingCounts);
		m_aCOA_PendingPrefabs.Clear();
		m_aCOA_PendingCounts.Clear();
	}

	//------------------------------------------------------------------------------------------------
	protected void COA_SetArsenalContents(RplId arsenalId, notnull array<string> prefabs, notnull array<int> counts)
	{
		// Limited editors (Tactical Camera) may look, but not change the world
		SCR_EditorManagerEntity editorManager = GetManager();
		if (!editorManager || editorManager.IsLimited())
			return;

		SCR_ArsenalComponent arsenal = SCR_ArsenalComponent.Cast(Replication.FindItem(arsenalId));
		if (!arsenal)
		{
			Print(string.Format("[COA] Arsenal contents: no arsenal with replication ID %1", arsenalId), LogLevel.WARNING);
			return;
		}

		arsenal.COA_SetContents(prefabs, counts);
	}
}
