#include <gtest/gtest.h>
#include "Core/Systems/LightCollector.h"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <numeric>
#include <random>
#include <vector>

using namespace Scion::Core::ECS;
using namespace Scion::Core::Systems::LightCollector;
using Scion::Rendering::LightInstance;

namespace
{
const float NaN{ std::numeric_limits<float>::quiet_NaN() };
const float Inf{ std::numeric_limits<float>::infinity() };

// The view used by most tests: centered on the origin, 100 units wide
const ViewCircle View{ glm::vec2{ 0.f }, 100.f };

LightComponent MakeLight()
{
	LightComponent light{};
	light.radius = 50.f;
	return light;
}

Candidate MakeCandidate( float distanceSq, std::uint32_t order )
{
	Candidate candidate{};
	candidate.distanceSq = distanceSq;
	candidate.order = order;
	// The instance carries the order too, so a test can tell which candidate it is looking at
	candidate.instance.positionRadiusFalloff = glm::vec4{ static_cast<float>( order ), 0.f, 1.f, 1.f };
	return candidate;
}

std::vector<std::uint32_t> Orders( const std::vector<Candidate>& candidates )
{
	std::vector<std::uint32_t> orders;
	for ( const auto& candidate : candidates )
		orders.push_back( candidate.order );

	return orders;
}

// Same rule as KeepClosest, written the slow obvious way: full sort by distance then order, cut, sort by order
std::vector<std::uint32_t> ReferenceKeepClosest( std::vector<Candidate> candidates, std::size_t maxLights )
{
	std::sort( candidates.begin(), candidates.end(), []( const Candidate& a, const Candidate& b ) {
		if ( a.distanceSq != b.distanceSq )
			return a.distanceSq < b.distanceSq;

		return a.order < b.order;
	} );

	if ( candidates.size() > maxLights )
		candidates.resize( maxLights );

	auto orders = Orders( candidates );
	std::sort( orders.begin(), orders.end() );
	return orders;
}
} // namespace

TEST( LightCollectorBuildInstance, PointLightPacksEveryField )
{
	LightComponent light = MakeLight();
	light.color = { 0.5f, 0.25f, 1.f };
	light.intensity = 2.f;
	light.radius = 100.f;
	light.falloff = 3.f;
	light.offset = { 10.f, -4.f };
	light.height = 7.f;

	LightInstance instance{};
	ASSERT_TRUE( BuildInstance( light, { 100.f, 200.f }, { 2.f, 3.f }, 90.f, instance ) );

	// The offset is multiplied by the owner scale: ( 100 + 10 * 2, 200 - 4 * 3 )
	EXPECT_EQ( instance.positionRadiusFalloff, glm::vec4( 120.f, 188.f, 100.f, 3.f ) );
	// The color is multiplied by the intensity and the type is 0 for a point light
	EXPECT_EQ( instance.colorType, glm::vec4( 1.f, 0.5f, 2.f, 0.f ) );
	// A point light has no direction, and a cone that never cuts anything off. Height goes in w.
	EXPECT_EQ( instance.spot, glm::vec4( 0.f, 1.f, -1.f, 7.f ) );
}

TEST( LightCollectorBuildInstance, PointLightIgnoresOwnerRotationAndDirection )
{
	LightComponent light = MakeLight();
	light.direction = 77.f;

	LightInstance a{};
	LightInstance b{};
	ASSERT_TRUE( BuildInstance( light, { 5.f, 5.f }, { 1.f, 1.f }, 0.f, a ) );
	ASSERT_TRUE( BuildInstance( light, { 5.f, 5.f }, { 1.f, 1.f }, 200.f, b ) );
	EXPECT_EQ( a.spot, b.spot );
	EXPECT_EQ( a.spot.x, 0.f );
}

