#include "Core/ECS/Components/LightComponent.h"
#include <entt/entt.hpp>
#include <sol/sol.hpp>
#include <sstream>

namespace Scion::Core::ECS
{
std::string LightComponent::to_string() const
{
	std::stringstream ss;
	ss << "==== Light Component ==== \n"
	   << std::boolalpha << "Type: " << ( eType == ELightType::Spot ? "Spot" : "Point" ) << "\n"
	   << "Color: [ r = " << color.r << ", g = " << color.g << ", b = " << color.b << " ]\n"
	   << "Intensity: " << intensity << "\n"
	   << "Radius: " << radius << "\n"
	   << "Falloff: " << falloff << "\n"
	   << "Offset: [ x = " << offset.x << ", y = " << offset.y << " ]\n"
	   << "Height: " << height << "\n"
	   << "Direction: " << direction << "\n"
	   << "Inner Angle: " << innerAngle << "\n"
	   << "Outer Angle: " << outerAngle << "\n"
	   << "Enabled: " << bEnabled << "\n"
	   << "Casts Shadows: " << bCastsShadows << "\n";

	return ss.str();
}

[[nodiscard]] bool LightComponent::IsValid() const
{
	using namespace LightLimits;
	return static_cast<uint8_t>( eType ) < LIGHT_TYPE_COUNT && InRange( color.r, MIN_COLOR, MAX_COLOR ) &&
		   InRange( color.g, MIN_COLOR, MAX_COLOR ) && InRange( color.b, MIN_COLOR, MAX_COLOR ) &&
		   InRange( intensity, MIN_INTENSITY, MAX_INTENSITY ) && InRange( radius, MIN_RADIUS, MAX_RADIUS ) &&
		   InRange( falloff, MIN_FALLOFF, MAX_FALLOFF ) && std::isfinite( offset.x ) && std::isfinite( offset.y ) &&
		   InRange( height, MIN_HEIGHT, MAX_HEIGHT ) && std::isfinite( direction ) &&
		   InRange( innerAngle, MIN_ANGLE, MAX_ANGLE ) && InRange( outerAngle, MIN_ANGLE, MAX_ANGLE ) &&
		   innerAngle <= outerAngle;
}

bool LightComponent::Sanitize()
{
	using namespace LightLimits;
	const LightComponent before{ *this };

	if ( static_cast<uint8_t>( eType ) >= LIGHT_TYPE_COUNT )
		eType = ELightType::Point;

	color.r = ClampOr( color.r, MIN_COLOR, MAX_COLOR, 1.f );
	color.g = ClampOr( color.g, MIN_COLOR, MAX_COLOR, 1.f );
	color.b = ClampOr( color.b, MIN_COLOR, MAX_COLOR, 1.f );
	intensity = ClampOr( intensity, MIN_INTENSITY, MAX_INTENSITY, DEFAULT_INTENSITY );
	radius = ClampOr( radius, MIN_RADIUS, MAX_RADIUS, DEFAULT_RADIUS );
	falloff = ClampOr( falloff, MIN_FALLOFF, MAX_FALLOFF, DEFAULT_FALLOFF );
	offset.x = std::isfinite( offset.x ) ? offset.x : 0.f;
	offset.y = std::isfinite( offset.y ) ? offset.y : 0.f;
	height = ClampOr( height, MIN_HEIGHT, MAX_HEIGHT, 0.f );
	direction = std::isfinite( direction ) ? direction : 0.f;
	innerAngle = ClampOr( innerAngle, MIN_ANGLE, MAX_ANGLE, DEFAULT_INNER_ANGLE );
	outerAngle = ClampOr( outerAngle, MIN_ANGLE, MAX_ANGLE, DEFAULT_OUTER_ANGLE );
	if ( innerAngle > outerAngle )
		innerAngle = outerAngle;

	return before.eType != eType || before.color != color || before.intensity != intensity || before.radius != radius ||
		   before.falloff != falloff || before.offset != offset || before.height != height ||
		   before.direction != direction || before.innerAngle != innerAngle || before.outerAngle != outerAngle;
}

void LightComponent::CreateLuaLightBind( sol::state& lua )
{
	using namespace LightLimits;

	lua.new_enum<ELightType>( "LightType",
							  {
								  { "Point", ELightType::Point },
								  { "Spot", ELightType::Spot },
							  } );

	lua.new_usertype<LightComponent>(
		"Light",
		"type_id",
		entt::type_hash<LightComponent>::value,
		sol::call_constructor,
		sol::factories( []() { return LightComponent{}; },
						[]( ELightType eType ) {
							LightComponent light{};
							light.eType = eType == ELightType::Spot ? ELightType::Spot : ELightType::Point;
							return light;
						} ),
		"type",
		sol::property( []( const LightComponent& light ) { return light.eType; },
					   []( LightComponent& light, ELightType eType ) {
						   light.eType = eType == ELightType::Spot ? ELightType::Spot : ELightType::Point;
					   } ),
		"color",
		sol::property( []( const LightComponent& light ) { return light.color; },
					   []( LightComponent& light, const glm::vec3& color ) {
						   light.color.r = ClampOr( color.r, MIN_COLOR, MAX_COLOR, 1.f );
						   light.color.g = ClampOr( color.g, MIN_COLOR, MAX_COLOR, 1.f );
						   light.color.b = ClampOr( color.b, MIN_COLOR, MAX_COLOR, 1.f );
					   } ),
		"intensity",
		sol::property( []( const LightComponent& light ) { return light.intensity; },
					   []( LightComponent& light, float value ) {
						   light.intensity = ClampOr( value, MIN_INTENSITY, MAX_INTENSITY, DEFAULT_INTENSITY );
					   } ),
		"radius",
		sol::property( []( const LightComponent& light ) { return light.radius; },
					   []( LightComponent& light, float value ) {
						   light.radius = ClampOr( value, MIN_RADIUS, MAX_RADIUS, DEFAULT_RADIUS );
					   } ),
		"falloff",
		sol::property( []( const LightComponent& light ) { return light.falloff; },
					   []( LightComponent& light, float value ) {
						   light.falloff = ClampOr( value, MIN_FALLOFF, MAX_FALLOFF, DEFAULT_FALLOFF );
					   } ),
		"offset",
		sol::property( []( const LightComponent& light ) { return light.offset; },
					   []( LightComponent& light, const glm::vec2& offset ) {
						   light.offset.x = std::isfinite( offset.x ) ? offset.x : 0.f;
						   light.offset.y = std::isfinite( offset.y ) ? offset.y : 0.f;
					   } ),
		"height",
		sol::property( []( const LightComponent& light ) { return light.height; },
					   []( LightComponent& light, float value ) {
						   light.height = ClampOr( value, MIN_HEIGHT, MAX_HEIGHT, 0.f );
					   } ),
		"direction",
		sol::property(
			[]( const LightComponent& light ) { return light.direction; },
			[]( LightComponent& light, float value ) { light.direction = std::isfinite( value ) ? value : 0.f; } ),
		"innerAngle",
		sol::property( []( const LightComponent& light ) { return light.innerAngle; },
					   []( LightComponent& light, float value ) {
						   light.innerAngle = ClampOr( value, MIN_ANGLE, MAX_ANGLE, DEFAULT_INNER_ANGLE );
						   if ( light.outerAngle < light.innerAngle )
							   light.outerAngle = light.innerAngle;
					   } ),
		"outerAngle",
		sol::property( []( const LightComponent& light ) { return light.outerAngle; },
					   []( LightComponent& light, float value ) {
						   light.outerAngle = ClampOr( value, MIN_ANGLE, MAX_ANGLE, DEFAULT_OUTER_ANGLE );
						   if ( light.innerAngle > light.outerAngle )
							   light.innerAngle = light.outerAngle;
					   } ),
		"bEnabled",
		&LightComponent::bEnabled,
		"bCastsShadows",
		&LightComponent::bCastsShadows );
}
} // namespace Scion::Core::ECS
