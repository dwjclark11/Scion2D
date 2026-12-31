#pragma once
#include <sol/sol.hpp>

namespace Scion::Core::ECS
{
class Registry;
}

namespace Scion::Rendering
{
class Camera2D;
class SpriteBatchRenderer;
} // namespace Scion::Rendering

namespace Scion::Core::Systems
{
class LightingPipeline;
struct LightingStats;

class RenderSystem
{
  public:
	RenderSystem();
	~RenderSystem();

	void Update( Scion::Core::ECS::Registry& registry, Scion::Rendering::Camera2D& camera );

	/*
	 * @brief What the last lit frame did, and the GPU time of the whole Update when timing is on.
	 * Timing is off by default.
	 */
	[[nodiscard]] const LightingStats& GetLightingStats() const;
	void SetGpuTimingEnabled( bool bEnabled );
	[[nodiscard]] bool GetGpuMs( float& outMs ) const;
	static void CreateRenderSystemLuaBind( sol::state& lua, Scion::Core::ECS::Registry& registry );

  private:
	std::unique_ptr<Scion::Rendering::SpriteBatchRenderer> m_pBatchRenderer;
	std::unique_ptr<LightingPipeline> m_pLightingPipeline;
};
} // namespace Scion::Core::Systems
