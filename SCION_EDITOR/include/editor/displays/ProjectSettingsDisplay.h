#pragma once
#include "IDisplay.h"

namespace Scion::Core
{
class ProjectInfo;
class CoreEngineData;
namespace ECS
{
class MainRegistry;
}
} // namespace Scion::Core

namespace Scion::Editor
{
class ProjectSettingsDisplay : public IDisplay
{
  public:
	ProjectSettingsDisplay();
	~ProjectSettingsDisplay();

	virtual void Update() override;
	virtual void Draw() override;
	virtual void OnProjectChanged() override;

  private:
	struct SettingItem
	{
		std::string sName{};
		std::function<void()> drawFunc;
	};

	struct SettingCategory
	{
		std::string sName;
		std::vector<SettingItem> items;
		std::vector<SettingCategory> subCategories;
	};

	void DrawCategoryTree( const SettingCategory& category, std::string& selected );
	void DrawSettingsPanel( const SettingCategory& category, std::string& selected );
	void CreateProjectSettings();

	SettingCategory CreateGeneralSettings( Scion::Core::CoreEngineData& coreGlobals,
										   Scion::Core::ProjectInfo& projectInfo,
										   Scion::Core::ECS::MainRegistry& mainRegistry );

	SettingCategory CreatePhysicsSettings( Scion::Core::CoreEngineData& coreGlobals,
										   Scion::Core::ProjectInfo& projectInfo,
										   Scion::Core::ECS::MainRegistry& mainRegistry );

	SettingCategory CreateGraphicsSettings( Scion::Core::CoreEngineData& coreGlobals,
											Scion::Core::ProjectInfo& projectInfo,
											Scion::Core::ECS::MainRegistry& mainRegistry );

	SettingCategory CreateAudioSettings( Scion::Core::CoreEngineData& coreGlobals,
										 Scion::Core::ProjectInfo& projectInfo,
										 Scion::Core::ECS::MainRegistry& mainRegistry );

	SettingCategory CreateLayerSettings( Scion::Core::ProjectInfo& projectInfo );
	void DrawLayerSettings( Scion::Core::ProjectInfo& projectInfo );

	void DrawResolutionSettings( Scion::Core::CoreEngineData& coreGlobals );

  private:
	SettingCategory m_SettingsCategory;
	std::string m_sSelectedCategory;
	bool m_bIconPathError{ false };

	/* Layers category state. A negative new layer value means use the next free value. */
	std::string m_sNewLayerName{};
	int m_NewLayerValue{ -1 };
	std::string m_sLayerError{};
	std::string m_sRenameLayerBuf{};
	int m_RenamingLayer{ -1 };
	bool m_bFocusRename{ false };
	int m_PendingDeleteLayer{ -1 };
	bool m_bOpenDeletePopup{ false };
};
} // namespace Scion::Editor
