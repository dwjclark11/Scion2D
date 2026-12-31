#pragma once
#include "Core/Systems/LightCollector.h"

namespace Scion::Rendering
{
class ShapeRenderer;
}

namespace Scion::Editor
{
/*
 * @brief Adds the overlay of one light to the shape renderer: a ring for the radius, a dot at the center, and
 * for a spot light the cone arc, the inner and outer cone lines and the direction. Line widths and the dot are
 * in screen pixels, so cameraScale is the zoom of the camera that draws them.
 * The caller does Begin, End and Render, and has the color shader and the camera set up.
 */
void BuildLightOverlay( Scion::Rendering::ShapeRenderer& shapes,
						const Scion::Core::Systems::LightCollector::LightShape& shape, bool bEnabled,
						float cameraScale );
} // namespace Scion::Editor
