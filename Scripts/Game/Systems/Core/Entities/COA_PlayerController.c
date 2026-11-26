class COA_PlayerControllerClass : SCR_PlayerControllerClass
{
}

class COA_PlayerController : SCR_PlayerController
{	
	//Grace period from respawn to use mini arsenal in ms
	static float GRACE_PERIOD_TIME = 60000;
	
	//Last time this character was respawned.
	float m_fTimeOfLastRespawn;

	//! Server copy of the spawn time (m_fTimeOfLastRespawn is only set on the owning client), used to
	//! validate grace-period requests such as the mini arsenal
	float m_fServerTimeOfLastSpawn;

//=============================================================================================================================================================================================================================================================================================================================================================
//	 ENTITY UPDATES
//=============================================================================================================================================================================================================================================================================================================================================================
	
	//------------------------------------------------------------------------------------------------
	//! Checks to see if grace period is up for a respawn to use the mini arsenal
	//! \return if the grace period is over and we have to hide the mini arsenal
	//! Server: has the respawn grace period passed for this player (see m_fServerTimeOfLastSpawn)
	static bool IsGracePeriodOverForPlayer(int playerId)
	{
		COA_PlayerController pc = COA_PlayerController.Cast(GetGame().GetPlayerManager().GetPlayerController(playerId));
		if (!pc)
			return true;

		return GetGame().GetWorld().GetWorldTime() - pc.m_fServerTimeOfLastSpawn > GRACE_PERIOD_TIME;
	}

	//------------------------------------------------------------------------------------------------
	static bool IsGracePeriodOver()
	{
		COA_PlayerController pc = COA_PlayerController.Cast(GetGame().GetPlayerController());
		if (!pc)
			return false;

		float timeElapesed = GetGame().GetWorld().GetWorldTime() - pc.m_fTimeOfLastRespawn;
		if (timeElapesed > GRACE_PERIOD_TIME)
			return true;
		else 
			return false;
	}

	//------------------------------------------------------------------------------------------------
	override void OnControlledEntityChanged(IEntity from, IEntity to)
	{
		super.OnControlledEntityChanged(from, to);
		
		if (from)
		{
			SCR_CharacterControllerComponent charController = SCR_CharacterControllerComponent.Cast(from.FindComponent(SCR_CharacterControllerComponent));
			if (charController && charController.IsDead())
			{
				COA_PlayerControllerManager manager = COA_PlayerControllerManager.GetInstance();
				if (manager)
				{
					vector mat[4];
					from.GetTransform(mat);
					manager.m_vPlayersLastDeath = mat;
				};
			};
		};
		
		if (!Replication.IsServer())
		{
			m_fTimeOfLastRespawn = GetGame().GetWorld().GetWorldTime();
		}
		else if (to)
		{
			m_fServerTimeOfLastSpawn = GetGame().GetWorld().GetWorldTime();
		};
	}
	
//=============================================================================================================================================================================================================================================================================================================================================================
//	 CONNECTION EVENTS
//=============================================================================================================================================================================================================================================================================================================================================================
	
	//------------------------------------------------------------------------------------------------
	//! Called when the player controller updates (typically whenever a player joins/rejoins)
	override protected void UpdateLocalPlayerController()
	{
		super.UpdateLocalPlayerController();
		
		if (RplSession.Mode() == RplMode.Dedicated || !COA_Gamemode.GetInstance() || !COA_PlayerControllerManager.GetInstance())
			return;
		
		COA_PlayerControllerManager.GetInstance().InitilizePlayerControllerComp();
	}

	//------------------------------------------------------------------------------------------------
	//! Called when the player disconnects from the game
	//! Ensures settings are reset to their stored values
	override void DisconnectFromGame()
	{
		// Check if gamemode instance exists, if not, exit early
		if (!COA_Gamemode.GetInstance())
		{
			// Call the parent implementation
			super.DisconnectFromGame();
			return;
		};

		// Get the Lobby player controller comp
		COA_PlayerSettingsManager playerSettingsManager = COA_PlayerSettingsManager.GetInstance();
		
		// Can't do things if the pc comp doesnt exist
		if (playerSettingsManager)
			// Reset settings to previously stored values
			playerSettingsManager.ResetSettingsToStoredValues();
		
		super.DisconnectFromGame();
	}
	
//=============================================================================================================================================================================================================================================================================================================================================================
//	 RADIO EVENTS
//=============================================================================================================================================================================================================================================================================================================================================================
	
	//------------------------------------------------------------------------------------------------
	override void UpdateSettings()
	{
		SCR_FactionManager factionMan = SCR_FactionManager.Cast(GetGame().GetFactionManager());
		if (!factionMan)
			return;
		if (COA_EntityHelper.IsSpectator(GetControlledEntity()))
			return;
		
		// m_aRadios can still hold the spectator radio right after switching entity. Match on the GUID only -
		// the path this used to compare against was stale (SpecRadioBag.et lives in Prefabs/!Systems/!Spectator/Radios/),
		// so the check never matched.
		foreach (IEntity radio: m_aRadios)
		{
			if (!radio)
				continue;

			if (!radio.GetPrefabData())
				continue;

			string prefabName = radio.GetPrefabData().GetPrefabName();
			if (prefabName.StartsWith("{13A97D10A827AE01}"))
				return;
		}
		
		m_aRadioSettings.Clear();
		foreach (IEntity radio: m_aRadios)
		{
			if (!radio)
				continue;
			CVON_RadioComponent radioComp = CVON_RadioComponent.Cast(radio.FindComponent(CVON_RadioComponent));
			if (!radioComp)
				continue;

			// Settings are for the radios a player carries: not a vehicle radio or someone else's handset
			if (radioComp.GetCarrier() != GetControlledEntity())
				continue;

			if (radioComp.m_sFactionKey != "")
			{
				Faction playerFaction = factionMan.GetPlayerFaction(GetPlayerId());
				if (!playerFaction)
					return;

				// A shared-frequency key lists every faction on it ("OPFOR|INDFOR|")
				array<string> radioKeys = {};
				radioComp.m_sFactionKey.Split("|", radioKeys, true);
				if (!radioKeys.Contains(playerFaction.GetFactionKey()))
					return;
			}

			ref CVON_RadioSettingObject setting = new CVON_RadioSettingObject();
			setting.m_sFreq = radioComp.m_sFrequency;
			setting.m_Stereo = radioComp.m_eStereo;
			setting.m_iVolume = radioComp.m_iVolume;
			m_aRadioSettings.Insert(setting);
		}
	}
}