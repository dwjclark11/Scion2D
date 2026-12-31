#pragma once

#include "Core/ECS/Components/LightLimits.h"
#include "ScionFilesystem/Serializers/JSONSerializer.h"
#include <glm/glm.hpp>
#include <rapidjson/document.h>

namespace Scion::Core::SceneAmbient
{
inline glm::vec3 Default()
{
	return glm::vec3{ 1.f };
}

/* Each channel goes into 0 to 16. A channel that is not a finite number becomes 1. */
inline glm::vec3 Clamp( const glm::vec3& ambient )
{
	using namespace Scion::Core::ECS::LightLimits;
	return glm::vec3{ ClampOr( ambient.r, MIN_AMBIENT, MAX_AMBIENT, 1.f ),
					  ClampOr( ambient.g, MIN_AMBIENT, MAX_AMBIENT, 1.f ),
					  ClampOr( ambient.b, MIN_AMBIENT, MAX_AMBIENT, 1.f ) };
}

/* Reads "ambient": { r, g, b } from the scene_data object. A missing or damaged key gives white. */
inline glm::vec3 FromJson( const rapidjson::Value& sceneData )
{
	if ( !sceneData.IsObject() || !sceneData.HasMember( "ambient" ) || !sceneData[ "ambient" ].IsObject() )
		return Default();

	const auto& ambient = sceneData[ "ambient" ];
	const auto channel = [ & ]( const char* sKey ) {
		return ambient.HasMember( sKey ) && ambient[ sKey ].IsNumber() ? ambient[ sKey ].GetFloat() : 1.f;
	};

	return Clamp( glm::vec3{ channel( "r" ), channel( "g" ), channel( "b" ) } );
}

inline void WriteJson( Scion::Filesystem::JSONSerializer& serializer, const glm::vec3& ambient )
{
	serializer.StartNewObject( "ambient" )
		.AddKeyValuePair( "r", ambient.r )
		.AddKeyValuePair( "g", ambient.g )
		.AddKeyValuePair( "b", ambient.b )
		.EndObject();
}

} // namespace Scion::Core::SceneAmbient