TEST( LightCollectorBuildInstance, SpotLightPacksConeAndDirectionWithOwnerRotation )
{
	LightComponent light = MakeLight();
	light.eType = ELightType::Spot;
	light.direction = 30.f;
	light.innerAngle = 20.f;
	light.outerAngle = 40.f;
	light.height = 12.f;

	LightInstance instance{};
	ASSERT_TRUE( BuildInstance( light, { 0.f, 0.f }, { 1.f, 1.f }, 60.f, instance ) );

	EXPECT_EQ( instance.colorType.w, 1.f );
	// 30 + 60 degrees is a quarter turn
	EXPECT_NEAR( instance.spot.x, 1.5707964f, 1e-6f );
	EXPECT_NEAR( instance.spot.y, 0.9396926f, 1e-6f ); // cos 20
	EXPECT_NEAR( instance.spot.z, 0.7660444f, 1e-6f ); // cos 40
	EXPECT_EQ( instance.spot.w, 12.f );
	EXPECT_GT( instance.spot.y, instance.spot.z ) << "inner cone must be tighter than the outer one";
}

TEST( LightCollectorBuildInstance, SpotAnglesAreClampedToTheirRanges )
{
	LightComponent light = MakeLight();
	light.eType = ELightType::Spot;

	// Inner wider than outer: inner is pulled down to outer
	light.innerAngle = 50.f;
	light.outerAngle = 30.f;
	LightInstance instance{};
	ASSERT_TRUE( BuildInstance( light, {}, { 1.f, 1.f }, 0.f, instance ) );
	EXPECT_EQ( instance.spot.y, instance.spot.z );
	EXPECT_NEAR( instance.spot.z, 0.8660254f, 1e-6f ); // cos 30

	// Outer past 180 is cut to 180, a full circle
	light.innerAngle = 0.f;
	light.outerAngle = 400.f;
	ASSERT_TRUE( BuildInstance( light, {}, { 1.f, 1.f }, 0.f, instance ) );
	EXPECT_NEAR( instance.spot.z, -1.f, 1e-6f );
	EXPECT_NEAR( instance.spot.y, 1.f, 1e-6f );

	// Negative angles are cut to 0
	light.innerAngle = -10.f;
	light.outerAngle = -5.f;
	ASSERT_TRUE( BuildInstance( light, {}, { 1.f, 1.f }, 0.f, instance ) );
	EXPECT_NEAR( instance.spot.y, 1.f, 1e-6f );
	EXPECT_NEAR( instance.spot.z, 1.f, 1e-6f );
}

TEST( LightCollectorBuildInstance, OnlyOneColorChannelIsEnough )
{
	LightComponent light = MakeLight();
	light.color = { 0.f, 0.f, 0.1f };

	LightInstance instance{};
	EXPECT_TRUE( BuildInstance( light, {}, { 1.f, 1.f }, 0.f, instance ) );
	EXPECT_EQ( instance.colorType.z, 0.1f );
}

