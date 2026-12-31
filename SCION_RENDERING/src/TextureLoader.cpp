#include "Rendering/Essentials/TextureLoader.h"
#include "Rendering/Essentials/IconInfo.h"
#include "Rendering/Utils/GLDebugLabel.h"
#include <Logger/Logger.h>

#include <SOIL2/SOIL2.h>
#include <fstream>

namespace Scion::Rendering
{

GLuint TextureLoader::CreateRGBA8Texture( const unsigned char* pixels, int width, int height, bool bLinear,
										  GLenum wrapMode )
{
	GLuint id{ 0 };
	glCreateTextures( GL_TEXTURE_2D, 1, &id );

	glTextureStorage2D( id, 1, GL_RGBA8, width, height );

	if ( pixels )
		glTextureSubImage2D( id, 0, 0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels );

	glTextureParameteri( id, GL_TEXTURE_WRAP_S, wrapMode );
	glTextureParameteri( id, GL_TEXTURE_WRAP_T, wrapMode );
	glTextureParameteri( id, GL_TEXTURE_MAG_FILTER, bLinear ? GL_LINEAR : GL_NEAREST );
	glTextureParameteri( id, GL_TEXTURE_MIN_FILTER, bLinear ? GL_LINEAR : GL_NEAREST );

	return id;
}

bool TextureLoader::LoadTexture( const std::string& filepath, GLuint& id, int& width, int& height, bool blended )
{
	int channels = 0;

	// Always load 4 channels, the immutable texture storage is RGBA8
	unsigned char* image = SOIL_load_image( filepath.c_str(), &width, &height, &channels, SOIL_LOAD_RGBA );

	if ( !image )
	{
		SCION_ERROR( "SOIL failed to load image [{0}] -- {1}", filepath, SOIL_last_result() );
		return false;
	}

	id = CreateRGBA8Texture( image, width, height, blended );

	SOIL_free_image_data( image );

	SetGLLabel( GL_TEXTURE, id, filepath );

	return true;
}

bool TextureLoader::LoadFBTexture( GLuint& id, int width, int height )
{
	id = CreateRGBA8Texture( nullptr, width, height, false );
	SetGLLabel( GL_TEXTURE, id, "FramebufferColor" );
	return true;
}

bool TextureLoader::LoadTextureFromMemory( const unsigned char* imageData, size_t length, GLuint& id, int& width,
										   int& height, bool blended )
{
	int channels = 0;
	unsigned char* image = SOIL_load_image_from_memory(
		imageData, static_cast<int>( length ), &width, &height, &channels, SOIL_LOAD_RGBA );

	if ( !image )
	{
		SCION_ERROR( "Failed to load texture from memory." );
		return false;
	}

	id = CreateRGBA8Texture( image, width, height, blended );

	SOIL_free_image_data( image );

	SetGLLabel( GL_TEXTURE, id, "MemoryTexture" );

	return true;
}

bool TextureLoader::LoadIconTexture( const std::string& filepath, GLuint& id, int& width, int& height )
{
	std::ifstream file( filepath, std::ios::binary | std::ios::ate );

	if ( !file )
	{
		SCION_ERROR( "Failed to open ICO file: {}", filepath );
		return false;
	}

	const std::streamsize fileSize = file.tellg();
	file.seekg( 0, std::ios::beg );
	std::vector<uint8_t> fileData( fileSize );
	file.read( reinterpret_cast<char*>( fileData.data() ), fileSize );

	ICONDIR* iconDir = reinterpret_cast<ICONDIR*>( fileData.data() );
	if ( iconDir->type != 1 || iconDir->count == 0 )
	{
		SCION_ERROR( "Failed to load Icon Texture [{}]: Invalid ICO format.", filepath );
		return false;
	}

	ICONDIRENTRY* entry = reinterpret_cast<ICONDIRENTRY*>( fileData.data() + sizeof( ICONDIR ) );

	size_t offset = entry->imageOffset;
	size_t size = entry->bytesInRes;

	if ( offset + size > fileData.size() )
	{
		SCION_ERROR( "Corrupted ICO Image." );
		return false;
	}

	uint8_t* imageData = fileData.data() + offset;

	if ( IsPNG( imageData, size ) )
	{
		width = 0;
		height = 0;

		int channels = 0;
		unsigned char* image = SOIL_load_image_from_memory(
			imageData, static_cast<int>( size ), &width, &height, &channels, SOIL_LOAD_RGBA );

		if ( !image )
		{
			SCION_ERROR( "Failed to load icon. Failed to decode PNG inside of ICO." );
			return false;
		}

		id = CreateRGBA8Texture( image, width, height, true );
		SOIL_free_image_data( image );
	}
	else
	{
		BITMAPINFOHEADER* bmpHeader = reinterpret_cast<BITMAPINFOHEADER*>( imageData );

		if ( bmpHeader->bitCount != 32 )
		{
			SCION_ERROR( "Only 32-bit BMP icons or PNG icons are supported." );
			return false;
		}

		width = bmpHeader->width;
		height = bmpHeader->height / 2; // Height includes XOR + AND MASK

		size_t pixelDataSize = width * height * 4;
		uint8_t* pixelData = imageData + bmpHeader->size;

		// Convert BGRA -> RGBA and flip vertically
		std::vector<uint8_t> rgbaData( pixelDataSize );
		for ( int y = 0; y < height; ++y )
		{
			for ( int x = 0; x < width; ++x )
			{
				int srcIndex = ( ( height - 1 - y ) * width + x ) * 4;
				int dstIndex = ( y * width + x ) * 4;

				rgbaData[ dstIndex + 0 ] = pixelData[ srcIndex + 2 ]; // R
				rgbaData[ dstIndex + 1 ] = pixelData[ srcIndex + 1 ]; // R
				rgbaData[ dstIndex + 2 ] = pixelData[ srcIndex + 0 ]; // R
				rgbaData[ dstIndex + 3 ] = pixelData[ srcIndex + 3 ]; // R
			}
		}

		id = CreateRGBA8Texture( rgbaData.data(), width, height, true );
	}

	SetGLLabel( GL_TEXTURE, id, filepath );

	return true;
}

bool TextureLoader::IsPNG( const uint8_t* data, size_t size )
{
	static const uint8_t pngSig[ 8 ] = { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n' };
	return size >= 8 && std::memcmp( data, pngSig, 8 ) == 0;
}

std::unique_ptr<Texture> TextureLoader::Create( Texture::TextureType type, const std::string& texturePath,
												bool bTileset )
{
	GLuint id{ 0 };
	int width{ 0 }, height{ 0 };

	bool bLoadSuccessful{ false };
	switch ( type )
	{
	case Texture::TextureType::PIXEL: bLoadSuccessful = LoadTexture( texturePath, id, width, height, false ); break;
	case Texture::TextureType::BLENDED: bLoadSuccessful = LoadTexture( texturePath, id, width, height, true ); break;
	case Texture::TextureType::ICON: bLoadSuccessful = LoadIconTexture( texturePath, id, width, height ); break;
	default: assert( false && "The current type is not defined, Please use a defined texture type!" ); return nullptr;
	}

	return bLoadSuccessful ? std::make_unique<Texture>( id, width, height, type, texturePath, bTileset ) : nullptr;
}

std::unique_ptr<Texture> TextureLoader::Create( Texture::TextureType type, int width, int height, bool bTileset )
{
	SCION_ASSERT( type == Texture::TextureType::FRAMEBUFFER && "Must be framebuffer type" );

	if ( type != Texture::TextureType::FRAMEBUFFER )
	{
		SCION_ERROR( "Failed to create texture for frame buffer. Incorrect type passed in!" );
		return nullptr;
	}

	GLuint id{ 0 };
	if ( LoadFBTexture( id, width, height ) )
	{
		return std::make_unique<Texture>( id, width, height, type, "", bTileset );
	}

	return nullptr;
}

std::unique_ptr<Texture> TextureLoader::CreateFromMemory( const unsigned char* imageData, size_t length, bool blended,
														  bool bTileset )
{
	GLuint id{ 0 };
	int width{ 0 }, height{ 0 };

	if ( LoadTextureFromMemory( imageData, length, id, width, height, blended ) )
	{
		return std::make_unique<Texture>(
			id, width, height, blended ? Texture::TextureType::BLENDED : Texture::TextureType::PIXEL, "", bTileset );
	}

	return nullptr;
}
} // namespace Scion::Rendering
