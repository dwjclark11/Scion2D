#pragma once

#include "Core/ECS/Components/LightComponent.h"
#include "Core/Loaders/GameObjectFile.h"

namespace Scion::Core::Loaders
{
/* Sanitizes a copy first, so the record always passes GameObjectFile::Validate. */
inline GameObjectLight LightToRecord( const Scion::Core::ECS::LightComponent& component, bool* pWasClamped = nullptr )
{
	Scion::Core::ECS::LightComponent light{ component };
	const bool bClamped = light.Sanitize();
	if ( pWasClamped )
		*pWasClamped = bClamped;

	GameObjectLight record{};
	record.type = static_cast<uint8_t>( light.eType );
	record.colorR = light.color.r;
	record.colorG = light.color.g;
	record.colorB = light.color.b;
	record.intensity = light.intensity;
	record.radius = light.radius;
	record.falloff = light.falloff;
	record.offsetX = light.offset.x;
	record.offsetY = light.offset.y;
	record.height = light.height;
	record.direction = light.direction;
	record.innerAngle = light.innerAngle;
	record.outerAngle = light.outerAngle;
	record.bEnabled = light.bEnabled;
	record.bCastsShadows = light.bCastsShadows;
	return record;
}

inline Scion::Core::ECS::LightComponent LightFromRecord( const GameObjectLight& record )
{
	Scion::Core::ECS::LightComponent light{};
	light.eType = static_cast<Scion::Core::ECS::ELightType>( record.type );
	light.color = glm::vec3{ record.colorR, record.colorG, record.colorB };
	light.intensity = record.intensity;
	light.radius = record.radius;
	light.falloff = record.falloff;
	light.offset = glm::vec2{ record.offsetX, record.offsetY };
	light.height = record.height;
	light.direction = record.direction;
	light.innerAngle = record.innerAngle;
	light.outerAngle = record.outerAngle;
	light.bEnabled = record.bEnabled;
	light.bCastsShadows = record.bCastsShadows;
	return light;
}

} // namespace Scion::Core::Loaders