TEST( LightCollectorBuildInstance, LightsThatAddNothingAreRejected )
{
	struct Case
	{
		const char* sName;
		LightComponent light;
		glm::vec2 position;
		float rotation;
	};

	const auto with = []( auto change ) {
		LightComponent light = MakeLight();
		change( light );
		return light;
	};

	const std::vector<Case> cases{
		{ "disabled", with( []( LightComponent& l ) { l.bEnabled = false; } ), { 0.f, 0.f }, 0.f },
		{ "black", with( []( LightComponent& l ) { l.color = glm::vec3{ 0.f }; } ), { 0.f, 0.f }, 0.f },
		{ "zero intensity", with( []( LightComponent& l ) { l.intensity = 0.f; } ), { 0.f, 0.f }, 0.f },
		{ "negative intensity", with( []( LightComponent& l ) { l.intensity = -2.f; } ), { 0.f, 0.f }, 0.f },
		{ "nan intensity", with( []( LightComponent& l ) { l.intensity = NaN; } ), { 0.f, 0.f }, 0.f },
		{ "inf intensity", with( []( LightComponent& l ) { l.intensity = Inf; } ), { 0.f, 0.f }, 0.f },
		{ "nan color", with( []( LightComponent& l ) { l.color.g = NaN; } ), { 0.f, 0.f }, 0.f },
		{ "nan falloff", with( []( LightComponent& l ) { l.falloff = NaN; } ), { 0.f, 0.f }, 0.f },
		{ "zero radius", with( []( LightComponent& l ) { l.radius = 0.f; } ), { 0.f, 0.f }, 0.f },
		{ "negative radius", with( []( LightComponent& l ) { l.radius = -1.f; } ), { 0.f, 0.f }, 0.f },
		{ "nan radius", with( []( LightComponent& l ) { l.radius = NaN; } ), { 0.f, 0.f }, 0.f },
		{ "inf radius", with( []( LightComponent& l ) { l.radius = Inf; } ), { 0.f, 0.f }, 0.f },
		{ "nan position", with( []( LightComponent& ) {} ), { NaN, 0.f }, 0.f },
		{ "inf position", with( []( LightComponent& ) {} ), { 0.f, Inf }, 0.f },
		{ "nan offset", with( []( LightComponent& l ) { l.offset.x = NaN; } ), { 0.f, 0.f }, 0.f },
		{ "spot nan direction",
		  with( []( LightComponent& l ) {
			  l.eType = ELightType::Spot;
			  l.direction = NaN;
		  } ),
		  { 0.f, 0.f },
		  0.f },
		{ "spot nan owner rotation",
		  with( []( LightComponent& l ) { l.eType = ELightType::Spot; } ),
		  { 0.f, 0.f },
		  NaN },
	};

	for ( const auto& testCase : cases )
	{
		// A rejected light must leave the output alone
		LightInstance instance{};
		instance.positionRadiusFalloff = glm::vec4{ 9.f };
		instance.colorType = glm::vec4{ 9.f };
		instance.spot = glm::vec4{ 9.f };

		EXPECT_FALSE( BuildInstance( testCase.light, testCase.position, { 1.f, 1.f }, testCase.rotation, instance ) )
			<< testCase.sName;
		EXPECT_EQ( instance.positionRadiusFalloff, glm::vec4{ 9.f } ) << testCase.sName;
		EXPECT_EQ( instance.colorType, glm::vec4{ 9.f } ) << testCase.sName;
		EXPECT_EQ( instance.spot, glm::vec4{ 9.f } ) << testCase.sName;
	}
}

TEST( LightCollectorBuildInstance, PointLightDoesNotCareAboutANonFiniteOwnerRotation )
{
	// The rotation only matters for the direction of a spot light
	LightInstance instance{};
	EXPECT_TRUE( BuildInstance( MakeLight(), {}, { 1.f, 1.f }, NaN, instance ) );
}

TEST( LightCollectorComputeShape, GivesPositionRadiusAndSpotCone )
{
	LightComponent light = MakeLight();
	light.radius = 80.f;
	light.offset = { 2.f, 2.f };

	LightShape shape{};
	ASSERT_TRUE( ComputeShape( light, { 10.f, 20.f }, { 3.f, 0.5f }, 45.f, shape ) );
	EXPECT_EQ( shape.center, glm::vec2( 16.f, 21.f ) );
	EXPECT_EQ( shape.radius, 80.f );
	EXPECT_FALSE( shape.bSpot );
	EXPECT_EQ( shape.innerAngle, 180.f );
	EXPECT_EQ( shape.outerAngle, 180.f );

	light.eType = ELightType::Spot;
	light.direction = 15.f;
	light.innerAngle = 10.f;
	light.outerAngle = 25.f;
	ASSERT_TRUE( ComputeShape( light, { 10.f, 20.f }, { 3.f, 0.5f }, 45.f, shape ) );
	EXPECT_TRUE( shape.bSpot );
	EXPECT_NEAR( shape.direction, glm::radians( 60.f ), 1e-6f );
	EXPECT_EQ( shape.innerAngle, 10.f );
	EXPECT_EQ( shape.outerAngle, 25.f );
}

TEST( LightCollectorComputeShape, DisabledAndBlackLightsStillHaveAShapeForTheGizmo )
{
	LightComponent light = MakeLight();
	light.bEnabled = false;
	light.color = glm::vec3{ 0.f };
	light.intensity = 0.f;

	LightShape shape{};
	EXPECT_TRUE( ComputeShape( light, {}, { 1.f, 1.f }, 0.f, shape ) );

	LightInstance instance{};
	EXPECT_FALSE( BuildInstance( light, {}, { 1.f, 1.f }, 0.f, instance ) );
}

