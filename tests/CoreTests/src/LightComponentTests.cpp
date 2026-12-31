#include <gtest/gtest.h>
#include "Core/ECS/Components/LightComponent.h"
#include "Core/Loaders/GameObjectLightConversion.h"
#include <limits>

using namespace Scion::Core::ECS;
using namespace Scion::Core::Loaders;

namespace
{
const float NaN{ std::numeric_limits<float>::quiet_NaN() };
const float Inf{ std::numeric_limits<float>::infinity() };
} // namespace

TEST( LightComponent, DefaultsMatchThePlan )
{
	const LightComponent light{};
	EXPECT_EQ( light.eType, ELightType::Point );
	EXPECT_EQ( light.color, glm::vec3( 1.f ) );
	EXPECT_EQ( light.intensity, 1.f );
	EXPECT_EQ( light.radius, 128.f );
	EXPECT_EQ( light.falloff, 2.f );
	EXPECT_EQ( light.offset, glm::vec2( 0.f ) );
	EXPECT_EQ( light.height, 0.f );
	EXPECT_EQ( light.direction, 0.f );
	EXPECT_EQ( light.innerAngle, 20.f );
	EXPECT_EQ( light.outerAngle, 35.f );
	EXPECT_TRUE( light.bEnabled );
	EXPECT_FALSE( light.bCastsShadows );
	EXPECT_TRUE( light.IsValid() );
}

TEST( LightComponent, ValidLightIsLeftAlone )
{
	LightComponent light{};
	light.eType = ELightType::Spot;
	light.color = { 0.1f, 0.2f, 0.3f };
	light.intensity = 12.f;
	light.radius = 500.f;
	light.falloff = 3.f;
	light.offset = { -10.f, 25.f };
	light.height = 40.f;
	light.direction = 725.f;
	light.innerAngle = 5.f;
	light.outerAngle = 60.f;

	const LightComponent before{ light };
	EXPECT_FALSE( light.Sanitize() );
	EXPECT_EQ( light.color, before.color );
	EXPECT_EQ( light.direction, before.direction );
	EXPECT_EQ( light.innerAngle, before.innerAngle );
	EXPECT_EQ( light.outerAngle, before.outerAngle );
}

TEST( LightComponent, SanitizeClampsEachValue )
{
	LightComponent light{};
	light.color = { -1.f, 2.f, 0.5f };
	light.intensity = 5000.f;
	light.radius = 1.0e9f;
	light.falloff = 0.f;
	light.height = -3.f;
	light.innerAngle = -5.f;
	light.outerAngle = 400.f;

	EXPECT_FALSE( light.IsValid() );
	EXPECT_TRUE( light.Sanitize() );
	EXPECT_TRUE( light.IsValid() );
	EXPECT_EQ( light.color, glm::vec3( 0.f, 1.f, 0.5f ) );
	EXPECT_EQ( light.intensity, 1000.f );
	EXPECT_EQ( light.radius, 65536.f );
	EXPECT_EQ( light.falloff, 0.1f );
	EXPECT_EQ( light.height, 0.f );
	EXPECT_EQ( light.innerAngle, 0.f );
	EXPECT_EQ( light.outerAngle, 180.f );
}

TEST( LightComponent, ZeroAndNegativeRadiusAreInvalidAndClamped )
{
	for ( float radius : { 0.f, -1.f, -1.0e6f } )
	{
		LightComponent light{};
		light.radius = radius;
		EXPECT_FALSE( light.IsValid() ) << radius;
		EXPECT_TRUE( light.Sanitize() ) << radius;
		EXPECT_GT( light.radius, 0.f );
		EXPECT_TRUE( light.IsValid() );
	}
}

TEST( LightComponent, NonFiniteValuesGoBackToDefaults )
{
	LightComponent light{};
	light.color = { NaN, Inf, -Inf };
	light.intensity = NaN;
	light.radius = Inf;
	light.falloff = -Inf;
	light.offset = { NaN, Inf };
	light.height = NaN;
	light.direction = Inf;
	light.innerAngle = NaN;
	light.outerAngle = NaN;

	EXPECT_FALSE( light.IsValid() );
	EXPECT_TRUE( light.Sanitize() );
	EXPECT_TRUE( light.IsValid() );
	EXPECT_EQ( light.color, glm::vec3( 1.f ) );
	EXPECT_EQ( light.intensity, 1.f );
	EXPECT_EQ( light.radius, 128.f );
	EXPECT_EQ( light.falloff, 2.f );
	EXPECT_EQ( light.offset, glm::vec2( 0.f ) );
	EXPECT_EQ( light.height, 0.f );
	EXPECT_EQ( light.direction, 0.f );
	EXPECT_EQ( light.innerAngle, 20.f );
	EXPECT_EQ( light.outerAngle, 35.f );
}

TEST( LightComponent, InnerAngleNeverPassesOuterAngle )
{
	LightComponent light{};
	light.innerAngle = 90.f;
	light.outerAngle = 30.f;
	EXPECT_FALSE( light.IsValid() );
	EXPECT_TRUE( light.Sanitize() );
	EXPECT_LE( light.innerAngle, light.outerAngle );
	EXPECT_EQ( light.outerAngle, 30.f );
	EXPECT_EQ( light.innerAngle, 30.f );
}

TEST( LightComponent, BadTypeFallsBackToPoint )
{
	LightComponent light{};
	light.eType = static_cast<ELightType>( 7 );
	EXPECT_FALSE( light.IsValid() );
	EXPECT_TRUE( light.Sanitize() );
	EXPECT_EQ( light.eType, ELightType::Point );
}

TEST( LightComponent, SanitizeTwiceChangesNothingTheSecondTime )
{
	LightComponent light{};
	light.radius = -4.f;
	light.intensity = NaN;
	EXPECT_TRUE( light.Sanitize() );
	EXPECT_FALSE( light.Sanitize() );
}

