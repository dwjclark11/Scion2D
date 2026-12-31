#include "Core/Systems/SpriteNormals.h"
#include "Core/Systems/LightingPipeline.h"
#include "Core/Resources/AssetManager.h"

#include <Rendering/Essentials/Shader.h>
#include <Rendering/Essentials/Texture.h>

namespace Scion::Core::Systems
{
bool CanDrawNormals( Scion::Resources::AssetManager& assetManager )
{
	if ( !LightingPipeline::IsProjectNormalMapsEnabled() )
		return false;

	if ( !assetManager.GetDefaultNormalTexture() )
		return false;

	// Look in the map directly, GetShader logs an error for a missing shader and this runs every frame
	const auto& shaders = assetManager.GetAllShaders();
	const auto itr = shaders.find( SPRITE_NORMALS_SHADER_NAME );

	return itr != shaders.end() && itr->second && itr->second->ShaderProgramID() != 0;
}

GLuint SpriteNormalLookup::Get( const std::string& sTextureName )
{
	if ( !m_bActive )
		return 0;

	if ( m_LastID != 0 && sTextureName == m_sLastName )
		return m_LastID;

	const auto* pNormal = m_AssetManager.ResolveNormalTexture( sTextureName );
	m_LastID = pNormal ? pNormal->GetID() : 0;
	m_sLastName = sTextureName;

	return m_LastID;
}
} // namespace Scion::Core::Systems
