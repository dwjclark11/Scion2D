#include "Rendering/Essentials/Texture.h"
#include <sol/sol.hpp>

namespace Scion::Rendering
{

Texture::Texture()
	: Texture( 0, 0, 0, TextureType::NONE, "", false )
{
}

Texture::Texture( GLuint id, int width, int height, TextureType type, const std::string& texturePath, bool bIsTileset )
	: m_TextureID{ id }
	, m_Width{ width }
	, m_Height{ height }
	, m_eType{ type }
	, m_sPath{ texturePath }
	, m_bTileset{ bIsTileset }
	, m_bBuiltInTexture{ false }
{
}

void Texture::Bind()
{
	glBindTexture( GL_TEXTURE_2D, m_TextureID );
}

void Texture::Unbind()
{
	glBindTexture( GL_TEXTURE_2D, 0 );
}
void Texture::Destroy()
{
	glDeleteTextures( 1, &m_TextureID );
}

void Texture::CreateLuaBind( sol::state& lua )
{
	lua.new_usertype<Texture>( "Texture",
							   sol::no_constructor,
							   "enable",
							   &Texture::Bind,
							   "disable",
							   &Texture::Unbind,
							   "width",
							   &Texture::GetWidth,
							   "height",
							   &Texture::GetHeight );
}

} // namespace Scion::Rendering
