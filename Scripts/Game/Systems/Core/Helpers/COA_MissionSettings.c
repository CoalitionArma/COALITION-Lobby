//------------------------------------------------------------------------------------------------
// Mission settings an admin can change while the mission runs (admin menu > Mission Settings).
//
// Every machine builds the same list from the game mode and its components. The server checks a
// change, applies it and replicates the list of changed values (COA_Gamemode.m_aMissionSettingChanges);
// clients, late joiners included, apply the same values to their own copy.
//
// To offer a game mode component's settings, override both hooks of SCR_BaseGameModeComponent:
//
//	override void COA_GetMissionSettings(notnull COA_MissionSettings settings)
//	{
//		super.COA_GetMissionSettings(settings);
//		settings.SetGroup("My Mode");
//		settings.AddInt("m_iScoreToWin", "Score to win", m_iScoreToWin);
//	}
//
//	override bool COA_SetMissionSetting(string name, float value)
//	{
//		switch (name)
//		{
//			case "m_iScoreToWin": m_iScoreToWin = value; return true;
//		}
//
//		return super.COA_SetMissionSetting(name, value);
//	}
//
// The description and the limits come from the member's [Attribute] when it has them. Pick the lock by
// where the member is read: a value copied when the round starts does nothing afterwards. Settings are meant
// to act on the running mission, so rather than locking a clock or a win target, update the running copy in
// COA_SetMissionSetting (server only). A setting that locks disappears from the admin's list.
//------------------------------------------------------------------------------------------------

enum COA_EMissionSettingType
{
	BOOL,
	INT,
	FLOAT,
	ENUM
}

//------------------------------------------------------------------------------------------------
//! When a setting stops being changeable
enum COA_EMissionSettingLock
{
	NEVER,
	ROUND_LIVE		//!< once safestart has ended
}

//------------------------------------------------------------------------------------------------
class COA_MissionSetting : Managed
{
	string m_sId;						//!< unique, sent over the network
	string m_sMember;					//!< name passed to COA_SetMissionSetting
	string m_sGroup;
	string m_sLabel;
	string m_sDescription;
	COA_EMissionSettingType m_eType;
	COA_EMissionSettingLock m_eLock;
	SCR_BaseGameModeComponent m_Component;	//!< null for the game mode's own settings
	float m_fValue;
	float m_fDefault;					//!< what the mission was made with
	bool m_bHasMin;
	bool m_bHasMax;
	float m_fMin;
	float m_fMax;
	ref array<string> m_aOptionNames = {};	//!< BOOL and ENUM
	ref array<int> m_aOptionValues = {};

	//------------------------------------------------------------------------------------------------
	void SetLimits(float min, float max)
	{
		m_bHasMin = true;
		m_bHasMax = true;
		m_fMin = min;
		m_fMax = max;
	}

	//------------------------------------------------------------------------------------------------
	bool HasOptions()
	{
		return m_eType == COA_EMissionSettingType.BOOL || m_eType == COA_EMissionSettingType.ENUM;
	}

	//------------------------------------------------------------------------------------------------
	bool IsChanged()
	{
		return !float.AlmostEqual(m_fValue, m_fDefault);
	}

	//------------------------------------------------------------------------------------------------
	//! \return row of the current value in the option arrays, -1 for a number
	int GetCurrentOption()
	{
		int current = Math.Round(m_fValue);
		return m_aOptionValues.Find(current);
	}

	//------------------------------------------------------------------------------------------------
	string FormatValue(float value)
	{
		if (m_eType == COA_EMissionSettingType.FLOAT)
			return value.ToString();

		int rounded = Math.Round(value);
		int option = m_aOptionValues.Find(rounded);
		if (option >= 0)
			return m_aOptionNames[option];

		return rounded.ToString();
	}

