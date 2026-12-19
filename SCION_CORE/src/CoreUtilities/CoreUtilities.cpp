#include "Core/CoreUtilities/CoreUtilities.h"
#include "Core/ECS/Components/AllComponents.h"
#include "Core/Scene/Scene.h"
#include "Core/Loaders/TilemapConversion.h"

#include "ScionUtilities/MathUtilities.h"
#include "Core/Resources/AssetManager.h"
#include "Core/ECS/Registry.h"

#include <Rendering/Essentials/Font.h>

#include <glm/gtc/matrix_transform.hpp>

using namespace Scion::Core::ECS;

namespace Scion::Core
{

bool EntityInView( const TransformComponent& transform, float entityWidth, float entityHeight,
				   const Scion::Rendering::Camera2D& camera )
{
	// --- 1. Camera AABB in world space ---
	const float invScale = 1.f / camera.GetScale();

	// Top-left of camera in world space
	const glm::vec2 cameraTopLeft = camera.GetPosition() - camera.GetScreenOffset();

	// Camera view dimensions in world space
	const float camWorldWidth = camera.GetWidth() * invScale;
	const float camWorldHeight = camera.GetHeight() * invScale;

	// Entity dimensions in world space
	const float entWorldWidth = entityWidth * transform.scale.x;
	const float entWorldHeight = entityHeight * transform.scale.y;

	// Expand camera bounds so we only cull when NO part of the entity is visible.
	// An entity is still partially visible if its far edge reaches cameraLeft, etc.
	const float cameraLeft = cameraTopLeft.x - entWorldWidth;
	const float cameraRight = cameraTopLeft.x + camWorldWidth;
	const float cameraTop = cameraTopLeft.y - entWorldHeight;
	const float cameraBottom = cameraTopLeft.y + camWorldHeight;

	// --- 2. Entity AABB in world space ---
	const float entityMinX = transform.position.x;
	const float entityMaxX = transform.position.x + entWorldWidth;
	const float entityMinY = transform.position.y;
	const float entityMaxY = transform.position.y + entWorldHeight;

	// --- 3. AABB overlap test ---
	// Cull only when the entity is FULLY outside on at least one axis.
	// Two AABBs do NOT overlap if one is entirely to the left/right/above/below the other.
	if ( entityMaxX < cameraLeft ||	 // entity entirely left of camera
		 entityMinX > cameraRight || // entity entirely right of camera
		 entityMaxY < cameraTop ||	 // entity entirely above camera
		 entityMinY > cameraBottom ) // entity entirely below camera
	{
		return false; // Fully outside, cull it
	}

	return true; // At least partially in view
}

glm::mat4 RSTModel( const TransformComponent& transform, float width, float height )
{
	glm::mat4 model{ 1.f };
	if ( transform.rotation > 0.f || transform.rotation < 0.f || transform.scale.x > 1.f || transform.scale.x < 1.f ||
		 transform.scale.y > 1.f || transform.scale.y < 1.f )
	{
		model = glm::translate( model, glm::vec3{ transform.position, 0.f } );
		model = glm::translate(
			model, glm::vec3{ ( width * transform.scale.x ) * 0.5f, ( height * transform.scale.y ) * 0.5f, 0.f } );
		model = glm::rotate( model, glm::radians( transform.rotation ), glm::vec3{ 0.f, 0.f, 1.f } );
		model = glm::translate(
			model, glm::vec3{ ( width * transform.scale.x ) * -0.5f, ( height * transform.scale.y ) * -0.5f, 0.f } );
		model = glm::scale( model, glm::vec3{ transform.scale, 1.0f } );
		model = glm::translate( model, glm::vec3{ -transform.position, 0.f } );
	}

	return model;
}

void GenerateUVs( Scion::Core::ECS::SpriteComponent& sprite, int textureWidth, int textureHeight )
{
	// Store unpadded sizes
	sprite.uvWidthUnpadded = sprite.width / static_cast<float>( textureWidth );
	sprite.uvHeightUnpadded = sprite.height / static_cast<float>( textureHeight );

	// Half a texel (in UV Space)
	sprite.texelOffsetX = 0.5f / textureWidth;
	sprite.texelOffsetY = 0.5f / textureHeight;

	// Shrink width/height by 1 texel total ( both sides )
	sprite.uvs.uvWidth = sprite.uvWidthUnpadded - sprite.texelOffsetX * 2.0f;
	sprite.uvs.uvHeight = sprite.uvHeightUnpadded - sprite.texelOffsetY * 2.0f;

	// Base UV and inset by half a text to prevent bleeding
	float u0 = sprite.startX * sprite.uvWidthUnpadded + sprite.texelOffsetX;
	float v0 = sprite.startY * sprite.uvHeightUnpadded + sprite.texelOffsetY;

	// Store the uvs
	sprite.uvs.u = u0;
	sprite.uvs.v = v0;
}

void GenerateUVsExt( Scion::Core::ECS::SpriteComponent& sprite, int textureWidth, int textureHeight, float u, float v )
{
	sprite.uvs.uvWidth = sprite.width / textureWidth;
	sprite.uvs.uvHeight = sprite.height / textureHeight;

	sprite.uvs.u = u;
	sprite.uvs.v = v;
}

std::tuple<int, int> ConvertWorldPosToIsoCoords( const glm::vec2& position, const Canvas& canvas )
{
	const auto [ cellX, cellY ] =
		Scion::Core::Loaders::IsoWorldToCell( position.x, position.y, canvas.tileWidth, canvas.tileHeight );

	return std::make_tuple( cellX, cellY );
}

std::tuple<float, float> GetTextBlockSize( const Scion::Core::ECS::TextComponent& textComp,
										   const Scion::Core::ECS::TransformComponent& transform,
										   Scion::Resources::AssetManager& assetManager )
{
	const auto& pFont = assetManager.GetFont( textComp.sFontName );
	if ( !pFont )
	{
		SCION_ERROR( "Failed to get font [{}] - Does not exist in asset manager!", textComp.sFontName );
		return std::make_tuple( -1.f, -1.f );
	}
	float fontSize = pFont->GetFontSize();
	// There is no wrap, find width, height is not needed.
	if ( textComp.wrap < 0.f || textComp.wrap < fontSize )
	{
		glm::vec2 position{ 0.f }, temp_pos{ position };
		for ( const auto& character : textComp.sTextStr )
		{
			pFont->GetNextCharPos( character, temp_pos );
		}

		const auto& paddingInfo = pFont->AveragePaddingInfo();
		return std::make_tuple(
			std::abs( ( ( position - temp_pos ).x - ( paddingInfo.paddingX * 0.5f ) ) * transform.scale.x ),
			( 1 * fontSize + ( paddingInfo.paddingY * 0.5f ) ) * transform.scale.y );
	}

	// Calculate Text boxSize
	int numRows{ 0 };
	glm::vec2 pos{ transform.position }, temp_pos{ pos };
	std::string text_holder{};

	float wrap{ textComp.wrap };

	int infiniteLoopCheck{ 0 };

	for ( int i = 0; i < textComp.sTextStr.size(); i++ )
	{
		if ( infiniteLoopCheck >= SANITY_LOOP_CHECK )
		{
			SCION_ERROR( "Failed to get Text Box size correctly. Please check you text wrap, padding, textStr, etc." );
			return std::make_tuple( -1.f, -1.f );
		}

		char character = textComp.sTextStr[ i ];

		text_holder += character;
		bool bNewLine = character == '\n';
		size_t text_size = text_holder.size();
		pFont->GetNextCharPos( character, temp_pos );

		if ( text_size > 0 && ( temp_pos.x > ( wrap + pos.x ) || character == '\0' || bNewLine ) )
		{
			if ( !bNewLine )
			{
				while ( textComp.sTextStr[ i ] != ' ' && textComp.sTextStr[ i ] != '.' &&
						textComp.sTextStr[ i ] != '!' && textComp.sTextStr[ i ] != '?' && text_size > 0 )
				{
					i--;
					text_holder.pop_back();
					text_size = text_holder.size();
					infiniteLoopCheck++;
					if ( i < 0 )
					{
						SCION_ERROR( "Text wrap is too small!" );
						return std::make_tuple( -1.f, -1.f );
					}
				}
			}
			else
			{
				text_holder.pop_back();
				text_size = text_holder.size();
			}

			if ( text_size > 0 )
			{
				if ( std::isalpha( text_holder[ 0 ] ) )
				{
					temp_pos = pos;
					text_holder.clear();
					infiniteLoopCheck = 0;
					numRows++;
				}
				else
				{
					text_holder.erase( 0, 1 );
					temp_pos.x -= fontSize;
				}
			}
		}
	}

	if ( !text_holder.empty() )
		numRows++;

	float height = numRows * fontSize;
	if ( height < fontSize )
		height = fontSize;

	const auto& paddingInfo = pFont->AveragePaddingInfo();
	return std::make_tuple( wrap - paddingInfo.paddingX * 0.5f, height + paddingInfo.paddingY * 0.5f );
}

void UpdateDirtyEntities( Scion::Core::ECS::Registry& registry )
{
	auto& reg = registry.GetRegistry();
	auto view = reg.view<ECS::TransformComponent>();
	for ( auto entity : view )
	{
		auto& transform = view.get<ECS::TransformComponent>( entity );
		if ( transform.bDirty )
		{
			transform.bDirty = false;
		}

		if ( reg.all_of<ECS::TextComponent>( entity ) )
		{
			auto& text = reg.get<ECS::TextComponent>( entity );
			text.bDirty = false;
		}
	}
}

} // namespace Scion::Core
