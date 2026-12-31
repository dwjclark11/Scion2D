#include <gtest/gtest.h>
#include "Core/CoreUtilities/EngineShaders.h"
#include "Rendering/Buffers/LightTypes.h"
#include "Rendering/Essentials/BatchTypes.h"

#include <string>
#include <vector>

using namespace Scion::Core::Shaders;
using Scion::Rendering::SameSpriteBatch;

namespace
{
std::vector<std::string> Lines( const std::string& sSource )
{
	std::vector<std::string> lines;
	std::string sLine;
	for ( const char c : sSource )
	{
		if ( c == '\n' )
		{
			lines.push_back( sLine );
			sLine.clear();
		}
		else
		{
			sLine += c;
		}
	}

	lines.push_back( sLine );
	return lines;
}

std::string FirstWord( const std::string& sLine )
{
	const auto start = sLine.find_first_not_of( " \t" );
	if ( start == std::string::npos )
		return {};

	return sLine.substr( start, sLine.find_first_of( " \t", start ) - start );
}

// The source with every "#ifdef NAME ... #endif" block removed, whatever is in it
std::string WithoutIfdefBlocks( const std::string& sSource )
{
	std::string sResult;
	int depth{ 0 };
	for ( const auto& sLine : Lines( sSource ) )
	{
		const std::string sWord = FirstWord( sLine );
		if ( sWord == "#ifdef" || sWord == "#ifndef" || sWord == "#if" )
		{
			++depth;
			continue;
		}

		if ( sWord == "#endif" )
		{
			--depth;
			continue;
		}

		if ( depth == 0 )
			sResult += sLine + "\n";
	}

	return sResult;
}

// Only the text inside the "#ifdef USE_NORMALS" blocks
std::string OnlyIfdefBlocks( const std::string& sSource )
{
	std::string sResult;
	int depth{ 0 };
	for ( const auto& sLine : Lines( sSource ) )
	{
		const std::string sWord = FirstWord( sLine );
		if ( sWord == "#ifdef" )
		{
			++depth;
			continue;
		}

		if ( sWord == "#endif" )
		{
			--depth;
			continue;
		}

		if ( depth > 0 )
			sResult += sLine + "\n";
	}

	return sResult;
}

bool Has( const std::string& sSource, const std::string& sText )
{
	return sSource.find( sText ) != std::string::npos;
}

std::size_t Count( const std::string& sSource, const std::string& sText )
{
	std::size_t count{ 0 };
	for ( auto pos = sSource.find( sText ); pos != std::string::npos; pos = sSource.find( sText, pos + sText.size() ) )
		++count;

	return count;
}
} // namespace

TEST( ShaderWithDefine, PutsTheDefineOnTheLineAfterVersion )
{
	const std::string sResult = WithDefine( "#version 460 core\nvoid main() {}\n", "USE_NORMALS" );
	EXPECT_EQ( sResult, "#version 460 core\n#define USE_NORMALS\nvoid main() {}\n" );
}

TEST( ShaderWithDefine, KeepsTextBeforeTheVersionLine )
{
	// Engine shaders are raw strings that start with a newline
	const std::string sResult = WithDefine( "\n#version 460 core\nvoid main() {}\n", "A" );
	EXPECT_EQ( sResult, "\n#version 460 core\n#define A\nvoid main() {}\n" );
}

TEST( ShaderWithDefine, OnlyAddsALineAndNeverChangesTheRest )
{
	const std::string sOriginal{ basicShaderFrag };
	const std::string sResult = WithDefine( sOriginal, "USE_NORMALS" );

	const std::string sInserted{ "#define USE_NORMALS\n" };
	ASSERT_EQ( sResult.size(), sOriginal.size() + sInserted.size() );

	const auto pos = sResult.find( sInserted );
	ASSERT_NE( pos, std::string::npos );
	std::string sBack = sResult;
	sBack.erase( pos, sInserted.size() );
	EXPECT_EQ( sBack, sOriginal );
}

