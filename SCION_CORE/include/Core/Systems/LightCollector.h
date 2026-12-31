#pragma once
#include "Core/ECS/Components/LightComponent.h"
#include <Rendering/Buffers/LightTypes.h>
#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

// Pure functions behind the light pass: turn components into GPU instances, cull them against the view
// and keep the closest ones when there are more than Max Lights. No GL, no registry, no camera.
namespace Scion::Core::Systems::LightCollector
{
// A circle around the whole camera view. Safe against camera rotation and shake.
struct ViewCircle
{
	glm::vec2 center{ 0.f };
	float radius{ 0.f };
};

struct Candidate
{
	Scion::Rendering::LightInstance instance{};
	float distanceSq{ 0.f };
	// The entity id of the owner, used to break ties and to keep the draw order steady
	std::uint32_t order{ 0 };
};

// Where a light is and how far and wide it reaches. Used by the light pass and by the editor gizmo,
// so what the gizmo draws is what the shader lights.
// Spot angles are half angles measured from the direction, in degrees. The direction is in radians and
// includes the owner rotation. A point light has no direction and a cone of 180 degrees.
struct LightShape
{
	glm::vec2 center{ 0.f };
	float radius{ 0.f };
	bool bSpot{ false };
	float direction{ 0.f };
	float innerAngle{ 180.f };
	float outerAngle{ 180.f };
};

// Returns false when the position, radius or direction is not a finite number or the radius is not positive.
// Does not look at the color or at bEnabled, a gizmo wants the shape of a light that is switched off too.
[[nodiscard]] inline bool ComputeShape( const ECS::LightComponent& light, const glm::vec2& ownerPosition,
										const glm::vec2& ownerScale, float ownerRotationDegrees, LightShape& out )
{
	if ( !std::isfinite( light.radius ) || light.radius <= 0.f )
		return false;

	const glm::vec2 position = ownerPosition + light.offset * ownerScale;
	if ( !std::isfinite( position.x ) || !std::isfinite( position.y ) )
		return false;

	LightShape shape{};
	shape.center = position;
	shape.radius = light.radius;
	shape.bSpot = light.eType == ECS::ELightType::Spot;

	if ( shape.bSpot )
	{
		shape.outerAngle = std::clamp( light.outerAngle, 0.f, 180.f );
		shape.innerAngle = std::clamp( light.innerAngle, 0.f, shape.outerAngle );
		shape.direction = glm::radians( light.direction + ownerRotationDegrees );

		if ( !std::isfinite( shape.direction ) )
			return false;
	}

	out = shape;
	return true;
}

// Returns false when the light adds nothing: disabled, black, zero intensity or a value that is not finite.
[[nodiscard]] inline bool BuildInstance( const ECS::LightComponent& light, const glm::vec2& ownerPosition,
										 const glm::vec2& ownerScale, float ownerRotationDegrees,
										 Scion::Rendering::LightInstance& out )
{
	if ( !light.bEnabled )
		return false;

	const glm::vec3 energy = light.color * light.intensity;
	if ( !std::isfinite( energy.r ) || !std::isfinite( energy.g ) || !std::isfinite( energy.b ) )
		return false;

	if ( energy.r <= 0.f && energy.g <= 0.f && energy.b <= 0.f )
		return false;

	if ( !std::isfinite( light.falloff ) )
		return false;

	LightShape shape{};
	if ( !ComputeShape( light, ownerPosition, ownerScale, ownerRotationDegrees, shape ) )
		return false;

	const float cosInner = shape.bSpot ? std::cos( glm::radians( shape.innerAngle ) ) : 1.f;
	const float cosOuter = shape.bSpot ? std::cos( glm::radians( shape.outerAngle ) ) : -1.f;

	out.positionRadiusFalloff = glm::vec4{ shape.center, shape.radius, light.falloff };
	out.colorType =
		glm::vec4{ energy, shape.bSpot ? Scion::Rendering::LIGHT_TYPE_SPOT : Scion::Rendering::LIGHT_TYPE_POINT };
	out.spot = glm::vec4{ shape.direction, cosInner, cosOuter, light.height };
	return true;
}

// True when the light circle touches the view circle
[[nodiscard]] inline bool CircleOverlapsView( const glm::vec2& center, float radius, const ViewCircle& view )
{
	const glm::vec2 delta = center - view.center;
	const float reach = radius + view.radius;
	return glm::dot( delta, delta ) <= reach * reach;
}

// Keeps the lights closest to the view center when there are more than maxLights.
// The result is sorted by order, so the same scene gives the same light buffer every frame.
inline void KeepClosest( std::vector<Candidate>& candidates, std::size_t maxLights )
{
	if ( candidates.size() <= maxLights )
		return;

	const auto closer = []( const Candidate& a, const Candidate& b ) {
		return a.distanceSq != b.distanceSq ? a.distanceSq < b.distanceSq : a.order < b.order;
	};

	if ( maxLights > 0 )
		std::nth_element( candidates.begin(),
						  candidates.begin() + static_cast<std::ptrdiff_t>( maxLights ),
						  candidates.end(),
						  closer );

	candidates.resize( maxLights );
	std::sort( candidates.begin(), candidates.end(), []( const Candidate& a, const Candidate& b ) {
		return a.order < b.order;
	} );
}

// Adds a light when it is built and reaches the view. Order is the entity id of the owner.
inline bool TryAddCandidate( std::vector<Candidate>& candidates, const ECS::LightComponent& light,
							 const glm::vec2& ownerPosition, const glm::vec2& ownerScale, float ownerRotationDegrees,
							 const ViewCircle& view, std::uint32_t order )
{
	Candidate candidate{};
	if ( !BuildInstance( light, ownerPosition, ownerScale, ownerRotationDegrees, candidate.instance ) )
		return false;

	const glm::vec2 position{ candidate.instance.positionRadiusFalloff.x, candidate.instance.positionRadiusFalloff.y };
	if ( !CircleOverlapsView( position, candidate.instance.positionRadiusFalloff.z, view ) )
		return false;

	const glm::vec2 delta = position - view.center;
	candidate.distanceSq = glm::dot( delta, delta );
	candidate.order = order;
	candidates.push_back( candidate );
	return true;
}

// Decides when to log that more lights reach the view than Max Lights allows.
// One warning per scene, and again when the Max Lights setting changes, so lowering it in the editor says so.
class CapWarning
{
  public:
	// sceneKey must be different for different scenes. Returns true when the caller should log now.
	[[nodiscard]] bool ShouldWarn( std::size_t sceneKey, std::size_t found, std::size_t maxLights )
	{
		if ( sceneKey != m_SceneKey || maxLights != m_MaxLights )
		{
			m_SceneKey = sceneKey;
			m_MaxLights = maxLights;
			m_bWarned = false;
		}

		if ( found <= maxLights || m_bWarned )
			return false;

		m_bWarned = true;
		return true;
	}

  private:
	std::size_t m_SceneKey{ 0 };
	std::size_t m_MaxLights{ 0 };
	bool m_bWarned{ false };
};
} // namespace Scion::Core::Systems::LightCollector