	//------------------------------------------------------------------------------------------------
	//! \return the accepted numbers in words, empty when anything goes
	string FormatLimits()
	{
		if (HasOptions())
			return "";

		if (m_bHasMin && m_bHasMax)
			return string.Format("%1 to %2", FormatValue(m_fMin), FormatValue(m_fMax));

		if (m_bHasMin)
			return string.Format("%1 or more", FormatValue(m_fMin));

		if (m_bHasMax)
			return string.Format("%1 or less", FormatValue(m_fMax));

		return "";
	}

	//------------------------------------------------------------------------------------------------
	bool IsValid(float value)
	{
		if (HasOptions())
		{
			int option = Math.Round(value);
			return m_aOptionValues.Contains(option);
		}

		if (m_bHasMin && value < m_fMin)
			return false;

		return !m_bHasMax || value <= m_fMax;
	}
}

//------------------------------------------------------------------------------------------------
class COA_MissionSettings : Managed
{
	protected static const string SEPARATOR = "|";

	protected COA_Gamemode m_Gamemode;
	protected ref array<ref COA_MissionSetting> m_aSettings = {};
	protected int m_iRevision;

	// Only while building
	protected SCR_BaseGameModeComponent m_CurrentComponent;
	protected string m_sCurrentGroup;

	//------------------------------------------------------------------------------------------------
	//! Values at this moment become the mission defaults, so build before applying any change
	void Build(notnull COA_Gamemode gamemode)
	{
		m_Gamemode = gamemode;
		m_aSettings.Clear();

		m_CurrentComponent = null;
		gamemode.COA_GetMissionSettings(this);

		array<Managed> components = {};
		gamemode.FindComponents(SCR_BaseGameModeComponent, components);
		foreach (Managed managed : components)
		{
			m_CurrentComponent = SCR_BaseGameModeComponent.Cast(managed);
			if (m_CurrentComponent)
				m_CurrentComponent.COA_GetMissionSettings(this);
		}

		m_CurrentComponent = null;
	}

	//-----------------------------------------------------------------------------
	// Registering, called from COA_GetMissionSettings
	//-----------------------------------------------------------------------------

	//------------------------------------------------------------------------------------------------
	//! Heading the settings added after this are listed under
	void SetGroup(string group)
	{
		m_sCurrentGroup = group;
	}

	//------------------------------------------------------------------------------------------------
	COA_MissionSetting AddBool(string member, string label, bool value, COA_EMissionSettingLock lockedFrom = COA_EMissionSettingLock.NEVER, string description = "")
	{
		float number;
		if (value)
			number = 1;

		COA_MissionSetting setting = AddSetting(member, label, number, COA_EMissionSettingType.BOOL, lockedFrom, description);
		setting.m_aOptionNames.Insert("On");
		setting.m_aOptionValues.Insert(1);
		setting.m_aOptionNames.Insert("Off");
		setting.m_aOptionValues.Insert(0);
		return setting;
	}

	//------------------------------------------------------------------------------------------------
	COA_MissionSetting AddInt(string member, string label, int value, COA_EMissionSettingLock lockedFrom = COA_EMissionSettingLock.NEVER, string description = "")
	{
		return AddSetting(member, label, value, COA_EMissionSettingType.INT, lockedFrom, description);
	}

	//------------------------------------------------------------------------------------------------
	COA_MissionSetting AddFloat(string member, string label, float value, COA_EMissionSettingLock lockedFrom = COA_EMissionSettingLock.NEVER, string description = "")
	{
		return AddSetting(member, label, value, COA_EMissionSettingType.FLOAT, lockedFrom, description);
	}

	//------------------------------------------------------------------------------------------------
	COA_MissionSetting AddEnum(string member, string label, int value, typename enumType, COA_EMissionSettingLock lockedFrom = COA_EMissionSettingLock.NEVER, string description = "")
	{
		COA_MissionSetting setting = AddSetting(member, label, value, COA_EMissionSettingType.ENUM, lockedFrom, description);

		int count = enumType.GetVariableCount();
		for (int i = 0; i < count; i++)
		{
			int optionValue;
			if (enumType.GetVariableType(i) != int || !enumType.GetVariableValue(null, i, optionValue))
				continue;

			string optionName = enumType.GetVariableName(i);
			optionName.Replace("_", " ");
			setting.m_aOptionNames.Insert(optionName);
			setting.m_aOptionValues.Insert(optionValue);
		}

		return setting;
	}

