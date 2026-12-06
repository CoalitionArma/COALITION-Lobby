//------------------------------------------------------------------------------------------------
//! Spectators can't use the pause menu's Respawn.
//! Fixes a bug where spectator respawns kill the server
modded class SCR_RespawnComponent
{
	//------------------------------------------------------------------------------------------------
	override void RequestPlayerSuicide()
	{
		if (m_PlayerController && COA_EntityHelper.IsSpectator(m_PlayerController.GetControlledEntity()))
			return;

		super.RequestPlayerSuicide();
	}
}

//------------------------------------------------------------------------------------------------
//! ...and aren't asked to confirm one: no Respawn dialog for a spectator
modded class PauseMenuUI
{
	//------------------------------------------------------------------------------------------------
	override protected bool CanRespawn()
	{
		PlayerController playerController = GetGame().GetPlayerController();
		if (playerController && COA_EntityHelper.IsSpectator(playerController.GetControlledEntity()))
			return false;

		return super.CanRespawn();
	}
}
