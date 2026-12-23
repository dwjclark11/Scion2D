#pragma once
#include "IDisplay.h"
#include <chrono>

namespace Scion::Filesystem
{
class DirectoryWatcher;
}

namespace Scion::Editor
{
class ScriptDisplay : public IDisplay
{
  public:
	ScriptDisplay();
	virtual ~ScriptDisplay();

	virtual void Draw() override;
	virtual void Update() override;
	virtual void OnProjectClosing() override;
	virtual void OnProjectChanged() override;

  private:
	void SetupProject();
	void GenerateScriptList();
	void WriteScriptListToFile();
	void OnFileChanged( const std::filesystem::path& path, bool bModified );
	bool FindScripts( std::vector<std::string>& scripts ) const;

  private:
	std::vector<std::string> m_ScriptList;
	std::vector<std::string> m_Scripts;
	std::string m_sScriptsDirectory;
	int m_Selected;
	bool m_bScriptsChanged;
	bool m_bListScripts;

	std::unique_ptr<Scion::Filesystem::DirectoryWatcher> m_pDirWatcher;
	std::atomic_bool m_bFilesChanged;

	// A save writes temp files and renames them, so one save is a burst of changes. The folder is read when it settles.
	std::chrono::steady_clock::time_point m_RescanTime;
	bool m_bRescanPending;
};

} // namespace Scion::Editor