TEST( ShaderWithDefine, DefineComesAfterVersionAndBeforeAnyCode )
{
	const std::string sResult = WithDefine( basicShaderFrag, "USE_NORMALS" );
	const auto version = sResult.find( "#version" );
	const auto define = sResult.find( "#define USE_NORMALS" );
	ASSERT_NE( version, std::string::npos );
	ASSERT_NE( define, std::string::npos );
	EXPECT_LT( version, define );
	EXPECT_LT( define, sResult.find( "#ifdef USE_NORMALS" ) );
	EXPECT_LT( define, sResult.find( "void main" ) );
}

TEST( ShaderWithDefine, SourceWithoutAVersionLineIsReturnedAsItIs )
{
	EXPECT_EQ( WithDefine( "void main() {}\n", "A" ), "void main() {}\n" );
	EXPECT_EQ( WithDefine( "", "A" ), "" );
}

TEST( ShaderWithDefine, VersionWithoutALineEndIsReturnedAsItIs )
{
	EXPECT_EQ( WithDefine( "#version 460 core", "A" ), "#version 460 core" );
}

TEST( ShaderWithDefine, TwoDefinesKeepTheirOrder )
{
	const std::string sResult = WithDefine( WithDefine( "#version 460 core\nvoid main() {}\n", "A" ), "B" );
	EXPECT_EQ( sResult, "#version 460 core\n#define B\n#define A\nvoid main() {}\n" );
}

TEST( ShaderWithDefine, DoesNotChangeTheSourceItWasGiven )
{
	const std::string sSource{ "#version 460 core\nvoid main() {}\n" };
	const std::string sCopy = sSource;
	(void)WithDefine( sSource, "A" );
	EXPECT_EQ( sSource, sCopy );
}

TEST( BasicSpriteShader, PlainVariantHasOnlyTheColorOutput )
{
	const std::string sPlain = WithoutIfdefBlocks( basicShaderFrag );

	EXPECT_TRUE( Has( sPlain, "layout( location = 0 ) out vec4 color;" ) );
	EXPECT_FALSE( Has( sPlain, "normalOut" ) );
	EXPECT_FALSE( Has( sPlain, "tNormal" ) );
	EXPECT_FALSE( Has( sPlain, "location = 1" ) );
	EXPECT_TRUE( Has( sPlain, "color = textureColor * fragColor;" ) );
}

TEST( BasicSpriteShader, EverythingAboutNormalsIsInsideTheDefineBlocks )
{
	const std::string sSource{ basicShaderFrag };
	const std::string sInside = OnlyIfdefBlocks( sSource );

	// The same count outside the blocks is zero, so the plain variant cannot write a second attachment
	EXPECT_EQ( Count( sSource, "normalOut" ), Count( sInside, "normalOut" ) );
	EXPECT_GE( Count( sSource, "normalOut" ), 2u ) << "declared and written";
	EXPECT_EQ( Count( sSource, "tNormal" ), Count( sInside, "tNormal" ) );
	EXPECT_GE( Count( sSource, "tNormal" ), 2u ) << "declared and sampled";
}

TEST( BasicSpriteShader, NormalVariantWritesAttachmentOneFromUnitOne )
{
	const std::string sInside = OnlyIfdefBlocks( basicShaderFrag );

	EXPECT_TRUE( Has( sInside, "layout( location = 1 ) out vec4 normalOut;" ) );
	EXPECT_TRUE( Has( sInside, "layout( binding = 1 ) uniform sampler2D tNormal;" ) );
	// Unit 0 is the diffuse texture the batch binds, the normal map must not take it
	EXPECT_FALSE( Has( sInside, "binding = 0" ) );
}