	//------------------------------------------------------------------------------------------------
	protected COA_MissionSetting AddSetting(string member, string label, float value, COA_EMissionSettingType type, COA_EMissionSettingLock lockedFrom, string description)
	{
		COA_MissionSetting setting = new COA_MissionSetting();
		setting.m_sMember = member;
		setting.m_sGroup = m_sCurrentGroup;
		setting.m_sLabel = label;
		setting.m_sDescription = description;
		setting.m_eType = type;
		setting.m_eLock = lockedFrom;
		setting.m_Component = m_CurrentComponent;
		setting.m_fValue = value;
		setting.m_fDefault = value;

		typename ownerType = m_Gamemode.Type();
		if (m_CurrentComponent)
			ownerType = m_CurrentComponent.Type();

		ReadAttribute(setting, ownerType);

		// No limits given: only a setting that already is negative can be set to a negative number
		if (!setting.m_bHasMin && value >= 0)
		{
			setting.m_bHasMin = true;
			setting.m_fMin = 0;
		}

		// The same component can be on the game mode twice
		string id = string.Format("%1.%2", ownerType.ToString(), member);
		setting.m_sId = id;
		int duplicate = 1;
		while (FindSetting(setting.m_sId))
		{
			duplicate++;
			setting.m_sId = string.Format("%1#%2", id, duplicate);
		}

		m_aSettings.Insert(setting);
		return setting;
	}

