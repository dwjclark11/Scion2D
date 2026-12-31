#include <gtest/gtest.h>
#include "Core/ECS/Components/LightComponent.h"
#include "Core/ECS/Components/LightLimits.h"

#include <limits>

using namespace Scion::Core;
using namespace Scion::Core::ECS::LightLimits;

namespace
{
const float NaN{ std::numeric_limits<float>::quiet_NaN() };
const float Inf{ std::numeric_limits<float>::infinity() };
} // namespace

TEST( MaxLightsSetting, RangeAndDefaultAreWhatTheProjectSettingPromises )
{
	EXPECT_EQ( LIGHTING_MIN_LIGHTS_LIMIT, 1 );
	EXPECT_EQ( LIGHTING_MAX_LIGHTS_LIMIT, 1024 );
	EXPECT_EQ( LIGHTING_DEFAULT_MAX_LIGHTS, 64 );
	EXPECT_EQ( ClampMaxLights( LIGHTING_DEFAULT_MAX_LIGHTS ), LIGHTING_DEFAULT_MAX_LIGHTS );
}

TEST( MaxLightsSetting, ValuesInRangeAreKept )
{
	for ( const int value : { 1, 2, 16, 63, 64, 65, 500, 1023, 1024 } )
		EXPECT_EQ( ClampMaxLights( value ), value );
}

TEST( MaxLightsSetting, ValuesOutOfRangeGoToTheNearestEnd )
{
	EXPECT_EQ( ClampMaxLights( 0 ), 1 );
	EXPECT_EQ( ClampMaxLights( -1 ), 1 );
	EXPECT_EQ( ClampMaxLights( -1000000 ), 1 );
	EXPECT_EQ( ClampMaxLights( std::numeric_limits<int>::min() ), 1 );
	EXPECT_EQ( ClampMaxLights( 1025 ), 1024 );
	EXPECT_EQ( ClampMaxLights( 5000 ), 1024 );
	EXPECT_EQ( ClampMaxLights( std::numeric_limits<int>::max() ), 1024 );
}

TEST( MaxLightsSetting, ClampingIsIdempotentAndNeverLeavesTheRange )
{
	for ( int value = -50; value < 1200; ++value )
	{
		const int clamped = ClampMaxLights( value );
		EXPECT_GE( clamped, LIGHTING_MIN_LIGHTS_LIMIT ) << value;
		EXPECT_LE( clamped, LIGHTING_MAX_LIGHTS_LIMIT ) << value;
		EXPECT_EQ( ClampMaxLights( clamped ), clamped ) << value;
	}
}

TEST( MaxLightsSetting, CanBeUsedAtCompileTime )
{
	static_assert( ClampMaxLights( 0 ) == 1 );
	static_assert( ClampMaxLights( 4096 ) == 1024 );
	static_assert( ClampMaxLights( 100 ) == 100 );
	SUCCEED();
}

TEST( LightLimitsHelpers, ClampOrKeepsValuesInsideTheRange )
{
	EXPECT_EQ( ClampOr( 0.5f, 0.f, 1.f, 9.f ), 0.5f );
	EXPECT_EQ( ClampOr( 0.f, 0.f, 1.f, 9.f ), 0.f );
	EXPECT_EQ( ClampOr( 1.f, 0.f, 1.f, 9.f ), 1.f );
}

TEST( LightLimitsHelpers, ClampOrClampsToTheEnds )
{
	EXPECT_EQ( ClampOr( -0.001f, 0.f, 1.f, 9.f ), 0.f );
	EXPECT_EQ( ClampOr( 1.001f, 0.f, 1.f, 9.f ), 1.f );
	EXPECT_EQ( ClampOr( -1e30f, 0.f, 1.f, 9.f ), 0.f );
	EXPECT_EQ( ClampOr( 1e30f, 0.f, 1.f, 9.f ), 1.f );
}

TEST( LightLimitsHelpers, ClampOrGivesTheFallbackForNonFiniteValues )
{
	EXPECT_EQ( ClampOr( NaN, 0.f, 1.f, 0.25f ), 0.25f );
	EXPECT_EQ( ClampOr( Inf, 0.f, 1.f, 0.25f ), 0.25f );
	EXPECT_EQ( ClampOr( -Inf, 0.f, 1.f, 0.25f ), 0.25f );
}