TEST( LightRecordConversion, ComponentSurvivesRecordFileAndBack )
{
	LightComponent light{};
	light.eType = ELightType::Spot;
	light.color = { 0.9f, 0.4f, 0.1f };
	light.intensity = 7.5f;
	light.radius = 300.f;
	light.falloff = 1.25f;
	light.offset = { 3.f, -8.f };
	light.height = 16.f;
	light.direction = 135.f;
	light.innerAngle = 12.f;
	light.outerAngle = 48.f;
	light.bEnabled = false;
	light.bCastsShadows = true;

	bool bClamped{ true };
	GameObjectData data;
	GameObjectRecord record;
	record.id = GameObjectId{ "torch", "lights" };
	record.light = LightToRecord( light, &bClamped );
	EXPECT_FALSE( bClamped );
	data.objects = { record };

	std::vector<uint8_t> bytes;
	GameObjectFileDiagnostics diag;
	ASSERT_TRUE( GameObjectFile::Serialize( data, bytes, &diag ) ) << diag.sError;
	const auto back = GameObjectFile::Deserialize( bytes.data(), bytes.size(), &diag );
	ASSERT_TRUE( back.has_value() ) << diag.sError;
	ASSERT_TRUE( back->objects[ 0 ].light.has_value() );

	const LightComponent result = LightFromRecord( *back->objects[ 0 ].light );
	EXPECT_EQ( result.eType, light.eType );
	EXPECT_EQ( result.color, light.color );
	EXPECT_EQ( result.intensity, light.intensity );
	EXPECT_EQ( result.radius, light.radius );
	EXPECT_EQ( result.falloff, light.falloff );
	EXPECT_EQ( result.offset, light.offset );
	EXPECT_EQ( result.height, light.height );
	EXPECT_EQ( result.direction, light.direction );
	EXPECT_EQ( result.innerAngle, light.innerAngle );
	EXPECT_EQ( result.outerAngle, light.outerAngle );
	EXPECT_EQ( result.bEnabled, light.bEnabled );
	EXPECT_EQ( result.bCastsShadows, light.bCastsShadows );
}

TEST( LightRecordConversion, BadComponentIsClampedSoTheFileStillWrites )
{
	LightComponent light{};
	light.radius = NaN;
	light.intensity = -50.f;
	light.innerAngle = 170.f;
	light.outerAngle = 10.f;
	light.color = { 2.f, -1.f, 0.5f };
	light.offset = { Inf, 4.f };

	bool bClamped{ false };
	GameObjectData data;
	GameObjectRecord record;
	record.id = GameObjectId{ "broken", "" };
	record.light = LightToRecord( light, &bClamped );
	data.objects = { record };

	EXPECT_TRUE( bClamped );

	// What goes into the record is the same as what Sanitize gives the component
	LightComponent expected{ light };
	EXPECT_TRUE( expected.Sanitize() );
	ASSERT_TRUE( record.light.has_value() );
	EXPECT_EQ( record.light->radius, LightLimits::DEFAULT_RADIUS ) << "nan radius goes back to the default";
	EXPECT_EQ( record.light->intensity, LightLimits::MIN_INTENSITY );
	EXPECT_EQ( record.light->innerAngle, 10.f ) << "inner never passes outer";
	EXPECT_EQ( record.light->outerAngle, 10.f );
	EXPECT_EQ( record.light->colorR, LightLimits::MAX_COLOR );
	EXPECT_EQ( record.light->colorG, LightLimits::MIN_COLOR );
	EXPECT_EQ( record.light->colorB, 0.5f );
	EXPECT_EQ( record.light->offsetX, 0.f ) << "inf offset is dropped";
	EXPECT_EQ( record.light->offsetY, 4.f );

	std::vector<uint8_t> bytes;
	GameObjectFileDiagnostics diag;
	ASSERT_TRUE( GameObjectFile::Serialize( data, bytes, &diag ) ) << diag.sError;

	const auto back = GameObjectFile::Deserialize( bytes.data(), bytes.size(), &diag );
	ASSERT_TRUE( back.has_value() ) << diag.sError;
	ASSERT_TRUE( back->objects[ 0 ].light.has_value() );

	const LightComponent result = LightFromRecord( *back->objects[ 0 ].light );
	EXPECT_TRUE( result.IsValid() );
	EXPECT_EQ( result.radius, expected.radius );
	EXPECT_EQ( result.intensity, expected.intensity );
	EXPECT_EQ( result.innerAngle, expected.innerAngle );
	EXPECT_EQ( result.outerAngle, expected.outerAngle );
	EXPECT_EQ( result.color, expected.color );
	EXPECT_EQ( result.offset, expected.offset );
}

TEST( LightRecordConversion, ValidComponentIsNotReportedAsClamped )
{
	bool bClamped{ true };
	(void)LightToRecord( LightComponent{}, &bClamped );
	EXPECT_FALSE( bClamped );
}

TEST( LightRecordConversion, ConvertingTwiceGivesTheSameRecord )
{
	LightComponent light{};
	light.radius = -3.f;
	light.falloff = 99.f;

	bool bFirst{ false };
	const auto first = LightToRecord( light, &bFirst );
	EXPECT_TRUE( bFirst );

	// The record is already in range, so turning it back into a component and again into a record changes nothing
	bool bSecond{ true };
	const auto second = LightToRecord( LightFromRecord( first ), &bSecond );
	EXPECT_FALSE( bSecond );
	EXPECT_EQ( second.radius, first.radius );
	EXPECT_EQ( second.falloff, first.falloff );
	EXPECT_EQ( second.intensity, first.intensity );
}