TEST( LightCollectorComputeShape, RejectsValuesThatCannotBeDrawn )
{
	LightShape shape{};
	shape.radius = 123.f;

	LightComponent light = MakeLight();
	light.radius = 0.f;
	EXPECT_FALSE( ComputeShape( light, {}, { 1.f, 1.f }, 0.f, shape ) );

	light = MakeLight();
	light.radius = NaN;
	EXPECT_FALSE( ComputeShape( light, {}, { 1.f, 1.f }, 0.f, shape ) );

	light = MakeLight();
	EXPECT_FALSE( ComputeShape( light, { NaN, 0.f }, { 1.f, 1.f }, 0.f, shape ) );
	EXPECT_FALSE( ComputeShape( light, { 0.f, 0.f }, { Inf, 1.f }, 0.f, shape ) ) << "0 * inf is nan";

	EXPECT_EQ( shape.radius, 123.f ) << "output must not change on failure";
}

TEST( LightCollectorView, CircleTouchingTheViewCountsAsInside )
{
	const ViewCircle view{ glm::vec2{ 0.f }, 5.f };

	EXPECT_TRUE( CircleOverlapsView( { 0.f, 0.f }, 0.f, view ) ) << "a point inside";
	EXPECT_TRUE( CircleOverlapsView( { 10.f, 0.f }, 5.f, view ) ) << "touching exactly";
	EXPECT_TRUE( CircleOverlapsView( { 0.f, -10.f }, 5.f, view ) ) << "touching exactly, other side";
	EXPECT_TRUE( CircleOverlapsView( { 6.f, 8.f }, 5.f, view ) ) << "touching on a diagonal, distance 10";
	EXPECT_FALSE( CircleOverlapsView( { 10.01f, 0.f }, 5.f, view ) );
	EXPECT_FALSE( CircleOverlapsView( { 100.f, 100.f }, 5.f, view ) );
	EXPECT_FALSE( CircleOverlapsView( { 6.f, 8.f }, 4.9f, view ) );
	EXPECT_TRUE( CircleOverlapsView( { 1000.f, 0.f }, 1000.f, view ) ) << "a huge light that surrounds the view";
}

TEST( LightCollectorView, MovesWithTheViewCenter )
{
	const ViewCircle view{ glm::vec2{ 1000.f, -500.f }, 10.f };
	EXPECT_TRUE( CircleOverlapsView( { 1005.f, -500.f }, 1.f, view ) );
	EXPECT_FALSE( CircleOverlapsView( { 0.f, 0.f }, 1.f, view ) );
}

TEST( LightCollectorTryAdd, AddsDistanceAndOrder )
{
	std::vector<Candidate> candidates;
	LightComponent light = MakeLight();

	ASSERT_TRUE( TryAddCandidate( candidates, light, { 30.f, 40.f }, { 1.f, 1.f }, 0.f, View, 42u ) );
	ASSERT_EQ( candidates.size(), 1u );
	EXPECT_EQ( candidates[ 0 ].order, 42u );
	EXPECT_EQ( candidates[ 0 ].distanceSq, 2500.f );
	EXPECT_EQ( candidates[ 0 ].instance.positionRadiusFalloff.x, 30.f );
	EXPECT_EQ( candidates[ 0 ].instance.positionRadiusFalloff.y, 40.f );
}

TEST( LightCollectorTryAdd, DistanceIsMeasuredFromTheViewCenterNotTheOrigin )
{
	std::vector<Candidate> candidates;
	const ViewCircle view{ glm::vec2{ 100.f, 100.f }, 50.f };

	ASSERT_TRUE( TryAddCandidate( candidates, MakeLight(), { 103.f, 104.f }, { 1.f, 1.f }, 0.f, view, 1u ) );
	EXPECT_EQ( candidates[ 0 ].distanceSq, 25.f );
}

