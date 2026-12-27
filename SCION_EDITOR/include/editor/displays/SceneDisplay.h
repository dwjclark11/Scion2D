#pragma once
#include "IDisplay.h"

namespace Scion::Core::Events
{
struct KeyEvent;
}

namespace Scion::Editor::Events
{
struct ViewportSizeChangedEvent;
}

namespace Scion::Editor
{
class SceneDisplay : public IDisplay
{
  public:
	SceneDisplay();
	~SceneDisplay() = default;

	virtual void Draw() override;
	virtual void Update() override;
	virtual void OnProjectClosing() override;
	virtual void OnProjectChanged() override;

  protected:
	virtual void DrawToolbar() override;

  private:
	void LoadScene();
	void UnloadScene();
	void RenderScene() const;

	void HandleKeyEvent( const Scion::Core::Events::KeyEvent keyEvent );
	void HandleViewportSizeChanged( Scion::Editor::Events::ViewportSizeChangedEvent& sizeEvent );

	/* Makes the scene framebuffer match the logical viewport. Must run before the scene is drawn. */
	void SyncFramebufferSize() const;

  private:
	bool m_bPlayScene;
	bool m_bWindowActive;
	bool m_bSceneLoaded;
};
} // namespace Scion::Editor
