#pragma once
#include <vector>
#include <memory>

namespace Scion::Editor
{
class IDisplay
{
  public:
	virtual ~IDisplay() = default;
	virtual void Draw() = 0;
	virtual void Update() {}

	/* Called before the current project is closed. Release anything that points into the project. */
	virtual void OnProjectClosing() {}
	/* Called after a new project has been created or loaded. Refresh any cached project state. */
	virtual void OnProjectChanged() {}
	/* Return true if the display is in the middle of work that cannot be interrupted by a project switch. */
	virtual bool IsBusy() const { return false; }

  protected:
	virtual void DrawToolbar() {}
};

struct DisplayHolder
{
	std::vector<std::unique_ptr<IDisplay>> displays;
};
} // namespace Scion::Editor
