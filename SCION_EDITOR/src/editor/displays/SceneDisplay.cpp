#include "editor/displays/SceneDisplay.h"
#include "Rendering/Buffers/Framebuffer.h"
#include "Rendering/Core/Camera2D.h"
#include "Rendering/Core/Renderer.h"
#include "Rendering/Essentials/Texture.h"
#include "Core/ECS/MainRegistry.h"
#include "Core/ECS/Components/AllComponents.h"
#include "Core/Systems/AnimationSystem.h"
#include "Core/Systems/RenderSystem.h"
#include "Core/Scene/SceneManager.h"
#include "Core/Systems/RenderUISystem.h"
#include "Core/Systems/RenderShapeSystem.h"
#include "Core/Systems/PhysicsSystem.h"
#include "Core/Systems/ScriptingSystem.h"
#include "Core/CoreUtilities/CoreEngineData.h"
#include "Core/CoreUtilities/FramePacer.h"

#include "Logger/Logger.h"
#include "Logger/CrashLogger.h"

#include "Core/Scripting/CrashLoggerTestBindings.h"
#include "Core/Scripting/ScriptingUtilities.h"

#include "Physics/Box2DWrappers.h"
#include "Physics/ContactListener.h"
#include "Core/Resources/AssetManager.h"

#include "editor/utilities/EditorFramebuffers.h"
#include "editor/events/EditorEventTypes.h"
#include "editor/utilities/EditorUtilities.h"
#include "editor/utilities/imgui/ImGuiUtils.h"
#include "editor/utilities/fonts/IconsFontAwesome5.h"

#include "Core/CoreUtilities/ProjectInfo.h"
#include "editor/scene/SceneManager.h"
#include "editor/scene/SceneObject.h"

#include "editor/scripting/EditorCoreLuaWrappers.h"

#include "Sounds/AudioPlayer/AudioPlayer.hpp"

#include "Core/Events/EventDispatcher.h"
#include "Core/Events/EngineEventTypes.h"
#include "Windowing/Inputs/Keys.h"

#include <imgui.h>
#include <thread>

using namespace Scion::Core::Systems;
using namespace Scion::Core::ECS;
using namespace Scion::Rendering;
using namespace Scion::Physics;

constexpr float TARGET_FRAME_TIME_F = 1.f / 60.f;
constexpr double TARGET_FRAME_TIME = 1.0 / 60.0;

