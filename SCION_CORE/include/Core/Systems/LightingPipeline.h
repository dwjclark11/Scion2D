#pragma once
#include <Rendering/Utils/GLStateScope.h>
#include <Rendering/Buffers/LightTypes.h>
#include <Rendering/Utils/GpuTimer.h>
#include <glm/glm.hpp>

#include "Core/Systems/LightCollector.h"
#include "Core/Systems/TargetRetry.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string_view>
#include <utility>
#include <vector>

namespace Scion::Core::ECS
{
class Registry;
}

namespace Scion::Rendering
{
class Camera2D;
class SceneRenderTarget;
class FullscreenTriangle;
class LightBatchRenderer;
class Shader;
} // namespace Scion::Rendering

namespace Scion::Core::Systems
{
class LightingSystem;

// What a scene pass needs to light one frame. The pointers only have to live until the ScenePass ends.
struct SceneLighting
{
	ECS::Registry* pRegistry{ nullptr };
	const Scion::Rendering::Camera2D* pCamera{ nullptr };
	glm::vec3 ambient{ 1.f };
	// Names the scene for the Max Lights warning, which is logged once per scene
	std::string_view sSceneName{};
	// False draws exactly as before: nothing is allocated and nothing is changed
	bool bEnabled{ false };
	// Adds the scene normal attachment. The caller then draws with the shader that writes it and gives every
	// sprite a normal texture. Ignored while bEnabled is false.
	bool bNormalMaps{ false };
};

// What the last lit frame did. For the editor profiler and for measuring.
struct LightingStats
{
	// Counts every render of the scene, lit or not. A display can tell a stopped view from a steady one.
	std::uint64_t frames{ 0 };
	// False when the last frame was drawn without lighting
	bool bActive{ false };
	// Lights that reach the view, before the Max Lights cut
	std::size_t lightsFound{ 0 };
	std::size_t lightsDrawn{ 0 };
	std::size_t maxLights{ 0 };
	int width{ 0 };
	int height{ 0 };
	// Scene color (RGBA8), scene normals (RGBA8, only with normal maps) and the light buffer (RGBA16F)
	std::size_t targetBytes{ 0 };
	std::size_t instanceBufferBytes{ 0 };
	// The last lit frame had the scene normal attachment
	bool bNormalMaps{ false };
};

/*
 * @brief Shared by RenderSystem and EditorRenderSystem. Sprites are drawn into an offscreen scene target,
 * a light buffer is filled, and the two are multiplied into the framebuffer that was bound before.
 * Nothing is allocated or changed while the pipeline is off.
 */
class LightingPipeline
{
  public:
	// Drawing between BeginScenePass and the end of the ScenePass goes to the scene target.
	// The lights and the composite run when the ScenePass is destroyed, so early returns are safe.
	class ScenePass
	{
	  public:
		ScenePass() = default;
		explicit ScenePass( LightingPipeline* pPipeline )
			: m_pPipeline{ pPipeline }
		{
		}
		~ScenePass();

		ScenePass( const ScenePass& ) = delete;
		ScenePass& operator=( const ScenePass& ) = delete;
		ScenePass& operator=( ScenePass&& ) = delete;
		ScenePass( ScenePass&& other ) noexcept
			: m_pPipeline{ std::exchange( other.m_pPipeline, nullptr ) }
		{
		}

		[[nodiscard]] bool IsActive() const { return m_pPipeline != nullptr; }
		// True when the scene target has the normal attachment, so sprites must be drawn with normals
		[[nodiscard]] bool UsesNormals() const { return m_pPipeline != nullptr && m_pPipeline->m_bNormalsActive; }

	  private:
		LightingPipeline* m_pPipeline{ nullptr };
	};

	LightingPipeline();
	~LightingPipeline();

	// Returns an inactive pass when lighting is off or could not be set up. The caller then draws as before.
	[[nodiscard]] ScenePass BeginScenePass( const SceneLighting& lighting );

	// The Enable Lighting project setting
	[[nodiscard]] static bool IsProjectLightingEnabled();
	// Enable Lighting and Normal Maps are both on
	[[nodiscard]] static bool IsProjectNormalMapsEnabled();

	// Debug view: the composite draws the scene normal attachment instead of the lit scene.
	// Only has an effect while normal maps are active.
	void SetShowNormals( bool bShow ) { m_bShowNormals = bShow; }
	[[nodiscard]] bool IsShowingNormals() const { return m_bShowNormals; }

	[[nodiscard]] const LightingStats& GetStats() const { return m_Stats; }

	// GPU timing of everything between MeasureGpu and the end of the returned scope, lit or not.
	// Off by default, a timer query is cheap but not free. Turning it off frees the queries.
	void SetGpuTimingEnabled( bool bEnabled );
	[[nodiscard]] bool IsGpuTimingEnabled() const { return m_pGpuTimer != nullptr; }
	// Null until the first result is in
	[[nodiscard]] const Scion::Rendering::GpuTimer* GetGpuTimer() const { return m_pGpuTimer.get(); }
	// Declare this before the ScenePass, so the composite is inside the measured time
	[[nodiscard]] Scion::Rendering::GpuTimer::Scope MeasureGpu()
	{
		return Scion::Rendering::GpuTimer::Scope{ m_pGpuTimer.get() };
	}

  private:
	bool Initialize();
	void Finish();
	void RenderLights();
	void Composite();

  private:
	Scion::Rendering::GLStateScope m_SavedState;
	std::unique_ptr<Scion::Rendering::SceneRenderTarget> m_pTarget;
	std::unique_ptr<Scion::Rendering::FullscreenTriangle> m_pTriangle;
	std::unique_ptr<Scion::Rendering::Shader> m_pCompositeShader;
	std::unique_ptr<Scion::Rendering::Shader> m_pLightShader;
	std::unique_ptr<Scion::Rendering::LightBatchRenderer> m_pLightRenderer;
	std::unique_ptr<LightingSystem> m_pLightingSystem;
	std::vector<Scion::Rendering::LightInstance> m_Lights;
	ECS::Registry* m_pRegistry{ nullptr };
	const Scion::Rendering::Camera2D* m_pCamera{ nullptr };
	std::unique_ptr<Scion::Rendering::GpuTimer> m_pGpuTimer;
	LightCollector::CapWarning m_CapWarning;
	LightingStats m_Stats;
	// Only valid between BeginScenePass and the end of the pass
	std::string_view m_sSceneName{};
	std::size_t m_SceneKey{ 0 };
	glm::vec3 m_Ambient{ 1.f };
	TargetRetry m_TargetRetry;
	bool m_bInitFailed{ false };
	bool m_bNormalsActive{ false };
	bool m_bShowNormals{ false };
};
} // namespace Scion::Core::Systems