TEST( LightLimitsHelpers, InRangeIncludesBothEndsAndRejectsNonFiniteValues )
{
	EXPECT_TRUE( InRange( 0.f, 0.f, 1.f ) );
	EXPECT_TRUE( InRange( 1.f, 0.f, 1.f ) );
	EXPECT_TRUE( InRange( 0.5f, 0.f, 1.f ) );
	EXPECT_FALSE( InRange( -0.0001f, 0.f, 1.f ) );
	EXPECT_FALSE( InRange( 1.0001f, 0.f, 1.f ) );
	EXPECT_FALSE( InRange( NaN, -1e30f, 1e30f ) );
	EXPECT_FALSE( InRange( Inf, -1e30f, 1e30f ) );
	EXPECT_FALSE( InRange( -Inf, -1e30f, 1e30f ) );
}

TEST( LightLimitsRanges, EveryRangeHasLowBelowHigh )
{
	EXPECT_LT( MIN_COLOR, MAX_COLOR );
	EXPECT_LT( MIN_INTENSITY, MAX_INTENSITY );
	EXPECT_LT( MIN_RADIUS, MAX_RADIUS );
	EXPECT_LT( MIN_FALLOFF, MAX_FALLOFF );
	EXPECT_LT( MIN_HEIGHT, MAX_HEIGHT );
	EXPECT_LT( MIN_ANGLE, MAX_ANGLE );
	EXPECT_LT( MIN_AMBIENT, MAX_AMBIENT );
}

TEST( LightLimitsRanges, RadiusStaysPositiveSoTheShaderNeverDividesByZero )
{
	EXPECT_GT( MIN_RADIUS, 0.f );
	EXPECT_GT( MIN_FALLOFF, 0.f );
}

TEST( LightLimitsRanges, EveryDefaultIsInsideItsRange )
{
	EXPECT_TRUE( InRange( DEFAULT_INTENSITY, MIN_INTENSITY, MAX_INTENSITY ) );
	EXPECT_TRUE( InRange( DEFAULT_RADIUS, MIN_RADIUS, MAX_RADIUS ) );
	EXPECT_TRUE( InRange( DEFAULT_FALLOFF, MIN_FALLOFF, MAX_FALLOFF ) );
	EXPECT_TRUE( InRange( DEFAULT_INNER_ANGLE, MIN_ANGLE, MAX_ANGLE ) );
	EXPECT_TRUE( InRange( DEFAULT_OUTER_ANGLE, MIN_ANGLE, MAX_ANGLE ) );
	EXPECT_LE( DEFAULT_INNER_ANGLE, DEFAULT_OUTER_ANGLE );
}

TEST( LightLimitsRanges, ASceneAmbientOfOneIsInsideTheRangeAndCanGoBrighter )
{
	EXPECT_TRUE( InRange( 1.f, MIN_AMBIENT, MAX_AMBIENT ) );
	EXPECT_GT( MAX_AMBIENT, 1.f );
	EXPECT_EQ( MIN_AMBIENT, 0.f );
}

TEST( LightLimitsRanges, ALightAtTheEdgeOfEveryRangeIsStillValid )
{
	ECS::LightComponent low{};
	low.color = glm::vec3{ MIN_COLOR };
	low.intensity = MIN_INTENSITY;
	low.radius = MIN_RADIUS;
	low.falloff = MIN_FALLOFF;
	low.height = MIN_HEIGHT;
	low.innerAngle = MIN_ANGLE;
	low.outerAngle = MIN_ANGLE;
	EXPECT_TRUE( low.IsValid() );
	EXPECT_FALSE( low.Sanitize() );

	ECS::LightComponent high{};
	high.color = glm::vec3{ MAX_COLOR };
	high.intensity = MAX_INTENSITY;
	high.radius = MAX_RADIUS;
	high.falloff = MAX_FALLOFF;
	high.height = MAX_HEIGHT;
	high.innerAngle = MAX_ANGLE;
	high.outerAngle = MAX_ANGLE;
	EXPECT_TRUE( high.IsValid() );
	EXPECT_FALSE( high.Sanitize() );
}
