#pragma once
#include <SDL3/SDL.h>

namespace Scion::Windowing
{
class Window;
}

namespace Scion::Editor::Events
{
struct CloseEditorEvent;
struct ProjectSwitchRequestEvent;
} // namespace Scion::Editor::Events

namespace Scion::Editor
{
class Application
{
  public:
	static Application& GetInstance();
	void Run();

  private:
	bool Initialize();
	bool InitApp();
	bool LoadShaders();
	bool LoadEditorTextures();

	void ProcessEvents();
	void Update();
	void UpdateInputs();
	void Render();

	void CleanUp();
	bool CreateDisplays();

	void InitDisplays();
	void RenderDisplays();
	void RenderFooter();
	void RegisterEditorMetaFunctions();

	void OnCloseEditor( Scion::Editor::Events::CloseEditorEvent& close );
	void OnProjectSwitchRequest( Scion::Editor::Events::ProjectSwitchRequestEvent& request );
	void ProcessProjectSwitch();
	void UpdateWindowTitle();

	Application();
	~Application() = default;
	Application( const Application& ) = delete;
	Application& operator=( const Application& ) = delete;

  private:
	std::unique_ptr<Scion::Windowing::Window> m_pWindow;
	std::unique_ptr<class Hub> m_pHub;

	SDL_Event m_Event;
	bool m_bIsRunning;
	float m_FPS;
	// A switch requested while drawing is run from Update. The extra frame lets the modal draw its busy state.
	std::unique_ptr<Scion::Editor::Events::ProjectSwitchRequestEvent> m_pPendingSwitch;
	int m_SwitchDelayFrames;
};
} // namespace Scion::Editor
