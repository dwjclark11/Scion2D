#include "editor/tools/TileTool.h"
#include "Logger/Logger.h"
#include "editor/utilities/EditorUtilities.h"
#include "Core/ECS/MainRegistry.h"
#include "Core/Resources/AssetManager.h"
#include "Core/CoreUtilities/CoreUtilities.h"
#include "Core/CoreUtilities/ProjectInfo.h"
#include "Rendering/Core/BatchRenderer.h"
#include "Rendering/Core/Camera2D.h"
#include <Rendering/Essentials/Shader.h>
#include <Rendering/Essentials/Texture.h>

#include "editor/scene/SceneObject.h"

#include "ScionUtilities/MathUtilities.h"

using namespace Scion::Core::ECS;

namespace Scion::Editor
{
uint32_t TileTool::CheckForTile( const glm::vec2& position )
{
	if ( !m_pRegistry )
		return entt::null;

	auto tileView = m_pRegistry->GetRegistry().view<TileComponent, TransformComponent>();

	for ( auto entity : tileView )
	{
		Entity tile{ m_pRegistry, entity };
		const auto& transform = tile.GetComponent<TransformComponent>();
		const auto& sprite = tile.GetComponent<SpriteComponent>();

		if ( m_pCurrentScene && m_pCurrentScene->GetMapType() == Scion::Core::EMapType::Grid )
		{
			if ( position.x >= transform.position.x &&
				 position.x < transform.position.x + sprite.width * transform.scale.x &&
				 position.y >= transform.position.y &&
				 position.y < transform.position.y + sprite.height * transform.scale.y &&
				 m_pMouseTile->sprite.layer == sprite.layer )
			{
				return static_cast<uint32_t>( entity );
			}
		}
		else // Iso Grids, we check at the center of the tile if there is an entity.
		{
			// Get the center pos of the sprite
			int spriteCenterX = transform.position.x + ( ( sprite.width * transform.scale.x ) / 2.f );
			int spriteCenterY = transform.position.y + ( ( sprite.height * transform.scale.y ) / 2.f );

			// Get the offset of the position + sprite center
			int positionOffsetX = position.x + ( ( sprite.width * transform.scale.x ) / 2.f );
			int positionOffsetY = position.y + ( ( sprite.height * transform.scale.y ) / 2.f );

			if ( positionOffsetX == spriteCenterX && positionOffsetY == spriteCenterY &&
				 m_pMouseTile->sprite.layer == sprite.layer )
			{
				return static_cast<uint32_t>( entity );
			}
		}
	}

	return entt::null;
}

Scion::Core::ECS::Entity TileTool::CreateEntity()
{
	SCION_ASSERT( m_pRegistry && "The registry must be valid to create an entity." );
	return Scion::Core::ECS::Entity{ m_pRegistry, "", "" };
}

Scion::Core::ECS::Entity TileTool::CreateEntity( uint32_t id )
{
	SCION_ASSERT( m_pRegistry && "The registry must be valid to create an entity." );
	return Scion::Core::ECS::Entity{ m_pRegistry, static_cast<entt::entity>( id ) };
}

void TileTool::DrawMouseSprite()
{
	m_pBatchRenderer->Begin();
	const auto& sprite = m_pMouseTile->sprite;
	const auto& transform = m_pMouseTile->transform;

	glm::vec4 position{ transform.position.x,
						transform.position.y,
						sprite.width * transform.scale.x,
						sprite.height * transform.scale.y };

	glm::vec4 uvs{ sprite.uvs.u, sprite.uvs.v, sprite.uvs.uvWidth, sprite.uvs.uvHeight };

	const auto pTexture = MAIN_REGISTRY().GetAssetManager().GetTexture( sprite.sTextureName );
	if ( pTexture )
		m_pBatchRenderer->AddSprite(
			position, uvs, pTexture->GetID(), Scion::Core::PREVIEW_SPRITE_LAYER, glm::mat4{ 1.f }, sprite.color );

	m_pBatchRenderer->End();
	m_pBatchRenderer->Render();
}

void TileTool::ExamineMousePosition()
{
	if ( !m_pCamera )
		return;

	const auto& mouseWorldPos = GetMouseWorldCoords();
	auto& transform = m_pMouseTile->transform;

	const float cameraScale = m_pCamera->GetScale();
	bool bIsOffset{ true };

	if ( m_bGridSnap )
	{
		if ( m_pCurrentScene->GetMapType() == Scion::Core::EMapType::Grid )
		{
			glm::vec2 mouseGrid{ mouseWorldPos.x / ( m_MouseRect.x * transform.scale.x ),
								 mouseWorldPos.y / ( m_MouseRect.y * transform.scale.y ) };

			auto scaledGridToCamX = std::floor( mouseGrid.x );
			auto scaledGridToCamY = std::floor( mouseGrid.y );
			transform.position.x = scaledGridToCamX * m_MouseRect.x * transform.scale.x;
			transform.position.y = scaledGridToCamY * m_MouseRect.y * transform.scale.y;

			m_GridCoords.x = scaledGridToCamX;
			m_GridCoords.y = scaledGridToCamY;

			SetMouseWorldCoords( transform.position );
		}
		else
		{
			const auto& canvas = m_pCurrentScene->GetCanvas();

			float doubleWidth = canvas.tileWidth * 2.f;
			float doubleWidthOver4 = doubleWidth / 4.f;
			float tileHeightOver4 = canvas.tileHeight / 4.f;

			auto [ cellX, cellY ] = Scion::Core::ConvertWorldPosToIsoCoords( mouseWorldPos, canvas );

			transform.position.x =
				( ( doubleWidthOver4 * cellX ) - ( doubleWidthOver4 * cellY ) ) * 2.f /* + canvas.offset.x*/;
			transform.position.y = ( ( tileHeightOver4 * cellX ) + ( tileHeightOver4 * cellY ) ) * 2.f;

			m_GridCoords = glm::vec2{ cellX, cellY };
			SetMouseWorldCoords( transform.position );
		}
	}
	else
	{
		transform.position = bIsOffset ? mouseWorldPos - m_MouseRect * 0.5f : mouseWorldPos;
	}
}

TileTool::TileTool()
	: AbstractTool()
	, m_MouseRect{ 16.f }
	, m_bGridSnap{ true }
	, m_pBatchRenderer{ std::make_shared<Scion::Rendering::SpriteBatchRenderer>() }
	, m_pMouseTile{ std::make_shared<Tile>() }
{
	m_GridCoords = glm::vec2{ 0.f };
}

void TileTool::Update( Scion::Core::Canvas& canvas )
{
	AbstractTool::Update( canvas );
	ExamineMousePosition();
}

void TileTool::ClearMouseTextureData()
{
	m_pMouseTile->sprite = SpriteComponent{};
}

void TileTool::LoadSpriteTextureData( const std::string& textureName )
{
	// We need to get the current sprite layer to ensure that if we change tilesets,
	// the layer we are drawing on does not reset.
	int currentLayer = m_pMouseTile->sprite.layer;

	m_pMouseTile->sprite = SpriteComponent{ .sTextureName = textureName,
											.width = m_MouseRect.x,
											.height = m_MouseRect.y,
											.color = Scion::Rendering::Color{ 255, 255, 255, 255 },
											.startX = 0,
											.startY = 0,
											.layer = currentLayer };

	auto pTexture = MAIN_REGISTRY().GetAssetManager().GetTexture( textureName );
	SCION_ASSERT( pTexture && "Texture must exist" );
	Scion::Core::GenerateUVs( m_pMouseTile->sprite, pTexture->GetWidth(), pTexture->GetHeight() );
}

const std::string& TileTool::GetSpriteTexture() const
{
	return m_pMouseTile->sprite.sTextureName;
}

void TileTool::SetSpriteUVs( int startX, int startY )
{
	m_pMouseTile->sprite.startX = startX;
	m_pMouseTile->sprite.startY = startY;
	m_pMouseTile->sprite.uvs.u = startX * m_pMouseTile->sprite.uvs.uvWidth;
	m_pMouseTile->sprite.uvs.v = startY * m_pMouseTile->sprite.uvs.uvHeight;
}

void TileTool::SetSpriteRect( const glm::vec2& spriteRect )
{
	if ( m_pMouseTile->sprite.sTextureName.empty() )
		return;

	m_MouseRect = spriteRect;
	auto& sprite = m_pMouseTile->sprite;
	sprite.width = m_MouseRect.x;
	sprite.height = m_MouseRect.y;

	auto pTexture = MAIN_REGISTRY().GetAssetManager().GetTexture( sprite.sTextureName );
	SCION_ASSERT( pTexture && "Texture Must exist." );
	Scion::Core::GenerateUVs( sprite, pTexture->GetWidth(), pTexture->GetHeight() );
}

const bool TileTool::SpriteValid() const
{
	return !m_pMouseTile->sprite.sTextureName.empty();
}

const bool TileTool::CanDrawOrCreate() const
{
	auto& pProjectInfo = MAIN_REGISTRY().GetContext<Scion::Core::ProjectInfoPtr>();

	return IsActivated() && !OutOfBounds() && IsOverTilemapWindow() && SpriteValid() && m_pCurrentScene &&
		   !pProjectInfo->GetSpriteLayers().IsEmpty();
}
} // namespace Scion::Editor
