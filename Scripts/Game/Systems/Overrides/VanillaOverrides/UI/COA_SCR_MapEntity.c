//------------------------------------------------------------------------------------------------
//! Closes a map whose layout was destroyed while it was open.
//! A menu that hosts the map (spectator, respawn, briefing, AAR...) must close it when it closes. When
//! one doesn't, SCR_MapEntity stays "open" with its root widget gone: the map UI components stay
//! active, and anything they build on m_RootWidget (now null) lands on the workspace root, visible and
//! clickable over every later menu. That was CRF #1110 / #1744 / #1745: the scripted map markers
//! sitting over the slotting menu, mini arsenal and inventory, eating clicks. Opening and closing the
//! map with M cleared it, because OpenMap closes a map that is already open.
modded class SCR_MapEntity
{
	// Set while closing an orphaned map, so a script error inside the close chain can't make this
	// retry every frame. Cleared by the next OpenMap.
	protected bool m_bCOA_OrphanCloseTried;

	//------------------------------------------------------------------------------------------------
	override void OpenMap(MapConfiguration config)
	{
		m_bCOA_OrphanCloseTried = false;
		super.OpenMap(config);
	}

#ifndef DISABLE_GADGETS
	//------------------------------------------------------------------------------------------------
	override void EOnFrame(IEntity owner, float timeSlice)
	{
		// One null check on a frame handler that already runs - no extra per-frame work
		if (m_bIsOpen && !m_wMapRoot && !m_bCOA_OrphanCloseTried)
		{
			m_bCOA_OrphanCloseTried = true;
			Print("[Coalition Lobby] The map's menu closed without closing the map - closing it now", LogLevel.WARNING);
			CloseMap();
			return;
		}

		super.EOnFrame(owner, timeSlice);
	}
#endif
}
