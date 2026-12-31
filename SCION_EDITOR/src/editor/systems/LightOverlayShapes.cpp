#include "editor/systems/LightOverlayShapes.h"

#include <Rendering/Core/ShapeBatchRenderer.h>
#include <Rendering/Essentials/Primitives.h>

#include <algorithm>
#include <cmath>

using namespace Scion::Rendering;

namespace Scion::Editor
{
namespace
{
constexpr float LINE_PIXELS = 1.5f;
constexpr float CENTER_PIXELS = 3.f;
constexpr float ARC_STEP_DEGREES = 6.f;
constexpr int LAYER = 0;

const Color RADIUS_COLOR{ 255, 215, 0, 220 };
const Color RADIUS_FAINT_COLOR{ 255, 215, 0, 90 };
const Color INNER_COLOR{ 255, 255, 255, 170 };
const Color OFF_COLOR{ 150, 150, 150, 170 };

glm::vec2 Direction( float radians )
{
	return glm::vec2{ std::cos( radians ), std::sin( radians ) };
}
} // namespace

void BuildLightOverlay( Scion::Rendering::ShapeRenderer& shapes,
						const Scion::Core::Systems::LightCollector::LightShape& shape, bool bEnabled,
						float cameraScale )
{
	// Sizes are in pixels on screen, so the overlay keeps its look at any zoom
	const float scale = std::max( cameraScale, 0.0001f );
	const float lineWidth = LINE_PIXELS / scale;

	const Color mainColor = bEnabled ? RADIUS_COLOR : OFF_COLOR;
	const Color faintColor = bEnabled ? RADIUS_FAINT_COLOR : OFF_COLOR;
	const Color innerColor = bEnabled ? INNER_COLOR : OFF_COLOR;
	const glm::vec2 center = shape.center;

	const auto addRing = [ & ]( float radius, const Color& color ) {
		glm::mat4 model{ 1.f };
		model[ 3 ][ 0 ] = center.x;
		model[ 3 ][ 1 ] = center.y;
		shapes.AddRing( radius + lineWidth * 0.5f,
						std::max( radius - lineWidth * 0.5f, 0.f ),
						ShapeRenderer::CircleSegments( radius ),
						model,
						color,
						LAYER );
	};

	// The center of the light
	{
		glm::mat4 model{ 1.f };
		model[ 0 ][ 0 ] = CENTER_PIXELS / scale;
		model[ 1 ][ 1 ] = CENTER_PIXELS / scale;
		model[ 3 ][ 0 ] = center.x;
		model[ 3 ][ 1 ] = center.y;
		shapes.AddCircle( 1.f, 12, model, mainColor, LAYER );
	}

	const bool bCone = shape.bSpot && shape.outerAngle < 180.f;

	if ( !bCone )
	{
		addRing( shape.radius, mainColor );
	}
	else
	{
		// A faint full ring shows how far the light reaches, the arc and lines show the cone
		addRing( shape.radius, faintColor );

		const float outerRad = glm::radians( shape.outerAngle );
		const float innerRad = glm::radians( shape.innerAngle );

		const int steps = std::max( 2, static_cast<int>( std::ceil( shape.outerAngle * 2.f / ARC_STEP_DEGREES ) ) );
		glm::vec2 previous = center + Direction( shape.direction - outerRad ) * shape.radius;
		for ( int i = 1; i <= steps; ++i )
		{
			const float t = static_cast<float>( i ) / static_cast<float>( steps );
			const float angle = shape.direction - outerRad + 2.f * outerRad * t;
			const glm::vec2 next = center + Direction( angle ) * shape.radius;
			shapes.AddLine( previous, next, lineWidth, mainColor, LAYER );
			previous = next;
		}

		for ( const float sign : { -1.f, 1.f } )
		{
			shapes.AddLine( center,
							center + Direction( shape.direction + sign * outerRad ) * shape.radius,
							lineWidth,
							mainColor,
							LAYER );
			shapes.AddLine( center,
							center + Direction( shape.direction + sign * innerRad ) * shape.radius,
							lineWidth,
							innerColor,
							LAYER );
		}
	}

	if ( shape.bSpot )
	{
		// The direction of the cone, half as long as the radius
		shapes.AddLine(
			center, center + Direction( shape.direction ) * shape.radius * 0.5f, lineWidth, innerColor, LAYER );
	}
}

} // namespace Scion::Editor
