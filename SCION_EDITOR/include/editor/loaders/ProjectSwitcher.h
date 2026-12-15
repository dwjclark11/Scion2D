#pragma once

namespace Scion::Editor
{

	struct ProjectSwitchResult
	{
		bool bSuccess{ false };
		std::string sError{};
	};

	/**
	 * @brief Closes the project loaded in the running editor and creates or opens another one.
	 *
	 * Everything is saved before anything is cleared. Only project specific data is cleared,
	 * the editor textures, shaders, cursors and default fonts are kept. The displays are
	 * notified through IDisplay::OnProjectClosing and IDisplay::OnProjectChanged.
	 *
	 * Must be called outside of ImGui drawing, for example from Application::Update.
	 */
	class ProjectSwitcher
	{
	  public:
		/**
		 * @brief Saves and closes the current project then creates a new one.
		 * @param sProjectName The name of the new project.
		 * @param sLocation The folder the project folder is created in.
		 */
		ProjectSwitchResult CreateProject( const std::string& sProjectName, const std::string& sLocation );

		/**
		 * @brief Saves and closes the current project then opens another one.
		 * @param sProjectFile The full path to the .s2dprj file.
		 */
		ProjectSwitchResult OpenProject( const std::string& sProjectFile );

	  private:
		ProjectSwitchResult ValidateCreate( const std::string& sProjectName, const std::string& sLocation ) const;
		ProjectSwitchResult ValidateOpen( const std::string& sProjectFile ) const;

		ProjectSwitchResult Switch( const std::function<bool()>& loadNewProject, const std::string& sLoadError );

		bool IsAnyDisplayBusy() const;
		bool HasLoadedProject() const;
		void NotifyClosing() const;
		void NotifyChanged() const;

		/* Saves the loaded project. Nothing is cleared. */
		bool SaveCurrentProject( std::string& sError ) const;
		void ClearCurrentProject() const;
		void ApplyProject( const std::string& sProjectFile ) const;
	};

} // namespace Scion::Editor
