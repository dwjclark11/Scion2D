#pragma once
#include <string>
#include <string_view>

// Pure rules for finding the normal map of a texture. No OpenGL and no asset manager, so they can be tested alone.
namespace Scion::Resources::NormalMaps
{
// The normal map of the texture "hero" is the texture "hero_n"
inline constexpr std::string_view NORMAL_SUFFIX{ "_n" };

// Engine texture, 1x1, RGBA (128, 128, 255, 255). It decodes to the flat normal (0, 0, 1).
inline constexpr const char* DEFAULT_NORMAL_NAME{ "SCION_DEFAULT_NORMAL" };

// True for a name like "hero_n". The suffix alone is not a normal map name.
[[nodiscard]] inline bool IsNormalMapName( std::string_view sName )
{
	return sName.size() > NORMAL_SUFFIX.size() && sName.ends_with( NORMAL_SUFFIX );
}

// "hero_n" gives "hero". Returns an empty view when the name is not a normal map name.
[[nodiscard]] inline std::string_view GetBaseName( std::string_view sNormalName )
{
	if ( !IsNormalMapName( sNormalName ) )
		return {};

	return sNormalName.substr( 0, sNormalName.size() - NORMAL_SUFFIX.size() );
}

// "hero" gives "hero_n". An empty name gives an empty string. So does a name that is a normal map already,
// a normal map does not have a normal map of its own.
[[nodiscard]] inline std::string GetNormalName( std::string_view sTextureName )
{
	if ( sTextureName.empty() || IsNormalMapName( sTextureName ) )
		return {};

	std::string sNormal{ sTextureName };
	sNormal += NORMAL_SUFFIX;
	return sNormal;
}

enum class NormalChoice
{
	// No normal map texture exists for the texture
	UseDefault,
	// The normal map has the same size as the diffuse texture
	UseNormalMap,
	// The normal map exists but has another size. The sprite UVs are shared, so it cannot be used.
	SizeMismatch
};

[[nodiscard]] inline NormalChoice ChooseNormal( bool bNormalExists, int diffuseWidth, int diffuseHeight,
												int normalWidth, int normalHeight )
{
	if ( !bNormalExists )
		return NormalChoice::UseDefault;

	if ( diffuseWidth != normalWidth || diffuseHeight != normalHeight )
		return NormalChoice::SizeMismatch;

	return NormalChoice::UseNormalMap;
}
} // namespace Scion::Resources::NormalMaps
