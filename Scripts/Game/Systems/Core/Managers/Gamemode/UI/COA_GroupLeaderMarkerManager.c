//------------------------------------------------------------------------------------------------
// COA_GroupLeaderMarkerManager: floating group name above friendly group leaders during safestart.
//
// Runs only on machines with a local player (clients, listen host, Workbench). Group membership,
// leaders and names are already replicated, so each machine works out the markers itself:
// the leader list is refreshed on a timer, and only the on-screen positions move every frame.
//------------------------------------------------------------------------------------------------

//! Marker widgets and state for one group leader
class COA_GroupLeaderMarkerData
{
	Widget m_wMarkerRoot;
	TextWidget m_wMarkerText;
	PanelWidget m_wMarkerBackground;
	string m_sGroupName;
	int m_iFontSize;

	//------------------------------------------------------------------------------------------------
	void Cleanup()
	{
		if (m_wMarkerRoot)
			m_wMarkerRoot.RemoveFromHierarchy();

		m_wMarkerRoot = null;
		m_wMarkerText = null;
		m_wMarkerBackground = null;
	}
}

[ComponentEditorProps(category: "Lobby Component", description: "Manager for group leader 3D markers during safestart")]
class COA_GroupLeaderMarkerManagerClass: SCR_BaseGameModeComponentClass
{
}

class COA_GroupLeaderMarkerManager: SCR_BaseGameModeComponent
{
	[Attribute("2.0", desc: "Height offset above the character (meters)")]
	float m_fHeightOffset;

	[Attribute("20.0", desc: "Maximum font size of the text")]
	float m_fMaxTextSize;

	[Attribute("12.0", desc: "Minimum font size of the text")]
	float m_fMinTextSize;

	[Attribute("300.0", desc: "Maximum distance at which text is visible")]
	float m_fMaxDistance;

	[Attribute("5.0", desc: "Minimum distance for maximum size")]
	float m_fMinDistance;

	protected static const int REFRESH_INTERVAL_MS = 1000;
	protected static const float BACKGROUND_PADDING = 8.0;

	protected COA_SafestartManager m_SafestartManager;
	protected SCR_GroupsManagerComponent m_GroupsManager;
	protected PlayerManager m_PlayerManager;

	protected bool m_bSafestartActive;
	protected ref map<int, ref COA_GroupLeaderMarkerData> m_mPlayerMarkers = new map<int, ref COA_GroupLeaderMarkerData>();

