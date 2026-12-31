#include "Core/Loaders/TilemapLoader.h"
#include "Core/ECS/Components/ComponentSerializer.h"
#include "Core/ECS/Registry.h"
#include "Core/ECS/Entity.h"
#include "Core/CoreUtilities/CoreUtilities.h"
#include "Core/ECS/MainRegistry.h"
#include "Core/Loaders/GameObjectLightConversion.h"
#include "Core/Loaders/TilemapConversion.h"
#include "Core/Resources/AssetManager.h"
#include "Core/Scene/Scene.h"
#include <Rendering/Essentials/Texture.h>
#include "ScionFilesystem/Serializers/JSONSerializer.h"
#include "Logger/Logger.h"
#include <rapidjson/error/en.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <set>
#include <string>
#include <unordered_map>

using namespace Scion::Filesystem;
using namespace Scion::Core::ECS;

namespace fs = std::filesystem;

namespace Scion::Core::Loaders
{
bool TilemapLoader::SaveTilemapJSON( Scion::Core::ECS::Registry& registry, const std::string& sTilemapFile )
{
	std::unique_ptr<JSONSerializer> pSerializer{ nullptr };

	try
	{
		pSerializer = std::make_unique<JSONSerializer>( sTilemapFile );
	}
	catch ( const std::exception& ex )
	{
		SCION_ERROR( "Failed to save tilemap [{}] - [{}]", sTilemapFile, ex.what() );
		return false;
	}

	fs::path tilemapPath{ sTilemapFile };
	if ( !fs::exists( tilemapPath ) )
	{
		SCION_ERROR( "Failed to save tilemap - Filepath does not exist [{}]", sTilemapFile );
		return false;
	}

	pSerializer->StartDocument();
	pSerializer->StartNewArray( "tilemap" );

	auto tiles = registry.GetRegistry().view<TileComponent>();

	for ( auto tile : tiles )
	{
		pSerializer->StartNewObject();
		pSerializer->StartNewObject( "components" );
		auto tileEnt{ Entity{ &registry, tile } };

		const auto& transform = tileEnt.GetComponent<TransformComponent>();
		SERIALIZE_COMPONENT( *pSerializer, transform );

		const auto& sprite = tileEnt.GetComponent<SpriteComponent>();
		SERIALIZE_COMPONENT( *pSerializer, sprite );

		if ( tileEnt.HasComponent<BoxColliderComponent>() )
		{
			const auto& boxCollider = tileEnt.GetComponent<BoxColliderComponent>();
			SERIALIZE_COMPONENT( *pSerializer, boxCollider );
		}

		if ( tileEnt.HasComponent<CircleColliderComponent>() )
		{
			const auto& circleCollider = tileEnt.GetComponent<CircleColliderComponent>();
			SERIALIZE_COMPONENT( *pSerializer, circleCollider );
		}

		if ( tileEnt.HasComponent<AnimationComponent>() )
		{
			const auto& animation = tileEnt.GetComponent<AnimationComponent>();
			SERIALIZE_COMPONENT( *pSerializer, animation );
		}

		if ( tileEnt.HasComponent<PhysicsComponent>() )
		{
			const auto& physics = tileEnt.GetComponent<PhysicsComponent>();
			SERIALIZE_COMPONENT( *pSerializer, physics );
		}

		pSerializer->EndObject(); // Components object
		pSerializer->EndObject(); // tile object
	}

	pSerializer->EndArray(); // Tilemap array
	return pSerializer->EndDocument();
}

bool TilemapLoader::LoadTilemapJSON( Scion::Core::ECS::Registry& registry, const std::string& sTilemapFile )
{
	std::ifstream mapFile;
	mapFile.open( sTilemapFile );

	if ( !mapFile.is_open() )
	{
		SCION_ERROR( "Failed to open tilemap file [{}]", sTilemapFile );
		return false;
	}

	// The tilemap file could be empty if just created
	if ( mapFile.peek() == std::ifstream::traits_type::eof() )
	{
		// If the tilemap is an empty file, return true. must not have made any
		// tiles yet.
		return true;
	}

	std::stringstream ss;
	ss << mapFile.rdbuf();
	std::string contents = ss.str();
	rapidjson::StringStream jsonStr{ contents.c_str() };

	rapidjson::Document doc;
	doc.ParseStream( jsonStr );

	if ( doc.HasParseError() || !doc.IsObject() )
	{
		SCION_ERROR( "Failed to load tilemap: File: [{}] is not valid JSON. - {} - {}",
					 sTilemapFile,
					 rapidjson::GetParseError_En( doc.GetParseError() ),
					 doc.GetErrorOffset() );
		return false;
	}

	const rapidjson::Value& tilemap = doc[ "tilemap" ];
	if ( !tilemap.IsArray() || tilemap.Size() < 1 )
	{
		SCION_WARN( "Failed to load tilemap: File: [{}] - There needs to be at least 1 tile.", sTilemapFile );
		return true;
	}

	for ( const auto& tile : tilemap.GetArray() )
	{
		Entity newTile{ &registry, "", "" };
		const auto& components = tile[ "components" ];

		// Transform
		const auto& jsonTransform = components[ "transform" ];
		auto& transform = newTile.AddComponent<TransformComponent>();
		DESERIALIZE_COMPONENT( jsonTransform, transform );

		// Sprite
		const auto& jsonSprite = components[ "sprite" ];
		auto& sprite = newTile.AddComponent<SpriteComponent>();
		DESERIALIZE_COMPONENT( jsonSprite, sprite );

		if ( components.HasMember( "boxCollider" ) )
		{
			const auto& jsonBoxCollider = components[ "boxCollider" ];
			auto& boxCollider = newTile.AddComponent<BoxColliderComponent>();
			DESERIALIZE_COMPONENT( jsonBoxCollider, boxCollider );
		}

		if ( components.HasMember( "circleCollider" ) )
		{
			const auto& jsonCircleCollider = components[ "circleCollider" ];
			auto& circleCollider = newTile.AddComponent<CircleColliderComponent>();
			DESERIALIZE_COMPONENT( jsonCircleCollider, circleCollider );
		}

		if ( components.HasMember( "animation" ) )
		{
			const auto& jsonAnimation = components[ "animation" ];
			auto& animation = newTile.AddComponent<AnimationComponent>();
			DESERIALIZE_COMPONENT( jsonAnimation, animation );
		}

		if ( components.HasMember( "physics" ) )
		{
			const auto& jsonPhysics = components[ "physics" ];
			auto& physics = newTile.AddComponent<PhysicsComponent>();
			DESERIALIZE_COMPONENT( jsonPhysics, physics );
		}

		newTile.AddComponent<TileComponent>( TileComponent{ .id = static_cast<uint32_t>( newTile.GetHandle() ) } );
	}

	mapFile.close();
	return true;
}

bool TilemapLoader::SaveObjectMapJSON( Scion::Core::ECS::Registry& registry, const std::string& sObjectMapFile )
{
	std::unique_ptr<JSONSerializer> pSerializer{ nullptr };

	try
	{
		pSerializer = std::make_unique<JSONSerializer>( sObjectMapFile );
	}
	catch ( const std::exception& ex )
	{
		SCION_ERROR( "Failed to save game objects[{}] - [{}]", sObjectMapFile, ex.what() );
		return false;
	}

	fs::path objectPath{ sObjectMapFile };
	if ( !fs::exists( objectPath ) )
	{
		SCION_ERROR( "Failed to save game objects - Filepath does not exist [{}]", sObjectMapFile );
		return false;
	}

	pSerializer->StartDocument();
	pSerializer->StartNewArray( "game_objects" );

	auto gameObjects = registry.GetRegistry().view<entt::entity>( entt::exclude<TileComponent, UneditableComponent> );

	for ( auto object : gameObjects )
	{
		pSerializer->StartNewObject();
		pSerializer->StartNewObject( "components" );
		auto objectEnt{ Entity{ &registry, object } };

		if ( const auto* id = objectEnt.TryGetComponent<Identification>() )
		{
			SERIALIZE_COMPONENT( *pSerializer, *id );
		}

		if ( const auto* transform = objectEnt.TryGetComponent<TransformComponent>() )
		{
			SERIALIZE_COMPONENT( *pSerializer, *transform );
		}

		if ( const auto* sprite = objectEnt.TryGetComponent<SpriteComponent>() )
		{
			SERIALIZE_COMPONENT( *pSerializer, *sprite );
		}

		if ( objectEnt.HasComponent<BoxColliderComponent>() )
		{
			const auto& boxCollider = objectEnt.GetComponent<BoxColliderComponent>();
			SERIALIZE_COMPONENT( *pSerializer, boxCollider );
		}

		if ( objectEnt.HasComponent<CircleColliderComponent>() )
		{
			const auto& circleCollider = objectEnt.GetComponent<CircleColliderComponent>();
			SERIALIZE_COMPONENT( *pSerializer, circleCollider );
		}

		if ( objectEnt.HasComponent<AnimationComponent>() )
		{
			const auto& animation = objectEnt.GetComponent<AnimationComponent>();
			SERIALIZE_COMPONENT( *pSerializer, animation );
		}

		if ( objectEnt.HasComponent<PhysicsComponent>() )
		{
			const auto& physics = objectEnt.GetComponent<PhysicsComponent>();
			SERIALIZE_COMPONENT( *pSerializer, physics );
		}

		if ( objectEnt.HasComponent<TextComponent>() )
		{
			const auto& text = objectEnt.GetComponent<TextComponent>();
			SERIALIZE_COMPONENT( *pSerializer, text );
		}

		if ( objectEnt.HasComponent<LightComponent>() )
		{
			const auto& light = objectEnt.GetComponent<LightComponent>();
			SERIALIZE_COMPONENT( *pSerializer, light );
		}

		if ( objectEnt.HasComponent<UIComponent>() )
		{
			const auto& ui = objectEnt.GetComponent<UIComponent>();
			SERIALIZE_COMPONENT( *pSerializer, ui );
		}

		if ( auto* relations = objectEnt.TryGetComponent<Relationship>() )
		{
			pSerializer->StartNewObject( "relationship" );
			if ( relations->parent != entt::null )
			{
				Entity parent{ &registry, relations->parent };
				pSerializer->AddKeyValuePair( "parent", parent.GetName() );
			}
			else
			{
				pSerializer->AddKeyValuePair( "parent", std::string{} );
			}

			if ( relations->nextSibling != entt::null )
			{
				Entity nextSibling{ &registry, relations->nextSibling };
				pSerializer->AddKeyValuePair( "nextSibling", nextSibling.GetName() );
			}
			else
			{
				pSerializer->AddKeyValuePair( "nextSibling", std::string{} );
			}

			if ( relations->prevSibling != entt::null )
			{
				Entity prevSibling{ &registry, relations->prevSibling };
				pSerializer->AddKeyValuePair( "prevSibling", prevSibling.GetName() );
			}
			else
			{
				pSerializer->AddKeyValuePair( "prevSibling", std::string{} );
			}

			if ( relations->firstChild != entt::null )
			{
				Entity firstChild{ &registry, relations->firstChild };
				pSerializer->AddKeyValuePair( "firstChild", firstChild.GetName() );
			}
			else
			{
				pSerializer->AddKeyValuePair( "firstChild", std::string{} );
			}
			pSerializer->EndObject(); // Relationship Object
		}

		pSerializer->EndObject(); // Components object
		pSerializer->EndObject(); // Ent GameObject object
	}

	pSerializer->EndArray(); // GameObjects array
	return pSerializer->EndDocument();
}

bool TilemapLoader::LoadObjectMapJSON( Scion::Core::ECS::Registry& registry, const std::string& sObjectMapFile )
{
	std::ifstream mapFile;
	mapFile.open( sObjectMapFile );

	if ( !mapFile.is_open() )
	{
		SCION_ERROR( "Failed to open tilemap file [{}]", sObjectMapFile );
		return false;
	}

	// The object file could be empty if just created
	if ( mapFile.peek() == std::ifstream::traits_type::eof() )
	{
		// If the object is an empty file, return true. must not have made any
		// objects yet.
		return true;
	}

	std::stringstream ss;
	ss << mapFile.rdbuf();
	std::string contents = ss.str();
	rapidjson::StringStream jsonStr{ contents.c_str() };

	rapidjson::Document doc;
	doc.ParseStream( jsonStr );

	if ( doc.HasParseError() || !doc.IsObject() )
	{
		SCION_ERROR( "Failed to load tilemap: File: [{}] is not valid JSON. - {} - {}",
					 sObjectMapFile,
					 rapidjson::GetParseError_En( doc.GetParseError() ),
					 doc.GetErrorOffset() );
		return false;
	}

	const rapidjson::Value& gameObjects = doc[ "game_objects" ];
	if ( !gameObjects.IsArray() || gameObjects.Size() < 1 )
	{
		SCION_WARN( "Failed to load Game Objects: File: [{}] - There needs to be at least 1 tile.", sObjectMapFile );
		return true;
	}

	// Map of entity to relationships
	std::map<entt::entity, SaveRelationship> mapEntityToRelationship;

	for ( const auto& object : gameObjects.GetArray() )
	{
		Entity gameObject{ &registry, "", "" };
		const auto& components = object[ "components" ];

		// Transform
		const auto& jsonTransform = components[ "transform" ];
		auto& transform = gameObject.AddComponent<TransformComponent>();
		DESERIALIZE_COMPONENT( jsonTransform, transform );

		// Sprite -- We cannot assume that all game objects have a sprite
		if ( components.HasMember( "sprite" ) )
		{
			auto& jsonSprite = components[ "sprite" ];
			auto& sprite = gameObject.AddComponent<SpriteComponent>();
			DESERIALIZE_COMPONENT( jsonSprite, sprite );
		}

		if ( components.HasMember( "boxCollider" ) )
		{
			const auto& jsonBoxCollider = components[ "boxCollider" ];
			auto& boxCollider = gameObject.AddComponent<BoxColliderComponent>();
			DESERIALIZE_COMPONENT( jsonBoxCollider, boxCollider );
		}

		if ( components.HasMember( "circleCollider" ) )
		{
			const auto& jsonCircleCollider = components[ "circleCollider" ];
			auto& circleCollider = gameObject.AddComponent<CircleColliderComponent>();
			DESERIALIZE_COMPONENT( jsonCircleCollider, circleCollider );
		}

		if ( components.HasMember( "animation" ) )
		{
			const auto& jsonAnimation = components[ "animation" ];
			auto& animation = gameObject.AddComponent<AnimationComponent>();
			DESERIALIZE_COMPONENT( jsonAnimation, animation );
		}

		if ( components.HasMember( "physics" ) )
		{
			const auto& jsonPhysics = components[ "physics" ];
			auto& physics = gameObject.AddComponent<PhysicsComponent>();
			DESERIALIZE_COMPONENT( jsonPhysics, physics );
		}

		if ( components.HasMember( "id" ) )
		{
			const auto& jsonID = components[ "id" ];
			auto& id = gameObject.GetComponent<Identification>();
			DESERIALIZE_COMPONENT( jsonID, id );
		}

		if ( components.HasMember( "text" ) )
		{
			const auto& jsonText = components[ "text" ];
			auto& text = gameObject.AddComponent<TextComponent>();
			DESERIALIZE_COMPONENT( jsonText, text );
		}

		if ( components.HasMember( "light" ) )
		{
			const auto& jsonLight = components[ "light" ];
			auto& light = gameObject.AddComponent<LightComponent>();
			DESERIALIZE_COMPONENT( jsonLight, light );
		}

		if ( components.HasMember( "ui" ) )
		{
			const auto& jsonUI = components[ "ui" ];
			auto& ui = gameObject.AddComponent<UIComponent>();
			DESERIALIZE_COMPONENT( jsonUI, ui );
		}

		if ( components.HasMember( "relationship" ) )
		{
			const rapidjson::Value& relations = components[ "relationship" ];
			SaveRelationship saveRelations{};
			saveRelations.sParent = relations[ "parent" ].GetString();
			saveRelations.sNextSibling = relations[ "nextSibling" ].GetString();
			saveRelations.sPrevSibling = relations[ "prevSibling" ].GetString();
			saveRelations.sFirstChild = relations[ "firstChild" ].GetString();

			mapEntityToRelationship.emplace( gameObject.GetHandle(), saveRelations );
		}
	}

	// The old file only has names. When a name is used more than once, the object whose own saved links point
	// back at this one is the match. If nothing matches, the first one the view gives is used, like before.
	auto ids = registry.GetRegistry().view<Identification>( entt::exclude<TileComponent> );
	std::unordered_map<std::string, std::vector<entt::entity>> byName;
	for ( auto e : ids )
	{
		byName[ ids.get<Identification>( e ).name ].push_back( e );
	}

	size_t ambiguousLinks{ 0 };
	auto findTag = [ & ]( const std::string& sTag, const std::function<bool( const SaveRelationship& )>& pointsBack ) {
		const auto itr = byName.find( sTag );
		if ( itr == byName.end() )
			return entt::entity{ entt::null };

		const auto& candidates = itr->second;
		if ( candidates.size() == 1 )
			return candidates.front();

		for ( auto candidate : candidates )
		{
			const auto relItr = mapEntityToRelationship.find( candidate );
			if ( relItr != mapEntityToRelationship.end() && pointsBack( relItr->second ) )
				return candidate;
		}

		++ambiguousLinks;
		return candidates.front();
	};

	for ( auto& [ entity, saveRelations ] : mapEntityToRelationship )
	{
		Entity ent{ &registry, entity };
		auto& relations = ent.GetComponent<Relationship>();
		const std::string sSelf = ent.GetName();

		// Find the parent
		if ( !saveRelations.sParent.empty() )
		{
			relations.parent =
				findTag( saveRelations.sParent, [ & ]( const SaveRelationship& r ) { return r.sFirstChild == sSelf; } );
		}

		// Find the nextSibling
		if ( !saveRelations.sNextSibling.empty() )
		{
			relations.nextSibling = findTag( saveRelations.sNextSibling,
											 [ & ]( const SaveRelationship& r ) { return r.sPrevSibling == sSelf; } );
		}

		// Find the prevSibling
		if ( !saveRelations.sPrevSibling.empty() )
		{
			relations.prevSibling = findTag( saveRelations.sPrevSibling,
											 [ & ]( const SaveRelationship& r ) { return r.sNextSibling == sSelf; } );
		}

		// Find the firstChild
		if ( !saveRelations.sFirstChild.empty() )
		{
			relations.firstChild =
				findTag( saveRelations.sFirstChild, [ & ]( const SaveRelationship& r ) { return r.sParent == sSelf; } );
		}
	}

	if ( ambiguousLinks > 0 )
	{
		SCION_WARN( "Game objects [{}]: {} parent or sibling links point to a name that more than one object has, "
					"and could not be matched. The first object with that name was used.",
					sObjectMapFile,
					ambiguousLinks );
	}

	// The old file stored the UVs. They are rebuilt from the texture, like they are for a .sgo file.
	RebuildGameObjectUVs( registry, true );

	mapFile.close();
	return true;
}

namespace
{
const Scion::Rendering::Texture* FindTexture( const std::string& sTextureName )
{
	const auto& textures = ASSET_MANAGER().GetAllTextures();
	auto it = textures.find( sTextureName );
	return it == textures.end() ? nullptr : it->second.get();
}

/*
 * The UV of the first frame. The sprite of an animated tile holds the UV of whatever frame it was on, and tiles that
 * were out of the camera keep an old one, so the live UV cannot be used or the palette would fill with copies.
 */
void SetFirstFrameUVs( const SpriteComponent& sprite, TilePaletteEntry& entry, size_t& noBaseCount )
{
	if ( sprite.uvWidthUnpadded > 0.f && sprite.uvHeightUnpadded > 0.f )
	{
		entry.u = sprite.startX * sprite.uvWidthUnpadded + sprite.texelOffsetX;
		entry.v = sprite.startY * sprite.uvHeightUnpadded + sprite.texelOffsetY;
		return;
	}

	const auto* pTexture = FindTexture( sprite.sTextureName );
	if ( pTexture && pTexture->GetWidth() > 0 && pTexture->GetHeight() > 0 )
	{
		const float texWidth = static_cast<float>( pTexture->GetWidth() );
		const float texHeight = static_cast<float>( pTexture->GetHeight() );
		const float uvWidth = sprite.width / texWidth;
		const float uvHeight = sprite.height / texHeight;
		const float texelX = 0.5f / texWidth;
		const float texelY = 0.5f / texHeight;

		entry.u = sprite.startX * uvWidth + texelX;
		entry.v = sprite.startY * uvHeight + texelY;
		entry.uvWidth = uvWidth - texelX * 2.f;
		entry.uvHeight = uvHeight - texelY * 2.f;
		return;
	}

	++noBaseCount;
}

/* What BuildEntities copies for every tile that uses one palette entry. */
struct TileTemplate
{
	TransformComponent transform{};
	SpriteComponent sprite{};
	bool bAnimated{ false };
	AnimationComponent animation{};
};
} // namespace

TilemapData TilemapLoader::CollectTilemapData( Scion::Core::ECS::Registry& registry, const Scion::Core::Canvas& canvas,
											   Scion::Core::EMapType eMapType, TileCollectStats* pStats )
{
	const bool bIso = eMapType == Scion::Core::EMapType::IsoGrid;
	const auto tileWidth = static_cast<uint16_t>( std::clamp( canvas.tileWidth, 1, 0xFFFF ) );
	const auto tileHeight = static_cast<uint16_t>( std::clamp( canvas.tileHeight, 1, 0xFFFF ) );

	auto view = registry.GetRegistry().view<TileComponent, TransformComponent, SpriteComponent>();

	std::vector<TileSample> samples;
	samples.reserve( view.size_hint() );

	size_t droppedAnimations{ 0 };
	size_t animationsWithoutBase{ 0 };

	for ( auto entity : view )
	{
		const auto& transform = view.get<TransformComponent>( entity );
		const auto& sprite = view.get<SpriteComponent>( entity );

		TileSample sample{};
		sample.layer = sprite.layer;
		sample.x = transform.position.x;
		sample.y = transform.position.y;
		sample.isoCellX = sprite.isoCellX;
		sample.isoCellY = sprite.isoCellY;

		auto& entry = sample.entry;
		entry.sTexture = sprite.sTextureName;
		entry.width = sprite.width;
		entry.height = sprite.height;
		entry.startX = sprite.startX;
		entry.startY = sprite.startY;
		entry.u = sprite.uvs.u;
		entry.v = sprite.uvs.v;
		entry.uvWidth = sprite.uvs.uvWidth;
		entry.uvHeight = sprite.uvs.uvHeight;
		entry.scaleX = transform.scale.x;
		entry.scaleY = transform.scale.y;
		entry.rotation = transform.rotation;
		entry.color = PackColor( sprite.color.r, sprite.color.g, sprite.color.b, sprite.color.a );
		entry.bHidden = sprite.bHidden;
		entry.bIsoMetric = sprite.bIsoMetric;
		entry.bFlipX = sprite.bFlipX;
		entry.bFlipY = sprite.bFlipY;

		if ( const auto* pAnimation = registry.GetRegistry().try_get<AnimationComponent>( entity ) )
		{
			// A tile with no frames or no speed never moves, so it is saved as a still tile.
			if ( pAnimation->numFrames >= 1 && pAnimation->frameRate >= 1 )
			{
				entry.animation =
					TileAnimation{ .numFrames = static_cast<uint16_t>( std::min( pAnimation->numFrames, 0xFFFF ) ),
								   .frameRate = static_cast<uint16_t>( std::min( pAnimation->frameRate, 0xFFFF ) ),
								   .bVertical = pAnimation->bVertical,
								   .bLooped = pAnimation->bLooped };

				SetFirstFrameUVs( sprite, entry, animationsWithoutBase );
			}
			else
			{
				++droppedAnimations;
			}
		}

		samples.push_back( std::move( sample ) );
	}

	TileCollectStats stats{};
	auto data = CollectTiles( samples, tileWidth, tileHeight, bIso, TilemapFile::DEFAULT_CHUNK_SIZE, &stats );

	if ( stats.tilesSkipped > 0 )
	{
		SCION_ERROR( "Tilemap save: [{}] tiles have a position that is not a number and were not saved.",
					 stats.tilesSkipped );
	}

	if ( droppedAnimations > 0 )
	{
		SCION_WARN( "Tilemap save: [{}] tiles have an animation with no frames or no frame rate. Saved as still tiles.",
					droppedAnimations );
	}

	if ( animationsWithoutBase > 0 )
	{
		SCION_WARN( "Tilemap save: [{}] animated tiles have no texture to find their first frame. Saved with their "
					"current UVs.",
					animationsWithoutBase );
	}

	if ( pStats )
		*pStats = stats;

	return data;
}

size_t TilemapLoader::BuildEntities( Scion::Core::ECS::Registry& registry, const TilemapData& data )
{
	const auto tiles = ExpandTiles( data );
	if ( tiles.empty() )
		return 0;

	// Only the entries that a tile uses are set up, and each texture is looked up and reported once.
	std::vector<TileTemplate> templates( data.palette.size() );
	std::vector<bool> built( data.palette.size(), false );
	std::unordered_map<std::string, const Scion::Rendering::Texture*> textures;

	const int startTime = static_cast<int>( SDL_GetTicks() );

	for ( const auto& tile : tiles )
	{
		const size_t index = tile.paletteIndex - 1;
		if ( built[ index ] )
			continue;

		built[ index ] = true;
		const auto& entry = data.palette[ index ];
		auto& tileTemplate = templates[ index ];

		tileTemplate.transform.scale = glm::vec2{ entry.scaleX, entry.scaleY };
		tileTemplate.transform.rotation = entry.rotation;

		auto& sprite = tileTemplate.sprite;
		sprite.sTextureName = entry.sTexture;
		sprite.width = entry.width;
		sprite.height = entry.height;
		sprite.startX = entry.startX;
		sprite.startY = entry.startY;
		sprite.uvs = UVs{ .u = entry.u, .v = entry.v, .uvWidth = entry.uvWidth, .uvHeight = entry.uvHeight };
		UnpackColor( entry.color, sprite.color.r, sprite.color.g, sprite.color.b, sprite.color.a );
		sprite.bHidden = entry.bHidden;
		sprite.bIsoMetric = entry.bIsoMetric;
		sprite.bFlipX = entry.bFlipX;
		sprite.bFlipY = entry.bFlipY;

		auto textureIt = textures.find( entry.sTexture );
		if ( textureIt == textures.end() )
		{
			const auto* pTexture = FindTexture( entry.sTexture );
			if ( !pTexture )
			{
				SCION_ERROR( "Tilemap load: texture [{}] does not exist. The tiles that use it are still created.",
							 entry.sTexture );
			}

			textureIt = textures.emplace( entry.sTexture, pTexture ).first;
		}

		if ( entry.animation.has_value() )
		{
			tileTemplate.bAnimated = true;
			auto& animation = tileTemplate.animation;
			animation.numFrames = entry.animation->numFrames;
			animation.frameRate = entry.animation->frameRate;
			animation.bVertical = entry.animation->bVertical;
			animation.bLooped = entry.animation->bLooped;
			animation.currentFrame = 0;
			animation.startTime = startTime;

			// The animation system moves the UVs with these, and they are not in the file.
			if ( const auto* pTexture = textureIt->second;
				 pTexture && pTexture->GetWidth() > 0 && pTexture->GetHeight() > 0 )
			{
				const float texWidth = static_cast<float>( pTexture->GetWidth() );
				const float texHeight = static_cast<float>( pTexture->GetHeight() );
				sprite.uvWidthUnpadded = sprite.width / texWidth;
				sprite.uvHeightUnpadded = sprite.height / texHeight;
				sprite.texelOffsetX = 0.5f / texWidth;
				sprite.texelOffsetY = 0.5f / texHeight;
			}
		}
	}

	for ( const auto& tile : tiles )
	{
		const auto& tileTemplate = templates[ tile.paletteIndex - 1 ];

		Entity newTile{ &registry, "", "" };

		auto transform = tileTemplate.transform;
		transform.position = glm::vec2{ tile.x, tile.y };
		newTile.AddComponent<TransformComponent>( transform );

		auto sprite = tileTemplate.sprite;
		sprite.layer = tile.layer;
		if ( data.bIsometric && sprite.bIsoMetric )
		{
			sprite.isoCellX = tile.isoCellX;
			sprite.isoCellY = tile.isoCellY;
		}
		newTile.AddComponent<SpriteComponent>( sprite );

		if ( tileTemplate.bAnimated )
		{
			newTile.AddComponent<AnimationComponent>( tileTemplate.animation );
		}

		newTile.AddComponent<TileComponent>( TileComponent{ .id = static_cast<uint32_t>( newTile.GetHandle() ) } );
	}

	return tiles.size();
}

std::string TilemapLoader::GetPackagedTilemapName( const std::string& sSceneName )
{
	return sSceneName + "_tilemap.stm";
}

std::string TilemapLoader::GetPackagedTilemapPath( const std::string& sSceneName )
{
	return ( fs::path{ PACKAGED_TILEMAP_FOLDER } / GetPackagedTilemapName( sSceneName ) ).string();
}

std::string TilemapLoader::GetPackagedObjectName( const std::string& sSceneName )
{
	return sSceneName + "_objects.sgo";
}

std::string TilemapLoader::GetPackagedObjectPath( const std::string& sSceneName )
{
	return ( fs::path{ PACKAGED_OBJECT_FOLDER } / GetPackagedObjectName( sSceneName ) ).string();
}

bool TilemapLoader::IsStmFile( const std::string& sTilemapFile )
{
	std::string sExtension = fs::path{ sTilemapFile }.extension().string();
	std::transform( sExtension.begin(), sExtension.end(), sExtension.begin(), []( unsigned char c ) {
		return static_cast<char>( std::tolower( c ) );
	} );

	return sExtension == ".stm";
}

bool TilemapLoader::SaveTilemapStm( Scion::Core::ECS::Registry& registry, const std::string& sTilemapFile,
									const Scion::Core::Canvas& canvas, Scion::Core::EMapType eMapType,
									TileCollectStats* pStats )
{
	TileCollectStats stats{};
	const auto data = CollectTilemapData( registry, canvas, eMapType, &stats );

	TilemapFileDiagnostics diag{};
	if ( !TilemapFile::Write( data, fs::path{ sTilemapFile }, &diag ) )
	{
		SCION_ERROR( "Failed to save tilemap [{}] - {}", sTilemapFile, diag.sError );
		return false;
	}

	for ( const auto& sWarning : diag.warnings )
	{
		SCION_WARN( "Tilemap [{}] - {}", sTilemapFile, sWarning );
	}

	if ( pStats )
		*pStats = stats;

	return true;
}

bool TilemapLoader::LoadTilemapStm( Scion::Core::ECS::Registry& registry, const std::string& sTilemapFile )
{
	TilemapFileDiagnostics diag{};
	auto data = TilemapFile::Read( fs::path{ sTilemapFile }, &diag );
	if ( !data )
	{
		SCION_ERROR( "Failed to load tilemap [{}] - {}", sTilemapFile, diag.sError );
		return false;
	}

	for ( const auto& sWarning : diag.warnings )
	{
		SCION_WARN( "Tilemap [{}] - {}", sTilemapFile, sWarning );
	}

	BuildEntities( registry, *data );
	return true;
}

bool TilemapLoader::SaveTilemapFile( Scion::Core::ECS::Registry& registry, const std::string& sTilemapFile,
									 const Scion::Core::Canvas& canvas, Scion::Core::EMapType eMapType )
{
	if ( IsStmFile( sTilemapFile ) )
		return SaveTilemapStm( registry, sTilemapFile, canvas, eMapType );

	return SaveTilemapJSON( registry, sTilemapFile );
}

bool TilemapLoader::LoadTilemapFile( Scion::Core::ECS::Registry& registry, const std::string& sTilemapFile )
{
	if ( IsStmFile( sTilemapFile ) )
		return LoadTilemapStm( registry, sTilemapFile );

	return LoadTilemapJSON( registry, sTilemapFile );
}

size_t TilemapLoader::CountLegacyColliderTiles( Scion::Core::ECS::Registry& registry )
{
	auto& reg = registry.GetRegistry();

	size_t count{ 0 };
	for ( auto entity : reg.view<TileComponent>() )
	{
		if ( reg.all_of<BoxColliderComponent>( entity ) || reg.all_of<CircleColliderComponent>( entity ) ||
			 reg.all_of<PhysicsComponent>( entity ) )
		{
			++count;
		}
	}

	return count;
}

LegacyColliderResult TilemapLoader::ConvertLegacyTileColliders(
	Scion::Core::ECS::Registry& registry, bool bConvert, const std::function<bool( const std::string& )>& isNameTaken )
{
	auto& reg = registry.GetRegistry();

	// Collected first, because creating game objects changes the registry.
	std::vector<entt::entity> tiles;
	for ( auto entity : reg.view<TileComponent>() )
	{
		if ( reg.all_of<BoxColliderComponent>( entity ) || reg.all_of<CircleColliderComponent>( entity ) ||
			 reg.all_of<PhysicsComponent>( entity ) )
		{
			tiles.push_back( entity );
		}
	}

	std::sort( tiles.begin(), tiles.end() );

	LegacyColliderResult result{};
	result.tilesWithColliders = tiles.size();

	size_t nextNumber{ 1 };
	for ( auto tile : tiles )
	{
		if ( bConvert )
		{
			std::string sName;
			do
			{
				sName = "TileCollider_" + std::to_string( nextNumber++ );
			} while ( isNameTaken && isNameTaken( sName ) );

			Entity object{ &registry, sName, LEGACY_TILE_COLLIDER_GROUP };

			if ( const auto* pTransform = reg.try_get<TransformComponent>( tile ) )
			{
				auto& transform = object.AddComponent<TransformComponent>( *pTransform );
				transform.bDirty = true;
			}
			else
			{
				object.AddComponent<TransformComponent>();
			}

			if ( const auto* pBox = reg.try_get<BoxColliderComponent>( tile ) )
				object.AddComponent<BoxColliderComponent>( *pBox );

			if ( const auto* pCircle = reg.try_get<CircleColliderComponent>( tile ) )
				object.AddComponent<CircleColliderComponent>( *pCircle );

			if ( const auto* pPhysics = reg.try_get<PhysicsComponent>( tile ) )
				object.AddComponent<PhysicsComponent>( *pPhysics );

			result.objects.emplace_back( sName, object.GetHandle() );
		}

		reg.remove<BoxColliderComponent>( tile );
		reg.remove<CircleColliderComponent>( tile );
		reg.remove<PhysicsComponent>( tile );
	}

	return result;
}

namespace
{
constexpr float UV_DIFFERENCE_LIMIT{ 0.00001f };
constexpr size_t MAX_UV_WARNINGS{ 10 };

/* Same math as every other place that makes sprite UVs, so there is one answer for a sprite. */
bool ApplySpriteUVs( SpriteComponent& sprite )
{
	const auto* pTexture = FindTexture( sprite.sTextureName );
	if ( !pTexture || pTexture->GetWidth() <= 0 || pTexture->GetHeight() <= 0 )
		return false;

	GenerateUVs( sprite, pTexture->GetWidth(), pTexture->GetHeight() );
	return true;
}

bool UVsDiffer( const UVs& a, const UVs& b )
{
	return std::abs( a.u - b.u ) > UV_DIFFERENCE_LIMIT || std::abs( a.v - b.v ) > UV_DIFFERENCE_LIMIT ||
		   std::abs( a.uvWidth - b.uvWidth ) > UV_DIFFERENCE_LIMIT ||
		   std::abs( a.uvHeight - b.uvHeight ) > UV_DIFFERENCE_LIMIT;
}

uint16_t ClampToU16( int value )
{
	return static_cast<uint16_t>( std::clamp( value, 0, 0xFFFF ) );
}

GameObjectRecord CollectRecord( entt::registry& reg, entt::entity entity,
								const std::unordered_map<entt::entity, uint32_t>& indexOf )
{
	GameObjectRecord record{};

	if ( const auto* pId = reg.try_get<Identification>( entity ) )
		record.id = GameObjectId{ pId->name, pId->group };

	const auto* pRelationship = reg.try_get<Relationship>( entity );
	auto linkOf = [ & ]( entt::entity other ) -> uint32_t {
		if ( other == entt::null )
			return GAME_OBJECT_NO_LINK;

		const auto it = indexOf.find( other );
		return it == indexOf.end() ? GAME_OBJECT_NO_LINK : it->second;
	};

	GameObjectRelationship relationship{};
	if ( pRelationship )
	{
		relationship.parent = linkOf( pRelationship->parent );
		relationship.nextSibling = linkOf( pRelationship->nextSibling );
		relationship.prevSibling = linkOf( pRelationship->prevSibling );
		relationship.firstChild = linkOf( pRelationship->firstChild );
	}

	const bool bAnyLink =
		relationship.parent != GAME_OBJECT_NO_LINK || relationship.nextSibling != GAME_OBJECT_NO_LINK ||
		relationship.prevSibling != GAME_OBJECT_NO_LINK || relationship.firstChild != GAME_OBJECT_NO_LINK;
	if ( bAnyLink )
		record.relationship = relationship;

	if ( const auto* pTransform = reg.try_get<TransformComponent>( entity ) )
	{
		GameObjectTransform transform{};
		transform.positionX = pTransform->position.x;
		transform.positionY = pTransform->position.y;
		transform.scaleX = pTransform->scale.x;
		transform.scaleY = pTransform->scale.y;
		transform.rotation = pTransform->rotation;
		transform.bHasLocal = relationship.parent != GAME_OBJECT_NO_LINK;
		if ( transform.bHasLocal )
		{
			transform.localPositionX = pTransform->localPosition.x;
			transform.localPositionY = pTransform->localPosition.y;
			transform.localRotation = pTransform->localRotation;
		}

		record.transform = transform;
	}

	if ( const auto* pSprite = reg.try_get<SpriteComponent>( entity ) )
	{
		GameObjectSprite sprite{};
		sprite.sTexture = pSprite->sTextureName;
		sprite.width = pSprite->width;
		sprite.height = pSprite->height;
		sprite.startX = pSprite->startX;
		sprite.startY = pSprite->startY;
		sprite.layer = pSprite->layer;
		sprite.color = PackColor( pSprite->color.r, pSprite->color.g, pSprite->color.b, pSprite->color.a );
		sprite.bHidden = pSprite->bHidden;
		sprite.bIsoMetric = pSprite->bIsoMetric;
		sprite.bFlipX = pSprite->bFlipX;
		sprite.bFlipY = pSprite->bFlipY;
		sprite.isoCellX = pSprite->isoCellX;
		sprite.isoCellY = pSprite->isoCellY;
		record.sprite = std::move( sprite );
	}

	if ( const auto* pBox = reg.try_get<BoxColliderComponent>( entity ) )
		record.boxCollider = GameObjectBoxCollider{ pBox->width, pBox->height, pBox->offset.x, pBox->offset.y };

	if ( const auto* pCircle = reg.try_get<CircleColliderComponent>( entity ) )
		record.circleCollider = GameObjectCircleCollider{ pCircle->radius, pCircle->offset.x, pCircle->offset.y };

	if ( const auto* pAnimation = reg.try_get<AnimationComponent>( entity ) )
	{
		record.animation = GameObjectAnimation{ ClampToU16( pAnimation->numFrames ),
												ClampToU16( pAnimation->frameRate ),
												pAnimation->bVertical,
												pAnimation->bLooped };
	}

	if ( const auto* pPhysics = reg.try_get<PhysicsComponent>( entity ) )
	{
		const auto& a = pPhysics->GetAttributes();
		GameObjectPhysics physics{};
		physics.bodyType = static_cast<uint8_t>( a.eType );
		physics.density = a.density;
		physics.friction = a.friction;
		physics.restitution = a.restitution;
		physics.restitutionThreshold = a.restitutionThreshold;
		physics.radius = a.radius;
		physics.gravityScale = a.gravityScale;
		physics.bCircle = a.bCircle;
		physics.bBoxShape = a.bBoxShape;
		physics.bFixedRotation = a.bFixedRotation;
		physics.bIsSensor = a.bIsSensor;
		physics.bIsBullet = a.bIsBullet;
		physics.bUseFilters = a.bUseFilters;
		physics.filterCategory = a.filterCategory;
		physics.filterMask = a.filterMask;
		physics.groupIndex = a.groupIndex;
		physics.bCapsule = a.bCapsule;
		physics.capsuleHalfLength = a.capsuleHalfLength;
		physics.points.reserve( a.points.size() * 2 );
		for ( const auto& point : a.points )
		{
			physics.points.push_back( point.x );
			physics.points.push_back( point.y );
		}
		physics.cornerRadius = a.cornerRadius;
		physics.bChain = a.bChain;
		physics.bChainLoop = a.bChainLoop;
		physics.linearDamping = a.linearDamping;
		physics.angularDamping = a.angularDamping;
		physics.angle = a.angle;
		physics.sTag = a.objectData.tag;
		physics.sObjectGroup = a.objectData.group;
		physics.bCollider = a.objectData.bCollider;
		physics.bTrigger = a.objectData.bTrigger;
		physics.bIsFriendly = a.objectData.bIsFriendly;
		record.physics = std::move( physics );
	}

	if ( const auto* pText = reg.try_get<TextComponent>( entity ) )
	{
		GameObjectText text{};
		text.sText = pText->sTextStr;
		text.sFontName = pText->sFontName;
		text.padding = pText->padding;
		text.wrap = pText->wrap;
		text.bHidden = pText->bHidden;
		text.color = PackColor( pText->color.r, pText->color.g, pText->color.b, pText->color.a );
		record.text = std::move( text );
	}

	if ( const auto* pLight = reg.try_get<LightComponent>( entity ) )
	{
		bool bClamped{ false };
		record.light = LightToRecord( *pLight, &bClamped );
		if ( bClamped )
			SCION_WARN( "Game object save: a light had values that were out of range. They were clamped." );
	}

	record.bHasUI = reg.all_of<UIComponent>( entity );
	return record;
}
} // namespace

bool TilemapLoader::IsSgoFile( const std::string& sObjectFile )
{
	std::string sExtension = fs::path{ sObjectFile }.extension().string();
	std::transform( sExtension.begin(), sExtension.end(), sExtension.begin(), []( unsigned char c ) {
		return static_cast<char>( std::tolower( c ) );
	} );

	return sExtension == ".sgo";
}

GameObjectData TilemapLoader::CollectGameObjectData( Scion::Core::ECS::Registry& registry )
{
	auto& reg = registry.GetRegistry();
	auto view = reg.view<entt::entity>( entt::exclude<TileComponent, UneditableComponent> );

	std::vector<entt::entity> entities;
	for ( auto entity : view )
		entities.push_back( entity );

	// A view gives the newest entity first. The file lists objects in creation order, so a save and a load
	// do not flip the order of the objects every time.
	std::reverse( entities.begin(), entities.end() );
	std::unordered_map<entt::entity, uint32_t> indexOf;
	indexOf.reserve( entities.size() );
	for ( uint32_t i = 0; i < entities.size(); ++i )
		indexOf.emplace( entities[ i ], i );

	GameObjectData data{};
	data.objects.reserve( entities.size() );
	for ( auto entity : entities )
		data.objects.push_back( CollectRecord( reg, entity, indexOf ) );

	return data;
}

size_t TilemapLoader::BuildGameObjects( Scion::Core::ECS::Registry& registry, const GameObjectData& data,
										GameObjectBuildStats* pStats )
{
	auto& reg = registry.GetRegistry();

	std::vector<entt::entity> created;
	created.reserve( data.objects.size() );
	std::set<std::string> missingTextures;
	GameObjectBuildStats stats{};

	for ( const auto& record : data.objects )
	{
		const std::string sName = record.id ? record.id->sName : std::string{ "GameObject" };
		const std::string sGroup = record.id ? record.id->sGroup : std::string{};
		Entity object{ &registry, sName, sGroup };
		created.push_back( object.GetHandle() );

		if ( record.transform )
		{
			const auto& t = *record.transform;
			auto& transform = object.AddComponent<TransformComponent>();
			transform.position = glm::vec2{ t.positionX, t.positionY };
			transform.scale = glm::vec2{ t.scaleX, t.scaleY };
			transform.rotation = t.rotation;
			if ( t.bHasLocal )
			{
				transform.localPosition = glm::vec2{ t.localPositionX, t.localPositionY };
				transform.localRotation = t.localRotation;
			}
		}

		if ( record.sprite )
		{
			const auto& s = *record.sprite;
			auto& sprite = object.AddComponent<SpriteComponent>();
			sprite.sTextureName = s.sTexture;
			sprite.width = s.width;
			sprite.height = s.height;
			sprite.startX = s.startX;
			sprite.startY = s.startY;
			sprite.layer = s.layer;
			UnpackColor( s.color, sprite.color.r, sprite.color.g, sprite.color.b, sprite.color.a );
			sprite.bHidden = s.bHidden;
			sprite.bIsoMetric = s.bIsoMetric;
			sprite.bFlipX = s.bFlipX;
			sprite.bFlipY = s.bFlipY;
			sprite.isoCellX = s.isoCellX;
			sprite.isoCellY = s.isoCellY;

			if ( !s.sTexture.empty() && !ApplySpriteUVs( sprite ) )
			{
				missingTextures.insert( s.sTexture );
				++stats.spritesWithMissingTexture;
			}
		}

		if ( record.boxCollider )
		{
			auto& box = object.AddComponent<BoxColliderComponent>();
			box.width = record.boxCollider->width;
			box.height = record.boxCollider->height;
			box.offset = glm::vec2{ record.boxCollider->offsetX, record.boxCollider->offsetY };
		}

		if ( record.circleCollider )
		{
			auto& circle = object.AddComponent<CircleColliderComponent>();
			circle.radius = record.circleCollider->radius;
			circle.offset = glm::vec2{ record.circleCollider->offsetX, record.circleCollider->offsetY };
		}

		if ( record.animation )
		{
			auto& animation = object.AddComponent<AnimationComponent>();
			animation.numFrames = record.animation->numFrames;
			animation.frameRate = record.animation->frameRate;
			animation.bVertical = record.animation->bVertical;
			animation.bLooped = record.animation->bLooped;
		}

		if ( record.physics )
		{
			const auto& p = *record.physics;
			auto& physics = object.AddComponent<PhysicsComponent>();
			auto& a = physics.GetChangableAttributes();
			a.eType = static_cast<Scion::Physics::RigidBodyType>( p.bodyType );
			a.density = p.density;
			a.friction = p.friction;
			a.restitution = p.restitution;
			a.restitutionThreshold = p.restitutionThreshold;
			a.radius = p.radius;
			a.gravityScale = p.gravityScale;
			a.bCircle = p.bCircle;
			a.bBoxShape = p.bBoxShape;
			a.bFixedRotation = p.bFixedRotation;
			a.bIsSensor = p.bIsSensor;
			a.bIsBullet = p.bIsBullet;
			a.bUseFilters = p.bUseFilters;
			a.filterCategory = p.filterCategory;
			a.filterMask = p.filterMask;
			a.groupIndex = p.groupIndex;
			a.bCapsule = p.bCapsule;
			a.capsuleHalfLength = p.capsuleHalfLength;
			a.points.resize( p.points.size() / 2 );
			for ( size_t i = 0; i < a.points.size(); ++i )
				a.points[ i ] = glm::vec2{ p.points[ i * 2 ], p.points[ i * 2 + 1 ] };
			a.cornerRadius = p.cornerRadius;
			a.bChain = p.bChain;
			a.bChainLoop = p.bChainLoop;
			a.linearDamping = p.linearDamping;
			a.angularDamping = p.angularDamping;
			a.angle = p.angle;
			a.objectData.tag = p.sTag;
			a.objectData.group = p.sObjectGroup;
			a.objectData.bCollider = p.bCollider;
			a.objectData.bTrigger = p.bTrigger;
			a.objectData.bIsFriendly = p.bIsFriendly;
		}

		if ( record.text )
		{
			const auto& t = *record.text;
			auto& text = object.AddComponent<TextComponent>();
			text.sTextStr = t.sText;
			text.sFontName = t.sFontName;
			text.padding = t.padding;
			text.wrap = t.wrap;
			text.bHidden = t.bHidden;
			UnpackColor( t.color, text.color.r, text.color.g, text.color.b, text.color.a );
		}

		if ( record.light )
			object.AddComponent<LightComponent>( LightFromRecord( *record.light ) );

		if ( record.bHasUI )
			object.AddComponent<UIComponent>();
	}

	auto entityOf = [ & ]( uint32_t index ) {
		return index == GAME_OBJECT_NO_LINK || index >= created.size() ? entt::entity{ entt::null } : created[ index ];
	};

	for ( size_t i = 0; i < data.objects.size(); ++i )
	{
		if ( !data.objects[ i ].relationship )
			continue;

		const auto& link = *data.objects[ i ].relationship;
		auto& relationship = reg.get<Relationship>( created[ i ] );
		relationship.parent = entityOf( link.parent );
		relationship.nextSibling = entityOf( link.nextSibling );
		relationship.prevSibling = entityOf( link.prevSibling );
		relationship.firstChild = entityOf( link.firstChild );
	}

	for ( const auto& sTexture : missingTextures )
	{
		SCION_ERROR( "Game object load: texture [{}] does not exist. The sprites that use it are still created.",
					 sTexture );
	}

	stats.objects = created.size();
	if ( pStats )
		*pStats = stats;

	return created.size();
}

bool TilemapLoader::SaveGameObjectsSgo( Scion::Core::ECS::Registry& registry, const std::string& sObjectFile )
{
	const auto data = CollectGameObjectData( registry );

	GameObjectFileDiagnostics diag{};
	if ( !GameObjectFile::Write( data, fs::path{ sObjectFile }, &diag ) )
	{
		SCION_ERROR( "Failed to save game objects [{}] - {}", sObjectFile, diag.sError );
		return false;
	}

	for ( const auto& sWarning : diag.warnings )
	{
		SCION_WARN( "Game objects [{}] - {}", sObjectFile, sWarning );
	}

	return true;
}

bool TilemapLoader::LoadGameObjectsSgo( Scion::Core::ECS::Registry& registry, const std::string& sObjectFile )
{
	GameObjectFileDiagnostics diag{};
	auto data = GameObjectFile::Read( fs::path{ sObjectFile }, &diag );
	if ( !data )
	{
		SCION_ERROR( "Failed to load game objects [{}] - {}", sObjectFile, diag.sError );
		return false;
	}

	for ( const auto& sWarning : diag.warnings )
	{
		SCION_WARN( "Game objects [{}] - {}", sObjectFile, sWarning );
	}

	BuildGameObjects( registry, *data );
	return true;
}

bool TilemapLoader::SaveGameObjectFile( Scion::Core::ECS::Registry& registry, const std::string& sObjectFile )
{
	if ( IsSgoFile( sObjectFile ) )
		return SaveGameObjectsSgo( registry, sObjectFile );

	return SaveObjectMapJSON( registry, sObjectFile );
}

bool TilemapLoader::LoadGameObjectFile( Scion::Core::ECS::Registry& registry, const std::string& sObjectFile )
{
	if ( IsSgoFile( sObjectFile ) )
		return LoadGameObjectsSgo( registry, sObjectFile );

	return LoadObjectMapJSON( registry, sObjectFile );
}

size_t TilemapLoader::RebuildGameObjectUVs( Scion::Core::ECS::Registry& registry, bool bWarnOnDifference )
{
	auto& reg = registry.GetRegistry();

	std::set<std::string> missingTextures;
	size_t rebuilt{ 0 };
	size_t different{ 0 };

	for ( auto entity : reg.view<SpriteComponent>( entt::exclude<TileComponent, UneditableComponent> ) )
	{
		auto& sprite = reg.get<SpriteComponent>( entity );
		if ( sprite.sTextureName.empty() )
			continue;

		const UVs stored = sprite.uvs;
		if ( !ApplySpriteUVs( sprite ) )
		{
			missingTextures.insert( sprite.sTextureName );
			continue;
		}

		++rebuilt;

		if ( bWarnOnDifference && !reg.all_of<AnimationComponent>( entity ) && UVsDiffer( stored, sprite.uvs ) )
		{
			if ( ++different <= MAX_UV_WARNINGS )
			{
				const auto* pId = reg.try_get<Identification>( entity );
				SCION_WARN(
					"Game object [{}] has UVs that do not match its texture. The UVs made from the texture are used.",
					pId ? pId->name : std::string{ "?" } );
			}
		}
	}

	if ( different > MAX_UV_WARNINGS )
	{
		const size_t remaining = different - MAX_UV_WARNINGS;
		SCION_WARN( "{} more game objects have UVs that do not match their texture.", remaining );
	}

	for ( const auto& sTexture : missingTextures )
	{
		SCION_ERROR( "Game object load: texture [{}] does not exist. The UVs of its sprites are left as they are.",
					 sTexture );
	}

	return rebuilt;
}

} // namespace Scion::Core::Loaders
