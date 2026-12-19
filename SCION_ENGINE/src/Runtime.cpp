#include "Runtime.h"
#include "Core/ECS/MainRegistry.h"
#include "Core/ECS/Entity.h"
#include "Core/ECS/Components/AllComponents.h"
#include "Core/CoreUtilities/CoreEngineData.h"
#include "Core/CoreUtilities/CoreUtilities.h"
#include "Core/CoreUtilities/EngineShaders.h"
#include "Core/Resources/AssetManager.h"
#include "Core/Events/EventDispatcher.h"
#include "Core/Events/EngineEventTypes.h"
#include "Core/Scripting/InputManager.h"
#include "Core/Scripting/CrashLoggerTestBindings.h"
#include "Core/Scripting/ScriptingUtilities.h"

#include "Core/Scene/SceneManager.h"

#include "Core/Systems/AnimationSystem.h"
#include "Core/Systems/PhysicsSystem.h"
#include "Core/Systems/ScriptingSystem.h"
#include "Core/Systems/RenderSystem.h"
#include "Core/Systems/RenderUISystem.h"
#include "Core/Systems/RenderShapeSystem.h"

#include "Physics/Box2DWrappers.h"
#include "Physics/ContactListener.h"

#include "Logger/Logger.h"
#include "Logger/CrashLogger.h"
#include "ScionUtilities/HelperUtilities.h"
#include "ScionUtilities/ScionUtilities.h"

#include "Windowing/Window/Window.h"
#include "Windowing/Inputs/Mouse.h"
#include "Windowing/Inputs/Keyboard.h"
#include "Windowing/Inputs/Gamepad.h"
#include "Rendering/Core/Camera2D.h"
#include "Rendering/Core/Renderer.h"

#include "Core/Loaders/TilemapLoader.h"
#include "Core/CoreUtilities/ProjectInfo.h"

#include "Sounds/Essentials/Audio.hpp"

#include <SDL3/SDL.h>
#include <sol/sol.hpp>
#include <glad/glad.h>
#include <libzippp/libzippp.h>

namespace fs = std::filesystem;

using namespace Scion::Core::Systems;
using namespace Scion::Core::ECS;
using namespace Scion::Rendering;