TEST( LightCollectorTryAdd, CullsLightsOutsideTheView )
{
	std::vector<Candidate> candidates;
	LightComponent light = MakeLight(); // radius 50, view radius 100

	EXPECT_TRUE( TryAddCandidate( candidates, light, { 150.f, 0.f }, { 1.f, 1.f }, 0.f, View, 1u ) ) << "edge";
	EXPECT_FALSE( TryAddCandidate( candidates, light, { 150.5f, 0.f }, { 1.f, 1.f }, 0.f, View, 2u ) );
	EXPECT_FALSE( TryAddCandidate( candidates, light, { 0.f, -5000.f }, { 1.f, 1.f }, 0.f, View, 3u ) );
	ASSERT_EQ( candidates.size(), 1u );
	EXPECT_EQ( candidates[ 0 ].order, 1u );
}

TEST( LightCollectorTryAdd, OffsetAndScaleDecideIfTheLightIsSeen )
{
	std::vector<Candidate> candidates;
	LightComponent light = MakeLight();
	light.offset = { 1000.f, 0.f };

	// The owner is in the view but the light is moved far away from it
	EXPECT_FALSE( TryAddCandidate( candidates, light, { 0.f, 0.f }, { 1.f, 1.f }, 0.f, View, 1u ) );
	// The scale of zero pulls the offset back to the owner
	EXPECT_TRUE( TryAddCandidate( candidates, light, { 0.f, 0.f }, { 0.f, 0.f }, 0.f, View, 2u ) );
}

TEST( LightCollectorTryAdd, InvalidLightsAreNotAdded )
{
	std::vector<Candidate> candidates;
	LightComponent light = MakeLight();
	light.bEnabled = false;
	EXPECT_FALSE( TryAddCandidate( candidates, light, {}, { 1.f, 1.f }, 0.f, View, 1u ) );

	light = MakeLight();
	light.radius = NaN;
	EXPECT_FALSE( TryAddCandidate( candidates, light, {}, { 1.f, 1.f }, 0.f, View, 2u ) );
	EXPECT_TRUE( candidates.empty() );
}

TEST( LightCollectorKeepClosest, DoesNothingWhenEverythingFits )
{
	std::vector<Candidate> candidates{ MakeCandidate( 9.f, 7u ), MakeCandidate( 1.f, 2u ), MakeCandidate( 4.f, 5u ) };

	KeepClosest( candidates, 3 );
	EXPECT_EQ( Orders( candidates ), ( std::vector<std::uint32_t>{ 7u, 2u, 5u } ) ) << "same size, left as it was";

	KeepClosest( candidates, 100 );
	EXPECT_EQ( Orders( candidates ), ( std::vector<std::uint32_t>{ 7u, 2u, 5u } ) );
}

TEST( LightCollectorKeepClosest, KeepsTheClosestAndSortsByOrder )
{
	std::vector<Candidate> candidates{
		MakeCandidate( 900.f, 1u ),
		MakeCandidate( 4.f, 8u ),
		MakeCandidate( 100.f, 3u ),
		MakeCandidate( 1.f, 6u ),
		MakeCandidate( 400.f, 2u ),
		MakeCandidate( 9.f, 5u ),
	};

	KeepClosest( candidates, 3 );

	// Distances 1, 4 and 9 win. They belong to orders 6, 8 and 5, handed back sorted by order.
	EXPECT_EQ( Orders( candidates ), ( std::vector<std::uint32_t>{ 5u, 6u, 8u } ) );
	// The instance goes along with its candidate
	for ( const auto& candidate : candidates )
		EXPECT_EQ( candidate.instance.positionRadiusFalloff.x, static_cast<float>( candidate.order ) );
}

TEST( LightCollectorKeepClosest, TiesAreBrokenByTheLowerOrder )
{
	std::vector<Candidate> candidates{ MakeCandidate( 25.f, 40u ),
									   MakeCandidate( 25.f, 10u ),
									   MakeCandidate( 25.f, 30u ),
									   MakeCandidate( 25.f, 20u ) };

	KeepClosest( candidates, 2 );
	EXPECT_EQ( Orders( candidates ), ( std::vector<std::uint32_t>{ 10u, 20u } ) );
}

