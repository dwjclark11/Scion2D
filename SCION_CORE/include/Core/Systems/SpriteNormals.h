#pragma once
#include <glad/glad.h>
#include <string>

namespace Scion::Resources
{
class AssetManager;
}

namespace Scion::Core::Systems
{
// Name of the sprite shader built with USE_NORMALS. Added next to "basic" at startup.
inline constexpr const char* SPRITE_NORMALS_SHADER_NAME{ "basic_normals" };

/*
 * @brief True when the Normal Maps setting is on and everything the scene pass needs exists: the default
 * normal texture and the sprite shader that writes normals. Callers pass the result as SceneLighting::bNormalMaps.
 */
[[nodiscard]] bool CanDrawNormals( Scion::Resources::AssetManager& assetManager );

/*
 * @brief Finds the normal texture ID for each sprite of one frame. Returns 0 for every sprite when it is not
 * active, so the batches carry no normal. Tiles of one sheet share a name, so the last answer is reused.
 */
class SpriteNormalLookup
{
  public:
	SpriteNormalLookup( Scion::Resources::AssetManager& assetManager, bool bActive )
		: m_AssetManager{ assetManager }
		, m_bActive{ bActive }
	{
	}

	[[nodiscard]] GLuint Get( const std::string& sTextureName );

  private:
	Scion::Resources::AssetManager& m_AssetManager;
	std::string m_sLastName;
	GLuint m_LastID{ 0 };
	bool m_bActive;
};
} // namespace Scion::Core::Systems
