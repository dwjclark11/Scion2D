#include <gtest/gtest.h>
#include "Core/Resources/NormalMapRules.h"

#include <string>
#include <vector>

using namespace Scion::Resources::NormalMaps;

TEST( NormalMapRules, NormalMapNamesEndWithTheSuffixAfterAName )
{
	EXPECT_TRUE( IsNormalMapName( "hero_n" ) );
	EXPECT_TRUE( IsNormalMapName( "a_n" ) );
	EXPECT_TRUE( IsNormalMapName( "my hero_n" ) );
	EXPECT_TRUE( IsNormalMapName( "hero_n_n" ) ) << "it ends with the suffix";

	EXPECT_FALSE( IsNormalMapName( "" ) );
	EXPECT_FALSE( IsNormalMapName( "_n" ) ) << "the suffix alone has no texture it belongs to";
	EXPECT_FALSE( IsNormalMapName( "n" ) );
	EXPECT_FALSE( IsNormalMapName( "hero" ) );
	EXPECT_FALSE( IsNormalMapName( "hero_N" ) ) << "case matters";
	EXPECT_FALSE( IsNormalMapName( "hero_nn" ) );
	EXPECT_FALSE( IsNormalMapName( "hero_n " ) );
	EXPECT_FALSE( IsNormalMapName( "hero_nx" ) );
	EXPECT_FALSE( IsNormalMapName( "_nhero" ) );
	EXPECT_FALSE( IsNormalMapName( "hero_" ) );
}

TEST( NormalMapRules, BaseNameDropsOnlyTheSuffix )
{
	EXPECT_EQ( GetBaseName( "hero_n" ), "hero" );
	EXPECT_EQ( GetBaseName( "a_n" ), "a" );
	EXPECT_EQ( GetBaseName( "hero_n_n" ), "hero_n" ) << "only one suffix comes off";
	EXPECT_EQ( GetBaseName( "my hero_n" ), "my hero" );

	EXPECT_TRUE( GetBaseName( "hero" ).empty() );
	EXPECT_TRUE( GetBaseName( "" ).empty() );
	EXPECT_TRUE( GetBaseName( "_n" ).empty() );
}

TEST( NormalMapRules, NormalNameAddsTheSuffix )
{
	EXPECT_EQ( GetNormalName( "hero" ), "hero_n" );
	EXPECT_EQ( GetNormalName( "my hero" ), "my hero_n" );
	EXPECT_EQ( GetNormalName( "n" ), "n_n" );
	EXPECT_EQ( GetNormalName( "hero_nx" ), "hero_nx_n" );
	EXPECT_EQ( GetNormalName( "_n" ), "_n_n" ) << "the suffix alone is a normal map name only with a texture before it";
}

TEST( NormalMapRules, NormalMapsAndEmptyNamesHaveNoNormalMapOfTheirOwn )
{
	EXPECT_TRUE( GetNormalName( "" ).empty() );
	EXPECT_TRUE( GetNormalName( "hero_n" ).empty() );
	EXPECT_TRUE( GetNormalName( "hero_n_n" ).empty() );
}

TEST( NormalMapRules, BaseNameAndNormalNameAreInverses )
{
	const std::vector<std::string> names{ "hero", "tree", "a", "my hero", "hero_nx", "x_y_z", "N", "_n" };
	for ( const auto& sName : names )
	{
		const std::string sNormal = GetNormalName( sName );
		ASSERT_FALSE( sNormal.empty() ) << sName;
		EXPECT_TRUE( IsNormalMapName( sNormal ) ) << sName;
		EXPECT_EQ( GetBaseName( sNormal ), sName );
	}
}

TEST( NormalMapRules, DefaultNormalIsNeverTakenForANormalMap )
{
	const std::string sDefault{ DEFAULT_NORMAL_NAME };
	EXPECT_FALSE( sDefault.empty() );
	EXPECT_FALSE( IsNormalMapName( sDefault ) );
	EXPECT_FALSE( GetNormalName( sDefault ).empty() );
}

TEST( NormalMapRules, NoNormalMapMeansTheDefaultWhateverTheSizes )
{
	EXPECT_EQ( ChooseNormal( false, 64, 64, 64, 64 ), NormalChoice::UseDefault );
	EXPECT_EQ( ChooseNormal( false, 64, 64, 1, 1 ), NormalChoice::UseDefault );
	EXPECT_EQ( ChooseNormal( false, 0, 0, 0, 0 ), NormalChoice::UseDefault );
}

TEST( NormalMapRules, SameSizeUsesTheNormalMap )
{
	EXPECT_EQ( ChooseNormal( true, 64, 64, 64, 64 ), NormalChoice::UseNormalMap );
	EXPECT_EQ( ChooseNormal( true, 256, 32, 256, 32 ), NormalChoice::UseNormalMap );
	EXPECT_EQ( ChooseNormal( true, 1, 1, 1, 1 ), NormalChoice::UseNormalMap );
}

TEST( NormalMapRules, AnyOtherSizeCannotShareTheSpriteUvs )
{
	EXPECT_EQ( ChooseNormal( true, 64, 64, 32, 64 ), NormalChoice::SizeMismatch ) << "width";
	EXPECT_EQ( ChooseNormal( true, 64, 64, 64, 32 ), NormalChoice::SizeMismatch ) << "height";
	EXPECT_EQ( ChooseNormal( true, 64, 64, 128, 128 ), NormalChoice::SizeMismatch ) << "bigger";
	EXPECT_EQ( ChooseNormal( true, 64, 32, 32, 64 ), NormalChoice::SizeMismatch ) << "same pixel count, swapped";
	EXPECT_EQ( ChooseNormal( true, 64, 64, 1, 1 ), NormalChoice::SizeMismatch ) << "a 1x1 stand in is not a map";
}