TEST( LightCollectorKeepClosest, TieOnTheCutoffTakesTheLowerOrder )
{
	// Two lights are clearly closest, then two tie for the last slot
	std::vector<Candidate> candidates{ MakeCandidate( 1.f, 50u ),
									   MakeCandidate( 2.f, 60u ),
									   MakeCandidate( 3.f, 90u ),
									   MakeCandidate( 3.f, 70u ),
									   MakeCandidate( 8.f, 1u ) };

	KeepClosest( candidates, 3 );
	EXPECT_EQ( Orders( candidates ), ( std::vector<std::uint32_t>{ 50u, 60u, 70u } ) );
}

TEST( LightCollectorKeepClosest, ZeroMaxLightsKeepsNothing )
{
	std::vector<Candidate> candidates{ MakeCandidate( 1.f, 1u ), MakeCandidate( 2.f, 2u ) };
	KeepClosest( candidates, 0 );
	EXPECT_TRUE( candidates.empty() );
}

TEST( LightCollectorKeepClosest, EmptyInputStaysEmpty )
{
	std::vector<Candidate> candidates;
	KeepClosest( candidates, 0 );
	KeepClosest( candidates, 5 );
	EXPECT_TRUE( candidates.empty() );
}

TEST( LightCollectorKeepClosest, ResultDoesNotDependOnTheInputOrder )
{
	// Distinct orders, with ties in the distances
	const std::vector<Candidate> base{ MakeCandidate( 5.f, 1u ),
									   MakeCandidate( 5.f, 2u ),
									   MakeCandidate( 1.f, 3u ),
									   MakeCandidate( 9.f, 4u ),
									   MakeCandidate( 5.f, 5u ),
									   MakeCandidate( 2.f, 6u ) };

	const auto expected = ReferenceKeepClosest( base, 4 );
	ASSERT_EQ( expected, ( std::vector<std::uint32_t>{ 1u, 2u, 3u, 6u } ) );

	std::vector<std::size_t> permutation( base.size() );
	std::iota( permutation.begin(), permutation.end(), 0u );
	int permutations{ 0 };
	do
	{
		std::vector<Candidate> candidates;
		for ( const auto index : permutation )
			candidates.push_back( base[ index ] );

		KeepClosest( candidates, 4 );
		EXPECT_EQ( Orders( candidates ), expected );
		++permutations;
	} while ( std::next_permutation( permutation.begin(), permutation.end() ) );

	EXPECT_EQ( permutations, 720 );
}

TEST( LightCollectorKeepClosest, MatchesAFullSortOnRandomData )
{
	std::mt19937 random{ 12345u };

	for ( int round = 0; round < 50; ++round )
	{
		const std::size_t count = 1 + random() % 300;
		// Always fewer than the lights found, KeepClosest leaves a list that already fits as it is
		const std::size_t maxLights = random() % std::min<std::size_t>( count, 80 );

		std::vector<std::uint32_t> orders( count );
		std::iota( orders.begin(), orders.end(), 1000u );
		std::shuffle( orders.begin(), orders.end(), random );

		std::vector<Candidate> candidates;
		for ( const auto order : orders )
			// Only 20 distances for up to 300 lights, so there are plenty of ties
			candidates.push_back( MakeCandidate( static_cast<float>( random() % 20 ), order ) );

		const auto expected = ReferenceKeepClosest( candidates, maxLights );
		KeepClosest( candidates, maxLights );

		EXPECT_EQ( Orders( candidates ), expected ) << "round " << round;
		EXPECT_LE( candidates.size(), maxLights );
		EXPECT_TRUE( std::is_sorted( candidates.begin(),
									 candidates.end(),
									 []( const Candidate& a, const Candidate& b ) { return a.order < b.order; } ) );
	}
}

TEST( LightCollectorCapWarning, WarnsOncePerScene )
{
	CapWarning warning;

	EXPECT_TRUE( warning.ShouldWarn( 1, 100, 64 ) );
	EXPECT_FALSE( warning.ShouldWarn( 1, 100, 64 ) );
	EXPECT_FALSE( warning.ShouldWarn( 1, 500, 64 ) ) << "more lights is not a new scene";
	EXPECT_FALSE( warning.ShouldWarn( 1, 100, 64 ) );
}

