#pragma once
#include "IDisplay.h"

namespace Scion::Core::ECS
{
struct SpriteComponent;
}

namespace Scion::Editor
{
class SceneObject;

class TileDetailsDisplay : public IDisplay
{
  public:
	TileDetailsDisplay();
	virtual ~TileDetailsDisplay();

	virtual void Draw() override;
	virtual void OnProjectChanged() override;

  private:
	void DrawSpriteComponent( Scion::Core::ECS::SpriteComponent& sprite );
	void DrawTileLayers( SceneObject& scene, int& activeLayer );

  private:
	/* The layer value waiting on the "delete all tiles" confirmation. */
	int m_ClearLayer;
	bool m_bClearLayer;
};
} // namespace Scion::Editor
