#include <gtest/gtest.h>
#include "Core/Scene/SceneAmbient.h"
#include "ScionFilesystem/Serializers/JSONSerializer.h"

#include <rapidjson/document.h>

#include <atomic>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <limits>
#include <sstream>
#include <string>
#include <vector>

using namespace Scion::Core;

namespace fs = std::filesystem;

namespace
{
const float NaN{ std::numeric_limits<float>::quiet_NaN() };
const float Inf{ std::numeric_limits<float>::infinity() };

rapidjson::Document Parse( const std::string& sJson )
{
	rapidjson::Document doc;
	doc.Parse( sJson.c_str() );
	return doc;
}

glm::vec3 FromText( const std::string& sJson )
{
	const auto doc = Parse( sJson );
	EXPECT_FALSE( doc.HasParseError() ) << sJson;
	return SceneAmbient::FromJson( doc );
}

class TempFile
{
  public:
	TempFile()
	{
		static std::atomic<int> counter{ 0 };
		m_Path = fs::temp_directory_path() / ( "scion_ambient_test_" + std::to_string( ++counter ) + ".json" );
		fs::remove( m_Path );
	}

	~TempFile()
	{
		std::error_code ec;
		fs::remove( m_Path, ec );
	}

	std::string Path() const { return m_Path.string(); }

	std::string Text() const
	{
		std::ifstream file{ m_Path, std::ios::binary };
		std::stringstream ss;
		ss << file.rdbuf();
		return ss.str();
	}

  private:
	fs::path m_Path;
};
} // namespace

TEST( SceneAmbientClamp, DefaultIsWhiteSoAnOldSceneIsNotDarkened )
{
	EXPECT_EQ( SceneAmbient::Default(), glm::vec3( 1.f ) );
}

TEST( SceneAmbientClamp, ValuesInRangeAreKept )
{
	EXPECT_EQ( SceneAmbient::Clamp( { 0.f, 0.5f, 1.f } ), glm::vec3( 0.f, 0.5f, 1.f ) );
	EXPECT_EQ( SceneAmbient::Clamp( { 16.f, 2.5f, 0.25f } ), glm::vec3( 16.f, 2.5f, 0.25f ) );
}

TEST( SceneAmbientClamp, ValuesOutOfRangeGoToTheEnds )
{
	EXPECT_EQ( SceneAmbient::Clamp( { -1.f, 17.f, 1000.f } ), glm::vec3( 0.f, 16.f, 16.f ) );
	EXPECT_EQ( SceneAmbient::Clamp( { -1e30f, 16.0001f, 1.f } ), glm::vec3( 0.f, 16.f, 1.f ) );
}

TEST( SceneAmbientClamp, ANonFiniteChannelBecomesWhiteAndTheOthersAreKept )
{
	EXPECT_EQ( SceneAmbient::Clamp( { NaN, 0.5f, 0.25f } ), glm::vec3( 1.f, 0.5f, 0.25f ) );
	EXPECT_EQ( SceneAmbient::Clamp( { 0.5f, Inf, 0.25f } ), glm::vec3( 0.5f, 1.f, 0.25f ) );
	EXPECT_EQ( SceneAmbient::Clamp( { 0.5f, 0.25f, -Inf } ), glm::vec3( 0.5f, 0.25f, 1.f ) );
}

TEST( SceneAmbientClamp, ClampingTwiceChangesNothing )
{
	const glm::vec3 once = SceneAmbient::Clamp( { -3.f, NaN, 99.f } );
	EXPECT_EQ( SceneAmbient::Clamp( once ), once );
}

TEST( SceneAmbientFromJson, MissingKeyGivesWhite )
{
	EXPECT_EQ( FromText( "{}" ), glm::vec3( 1.f ) );
	EXPECT_EQ( FromText( R"({ "other": 3 })" ), glm::vec3( 1.f ) );
}

TEST( SceneAmbientFromJson, DamagedKeyGivesWhite )
{
	EXPECT_EQ( FromText( R"({ "ambient": 3 })" ), glm::vec3( 1.f ) );
	EXPECT_EQ( FromText( R"({ "ambient": "dark" })" ), glm::vec3( 1.f ) );
	EXPECT_EQ( FromText( R"({ "ambient": [ 0, 0, 0 ] })" ), glm::vec3( 1.f ) );
	EXPECT_EQ( FromText( R"({ "ambient": null })" ), glm::vec3( 1.f ) );
}

TEST( SceneAmbientFromJson, SceneDataThatIsNotAnObjectGivesWhite )
{
	EXPECT_EQ( FromText( "[]" ), glm::vec3( 1.f ) );
	EXPECT_EQ( FromText( "5" ), glm::vec3( 1.f ) );
	EXPECT_EQ( FromText( "null" ), glm::vec3( 1.f ) );

	const rapidjson::Value unset;
	EXPECT_EQ( SceneAmbient::FromJson( unset ), glm::vec3( 1.f ) );
}

TEST( SceneAmbientFromJson, ReadsEveryChannel )
{
	EXPECT_EQ( FromText( R"({ "ambient": { "r": 0.25, "g": 0.5, "b": 0.75 } })" ), glm::vec3( 0.25f, 0.5f, 0.75f ) );
	EXPECT_EQ( FromText( R"({ "ambient": { "r": 0, "g": 0, "b": 0 } })" ), glm::vec3( 0.f ) ) << "full dark is allowed";
}

TEST( SceneAmbientFromJson, WholeNumbersCountAsNumbers )
{
	EXPECT_EQ( FromText( R"({ "ambient": { "r": 2, "g": 0, "b": 16 } })" ), glm::vec3( 2.f, 0.f, 16.f ) );
}

