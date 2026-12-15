#pragma once

#include "IDisplay.h"
#include "editor/hub/RecentProjects.h"

namespace Scion::Editor::Events
{
struct OpenProjectModalEvent;
struct ProjectSwitchResultEvent;
} // namespace Scion::Editor::Events

namespace Scion::Editor
{

/**
 * @brief Draws the New Project and Open Project modals used by File > New and File > Open.
 *
 * The modals never touch the project themselves. They send a ProjectSwitchRequestEvent and
 * wait for the ProjectSwitchResultEvent that the application sends back.
 */
class ProjectModals : public IDisplay
{
  public:
	ProjectModals();
	virtual ~ProjectModals() = default;

	virtual void Draw() override;

  private:
	void OnOpenModal( Scion::Editor::Events::OpenProjectModalEvent& openEvent );
	void OnSwitchResult( Scion::Editor::Events::ProjectSwitchResultEvent& resultEvent );

	void HandleShortcuts();
	void BeginRequests();
	void DrawNewModal();
	void DrawOpenModal();
	void DrawSwitching();
	void DrawError() const;

	std::string ValidateNew() const;
	std::string ValidateOpen() const;

	void SendCreateRequest();
	void SendOpenRequest();

  private:
	RecentProjects m_Recents;

	std::string m_sNewName;
	std::string m_sNewLocation;
	std::string m_sOpenPath;
	std::string m_sError;

	int m_SelectedRecent;

	bool m_bOpenNewRequested;
	bool m_bOpenOpenRequested;
	bool m_bSwitching;
	bool m_bCloseModal;
};

} // namespace Scion::Editor