namespace Scion::Editor
{
void SceneDisplay::LoadScene()
{
	auto pCurrentScene = SCENE_MANAGER().GetCurrentSceneObject();
	if ( !pCurrentScene )
		return;

	pCurrentScene->CopySceneToRuntime();
	auto& runtimeRegistry = pCurrentScene->GetRuntimeRegistry();

	// The game sees the window size, the same as the packaged game. The canvas is only the size of the map.
	const int viewportWidth{ CORE_GLOBALS().WindowWidth() };
	const int viewportHeight{ CORE_GLOBALS().WindowHeight() };

	const auto& canvas = pCurrentScene->GetCanvas();
	auto& pCamera = runtimeRegistry.AddToContext( std::make_unique<Camera2D>( viewportWidth, viewportHeight ) );

	// The UI camera is built once at startup, so it follows the logical size here
	if ( auto* pUICamera = MAIN_REGISTRY().GetRenderUISystem().GetCamera() )
	{
		pUICamera->Resize( viewportWidth, viewportHeight );
		pUICamera->Update();
	}

	auto& pPhysicsWorld = runtimeRegistry.AddToContext(
		std::make_unique<Scion::Physics::World>( jade::b2d::Vec2{ 0.f, CORE_GLOBALS().GetGravity() } ) );

	auto& pContactListener = runtimeRegistry.AddToContext( std::make_unique<Scion::Physics::ContactListener>() );
	pPhysicsWorld->SetContactListener( pContactListener.get() );

	// Add the temporary event dispatcher
	runtimeRegistry.AddToContext( std::make_unique<Scion::Core::Events::EventDispatcher>() );

	// The render system reads the scene ambient from here. RenderScene copies it from the runtime data every frame.
	auto& pSceneData = runtimeRegistry.AddToContext( std::make_unique<Scion::Core::SceneManagerData>() );
	if ( auto* pRuntimeData = pCurrentScene->GetRuntimeData() )
	{
		pSceneData->sSceneName = pRuntimeData->sSceneName;
		pSceneData->sDefaultMusic = pRuntimeData->sDefaultMusic;
		pSceneData->ambient = pRuntimeData->ambient;
	}

	// Add necessary systems
	auto& scriptSystem = runtimeRegistry.AddToContext( std::make_unique<ScriptingSystem>() );
	runtimeRegistry.AddToContext( std::make_unique<MouseGuiInfo>() );

	auto& lua = runtimeRegistry.AddToContext( std::make_unique<sol::state>() );

	if ( !lua )
	{
		lua = std::make_unique<sol::state>();
	}

	lua->open_libraries( sol::lib::base,
						 sol::lib::math,
						 sol::lib::os,
						 sol::lib::table,
						 sol::lib::io,
						 sol::lib::string,
						 sol::lib::coroutine,
						 sol::lib::package );

	Scion::Core::Systems::ScriptingSystem::RegisterLuaBindings( *lua, runtimeRegistry );
	Scion::Core::Systems::ScriptingSystem::RegisterLuaFunctions( *lua, runtimeRegistry );
	Scion::Core::Systems::ScriptingSystem::RegisterLuaSystems( *lua, runtimeRegistry );

	// We need to be able to get the editor events from lua. Pass in the main registry to get the main
	// event dispatcher.
	Scion::Core::Systems::ScriptingSystem::RegisterLuaEvents( *lua, *MAIN_REGISTRY().GetRegistry() );
	LuaCoreBinder::CreateLuaBind( *lua, runtimeRegistry );
	EditorSceneManager::CreateSceneManagerLuaBind( *lua );

	// We need to initialize all of the physics entities
	auto physicsEntities = runtimeRegistry.GetRegistry().view<PhysicsComponent>();
	for ( auto entity : physicsEntities )
	{
		Entity ent{ &runtimeRegistry, entity };

		bool bBoxCollider{ ent.HasComponent<BoxColliderComponent>() };
		bool bCircleCollider{ ent.HasComponent<CircleColliderComponent>() };

		if ( !bBoxCollider && !bCircleCollider )
		{
			SCION_ERROR( "Entity must have a box or circle collider component to initialize physics on it." );
			continue;
		}

		auto& physics = ent.GetComponent<PhysicsComponent>();
		auto& physicsAttributes = physics.GetChangableAttributes();

		if ( bBoxCollider )
		{
			const auto& boxCollider = ent.GetComponent<BoxColliderComponent>();
			physicsAttributes.boxSize = glm::vec2{ boxCollider.width, boxCollider.height };
			physicsAttributes.offset = boxCollider.offset;
		}

		else if ( bCircleCollider )
		{
			const auto& circleCollider = ent.GetComponent<CircleColliderComponent>();
			physicsAttributes.radius = circleCollider.radius;
			physicsAttributes.offset = circleCollider.offset;
		}

		const auto& transform = ent.GetComponent<TransformComponent>();
		physicsAttributes.position = transform.position;
		physicsAttributes.scale = transform.scale;
		physicsAttributes.objectData.entityID = static_cast<std::int32_t>( entity );

		physics.Init( pPhysicsWorld, viewportWidth, viewportHeight );

		/*
		 * Set Filters/Masks/Group Index
		 */
		if ( physics.UseFilters() ) // Right now filters are disabled, since there is no way to set this from the editor
		{
			physics.SetFilterCategory();
			physics.SetFilterMask();

			// Should the group index be set based on the sprite layer?
			physics.SetGroupIndex();
		}
	}

	// Get the main script path
	auto& mainScript =
		runtimeRegistry.AddToContext<MainScriptPtr>( std::make_unique<Scion::Core::Scripting::MainScriptFunctions>() );

	auto& pProjectInfo = MAIN_REGISTRY().GetContext<Scion::Core::ProjectInfoPtr>();
	if ( !scriptSystem->LoadMainScript( *pProjectInfo, runtimeRegistry, *lua ) )
	{
		SCION_ERROR( "Failed to load the main lua script!" );
		return;
	}

	if ( !mainScript->init.valid() )
	{
		SCION_ERROR( "Failed to initialize main script. init() function is invalid." );
		return;
	}

	mainScript->init();

	// Setup Crash Tests
	Scion::Core::Scripting::CrashLoggerTests::CreateLuaBind( *lua );

	// Set the lua state for the crash logger.
	// This is used to log the lua stack trace in case of a crash
	SCION_CRASH_LOGGER().SetLuaState( lua->lua_state() );

	m_bSceneLoaded = true;
	m_bPlayScene = true;
}

void SceneDisplay::UnloadScene()
{
	EVENT_DISPATCHER().ClearHandlers<Scion::Core::Events::GamepadConnectEvent>();
	EVENT_DISPATCHER().ClearHandlers<Scion::Core::Events::LuaEvent>();

	m_bPlayScene = false;
	m_bSceneLoaded = false;
	auto pCurrentScene = SCENE_MANAGER().GetCurrentSceneObject();

	SCION_ASSERT( pCurrentScene && "Current Scene must be Valid." );

	auto& runtimeRegistry = pCurrentScene->GetRuntimeRegistry();

	runtimeRegistry.ClearRegistry();
	runtimeRegistry.RemoveContext<std::unique_ptr<Camera2D>>();
	runtimeRegistry.RemoveContext<Scion::Physics::PhysicsWorld>();
	runtimeRegistry.RemoveContext<std::unique_ptr<Scion::Physics::ContactListener>>();
	runtimeRegistry.RemoveContext<std::unique_ptr<ScriptingSystem>>();
	runtimeRegistry.RemoveContext<std::unique_ptr<Scion::Core::Events::EventDispatcher>>();
	runtimeRegistry.RemoveContext<std::unique_ptr<Scion::Core::SceneManagerData>>();
	runtimeRegistry.RemoveContext<MainScriptPtr>();
	runtimeRegistry.RemoveContext<std::unique_ptr<sol::state>>();

	auto& mainRegistry = MAIN_REGISTRY();
	mainRegistry.GetAudioPlayer().StopAllTracks();
}

void SceneDisplay::OnProjectClosing()
{
	// Stop the running scene before the scenes it uses are destroyed
	if ( m_bSceneLoaded && SCENE_MANAGER().GetCurrentSceneObject() )
	{
		UnloadScene();
	}

	m_bPlayScene = false;
	m_bSceneLoaded = false;
}

void SceneDisplay::OnProjectChanged()
{
	m_bPlayScene = false;
	m_bSceneLoaded = false;
}

void SceneDisplay::RenderScene() const
{
	auto& mainRegistry = MAIN_REGISTRY();
	auto& editorFramebuffers = mainRegistry.GetContext<std::unique_ptr<EditorFramebuffers>>();
	auto& renderer = mainRegistry.GetContext<std::unique_ptr<Scion::Rendering::Renderer>>();

	auto& renderSystem = mainRegistry.GetRenderSystem();
	auto& renderUISystem = mainRegistry.GetRenderUISystem();
	auto& renderShapeSystem = mainRegistry.GetRenderShapeSystem();

	SyncFramebufferSize();

	const auto& fb = editorFramebuffers->mapFramebuffers[ FramebufferType::SCENE ];

	fb->Bind();
	renderer->SetViewport( 0, 0, fb->Width(), fb->Height() );
	renderer->SetClearColor( 0.f, 0.f, 0.f, 1.f );
	renderer->ClearBuffers( true, true, false );

	auto pCurrentScene = SCENE_MANAGER().GetCurrentSceneObject();

	if ( pCurrentScene && m_bPlayScene )
	{
		auto& runtimeRegistry = pCurrentScene->GetRuntimeRegistry();
		auto& camera = runtimeRegistry.GetContext<std::unique_ptr<Camera2D>>();

		auto* pSceneData = runtimeRegistry.TryGetContext<std::unique_ptr<Scion::Core::SceneManagerData>>();
		auto* pRuntimeData = pCurrentScene->GetRuntimeData();
		if ( pSceneData && pRuntimeData )
		{
			( *pSceneData )->ambient = pRuntimeData->ambient;
		}

		renderSystem.Update( runtimeRegistry, *camera );

		if ( CORE_GLOBALS().RenderCollidersEnabled() )
		{
			renderShapeSystem.Update( runtimeRegistry, *camera );
		}

		renderUISystem.Update( runtimeRegistry );

		// Add Render Script stuff after everything???
		auto& scriptSystem = runtimeRegistry.GetContext<std::unique_ptr<Scion::Core::Systems::ScriptingSystem>>();
		scriptSystem->Render( runtimeRegistry );
	}

	fb->Unbind();
}

void SceneDisplay::SyncFramebufferSize() const
{
	auto& editorFramebuffers = MAIN_REGISTRY().GetContext<std::unique_ptr<EditorFramebuffers>>();
	const auto& fb = editorFramebuffers->mapFramebuffers[ FramebufferType::SCENE ];

	const int width{ CORE_GLOBALS().WindowWidth() };
	const int height{ CORE_GLOBALS().WindowHeight() };

	if ( fb->Width() != width || fb->Height() != height )
	{
		fb->Resize( width, height );
	}

	// Applied here, before anything is drawn, so a frame is never drawn into a texture of the old size
	fb->CheckResize();
}

void SceneDisplay::HandleViewportSizeChanged( Scion::Editor::Events::ViewportSizeChangedEvent& sizeEvent )
{
	if ( auto* pUICamera = MAIN_REGISTRY().GetRenderUISystem().GetCamera() )
	{
		pUICamera->Resize( sizeEvent.width, sizeEvent.height );
		pUICamera->Update();
	}

	// Physics bodies are placed relative to the window size when they are created. A running scene would
	// jump if the size changed under it, so it is stopped and the next Play uses the new size.
	if ( m_bSceneLoaded && SCENE_MANAGER().GetCurrentSceneObject() )
	{
		SCION_LOG(
			"Viewport size changed to {}x{}. The running scene was stopped.", sizeEvent.width, sizeEvent.height );
		UnloadScene();
	}
}

void SceneDisplay::HandleKeyEvent( const Scion::Core::Events::KeyEvent keyEvent )
{
	if ( m_bSceneLoaded )
	{
		if ( keyEvent.eType == Scion::Core::Events::EKeyEventType::Released )
		{
			if ( keyEvent.key == SCION_KEY_ESCAPE )
			{
				UnloadScene();
			}
		}
	}

	// Send double dispatch events to the scene dispatcher.
	auto pCurrentScene = SCENE_MANAGER().GetCurrentSceneObject();
	if ( !pCurrentScene )
		return;

	auto& runtimeRegistry = pCurrentScene->GetRuntimeRegistry();

	if ( auto* pEventDispatcher =
			 runtimeRegistry.TryGetContext<std::unique_ptr<Scion::Core::Events::EventDispatcher>>() )
	{
		if ( !pEventDispatcher->get()->HasHandlers<Scion::Core::Events::KeyEvent>() )
			return;

		pEventDispatcher->get()->EmitEvent( keyEvent );
	}
}

void SceneDisplay::DrawToolbar()
{
	auto& mainRegistry = MAIN_REGISTRY();
	auto& assetManager = mainRegistry.GetAssetManager();

	auto pPlayTexture = assetManager.GetTexture( "play_button" );
	auto pStopTexture = assetManager.GetTexture( "stop_button" );

	SCION_ASSERT( pPlayTexture && pStopTexture );

	ImGui::Separator();
	ImGui::PushStyleVar( ImGuiStyleVar_FramePadding, { 0.f, 0.f } );

	auto playTextureID = (ImTextureID)(intptr_t)pPlayTexture->GetID();
	if ( m_bPlayScene && m_bSceneLoaded )
	{
		ImGui::ActiveImageButton( "##playButton", playTextureID );
	}
	else
	{
		if ( ImGui::ImageButton( "##playButton", playTextureID, TOOL_BUTTON_SIZE ) )
		{
			LoadScene();
		}
	}

	if ( ImGui::IsItemHovered( ImGuiHoveredFlags_DelayNormal ) )
		ImGui::SetTooltip( "Play Scene" );

	ImGui::SameLine();

	auto stopTextureID = (ImTextureID)(intptr_t)pStopTexture->GetID();
	if ( !m_bPlayScene && !m_bSceneLoaded )
	{
		ImGui::ActiveImageButton( "##stopButton", stopTextureID );
	}
	else
	{
		if ( ImGui::ImageButton( "##stopButton", stopTextureID, TOOL_BUTTON_SIZE ) )
		{
			UnloadScene();
		}
	}

	if ( ImGui::IsItemHovered( ImGuiHoveredFlags_DelayNormal ) )
		ImGui::SetTooltip( "Stop Scene" );

	ImGui::TextDisabled( "%dx%d", CORE_GLOBALS().WindowWidth(), CORE_GLOBALS().WindowHeight() );
	if ( ImGui::IsItemHovered( ImGuiHoveredFlags_DelayNormal ) )
		ImGui::SetTooltip( "Game viewport size. Change it in Project Settings, Graphics, Resolution." );

	ImGui::Separator();
	ImGui::PopStyleVar( 1 );
}

SceneDisplay::SceneDisplay()
	: m_bPlayScene{ false }
	, m_bWindowActive{ false }
	, m_bSceneLoaded{ false }
{
	ADD_EVENT_HANDLER( Scion::Core::Events::KeyEvent, &SceneDisplay::HandleKeyEvent, *this );
	ADD_EVENT_HANDLER(
		Scion::Editor::Events::ViewportSizeChangedEvent, &SceneDisplay::HandleViewportSizeChanged, *this );
}

void SceneDisplay::Draw()
{
	static bool pOpen{ true };
	if ( !ImGui::Begin( ICON_FA_IMAGE " Scene", &pOpen ) )
	{
		ImGui::End();
		return;
	}

	DrawToolbar();
	RenderScene();

	if ( ImGui::BeginChild(
			 "##SceneChild", ImVec2{ 0.f, 0.f }, ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollWithMouse ) )
	{
		m_bWindowActive = ImGui::IsWindowFocused();

		auto& editorFramebuffers = MAIN_REGISTRY().GetContext<std::unique_ptr<EditorFramebuffers>>();
		const auto& fb = editorFramebuffers->mapFramebuffers[ FramebufferType::SCENE ];

		const ImVec2 childSize = ImGui::GetContentRegionAvail();

		if ( auto pCurrentScene = SCENE_MANAGER().GetCurrentSceneObject() )
		{
			auto& runtimeRegistry = pCurrentScene->GetRuntimeRegistry();
			// We need to set the relative mouse window so that any scripts scripts will
			// take into account the position of the imgui window relative to the actual window
			// position, size, etc.
			if ( auto* pMouseInfo = runtimeRegistry.TryGetContext<std::unique_ptr<MouseGuiInfo>>() )
			{
				ImGuiIO io = ImGui::GetIO();
				auto relativePos = ImGui::GetCursorScreenPos();
				ImVec2 windowSize{ ImGui::GetWindowSize() };

				( *pMouseInfo )->position = glm::vec2{ io.MousePos.x - relativePos.x, io.MousePos.y - relativePos.y };
				//( *pMouseInfo )->windowSize = glm::vec2{ fb->Width(), fb->Height() };
				( *pMouseInfo )->windowSize = glm::vec2{ childSize.x, childSize.y };
			}
		}

		ImGui::Image( (ImTextureID)(intptr_t)fb->GetTextureID(),
					  // ImVec2{ static_cast<float>( fb->Width() ), static_cast<float>( fb->Height() ) },
					  childSize,
					  ImVec2{ 0.f, 1.f },
					  ImVec2{ 1.f, 0.f } );

		ImGui::EndChild();

		// Check for resize based on the window size
		ImVec2 windowSize{ ImGui::GetWindowSize() };
		if ( fb->Width() != static_cast<int>( windowSize.x ) || fb->Height() != static_cast<int>( windowSize.y ) )
			fb->Resize( static_cast<int>( windowSize.x ), static_cast<int>( windowSize.y ) );
	}

	ImGui::End();
}

void SceneDisplay::Update()
{
	if ( !m_bPlayScene )
		return;

	auto pCurrentScene = SCENE_MANAGER().GetCurrentSceneObject();
	if ( !pCurrentScene )
		return;

	auto& runtimeRegistry = pCurrentScene->GetRuntimeRegistry();

	auto& mainRegistry = MAIN_REGISTRY();
	auto& coreGlobals = CORE_GLOBALS();

	static Scion::Core::FramePacer framePacer{ TARGET_FRAME_TIME };
	framePacer.Wait();
	coreGlobals.UpdateDeltaTime();

	auto& camera = runtimeRegistry.GetContext<std::unique_ptr<Scion::Rendering::Camera2D>>();
	if ( !camera )
	{
		SCION_ERROR( "Failed to get the camera from the registry context!" );
		return;
	}

	camera->Update();

	auto& scriptSystem = runtimeRegistry.GetContext<std::unique_ptr<Scion::Core::Systems::ScriptingSystem>>();
	scriptSystem->Update( runtimeRegistry );

	// Paused physics is skipped here too, like in the packaged game
	if ( coreGlobals.IsPhysicsEnabled() && !coreGlobals.IsPhysicsPaused() )
	{
		auto& pPhysicsWorld = runtimeRegistry.GetContext<Scion::Physics::PhysicsWorld>();
		pPhysicsWorld->Step( TARGET_FRAME_TIME_F );

		auto& dispatch = runtimeRegistry.GetContext<std::unique_ptr<Scion::Core::Events::EventDispatcher>>();

		// If there are no listeners for contact events, don't emit event
		if ( dispatch->HasHandlers<Scion::Core::Events::ContactEvent>() )
		{
			if ( auto& pContactListener = runtimeRegistry.GetContext<std::unique_ptr<ContactListener>>() )
			{
				auto pUserDataA = pContactListener->GetUserDataA();
				auto pUserDataB = pContactListener->GetUserDataB();

				// Only emit contact event if both contacts are valid
				if ( pUserDataA && pUserDataB )
				{
					try
					{
						auto ObjectA = std::any_cast<ObjectData>( pUserDataA->userData );
						auto ObjectB = std::any_cast<ObjectData>( pUserDataB->userData );

						dispatch->EmitEvent(
							Scion::Core::Events::ContactEvent{ .objectA = ObjectA, .objectB = ObjectB } );
					}
					catch ( const std::bad_any_cast& e )
					{
						SCION_ERROR( "Failed to cast to object data - {}", e.what() );
					}
				}
			}
		}
	}

	auto& pPhysicsSystem = mainRegistry.GetPhysicsSystem();
	pPhysicsSystem.Update( runtimeRegistry );

	auto& animationSystem = mainRegistry.GetAnimationSystem();
	animationSystem.Update( runtimeRegistry, *camera );

	runtimeRegistry.ClearPendingEntities();
}
} // namespace Scion::Editor
