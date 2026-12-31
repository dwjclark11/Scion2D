#pragma once
#include <SDL3/SDL.h>

namespace sol
{
class state;
}

namespace Scion::Windowing
{
class Window;
}

namespace Scion::Core
{
struct GameConfig;
}

namespace Scion::Engine
{
class RuntimeApp
{
  public:
	RuntimeApp();
	~RuntimeApp();

	void Run();

  private:
	void Initialize();

	bool LoadShaders();
	bool LoadConfig( sol::state& lua );
	bool LoadRegistryContext();
	void LoadBindings();
	bool LoadScripts();
	bool LoadPhysics();
	bool LoadZip();

	void ProcessEvents();
	void Update();
	void Render();

	void CleanUp();

  private:
	std::unique_ptr<Scion::Windowing::Window> m_pWindow;
	std::unique_ptr<Scion::Core::GameConfig> m_pGameConfig;
	SDL_Event m_Event;
	bool m_bRunning;
	/*
	   Hack to deal with a change in allocated channels.
	   The channels are automatically allocated in the music player in
	   the main registry; however, the game config could have more or less
	   channels to allocate. This needs to be done after the config and registry
	   have already been initialized.
	*/
	int m_DeltaAllocatedChannels{ 0 };
};
} // namespace Scion::Engine