TEST( LightCollectorCapWarning, StaysQuietWhenEverythingFits )
{
	CapWarning warning;

	EXPECT_FALSE( warning.ShouldWarn( 1, 0, 64 ) );
	EXPECT_FALSE( warning.ShouldWarn( 1, 63, 64 ) );
	EXPECT_FALSE( warning.ShouldWarn( 1, 64, 64 ) ) << "exactly Max Lights is not over the cap";
	EXPECT_TRUE( warning.ShouldWarn( 1, 65, 64 ) ) << "the quiet frames did not use up the warning";
}

TEST( LightCollectorCapWarning, WarnsAgainForANewScene )
{
	CapWarning warning;

	EXPECT_TRUE( warning.ShouldWarn( 1, 100, 64 ) );
	EXPECT_TRUE( warning.ShouldWarn( 2, 100, 64 ) );
	EXPECT_FALSE( warning.ShouldWarn( 2, 100, 64 ) );
	EXPECT_TRUE( warning.ShouldWarn( 1, 100, 64 ) ) << "back to the first scene";
}

TEST( LightCollectorCapWarning, WarnsAgainWhenMaxLightsChanges )
{
	CapWarning warning;

	EXPECT_TRUE( warning.ShouldWarn( 1, 100, 64 ) );
	EXPECT_FALSE( warning.ShouldWarn( 1, 100, 64 ) );
	EXPECT_TRUE( warning.ShouldWarn( 1, 100, 32 ) ) << "lowered in the editor";
	EXPECT_FALSE( warning.ShouldWarn( 1, 100, 32 ) );
	EXPECT_FALSE( warning.ShouldWarn( 1, 100, 128 ) ) << "raised above what is found, nothing to say";
	EXPECT_TRUE( warning.ShouldWarn( 1, 200, 128 ) ) << "the new cap is rearmed and 200 is over it";
}

TEST( LightCollectorCapWarning, ChangingTheSettingWhileUnderTheCapDoesNotWarn )
{
	CapWarning warning;

	EXPECT_FALSE( warning.ShouldWarn( 1, 10, 64 ) );
	EXPECT_FALSE( warning.ShouldWarn( 1, 10, 32 ) );
	EXPECT_FALSE( warning.ShouldWarn( 1, 10, 16 ) );
	EXPECT_TRUE( warning.ShouldWarn( 1, 10, 8 ) );
}

TEST( LightCollectorPipeline, CollectCullCapAndPackRespectsEveryRule )
{
	// The same steps LightingSystem::Collect runs, on a small scene
	struct Owner
	{
		std::uint32_t id;
		glm::vec2 position;
		LightComponent light;
	};

	std::vector<Owner> owners;
	const auto addOwner = [ & ]( std::uint32_t id, glm::vec2 position, auto change ) {
		LightComponent light = MakeLight();
		change( light );
		owners.push_back( { id, position, light } );
	};

	addOwner( 10u, { 10.f, 0.f }, []( LightComponent& ) {} );
	addOwner( 11u, { 20.f, 0.f }, []( LightComponent& ) {} );
	addOwner( 12u, { 30.f, 0.f }, []( LightComponent& ) {} );
	addOwner( 13u, { 1.f, 0.f }, []( LightComponent& l ) { l.bEnabled = false; } );
	addOwner( 14u, { 9000.f, 0.f }, []( LightComponent& ) {} );
	addOwner( 15u, { 0.f, 5.f }, []( LightComponent& l ) { l.intensity = 0.f; } );
	addOwner( 16u, { 0.f, 60.f }, []( LightComponent& ) {} );

	std::vector<Candidate> candidates;
	for ( const auto& owner : owners )
		TryAddCandidate( candidates, owner.light, owner.position, { 1.f, 1.f }, 0.f, View, owner.id );

	// Disabled, far away and zero intensity lights never become candidates
	EXPECT_EQ( Orders( candidates ), ( std::vector<std::uint32_t>{ 10u, 11u, 12u, 16u } ) );

	KeepClosest( candidates, 3 );
	// 16 is at distance 60, 12 is at 30, so 16 is the one that goes
	EXPECT_EQ( Orders( candidates ), ( std::vector<std::uint32_t>{ 10u, 11u, 12u } ) );
}