TEST( BasicSpriteShader, NormalAlphaFollowsTheLitPixelSoTransparentPixelsHaveNoNormal )
{
	const std::string sInside = OnlyIfdefBlocks( basicShaderFrag );
	EXPECT_TRUE( Has( sInside, "normalOut = vec4( ( normal * 127.0 + 128.0 ) / 255.0, color.a );" ) );
}

TEST( BasicSpriteShader, TheVariantKeepsTheVersionLineFirst )
{
	const auto lines = Lines( WithDefine( basicShaderFrag, "USE_NORMALS" ) );

	std::vector<std::string> code;
	for ( const auto& sLine : lines )
	{
		if ( !sLine.empty() )
			code.push_back( sLine );
	}

	ASSERT_GE( code.size(), 2u );
	EXPECT_EQ( code[ 0 ], "#version 450 core" );
	EXPECT_EQ( code[ 1 ], "#define USE_NORMALS" );
}

TEST( LightShader, VertexAttributesMatchTheLightInstanceLayout )
{
	const std::string sVert{ lightShaderVert };
	EXPECT_TRUE( Has( sVert, "layout (location = 0) in vec4 aPositionRadiusFalloff;" ) );
	EXPECT_TRUE( Has( sVert, "layout (location = 1) in vec4 aColorType;" ) );
	EXPECT_TRUE( Has( sVert, "layout (location = 2) in vec4 aSpot;" ) );

	// Three vec4 values, in the order of the struct that goes to the GPU
	EXPECT_EQ( sizeof( Scion::Rendering::LightInstance ), 3u * sizeof( float ) * 4u );
	EXPECT_EQ( offsetof( Scion::Rendering::LightInstance, positionRadiusFalloff ), 0u );
	EXPECT_EQ( offsetof( Scion::Rendering::LightInstance, colorType ), 16u );
	EXPECT_EQ( offsetof( Scion::Rendering::LightInstance, spot ), 32u );
}

TEST( LightShader, HeightComesFromTheFourthSpotComponent )
{
	const std::string sVert{ lightShaderVert };
	EXPECT_TRUE( Has( sVert, "fragHeight = aSpot.w;" ) );
	EXPECT_TRUE( Has( sVert, "fragFalloff = aPositionRadiusFalloff.w;" ) );
	EXPECT_TRUE( Has( sVert, "fragType = aColorType.w;" ) );
}

TEST( LightShader, NormalMapsAreOffWhenTheUniformIsZeroOrTheLightIsOnTheGround )
{
	const std::string sFrag{ lightShaderFrag };

	EXPECT_TRUE( Has( sFrag, "uniform int uNormalMaps;" ) );
	EXPECT_TRUE( Has( sFrag, "layout( binding = 0 ) uniform sampler2D uNormals;" ) );
	EXPECT_TRUE( Has( sFrag, "if ( uNormalMaps == 0 || fragHeight <= 0.0 )" ) );
	EXPECT_TRUE( Has( sFrag, "color = vec4( fragColor * attenuation * cone * NormalFactor(), 1.0 );" ) );
}

TEST( LightShader, TheFlatNormalByteDecodesToExactlyZero )
{
	const std::string sFrag{ lightShaderFrag };

	// Byte 128 is the middle of the normal map range. rgb * 2 - 1 would leave 0.004 there.
	EXPECT_TRUE( Has( sFrag, "( sceneNormal.rgb * 255.0 - 128.0 ) / 127.0" ) );
	EXPECT_FALSE( Has( sFrag, "sceneNormal.rgb * 2.0 - 1.0" ) );

	// The default normal texture is the flat color (128, 128, 255): x and y decode to exactly 0 and z to exactly 1
	EXPECT_EQ( ( 128.f - 128.f ) / 127.f, 0.f );
	EXPECT_EQ( ( 255.f - 128.f ) / 127.f, 1.f );
}

TEST( LightShader, TransparentNormalPixelsAreSkipped )
{
	const std::string sFrag{ lightShaderFrag };
	EXPECT_TRUE( Has( sFrag, "if ( sceneNormal.a <= 0.0 )" ) );
}