namespace Scion::Engine
{
RuntimeApp::RuntimeApp()
	: m_pWindow{ nullptr }
	, m_Event{}
	, m_bRunning{ true }
	, m_pGameConfig{ std::make_unique<Scion::Core::GameConfig>() }
{
}

RuntimeApp::~RuntimeApp()
{
}

void RuntimeApp::Run()
{
	Initialize();

	while ( m_bRunning )
	{
		ProcessEvents();
		Update();
		Render();
	}

	CleanUp();
}

void RuntimeApp::Initialize()
{
	SCION_INIT_LOGS( true, false );
	SCION_INIT_CRASH_LOGS();

	// Init SDL
	if ( !SDL_Init( SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMEPAD | SDL_INIT_JOYSTICK ) )
	{
		std::string error = SDL_GetError();
		throw std::runtime_error( fmt::format( "Failed to initialize SDL: {}", error ) );
	}

	// Set up OpenGL
	if ( !SDL_GL_LoadLibrary( NULL ) )
	{
		std::string error = SDL_GetError();
		throw std::runtime_error( fmt::format( "Failed to Open GL Library: {}", error ) );
	}

	// Set the OpenGL attributes
	SDL_GL_SetAttribute( SDL_GL_CONTEXT_MAJOR_VERSION, 4 );
	SDL_GL_SetAttribute( SDL_GL_CONTEXT_MINOR_VERSION, 5 );
	SDL_GL_SetAttribute( SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE );

	// Set the number of bits per channel
	SDL_GL_SetAttribute( SDL_GL_RED_SIZE, 8 );
	SDL_GL_SetAttribute( SDL_GL_GREEN_SIZE, 8 );
	SDL_GL_SetAttribute( SDL_GL_BLUE_SIZE, 8 );
	SDL_GL_SetAttribute( SDL_GL_DEPTH_SIZE, 24 );
	SDL_GL_SetAttribute( SDL_GL_STENCIL_SIZE, 8 );
	SDL_GL_SetAttribute( SDL_GL_DOUBLEBUFFER, 1 );
	SDL_GL_SetAttribute( SDL_GL_ACCELERATED_VISUAL, 1 );

	auto pLuaState = std::make_unique<sol::state>();
	pLuaState->open_libraries( sol::lib::base,
							   sol::lib::math,
							   sol::lib::os,
							   sol::lib::table,
							   sol::lib::io,
							   sol::lib::string,
							   sol::lib::package,
							   sol::lib::coroutine );

	// Set the lua state for the crash logger.
	// This is used to log the lua stack trace in case of a crash
	SCION_CRASH_LOGGER().SetLuaState( pLuaState->lua_state() );

	if ( !pLuaState || !LoadConfig( *pLuaState ) )
	{
		throw std::runtime_error( "Failed to initialize the game configuration." );
	}

	// Setup Crash Tests
	Scion::Core::Scripting::CrashLoggerTests::CreateLuaBind( *pLuaState );

	auto& coreGlobals = CORE_GLOBALS();

	// Create the Window
	m_pWindow = std::make_unique<Scion::Windowing::Window>(
		m_pGameConfig->sGameName.c_str(),
		m_pGameConfig->windowWidth,
		m_pGameConfig->windowHeight,
		true,
		static_cast<Uint32>( m_pGameConfig->windowFlags | SDL_WINDOW_OPENGL | SDL_WINDOW_HIGH_PIXEL_DENSITY ) );

	// Create the openGL context
	m_pWindow->SetGLContext( SDL_GL_CreateContext( m_pWindow->GetWindow().get() ) );

	// Initialize Glad
	if ( !gladLoadGLLoader( (GLADloadproc)SDL_GL_GetProcAddress ) )
	{
		throw std::runtime_error( "Failed to initialize GLAD" );
	}

	if ( !m_pWindow->GetGLContext() )
	{
		std::string error = SDL_GetError();
		throw std::runtime_error( fmt::format( "Failed to create OpenGL context: {}", error ) );
	}

	if ( !SDL_GL_MakeCurrent( m_pWindow->GetWindow().get(), m_pWindow->GetGLContext() ) )
	{
		std::string error = SDL_GetError();
		throw std::runtime_error( fmt::format( "Failed to make OpenGL context current: {}", error ) );
	}

	SDL_GL_SetSwapInterval( 1 );

	if ( !MIX_Init() )
	{
		SCION_ERROR( "MIX_Init failed: {}", SDL_GetError() );
	}

	auto& mainRegistry = MAIN_REGISTRY();
	if ( !mainRegistry.Initialize() )
	{
		throw std::runtime_error( "Failed to initialize the Main Registry." );
	}

	// Allocate SDL_Mixer channels
	if ( m_DeltaAllocatedChannels != 0 && !m_pGameConfig->audioConfig.UpdateSoundChannels( m_DeltaAllocatedChannels ) )
	{
		throw std::runtime_error( "Failed to allocated new channels" );
	}

	if ( !mainRegistry.GetAssetManager().CreateDefaultFonts() )
	{
		throw std::runtime_error( "Failed to create default fonts." );
	}

	auto& mainScript = mainRegistry.AddToContext( std::make_unique<Scion::Core::Scripting::MainScriptFunctions>() );
	auto& lua = mainRegistry.AddToContext( std::move( pLuaState ) );

	if ( !LoadShaders() )
	{
		throw std::runtime_error( "Failed to Load game shaders." );
	}

	LoadRegistryContext();
	LoadBindings();

	Scion::Core::CoreEngineData::RegisterMetaFunctions();

	if ( m_pGameConfig->bPackageAssets && !LoadZip() )
	{
		throw std::runtime_error( "Failed to load game assets zip file." );
	}

	if ( !LoadScripts() )
	{
		throw std::runtime_error( "Failed to load game scripts. " );
	}

	auto& pSceneManagerData = mainRegistry.AddToContext( std::make_unique<Scion::Core::SceneManagerData>() );

	Scion::Core::Loaders::TilemapLoader tl{};

	if ( !tl.LoadTilemapStm(
			 *mainRegistry.GetRegistry(),
			 Scion::Core::Loaders::TilemapLoader::GetPackagedTilemapPath( m_pGameConfig->sStartupScene ) ) )
	{
		throw std::runtime_error(
			fmt::format( "Failed to load the tilemap of the startup scene [{}].", m_pGameConfig->sStartupScene ) );
	}

	if ( !tl.LoadGameObjectsSgo(
			 *mainRegistry.GetRegistry(),
			 Scion::Core::Loaders::TilemapLoader::GetPackagedObjectPath( m_pGameConfig->sStartupScene ) ) )
	{
		throw std::runtime_error(
			fmt::format( "Failed to load the game objects of the startup scene [{}].", m_pGameConfig->sStartupScene ) );
	}

	pSceneManagerData->sSceneName = m_pGameConfig->sStartupScene;

	if ( !mainScript->init.valid() )
	{
		throw std::runtime_error( "Failed to initialize main script. init() function is invalid." );
	}

	mainScript->init();

	if ( coreGlobals.IsPhysicsEnabled() )
	{
		LoadPhysics();
	}
}

bool RuntimeApp::LoadShaders()
{
	auto& mainRegistry = MAIN_REGISTRY();
	auto& assetManager = mainRegistry.GetAssetManager();

	if ( !assetManager.AddShaderFromMemory(
			 "basic", Scion::Core::Shaders::basicShaderVert, Scion::Core::Shaders::basicShaderFrag ) )
	{
		SCION_ERROR( "Failed to add the basic shader to the asset manager" );
		return false;
	}

	if ( !assetManager.AddShaderFromMemory(
			 "color", Scion::Core::Shaders::colorShaderVert, Scion::Core::Shaders::colorShaderFrag ) )
	{
		SCION_ERROR( "Failed to add the color shader to the asset manager" );
		return false;
	}

	if ( !assetManager.AddShaderFromMemory(
			 "circle", Scion::Core::Shaders::circleShaderVert, Scion::Core::Shaders::circleShaderFrag ) )
	{
		SCION_ERROR( "Failed to add the color shader to the asset manager" );
		return false;
	}

	if ( !assetManager.AddShaderFromMemory(
			 "font", Scion::Core::Shaders::fontShaderVert, Scion::Core::Shaders::fontShaderFrag ) )
	{
		SCION_ERROR( "Failed to add the font shader to the asset manager" );
		return false;
	}

	return true;
}

bool RuntimeApp::LoadConfig( sol::state& lua )
{
	auto& coreGlobals = CORE_GLOBALS();
	const auto sConfigFile = fmt::format( "config{}config.luac", PATH_SEPARATOR );
	if ( !fs::exists( fs::path{ sConfigFile } ) )
	{
		SCION_ERROR( "Failed to load configuration. [{}] config file does not exist.", sConfigFile );
		return false;
	}

	sol::protected_function_result result{ lua.safe_script_file( sConfigFile, sol::script_pass_on_error ) };

	if ( !result.valid() )
	{
		sol::error err{ result.get<sol::error>() };
		throw std::runtime_error( fmt::format( "Failed to load configuration: {}", err.what() ) );
	}

	sol::optional<sol::table> maybeConfig = lua[ "GameConfig" ];
	if ( !maybeConfig )
	{
		throw std::runtime_error( "Game config file is missing the \"GameConfig\" table." );
	}

	const std::string sGameName = ( *maybeConfig )[ "GameName" ].get_or( std::string{ "GAME NAME NOT PROVIDED." } );
	m_pGameConfig->sGameName = sGameName;

	const std::string sStartScene = ( *maybeConfig )[ "StartupScene" ].get_or( std::string{ "" } );

	if ( sStartScene.empty() )
	{
		throw std::runtime_error( "Game config file is missing the \"StartScene\" entry." );
	}

	m_pGameConfig->sStartupScene = sStartScene;

	sol::optional<sol::table> maybeWindow = ( *maybeConfig )[ "WindowParams" ];
	if ( !maybeWindow )
	{
		throw std::runtime_error( "Game config file is missing the \"WindowParams\" table." );
	}

	int windowWidth = ( *maybeWindow )[ "width" ].get_or( 640 );
	int windowHeight = ( *maybeWindow )[ "height" ].get_or( 480 );
	uint32_t windowFlags = ( *maybeWindow )[ "flags" ].get_or( 0U );
	coreGlobals.SetWindowWidth( windowWidth );
	coreGlobals.SetWindowHeight( windowHeight );
	m_pGameConfig->windowWidth = windowWidth;
	m_pGameConfig->windowHeight = windowHeight;
	m_pGameConfig->windowFlags = windowFlags;

	sol::optional<sol::table> maybePhysics = ( *maybeConfig )[ "PhysicsParams" ];
	if ( maybePhysics )
	{
		bool bPhysicsEnabled = ( *maybePhysics )[ "bEnabled" ].get_or( false );
		int32_t positionIterations = ( *maybePhysics )[ "positionIterations" ].get_or( 0 );
		int32_t velocityIterations = ( *maybePhysics )[ "velocityIterations" ].get_or( 0 );
		float gravity = ( *maybePhysics )[ "gravity" ].get_or( 9.8f );
		bPhysicsEnabled ? coreGlobals.EnablePhysics() : coreGlobals.DisablePhysics();

		coreGlobals.SetPositionIterations( positionIterations );
		coreGlobals.SetVelocityIterations( velocityIterations );
		coreGlobals.SetGravity( gravity );
	}

	// TODO: Flags, etc

	m_pGameConfig->bPackageAssets = ( *maybeConfig )[ "bPackageAssets" ].get_or( false );

	sol::optional<sol::table> maybeAudio = ( *maybeConfig )[ "AudioParams" ];
	if ( maybeAudio )
	{
		if ( ( *maybeAudio )[ "allocatedChannels" ].valid() )
		{
			int allocatedChannels = m_pGameConfig->audioConfig.GetAllocatedChannelCount();
			int newAllocatedChannels = ( *maybeAudio )[ "allocatedChannels" ].get_or( 0 );
			m_DeltaAllocatedChannels = newAllocatedChannels - allocatedChannels;
		}
	}

	return true;
}

bool RuntimeApp::LoadRegistryContext()
{
	auto& coreGlobals = CORE_GLOBALS();
	auto& mainRegistry = MAIN_REGISTRY();
	// Right now we will make the camera use the window width/height; however, we should add a
	// way to change this through the game config tile.
	mainRegistry.AddToContext( std::make_unique<Camera2D>( coreGlobals.WindowWidth(), coreGlobals.WindowHeight() ) );

	if ( coreGlobals.IsPhysicsEnabled() )
	{
		auto& pPhysicsWorld = mainRegistry.AddToContext(
			std::make_unique<Scion::Physics::World>( jade::b2d::Vec2{ 0.f, coreGlobals.GetGravity() } ) );

		auto& pContactListener = mainRegistry.AddToContext( std::make_unique<Scion::Physics::ContactListener>() );
		pPhysicsWorld->SetContactListener( pContactListener.get() );
	}

	mainRegistry.AddToContext( std::make_unique<ScriptingSystem>() );

	return false;
}

void RuntimeApp::LoadBindings()
{
	auto& mainRegistry = MAIN_REGISTRY();

	auto& pLuaState = mainRegistry.GetContext<std::unique_ptr<sol::state>>();
	auto* pRegistry = mainRegistry.GetRegistry();

	ScriptingSystem::RegisterLuaBindings( *pLuaState, *pRegistry );
	ScriptingSystem::RegisterLuaFunctions( *pLuaState, *pRegistry );
	ScriptingSystem::RegisterLuaEvents( *pLuaState, *pRegistry );
	ScriptingSystem::RegisterLuaSystems( *pLuaState, *pRegistry );

	Scion::Core::SceneManager::CreateLuaBind( *pLuaState, *pRegistry );
}

bool RuntimeApp::LoadScripts()
{
	auto& mainRegistry = MAIN_REGISTRY();
	auto& scriptSystem = mainRegistry.GetContext<std::unique_ptr<ScriptingSystem>>();
	auto& lua = mainRegistry.GetContext<std::unique_ptr<sol::state>>();

	return scriptSystem->LoadMainScript( "assets/scripts/master.luac", *mainRegistry.GetRegistry(), *lua );
}

bool RuntimeApp::LoadPhysics()
{
	auto& mainRegistry = MAIN_REGISTRY();
	auto* pRegistry = mainRegistry.GetRegistry();
	auto& pPhysicsWorld = mainRegistry.GetContext<Scion::Physics::PhysicsWorld>();
	auto& pCamera = mainRegistry.GetContext<std::unique_ptr<Camera2D>>();

	// We need to initialize all of the physics entities
	auto physicsEntities = pRegistry->GetRegistry().view<PhysicsComponent>();
	for ( auto entity : physicsEntities )
	{
		Entity ent{ pRegistry, entity };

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

		physics.Init( pPhysicsWorld, pCamera->GetWidth(), pCamera->GetHeight() );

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

	return true;
}

bool RuntimeApp::LoadZip()
{
	auto& assetManager = MAIN_REGISTRY().GetAssetManager();

	const std::string zipAssetsPath{ fmt::format( "{}{}{}", "assets", PATH_SEPARATOR, "ScionAssets.zip" ) };

	if ( !fs::exists( fs::path{ zipAssetsPath } ) )
	{
		throw std::runtime_error( fmt::format( "Failed to load zipped assets at path: {}", zipAssetsPath ) );
	}

	libzippp::ZipArchive zipArchive{ zipAssetsPath };
	zipArchive.open( libzippp::ZipArchive::ReadOnly );
	std::vector<libzippp::ZipEntry> entries = zipArchive.getEntries();

	using namespace Scion::Utilities;

	for ( const auto& entry : entries )
	{
		auto text = entry.readAsText();
		sol::state lua;
		try
		{
			auto result = lua.safe_script( text );
			if ( !result.valid() )
			{
				sol::error error = result;
				throw error;
			}
		}
		catch ( const sol::error& error )
		{
			SCION_ERROR( "Failed to read in assets! {}", error.what() );
		}

		sol::optional<sol::table> s2dAsset = lua[ "S2D_Assets" ];
		if ( s2dAsset )
		{
			for ( const auto& [ index, assetTable ] : *s2dAsset )
			{
				sol::table asset = assetTable.as<sol::table>();
				auto pS2DAsset = std::make_unique<S2DAsset>();
				pS2DAsset->sName = asset[ "assetName" ].get_or( std::string{ "" } );
				pS2DAsset->eType = StrToAssetType( asset[ "assetType" ].get_or( std::string{ "" } ) );
				pS2DAsset->assetSize = asset[ "dataSize" ].get_or( 0U );
				pS2DAsset->assetEnd = asset[ "dataEnd" ].get_or( 0U );

				if ( pS2DAsset->eType == Scion::Utilities::AssetType::FONT )
				{
					pS2DAsset->optFontSize = asset[ "fontSize" ].get_or( 32.f );
				}
				else if ( pS2DAsset->eType == Scion::Utilities::AssetType::TEXTURE )
				{
					pS2DAsset->optPixelArt = asset[ "bPixelArt" ].get_or( false );
				}

				// Get the asset data
				sol::table dataTable = asset[ "data" ];
				for ( const auto& [ _, data ] : dataTable )
				{
					auto value = data.as<unsigned char>();
					pS2DAsset->assetData.push_back( value );
				}

				m_mapS2DAssets[ pS2DAsset->eType ].push_back( std::move( pS2DAsset ) );
			}
		}
	}

	for ( const auto& [ eType, assets ] : m_mapS2DAssets )
	{
		switch ( eType )
		{
		case AssetType::TEXTURE: {
			for ( const auto& pTexAsset : assets )
			{
				if ( !assetManager.AddTextureFromMemory( pTexAsset->sName,
														 pTexAsset->assetData.data(),
														 pTexAsset->assetSize,
														 ( pTexAsset->optPixelArt ? *pTexAsset->optPixelArt : true ) ) )
				{
					SCION_ERROR( "Failed to add texture [{}] from memory.", pTexAsset->sName );
				}
			}
			break;
		}
		case AssetType::MUSIC: {
			for ( const auto& pMusicAsset : assets )
			{
				if ( !assetManager.AddAudioFromMemory( pMusicAsset->sName,
													   pMusicAsset->assetData.data(),
													   pMusicAsset->assetSize,
													   Scion::Sounds::AudioType::Music ) )
				{
					SCION_ERROR( "Failed to add music [{}] from memory.", pMusicAsset->sName );
				}
			}
			break;
		}
		case AssetType::SOUNDFX: {
			for ( const auto& pSoundfxAsset : assets )
			{
				if ( !assetManager.AddAudioFromMemory( pSoundfxAsset->sName,
													   pSoundfxAsset->assetData.data(),
													   pSoundfxAsset->assetSize,
													   Scion::Sounds::AudioType::Music ) )
				{
					SCION_ERROR( "Failed to add music [{}] from memory.", pSoundfxAsset->sName );
				}
			}
			break;
		}
		case AssetType::FONT: {
			for ( const auto& pFontAsset : assets )
			{
				if ( !assetManager.AddFontFromMemory( pFontAsset->sName,
													  pFontAsset->assetData.data(),
													  ( pFontAsset->optFontSize ? *pFontAsset->optFontSize : 32.f ) ) )
				{
					SCION_ERROR( "Failed to add font [{}] from memory.", pFontAsset->sName );
				}
			}
			break;
		}
		}
	}

	zipArchive.close();
	return true;
}

void RuntimeApp::ProcessEvents()
{
	auto& inputManager = INPUT_MANAGER();
	auto& keyboard = inputManager.GetKeyboard();
	auto& mouse = inputManager.GetMouse();

	// Process Events
	while ( SDL_PollEvent( &m_Event ) )
	{
		switch ( m_Event.type )
		{
		case SDL_EVENT_QUIT: m_bRunning = false; break;
		case SDL_EVENT_KEY_DOWN:
			keyboard.OnKeyPressed( m_Event.key.key );
			EVENT_DISPATCHER().EmitEvent( Scion::Core::Events::KeyEvent{
				.key = static_cast<int>( m_Event.key.key ), .eType = Scion::Core::Events::EKeyEventType::Pressed } );
			break;
		case SDL_EVENT_KEY_UP:
			keyboard.OnKeyReleased( m_Event.key.key );
			EVENT_DISPATCHER().EmitEvent( Scion::Core::Events::KeyEvent{
				.key = static_cast<int>( m_Event.key.key ), .eType = Scion::Core::Events::EKeyEventType::Released } );
			break;
		case SDL_EVENT_MOUSE_BUTTON_DOWN: mouse.OnBtnPressed( m_Event.button.button ); break;
		case SDL_EVENT_MOUSE_BUTTON_UP: mouse.OnBtnReleased( m_Event.button.button ); break;
		case SDL_EVENT_MOUSE_WHEEL:
			mouse.SetMouseWheelX( m_Event.wheel.x );
			mouse.SetMouseWheelY( m_Event.wheel.y );
			break;
		case SDL_EVENT_MOUSE_MOTION: mouse.SetMouseMoving( true ); break;
		case SDL_EVENT_GAMEPAD_BUTTON_DOWN: inputManager.GamepadBtnPressed( m_Event ); break;
		case SDL_EVENT_GAMEPAD_BUTTON_UP: inputManager.GamepadBtnReleased( m_Event ); break;
		case SDL_EVENT_GAMEPAD_ADDED: {
			int index = inputManager.AddGamepad( m_Event.jdevice.which );
			if ( index > 0 )
			{
				EVENT_DISPATCHER().EmitEvent( Scion::Core::Events::GamepadConnectEvent{
					.eConnectType = Scion::Core::Events::EGamepadConnectType::Connected, .index = index } );
			}

			break;
		}
		case SDL_EVENT_GAMEPAD_REMOVED: {
			int index = inputManager.RemoveGamepad( m_Event.jdevice.which );

			if ( index > 0 )
			{
				EVENT_DISPATCHER().EmitEvent( Scion::Core::Events::GamepadConnectEvent{
					.eConnectType = Scion::Core::Events::EGamepadConnectType::Disconnected, .index = index } );
			}

			break;
		}
		case SDL_EVENT_JOYSTICK_AXIS_MOTION: inputManager.GamepadAxisValues( m_Event ); break;
		case SDL_EVENT_JOYSTICK_HAT_MOTION: inputManager.GamepadHatValues( m_Event ); break;
		case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED: {
			m_pWindow->SetSize( m_Event.window.data1, m_Event.window.data2 );
			break;
		}
		default: break;
		}
	}
}

void RuntimeApp::Update()
{
	auto& coreGlobals = CORE_GLOBALS();
	auto& mainRegistry = MAIN_REGISTRY();
	auto* registry = mainRegistry.GetRegistry();

	double dt = coreGlobals.GetDeltaTime();
	coreGlobals.UpdateDeltaTime();

	// Clamp delta time to the target frame rate
	if ( dt < Scion::Core::TARGET_FRAME_TIME )
	{
		std::this_thread::sleep_for( std::chrono::duration<double>( Scion::Core::TARGET_FRAME_TIME - dt ) );
	}

	auto& scriptSystem = mainRegistry.GetContext<std::unique_ptr<ScriptingSystem>>();
	scriptSystem->Update( *registry );

	if ( coreGlobals.IsPhysicsEnabled() && !coreGlobals.IsPhysicsPaused() )
	{
		auto& pPhysicsWorld = mainRegistry.GetContext<Scion::Physics::PhysicsWorld>();
		pPhysicsWorld->Step( Scion::Core::TARGET_FRAME_TIME_F );

		auto& dispatch = mainRegistry.GetContext<std::unique_ptr<Scion::Core::Events::EventDispatcher>>();

		// If there are no listeners for contact events, don't emit event
		if ( dispatch->HasHandlers<Scion::Core::Events::ContactEvent>() )
		{
			if ( auto& pContactListener = mainRegistry.GetContext<std::unique_ptr<Scion::Physics::ContactListener>>() )
			{
				auto pUserDataA = pContactListener->GetUserDataA();
				auto pUserDataB = pContactListener->GetUserDataB();

				// Only emit contact event if both contacts are valid
				if ( pUserDataA && pUserDataB )
				{
					try
					{
						auto ObjectA = std::any_cast<Scion::Physics::ObjectData>( pUserDataA->userData );
						auto ObjectB = std::any_cast<Scion::Physics::ObjectData>( pUserDataB->userData );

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

		auto& pPhysicsSystem = mainRegistry.GetPhysicsSystem();
		pPhysicsSystem.Update( *registry );
	}

	auto& camera = mainRegistry.GetContext<std::unique_ptr<Camera2D>>();
	mainRegistry.GetAnimationSystem().Update( *registry, *camera );

#ifdef _DEBUG
	if ( INPUT_MANAGER().GetKeyboard().IsKeyJustPressed( SCION_KEY_F2 ) )
	{
		coreGlobals.ToggleRenderCollisions();
	}
#endif

	INPUT_MANAGER().UpdateInputs();
	camera->Update();

	registry->ClearPendingEntities();
}

void RuntimeApp::Render()
{
	auto& coreGlobals = CORE_GLOBALS();
	auto& mainRegistry = MAIN_REGISTRY();
	auto& renderer = mainRegistry.GetRenderer();
	auto* registry = mainRegistry.GetRegistry();

	int w, h;
	SDL_GetWindowSize( m_pWindow->GetWindow().get(), &w, &h );

	renderer.SetViewport( 0, 0, w, h );
	renderer.SetClearColor( 0.0f, 0.0f, 0.0f, 1.f );
	renderer.ClearBuffers( true, true, false );

	auto& camera = mainRegistry.GetContext<std::unique_ptr<Camera2D>>();
	mainRegistry.GetRenderSystem().Update( *mainRegistry.GetRegistry(), *camera );
	mainRegistry.GetRenderUISystem().Update( *mainRegistry.GetRegistry() );

	if ( coreGlobals.RenderCollidersEnabled() )
	{
		mainRegistry.GetRenderShapeSystem().Update( *mainRegistry.GetRegistry(), *camera );
	}

	auto& scriptSystem = mainRegistry.GetContext<std::unique_ptr<ScriptingSystem>>();
	scriptSystem->Render( *registry );

	SDL_GL_SwapWindow( m_pWindow->GetWindow().get() );
}

void RuntimeApp::CleanUp()
{
	SDL_Quit();
}

} // namespace Scion::Engine