	//------------------------------------------------------------------------------------------------
	protected void ReadAttribute(notnull COA_MissionSetting setting, typename ownerType)
	{
		if (ReadAttributeOfType(setting, ownerType))
			return;

		array<typename> parentTypes = {};
		ownerType.GetInheritedTypes(parentTypes);
		foreach (typename parentType : parentTypes)
		{
			if (ReadAttributeOfType(setting, parentType))
				return;
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Description and limits the mission maker sees in the Workbench
	protected bool ReadAttributeOfType(notnull COA_MissionSetting setting, typename type)
	{
		int count = type.GetVariableCount();
		for (int i = 0; i < count; i++)
		{
			if (type.GetVariableName(i) != setting.m_sMember)
				continue;

			array<Class> attributes = {};
			type.GetVariableAttributes(i, attributes);
			foreach (Class attributeClass : attributes)
			{
				Attribute attribute = Attribute.Cast(attributeClass);
				if (!attribute)
					continue;

				if (setting.m_sDescription.IsEmpty())
					setting.m_sDescription = attribute.m_Desc;

				if (setting.HasOptions())
					return true;

				// "min max step", any of them can be "inf"
				array<string> limits = {};
				attribute.m_Params.Split(" ", limits, true);
				if (limits.Count() >= 1 && !limits[0].Contains("inf"))
				{
					setting.m_bHasMin = true;
					setting.m_fMin = limits[0].ToFloat();
				}

				if (limits.Count() >= 2 && !limits[1].Contains("inf"))
				{
					setting.m_bHasMax = true;
					setting.m_fMax = limits[1].ToFloat();
				}

				return true;
			}

			return false;
		}

		return false;
	}

	//-----------------------------------------------------------------------------
	// Reading
	//-----------------------------------------------------------------------------

	//------------------------------------------------------------------------------------------------
	//! Goes up with every applied change
	int GetRevision()
	{
		return m_iRevision;
	}

	//------------------------------------------------------------------------------------------------
	int Count()
	{
		return m_aSettings.Count();
	}

	//------------------------------------------------------------------------------------------------
	COA_MissionSetting Get(int index)
	{
		return m_aSettings[index];
	}

	//------------------------------------------------------------------------------------------------
	COA_MissionSetting FindSetting(string id)
	{
		foreach (COA_MissionSetting setting : m_aSettings)
		{
			if (setting.m_sId == id)
				return setting;
		}

		return null;
	}

	//------------------------------------------------------------------------------------------------
	//! Headings that still have something to change
	void GetGroups(notnull array<string> groups)
	{
		groups.Clear();
		foreach (COA_MissionSetting setting : m_aSettings)
		{
			if (!IsLocked(setting) && !groups.Contains(setting.m_sGroup))
				groups.Insert(setting.m_sGroup);
		}
	}

	//------------------------------------------------------------------------------------------------
	bool IsLocked(notnull COA_MissionSetting setting)
	{
		return IsLockActive(setting.m_eLock);
	}

	//------------------------------------------------------------------------------------------------
	bool IsLockActive(COA_EMissionSettingLock lockedFrom)
	{
		if (lockedFrom == COA_EMissionSettingLock.NEVER || m_Gamemode.m_GamemodeState < COA_EGamemodeState.GAME)
			return false;

		if (m_Gamemode.m_GamemodeState == COA_EGamemodeState.AAR)
			return true;

		COA_SafestartManager safestartManager = COA_SafestartManager.GetInstance();
		return !safestartManager || safestartManager.IsRoundLive();
	}

	//-----------------------------------------------------------------------------
	// Changing
	//-----------------------------------------------------------------------------

	//------------------------------------------------------------------------------------------------
	//! Server: check and apply one change
	//! \param[out] error why it was refused, in words for the admin
	bool Change(notnull COA_MissionSetting setting, float value, out string error)
	{
		if (IsLocked(setting))
		{
			error = string.Format("It is too late in the round to change %1.", setting.m_sLabel);
			return false;
		}

		if (setting.m_eType != COA_EMissionSettingType.FLOAT)
			value = Math.Round(value);

		if (!setting.IsValid(value))
		{
			error = string.Format("That value isn't allowed for %1.", setting.m_sLabel);
			return false;
		}

		if (!Apply(setting, value))
		{
			error = string.Format("%1 could not be changed.", setting.m_sLabel);
			return false;
		}

		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! Server: every value that differs from the mission default, as "id|value"
	void GetChanges(notnull array<string> changes)
	{
		changes.Clear();
		foreach (COA_MissionSetting setting : m_aSettings)
		{
			if (setting.IsChanged())
				changes.Insert(setting.m_sId + SEPARATOR + setting.m_fValue.ToString());
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Client: take over the server's values. A setting missing from the list is back to its default.
	void ApplyChanges(notnull array<string> changes)
	{
		map<string, float> values = new map<string, float>();
		foreach (string change : changes)
		{
			int separator = change.LastIndexOf(SEPARATOR);
			if (separator <= 0)
				continue;

			string id = change.Substring(0, separator);
			string number = change.Substring(separator + 1, change.Length() - separator - 1);
			values.Set(id, number.ToFloat());
		}

		foreach (COA_MissionSetting setting : m_aSettings)
		{
			float value = setting.m_fDefault;
			if (values.Contains(setting.m_sId))
				value = values.Get(setting.m_sId);

			if (!float.AlmostEqual(value, setting.m_fValue))
				Apply(setting, value);
		}
	}

	//------------------------------------------------------------------------------------------------
	protected bool Apply(notnull COA_MissionSetting setting, float value)
	{
		bool applied;
		if (setting.m_Component)
			applied = setting.m_Component.COA_SetMissionSetting(setting.m_sMember, value);
		else
			applied = m_Gamemode.COA_SetMissionSetting(setting.m_sMember, value);

		if (!applied)
		{
			Print(string.Format("[COA_MissionSettings] %1 is listed but COA_SetMissionSetting doesn't handle it", setting.m_sId), LogLevel.ERROR);
			return false;
		}

		setting.m_fValue = value;
		m_iRevision++;
		return true;
	}
}
