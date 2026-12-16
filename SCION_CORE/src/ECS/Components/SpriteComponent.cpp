#include "Core/ECS/Components/SpriteComponent.h"
#include "Core/ECS/MainRegistry.h"
#include "Core/Resources/AssetManager.h"
#include "Core/CoreUtilities/CoreUtilities.h"
#include <Rendering/Essentials/Texture.h>
#include <Logger/Logger.h>

using namespace Scion::Resources;

std::string Scion::Core::ECS::SpriteComponent::to_string() const
{
	std::stringstream ss;
	ss << "==== Sprite Component ==== \n"
	   << std::boolalpha << "Texture Name: " << sTextureName << "\n"
	   << "Width: " << width << "\n"
	   << "Height: " << height << "\n"
	   << "StartX: " << startX << "\n"
	   << "StartY: " << startY << "\n"
	   << "Layer: " << layer << "\n"
	   << "UVs: \n\t"
	   << "U: " << uvs.u << "\n\t"
	   << "V: " << uvs.v << "\n\t"
	   << "UvWidth: " << uvs.uvWidth << "\n\t"
	   << "UvHeight: " << uvs.uvHeight << "\n"
	   << "Color: \n\t"
	   << "Red: " << color.r << "\n\t"
	   << "Green: " << color.g << "\n\t"
	   << "Blue: " << color.b << "\n\t"
	   << "Alpha: " << color.a << "\n"
	   << "bHidden: " << bHidden << "\n";

	return ss.str();
}

void Scion::Core::ECS::SpriteComponent::CreateSpriteLuaBind( sol::state& lua )
{
	auto& mainRegistry = MAIN_REGISTRY();
	auto& assetManager = mainRegistry.GetAssetManager();

	// clang-format off
	lua.new_usertype<Scion::Rendering::Color>(
		"Color",
		sol::call_constructor,
		sol::factories( []( GLubyte r, GLubyte g, GLubyte b, GLubyte a ){
		    return Scion::Rendering::Color{ .r = r, .g = g, .b = b, .a = a };
		} ),
		"r", &Scion::Rendering::Color::r,
		"g", &Scion::Rendering::Color::g,
		"b", &Scion::Rendering::Color::b,
		"a", &Scion::Rendering::Color::a
	);

	lua.new_usertype<UVs>(
		"UVs",
		sol::call_constructor,
		sol::factories( []( float u, float v ) { return UVs{ .u = u, .v = v }; } ),
		"u", &UVs::u,
		"v", &UVs::v,
		"uvWidth", &UVs::uvWidth,
		"uvHeight", &UVs::uvHeight
	);

	lua.new_usertype<SpriteComponent>(
		"Sprite",
		"type_id",
		&entt::type_hash<SpriteComponent>::value,
		sol::call_constructor,
		sol::factories(
			[]( const std::string& textureName, float width, float height, int startX, int startY, int layer ) {
				return SpriteComponent{ .sTextureName = textureName,
										.width = width,
										.height = height,
										.uvs = UVs{},
										.color = Scion::Rendering::Color{ 255, 255, 255, 255 },
										.startX = startX,
										.startY = startY,
										.layer = layer };
			} ),
		"sTextureName",
		&SpriteComponent::sTextureName,
		"width",
		&SpriteComponent::width,
		"height",
		&SpriteComponent::height,
		"startX",
		&SpriteComponent::startX,
		"startY",
		&SpriteComponent::startY,
		"layer",
		&SpriteComponent::layer,
		"bHidden",
		&SpriteComponent::bHidden,
		"uvs",
		&SpriteComponent::uvs,
		"color",
		&SpriteComponent::color,
		"renderOffset",
		&SpriteComponent::renderOffset,
		"generateUVs",
		[ & ]( SpriteComponent& sprite ) {
			auto pTexture = assetManager.GetTexture( sprite.sTextureName );

			if ( !pTexture )
			{
				SCION_ERROR( "Failed to generate uvs -- Texture [{}] -- Does not exists or invalid",
							 sprite.sTextureName );
				return;
			}

			Scion::Core::GenerateUVs( sprite, pTexture->GetWidth(), pTexture->GetHeight() );
		},
		"inspectUVs",
		[]( SpriteComponent& sprite ) {
			sprite.uvs.u = sprite.startX * sprite.uvs.uvWidth;
			sprite.uvs.v = sprite.startY * sprite.uvs.uvHeight;
		},
		"inspectX",
		[]( SpriteComponent& sprite ) { sprite.uvs.u = sprite.startX * sprite.uvs.uvWidth; },
		"inspectY",
		[]( SpriteComponent& sprite ) { sprite.uvs.v = sprite.startY * sprite.uvs.uvHeight; } );

	// clang-format on
}
