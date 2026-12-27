#include "editor/scripting/EditorCoreLuaWrappers.h"
#include "Core/Scripting/InputManager.h"
#include "Core/ECS/Registry.h"
#include "Core/CoreUtilities/ScreenPresets.h"
#include "Rendering/Core/Camera2D.h"
#include "editor/utilities/EditorUtilities.h"
#include "Logger/Logger.h"
#include "Windowing/Inputs/Mouse.h"

#include <glm/glm.hpp>
#include <imgui.h>
#include <cmath>

using namespace Scion::Windowing::Inputs;

namespace Scion::Editor
{
void LuaCoreBinder::CreateLuaBind( sol::state& lua, Scion::Core::ECS::Registry& registry )
{
	auto& mouse = INPUT_MANAGER().GetMouse();
	auto& camera = registry.GetContext<std::unique_ptr<Scion::Rendering::Camera2D>>();

	lua.new_usertype<Mouse>(
		"Mouse",
		sol::no_constructor,
		"justPressed",
		[ & ]( int btn ) { return mouse.IsBtnJustPressed( btn ); },
		"justReleased",
		[ & ]( int btn ) { return mouse.IsBtnJustReleased( btn ); },
		"pressed",
		[ & ]( int btn ) { return mouse.IsBtnPressed( btn ); },
		"screenPosition",
		[ & ]() {
			const auto& mouseInfo = registry.GetContext<std::unique_ptr<MouseGuiInfo>>();
			// If the mouse info is invalid, return the mouse screen position from SDL.
			// This does not take into account ImGui::Docking, windowsize, relative position, etc.
			if ( !mouseInfo )
			{
				auto [ x, y ] = mouse.GetMouseScreenPosition();
				return glm::vec2{ x, y };
			}

			// The position is relative to the drawn game image. Scale it into the logical viewport so it
			// matches the screen position in the packaged game.
			const auto point = Scion::Core::ImageToViewport( { mouseInfo->position.x, mouseInfo->position.y },
															 mouseInfo->windowSize.x,
															 mouseInfo->windowSize.y,
															 camera->GetWidth(),
															 camera->GetHeight() );
			return glm::vec2{ point.x, point.y };
		},
		"worldPosition",
		[ & ]() {
			const auto& mouseInfo = registry.GetContext<std::unique_ptr<MouseGuiInfo>>();
			// If the mouse info is invalid, return the mouse screen position from SDL.
			// This does not take into account ImGui::Docking, windowsize, relative position, etc.
			if ( !mouseInfo )
			{
				auto [ x, y ] = mouse.GetMouseScreenPosition();
				return camera->ScreenCoordsToWorld( glm::vec2{ x, y } );
			}

			float widthRatio = mouseInfo->windowSize.x / static_cast<float>( camera->GetWidth() );
			float heightRatio = mouseInfo->windowSize.y / static_cast<float>( camera->GetHeight() );
			SCION_ASSERT( widthRatio > 0 && heightRatio > 0 && "Ensure the width and heigt ratios are above zero!" );
			int x = mouseInfo->position.x / widthRatio;
			int y = mouseInfo->position.y / heightRatio;

			return camera->ScreenCoordsToWorld( glm::vec2{ x, y } );
		},
		"wheelX",
		[ & ]() { return mouse.GetMouseWheelX(); },
		"wheelY",
		[ & ]() { return mouse.GetMouseWheelY(); } );

	/*
	 * TODO: Add more editor specific Core bindings here.
	 */
}
} // namespace Scion::Editor
