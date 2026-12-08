//! Editing a single arsenal (double click included) opens COA_ArsenalContentsDialog first.
//! The dialog's "Properties" button continues to the attribute window.
modded class SCR_AttributesManagerEditorComponent
{
	protected bool m_bCOA_SkipArsenalContents;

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
	void COA_RequestSetArsenalContents(RplId arsenalId, notnull array<string> prefabs, notnull array<int> counts)
	{
		Rpc(COA_RpcAsk_SetArsenalContents, arsenalId, prefabs, counts);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void COA_RpcAsk_SetArsenalContents(RplId arsenalId, array<string> prefabs, array<int> counts)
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
