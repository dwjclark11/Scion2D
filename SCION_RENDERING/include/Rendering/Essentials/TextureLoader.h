#pragma once
#include "Texture.h"
#include <memory>

namespace Scion::Rendering
{
class TextureLoader
{
  public:
	TextureLoader() = delete;

	/*
	 * @brief Loads a new texture into open GL and creates a new Texture object
	 * @params Takes in the type of texture to be created and a string for the filepath of the texture.
	 * @return Returns a shared_ptr<Texture> if successful, nullptr otherwise.
	 */
	static std::unique_ptr<Texture> Create( Texture::TextureType type, const std::string& texturePath,
											bool bTileset = false );
	static std::unique_ptr<Texture> Create( Texture::TextureType type, int width, int height, bool bTileset = false );

	static std::unique_ptr<Texture> CreateFromMemory( const unsigned char* imageData, size_t length,
													  bool blended = false, bool bTileset = false );

  private:
	static bool LoadTexture( const std::string& filepath, GLuint& id, int& width, int& height, bool blended = false );
	static bool LoadFBTexture( GLuint& id, int width, int height );
	static bool LoadTextureFromMemory( const unsigned char* imageData, size_t length, GLuint& id, int& width,
									   int& height, bool blended = false );

	static bool LoadIconTexture( const std::string& filepath, GLuint& id, int& width, int& height );

	// Creates an immutable single level RGBA8 texture and uploads the pixels. pixels can be null.
	static GLuint CreateRGBA8Texture( const unsigned char* pixels, int width, int height, bool bLinear,
									  GLenum wrapMode = GL_CLAMP_TO_EDGE );

	static bool IsPNG( const uint8_t* data, size_t size );
};
} // namespace Scion::Rendering