	// Reused between refreshes
	protected ref array<int> m_aScratchPlayerIds = {};
	protected ref array<int> m_aScratchToRemove = {};

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);

		// Dedicated servers and headless clients draw nothing
		if (System.IsConsoleApp())
			return;

		m_SafestartManager = COA_SafestartManager.GetInstance();
		m_GroupsManager = SCR_GroupsManagerComponent.GetInstance();
		m_PlayerManager = GetGame().GetPlayerManager();

		if (!m_SafestartManager || !m_GroupsManager || !m_PlayerManager)
			return;

		// Fires on clients through the RplProp callback and on the server/host directly
		m_SafestartManager.m_OnSafeStartChange.Insert(OnSafestartChanged);
		OnSafestartChanged(m_SafestartManager.GetSafestartStatus());
	}

	//------------------------------------------------------------------------------------------------
	protected void OnSafestartChanged(bool safestartActive)
	{
		m_bSafestartActive = safestartActive;

		ScriptCallQueue callQueue = GetGame().GetCallqueue();
		callQueue.Remove(RefreshMarkers);

		if (safestartActive)
		{
			SetEventMask(GetOwner(), EntityEvent.FRAME);
			RefreshMarkers();
			callQueue.CallLater(RefreshMarkers, REFRESH_INTERVAL_MS, true);
		}
		else
		{
			ClearEventMask(GetOwner(), EntityEvent.FRAME);
			RemoveAllMarkers();
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Only moves the existing markers; the leader list is rebuilt by RefreshMarkers on a timer
	override void EOnFrame(IEntity owner, float timeSlice)
	{
		if (m_mPlayerMarkers.IsEmpty())
			return;

		CameraBase camera = GetGame().GetCameraManager().CurrentCamera();
		SCR_MapEntity mapEntity = SCR_MapEntity.GetMapInstance();
		bool hideAll = !camera || (mapEntity && mapEntity.IsOpen());

		foreach (int playerId, COA_GroupLeaderMarkerData markerData : m_mPlayerMarkers)
		{
			if (hideAll)
				markerData.m_wMarkerRoot.SetVisible(false);
			else
				UpdateMarkerDisplay(playerId, markerData, camera);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Adds, renames and removes markers to match the current friendly group leaders
	protected void RefreshMarkers()
	{
		if (!m_bSafestartActive)
			return;

		m_aScratchPlayerIds.Clear();
		m_aScratchToRemove.Clear();
		m_PlayerManager.GetPlayers(m_aScratchPlayerIds);

		Faction localFaction = SCR_FactionManager.SGetLocalPlayerFaction();
		int localPlayerId = SCR_PlayerController.GetLocalPlayerId();

		foreach (int playerId : m_aScratchPlayerIds)
		{
			string groupName;
			if (playerId == localPlayerId || !GetFriendlyLeaderGroupName(playerId, localFaction, groupName))
				continue;

			COA_GroupLeaderMarkerData markerData = m_mPlayerMarkers.Get(playerId);
			if (!markerData)
			{
				markerData = CreateMarker();
				if (!markerData)
					continue;

				m_mPlayerMarkers.Set(playerId, markerData);
			}

			if (markerData.m_sGroupName != groupName)
				SetMarkerName(markerData, groupName);
		}

		foreach (int playerId, COA_GroupLeaderMarkerData markerData : m_mPlayerMarkers)
		{
			if (playerId == localPlayerId || m_aScratchPlayerIds.Find(playerId) == -1)
			{
				m_aScratchToRemove.Insert(playerId);
				continue;
			}

			string groupName;
			if (!GetFriendlyLeaderGroupName(playerId, localFaction, groupName))
				m_aScratchToRemove.Insert(playerId);
		}

		foreach (int playerId : m_aScratchToRemove)
			RemoveMarkerForPlayer(playerId);
	}

	//------------------------------------------------------------------------------------------------
	//! \param[out] groupName Name of the group the player leads
	//! \return True when the player leads a group of the local player's faction and is in the world
	protected bool GetFriendlyLeaderGroupName(int playerId, Faction localFaction, out string groupName)
	{
		if (!localFaction)
			return false;

		SCR_ChimeraCharacter character = SCR_ChimeraCharacter.Cast(m_PlayerManager.GetPlayerControlledEntity(playerId));
		if (!character || character.GetFaction() != localFaction)
			return false;

		SCR_AIGroup group = m_GroupsManager.GetPlayerGroup(playerId);
		if (!group || group.GetLeaderID() != playerId)
			return false;

		groupName = group.GetCustomName();
		if (groupName.IsEmpty())
			groupName = group.GetCustomNameWithOriginal();

		return !groupName.IsEmpty();
	}

	//------------------------------------------------------------------------------------------------
	protected COA_GroupLeaderMarkerData CreateMarker()
	{
		WorkspaceWidget workspace = GetGame().GetWorkspace();
		if (!workspace)
			return null;

		Widget parent = workspace.FindWidget("HudRoot");
		if (!parent)
			parent = workspace;

		int flags = WidgetFlags.VISIBLE | WidgetFlags.IGNORE_CURSOR | WidgetFlags.NOFOCUS;

		COA_GroupLeaderMarkerData markerData = new COA_GroupLeaderMarkerData();
		markerData.m_wMarkerRoot = workspace.CreateWidget(WidgetType.FrameWidgetTypeID, flags, Color.White, 50, parent);
		if (!markerData.m_wMarkerRoot)
			return null;

		markerData.m_wMarkerBackground = PanelWidget.Cast(workspace.CreateWidget(WidgetType.PanelWidgetTypeID, flags, Color.FromRGBA(0, 0, 0, 96), 0, markerData.m_wMarkerRoot));
		if (markerData.m_wMarkerBackground)
		{
			FrameSlot.SetAnchor(markerData.m_wMarkerBackground, 0.0, 0.0);
			FrameSlot.SetAlignment(markerData.m_wMarkerBackground, 0.0, 0.0);
			FrameSlot.SetPos(markerData.m_wMarkerBackground, 0, 0);
		}

		markerData.m_wMarkerText = TextWidget.Cast(workspace.CreateWidget(WidgetType.TextWidgetTypeID, flags, Color.White, 1, markerData.m_wMarkerRoot));
		if (markerData.m_wMarkerText)
		{
			FrameSlot.SetAnchor(markerData.m_wMarkerText, 0.5, 0.5);
			FrameSlot.SetAlignment(markerData.m_wMarkerText, 0.5, 0.5);
			FrameSlot.SetPos(markerData.m_wMarkerText, 0, 0);
			FrameSlot.SetSizeToContent(markerData.m_wMarkerText, true);
			markerData.m_iFontSize = Math.Round(m_fMaxTextSize);
			markerData.m_wMarkerText.SetExactFontSize(markerData.m_iFontSize);
		}

		// Shown by the next frame once it has a position
		markerData.m_wMarkerRoot.SetVisible(false);
		return markerData;
	}

	//------------------------------------------------------------------------------------------------
	protected void SetMarkerName(COA_GroupLeaderMarkerData markerData, string groupName)
	{
		markerData.m_sGroupName = groupName;
		if (!markerData.m_wMarkerText)
			return;

		markerData.m_wMarkerText.SetText(groupName);
		markerData.m_wMarkerText.SetColor(GetGroupColor(groupName));
	}

	//------------------------------------------------------------------------------------------------
	//! Squad colour by callsign
	protected Color GetGroupColor(string groupName)
	{
		string upperGroupName = groupName;
		upperGroupName.ToUpper();

		if (upperGroupName == "1-1" || upperGroupName == "2-1")
			return Color.FromRGBA(255, 0, 0, 255);    // Red
		if (upperGroupName == "1-2" || upperGroupName == "2-2")
			return Color.FromRGBA(0, 0, 255, 255);    // Blue
		if (upperGroupName == "1-3" || upperGroupName == "2-3")
			return Color.FromRGBA(0, 255, 0, 255);    // Green
		if (upperGroupName == "1-4" || upperGroupName == "2-4")
			return Color.FromRGBA(128, 0, 128, 255);  // Purple
		if (upperGroupName == "1-5" || upperGroupName == "2-5")
			return Color.FromRGBA(255, 165, 0, 255);  // Orange

		if (upperGroupName.Contains("COY") || upperGroupName.Contains("PLT"))
			return Color.FromRGBA(255, 255, 0, 255);  // Yellow

		return Color.FromRGBA(255, 255, 255, 255);
	}

	//------------------------------------------------------------------------------------------------
	//! Projects the marker above the leader's head, scales it by distance, hides it when off screen
	protected void UpdateMarkerDisplay(int playerId, COA_GroupLeaderMarkerData markerData, CameraBase camera)
	{
		Widget root = markerData.m_wMarkerRoot;
		IEntity playerEntity = m_PlayerManager.GetPlayerControlledEntity(playerId);
		if (!playerEntity)
		{
			root.SetVisible(false);
			return;
		}

		vector worldPos = playerEntity.GetOrigin();
		worldPos[1] = worldPos[1] + m_fHeightOffset;

		float distance = vector.Distance(camera.GetOrigin(), worldPos);
		vector screenPos = GetGame().GetWorkspace().ProjWorldToScreen(worldPos, GetGame().GetWorld());
		if (screenPos[2] < 0 || distance > m_fMaxDistance)
		{
			root.SetVisible(false);
			return;
		}

		float sizeFactor = Math.InverseLerp(m_fMaxDistance, m_fMinDistance, distance);
		float textWidth = 0;
		float textHeight = 0;

		if (markerData.m_wMarkerText)
		{
			// Only re-layout the text when the size has visibly changed
			int fontSize = Math.Round(Math.Lerp(m_fMinTextSize, m_fMaxTextSize, sizeFactor));
			if (fontSize != markerData.m_iFontSize)
			{
				markerData.m_iFontSize = fontSize;
				markerData.m_wMarkerText.SetExactFontSize(fontSize);
			}

			markerData.m_wMarkerText.GetTextSize(textWidth, textHeight);
		}

		float width = textWidth + BACKGROUND_PADDING;
		float height = textHeight + BACKGROUND_PADDING;
		FrameSlot.SetSize(root, width, height);
		FrameSlot.SetPos(root, screenPos[0] - width * 0.5, screenPos[1] - height * 0.5);
		if (markerData.m_wMarkerBackground)
			FrameSlot.SetSize(markerData.m_wMarkerBackground, width, height);

		root.SetOpacity(Math.Clamp(sizeFactor, 0.4, 1.0));
		root.SetVisible(true);
	}

	//------------------------------------------------------------------------------------------------
	protected void RemoveMarkerForPlayer(int playerId)
	{
		COA_GroupLeaderMarkerData markerData = m_mPlayerMarkers.Get(playerId);
		if (markerData)
			markerData.Cleanup();

		m_mPlayerMarkers.Remove(playerId);
	}

	//------------------------------------------------------------------------------------------------
	protected void RemoveAllMarkers()
	{
		foreach (int playerId, COA_GroupLeaderMarkerData markerData : m_mPlayerMarkers)
		{
			if (markerData)
				markerData.Cleanup();
		}

		m_mPlayerMarkers.Clear();
	}

	//------------------------------------------------------------------------------------------------
	override void OnDelete(IEntity owner)
	{
		GetGame().GetCallqueue().Remove(RefreshMarkers);

		if (m_SafestartManager && m_SafestartManager.m_OnSafeStartChange)
			m_SafestartManager.m_OnSafeStartChange.Remove(OnSafestartChanged);

		RemoveAllMarkers();
		super.OnDelete(owner);
	}

	//------------------------------------------------------------------------------------------------
	protected static COA_GroupLeaderMarkerManager s_Instance;

	//------------------------------------------------------------------------------------------------
	void COA_GroupLeaderMarkerManager(IEntityComponentSource src, IEntity ent, IEntity parent)
	{
		s_Instance = this;
	}

	//------------------------------------------------------------------------------------------------
	void ~COA_GroupLeaderMarkerManager()
	{
		if (s_Instance == this)
			s_Instance = null;
	}

	//------------------------------------------------------------------------------------------------
	static COA_GroupLeaderMarkerManager GetInstance()
	{
		return s_Instance;
	}
}
