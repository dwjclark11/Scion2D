#pragma once

#include "IDisplay.h"

namespace Scion::Editor
{

/**
 * @brief Asks what to do with the tile colliders of an old scene.
 *
 * An old .json tilemap can have tiles with colliders or physics. Tiles no longer support them, so the
 * user chooses to convert each one to a game object, or to drop them. The modal only shows while the
 * current scene waits for that choice. The scene does the work.
 */
class LegacyTilemapModal : public IDisplay
{
  public:
	LegacyTilemapModal() = default;
	virtual ~LegacyTilemapModal() = default;

	virtual void Draw() override;
};

} // namespace Scion::Editor
