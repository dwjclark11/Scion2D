#pragma once

#include <cmath>
#include <cstdint>

namespace Scion::Core::ECS
{
enum class ELightType : uint8_t
{
	Point = 0,
	Spot = 1
};

inline constexpr uint8_t LIGHT_TYPE_COUNT{ 2 };

/* Ranges for every light value. The file layer, the component and the editor all use these. */
namespace LightLimits
{
inline constexpr float MIN_COLOR{ 0.f };
inline constexpr float MAX_COLOR{ 1.f };
inline constexpr float MIN_INTENSITY{ 0.f };
inline constexpr float MAX_INTENSITY{ 1000.f };
inline constexpr float MIN_RADIUS{ 0.001f };
inline constexpr float MAX_RADIUS{ 65536.f };
inline constexpr float MIN_FALLOFF{ 0.1f };
inline constexpr float MAX_FALLOFF{ 8.f };
inline constexpr float MIN_HEIGHT{ 0.f };
inline constexpr float MAX_HEIGHT{ 65536.f };
inline constexpr float MIN_ANGLE{ 0.f };
inline constexpr float MAX_ANGLE{ 180.f };

/* Scene ambient. It can go above 1 for a bright scene. */
inline constexpr float MIN_AMBIENT{ 0.f };
inline constexpr float MAX_AMBIENT{ 16.f };

inline constexpr float DEFAULT_INTENSITY{ 1.f };
inline constexpr float DEFAULT_RADIUS{ 128.f };
inline constexpr float DEFAULT_FALLOFF{ 2.f };
inline constexpr float DEFAULT_INNER_ANGLE{ 20.f };
inline constexpr float DEFAULT_OUTER_ANGLE{ 35.f };

inline bool InRange( float value, float low, float high )
{
	return std::isfinite( value ) && value >= low && value <= high;
}

/* Non finite values give the fallback, everything else is clamped into the range. */
inline float ClampOr( float value, float low, float high, float fallback )
{
	if ( !std::isfinite( value ) )
		return fallback;

	return value < low ? low : ( value > high ? high : value );
}

} // namespace LightLimits
} // namespace Scion::Core::ECS

namespace Scion::Core
{
/* The Max Lights project setting. The one place the range and the default are written down. */
inline constexpr int LIGHTING_MIN_LIGHTS_LIMIT{ 1 };
inline constexpr int LIGHTING_MAX_LIGHTS_LIMIT{ 1024 };
inline constexpr int LIGHTING_DEFAULT_MAX_LIGHTS{ 64 };

inline constexpr int ClampMaxLights( int maxLights )
{
	return maxLights < LIGHTING_MIN_LIGHTS_LIMIT
			   ? LIGHTING_MIN_LIGHTS_LIMIT
			   : ( maxLights > LIGHTING_MAX_LIGHTS_LIMIT ? LIGHTING_MAX_LIGHTS_LIMIT : maxLights );
}
} // namespace Scion::Core
