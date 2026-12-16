//! Draws roll winners from sign-ups
class COA_SlotRolling
{
//====================================================================================================================
//	 STATIC METHODS
//====================================================================================================================

	//------------------------------------------------------------------------------------------------
	//! Slot sign-ups first, then squad sign-ups fill their rolled squad, then side sign-ups fill the rest. A player wins at most once, however many sign-ups they hold.
	//! \param[in] slotIds Slots to draw, in list order
	//! \param[in] slotGroupIds Slot ID -> group ID
	//! \param[in] signUps
	//! \param[in] rolledSquads Group IDs rolled as a whole
	//! \param[in] faction COA_EFactions value side sign-ups must target
	//! \param[out] winners Slot ID -> player ID
	//! \param[out] winKinds Slot ID -> COA_ERollSignUpKind the winner won with
	static void Draw(notnull array<int> slotIds, notnull map<int, int> slotGroupIds, notnull array<ref COA_RollSignUp> signUps, notnull set<int> rolledSquads, int faction, notnull map<int, int> winners, notnull map<int, int> winKinds)
	{
		array<ref COA_RollSignUp> pool = {};
		foreach (COA_RollSignUp signUp : signUps)
		{
			pool.Insert(signUp);
		}

		// Fisher-Yates shuffle
		for (int i = pool.Count() - 1; i > 0; i--)
		{
			int j = Math.RandomInt(0, i + 1);
			COA_RollSignUp temp = pool[i];
			pool[i] = pool[j];
			pool[j] = temp;
		}

		set<int> won = new set<int>();

		foreach (int slotId : slotIds)
		{
			foreach (COA_RollSignUp signUp : pool)
			{
				if (signUp.m_eKind == COA_ERollSignUpKind.SLOT && signUp.m_iTarget == slotId && !won.Contains(signUp.m_iPlayerId))
				{
					winners.Set(slotId, signUp.m_iPlayerId);
					winKinds.Set(slotId, signUp.m_eKind);
					won.Insert(signUp.m_iPlayerId);
					break;
				}
			}
		}

		foreach (COA_RollSignUp signUp : pool)
		{
			if (signUp.m_eKind != COA_ERollSignUpKind.SQUAD || won.Contains(signUp.m_iPlayerId) || !rolledSquads.Contains(signUp.m_iTarget))
				continue;

			foreach (int slotId : slotIds)
			{
				if (!winners.Contains(slotId) && slotGroupIds.Get(slotId) == signUp.m_iTarget)
				{
					winners.Set(slotId, signUp.m_iPlayerId);
					winKinds.Set(slotId, signUp.m_eKind);
					won.Insert(signUp.m_iPlayerId);
					break;
				}
			}
		}

		foreach (COA_RollSignUp signUp : pool)
		{
			if (signUp.m_eKind != COA_ERollSignUpKind.SIDE || won.Contains(signUp.m_iPlayerId) || signUp.m_iTarget != faction)
				continue;

			foreach (int slotId : slotIds)
			{
				if (!winners.Contains(slotId))
				{
					winners.Set(slotId, signUp.m_iPlayerId);
					winKinds.Set(slotId, signUp.m_eKind);
					won.Insert(signUp.m_iPlayerId);
					break;
				}
			}
		}
	}
}