TEST( SceneAmbientFromJson, AMissingOrWrongChannelIsWhiteWhileTheOthersAreKept )
{
	EXPECT_EQ( FromText( R"({ "ambient": { "g": 0.5, "b": 0.25 } })" ), glm::vec3( 1.f, 0.5f, 0.25f ) );
	EXPECT_EQ( FromText( R"({ "ambient": { "r": 0.5, "b": 0.25 } })" ), glm::vec3( 0.5f, 1.f, 0.25f ) );
	EXPECT_EQ( FromText( R"({ "ambient": { "r": 0.5, "g": 0.25 } })" ), glm::vec3( 0.5f, 0.25f, 1.f ) );
	EXPECT_EQ( FromText( R"({ "ambient": { "r": "x", "g": 0.5, "b": true } })" ), glm::vec3( 1.f, 0.5f, 1.f ) );
	EXPECT_EQ( FromText( R"({ "ambient": {} })" ), glm::vec3( 1.f ) );
}

TEST( SceneAmbientFromJson, OutOfRangeChannelsAreClamped )
{
	EXPECT_EQ( FromText( R"({ "ambient": { "r": 100, "g": -3, "b": 16.5 } })" ), glm::vec3( 16.f, 0.f, 16.f ) );
}

TEST( SceneAmbientFromJson, ANumberTooBigForAFloatBecomesWhiteNotInfinity )
{
	// 1e300 is a valid JSON number. It does not fit a float, so it is not finite and the channel falls back to white.
	const glm::vec3 ambient = FromText( R"({ "ambient": { "r": 1e300, "g": 0.5, "b": -1e300 } })" );
	EXPECT_EQ( ambient.r, 1.f );
	EXPECT_EQ( ambient.g, 0.5f );
	EXPECT_EQ( ambient.b, 1.f );
}

TEST( SceneAmbientFromJson, SceneFileWithOtherDataStillFindsTheAmbient )
{
	const auto ambient = FromText( R"({
		"name": "town",
		"layers": [ 1, 2, 3 ],
		"ambient": { "r": 0.1, "g": 0.2, "b": 0.4 },
		"music": "theme"
	})" );
	EXPECT_NEAR( ambient.r, 0.1f, 1e-6f );
	EXPECT_NEAR( ambient.g, 0.2f, 1e-6f );
	EXPECT_NEAR( ambient.b, 0.4f, 1e-6f );
}

TEST( SceneAmbientWriteJson, WrittenAmbientReadsBackTheSame )
{
	const std::vector<glm::vec3> values{ { 1.f, 1.f, 1.f },
										 { 0.f, 0.f, 0.f },
										 { 0.25f, 0.5f, 0.75f },
										 { 16.f, 8.f, 0.5f },
										 { 0.1f, 0.2f, 0.3f },
										 { 3.5f, 0.f, 12.125f } };

	for ( const auto& value : values )
	{
		TempFile file;
		{
			Scion::Filesystem::JSONSerializer serializer{ file.Path() };
			ASSERT_TRUE( serializer.StartDocument() );
			SceneAmbient::WriteJson( serializer, value );
			ASSERT_TRUE( serializer.EndDocument() );
		}

		const auto doc = Parse( file.Text() );
		ASSERT_FALSE( doc.HasParseError() ) << file.Text();
		ASSERT_TRUE( doc.HasMember( "ambient" ) );

		// The serializer writes at most 5 decimals
		const glm::vec3 back = SceneAmbient::FromJson( doc );
		EXPECT_NEAR( back.r, value.r, 1e-5f );
		EXPECT_NEAR( back.g, value.g, 1e-5f );
		EXPECT_NEAR( back.b, value.b, 1e-5f );
	}
}

TEST( SceneAmbientWriteJson, WritesTheThreeChannelsUnderAmbient )
{
	TempFile file;
	{
		Scion::Filesystem::JSONSerializer serializer{ file.Path() };
		ASSERT_TRUE( serializer.StartDocument() );
		SceneAmbient::WriteJson( serializer, { 0.5f, 0.25f, 2.f } );
		ASSERT_TRUE( serializer.EndDocument() );
	}

	const auto doc = Parse( file.Text() );
	ASSERT_FALSE( doc.HasParseError() );
	ASSERT_TRUE( doc[ "ambient" ].IsObject() );
	EXPECT_EQ( doc[ "ambient" ].MemberCount(), 3u );
	EXPECT_DOUBLE_EQ( doc[ "ambient" ][ "r" ].GetDouble(), 0.5 );
	EXPECT_DOUBLE_EQ( doc[ "ambient" ][ "g" ].GetDouble(), 0.25 );
	EXPECT_DOUBLE_EQ( doc[ "ambient" ][ "b" ].GetDouble(), 2.0 );
}

TEST( SceneAmbientWriteJson, AmbientSitsNextToTheOtherSceneData )
{
	TempFile file;
	{
		Scion::Filesystem::JSONSerializer serializer{ file.Path() };
		ASSERT_TRUE( serializer.StartDocument() );
		serializer.AddKeyValuePair( "name", std::string{ "cave" } );
		SceneAmbient::WriteJson( serializer, { 0.f, 0.f, 0.125f } );
		serializer.AddKeyValuePair( "music", std::string{ "echo" } );
		ASSERT_TRUE( serializer.EndDocument() );
	}

	const auto doc = Parse( file.Text() );
	ASSERT_FALSE( doc.HasParseError() ) << file.Text();
	EXPECT_STREQ( doc[ "name" ].GetString(), "cave" );
	EXPECT_STREQ( doc[ "music" ].GetString(), "echo" );

	const glm::vec3 back = SceneAmbient::FromJson( doc );
	EXPECT_EQ( back.r, 0.f );
	EXPECT_EQ( back.g, 0.f );
	EXPECT_NEAR( back.b, 0.125f, 1e-6f );
}