TEST( LightShader, GreenIsFlippedOnceBecauseWorldYGrowsDownward )
{
	const std::string sFrag{ lightShaderFrag };
	EXPECT_EQ( Count( sFrag, "normal.y = -normal.y;" ), 1u );
}

TEST( CompositeNormalView, NormalsAreReadFromUnitTwoAndOnlyShownOnRequest )
{
	const std::string sFrag{ compositeShaderFrag };
	EXPECT_TRUE( Has( sFrag, "layout( binding = 2 ) uniform sampler2D uNormals;" ) );
	EXPECT_TRUE( Has( sFrag, "uniform int uShowNormals;" ) );
	EXPECT_TRUE( Has( sFrag, "if ( uShowNormals != 0 )" ) );
}

TEST( SpriteBatchKey, SpritesShareABatchOnlyWithTheSameDiffuseAndNormal )
{
	EXPECT_TRUE( SameSpriteBatch( 3, 7, 3, 7 ) );
	EXPECT_TRUE( SameSpriteBatch( 0, 0, 0, 0 ) );

	EXPECT_FALSE( SameSpriteBatch( 3, 7, 4, 7 ) ) << "other diffuse";
	EXPECT_FALSE( SameSpriteBatch( 3, 7, 3, 8 ) ) << "other normal map";
	EXPECT_FALSE( SameSpriteBatch( 3, 7, 4, 8 ) ) << "both other";
	EXPECT_FALSE( SameSpriteBatch( 3, 0, 3, 7 ) ) << "no normal map and a normal map";
	EXPECT_FALSE( SameSpriteBatch( 3, 7, 7, 3 ) ) << "swapped ids are not the same sprite";
}

TEST( SpriteBatchKey, IsSymmetric )
{
	for ( unsigned a = 0; a < 4; ++a )
		for ( unsigned b = 0; b < 4; ++b )
			for ( unsigned c = 0; c < 4; ++c )
				for ( unsigned d = 0; d < 4; ++d )
					EXPECT_EQ( SameSpriteBatch( a, b, c, d ), SameSpriteBatch( c, d, a, b ) );
}

TEST( SpriteBatchKey, SplitsAStreamOfSpritesAtEveryChangeOfEitherTexture )
{
	struct Sprite
	{
		unsigned texture;
		unsigned normal;
	};

	// How the batch renderer counts draw calls: a new batch starts when the key differs from the previous sprite
	const auto countBatches = []( const std::vector<Sprite>& sprites ) {
		int batches{ 0 };
		for ( std::size_t i = 0; i < sprites.size(); ++i )
		{
			if ( i == 0 ||
				 !SameSpriteBatch(
					 sprites[ i - 1 ].texture, sprites[ i - 1 ].normal, sprites[ i ].texture, sprites[ i ].normal ) )
				++batches;
		}

		return batches;
	};

	EXPECT_EQ( countBatches( {} ), 0 );
	EXPECT_EQ( countBatches( { { 1, 0 } } ), 1 );
	EXPECT_EQ( countBatches( { { 1, 0 }, { 1, 0 }, { 1, 0 } } ), 1 );
	// A lit sprite between two flat sprites of the same texture splits the batch twice
	EXPECT_EQ( countBatches( { { 1, 0 }, { 1, 0 }, { 1, 5 }, { 1, 5 }, { 1, 0 } } ), 3 );
	EXPECT_EQ( countBatches( { { 1, 0 }, { 1, 0 }, { 1, 5 }, { 1, 5 }, { 2, 5 }, { 1, 0 } } ), 4 );
	// The same texture with different normal maps never shares a draw
	EXPECT_EQ( countBatches( { { 1, 5 }, { 1, 6 }, { 1, 5 }, { 1, 6 } } ), 4 );
}
