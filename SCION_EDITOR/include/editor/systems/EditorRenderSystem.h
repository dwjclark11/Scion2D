#pragma once
#include <glm/glm.hpp>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_set>

namespace Scion::Core
{
namespace ECS
{
class Registry;
}
} // namespace Scion::Core

namespace Scion::Core::Systems
{
class LightingPipeline;
struct LightingStats;
} // namespace Scion::Core::Systems

namespace Scion::Rendering
{
class Camera2D;
class SpriteBatchRenderer;
} // namespace Scion::Rendering

namespace Scion::Editor
{

class EditorRenderSystem
{
  public:
	EditorRenderSystem();
	~EditorRenderSystem();

	/*
	 * @brief Loops through all of the entities in the registry that have a sprite
	 * and transform component. Applies all the necessary transformations and adds them
	 * to a Batch to be rendered. Tiles on a hidden layer are skipped, nothing else is.
	 */
	void Update( Scion::Core::ECS::Registry& registry, Scion::Rendering::Camera2D& camera,
				 const std::unordered_set<int>& hiddenLayers = {} );

	/*
	 * @brief Preview lighting in the edit view. This is editor state, it is not saved in the scene.
	 * On by default. Off draws the scene unlit, so tile editing in a dark scene stays easy.
	 * The edit view is only lit when the Enable Lighting project setting is on too.
	 */
	void SetPreviewLighting( bool bEnabled ) { m_bPreviewLighting = bEnabled; }
	[[nodiscard]] bool IsPreviewLightingEnabled() const { return m_bPreviewLighting; }

	// Debug view: draws the scene normals instead of the lit scene. Only has an effect while normal maps are on.
	void SetShowNormals( bool bShow );
	[[nodiscard]] bool IsShowingNormals() const;

	/*
	 * @brief The ambient and the name of the scene shown. Read again every frame.
	 */
	void SetPreviewScene( std::string_view sSceneName, const glm::vec3& ambient );

	/*
	 * @brief What the last lit frame did, and the GPU time of the whole Update when timing is on.
	 * Timing is off by default.
	 */
	[[nodiscard]] const Scion::Core::Systems::LightingStats& GetLightingStats() const;
	void SetGpuTimingEnabled( bool bEnabled );
	[[nodiscard]] bool GetGpuMs( float& outMs ) const;

  private:
	std::unique_ptr<Scion::Rendering::SpriteBatchRenderer> m_pBatchRenderer;
	std::unique_ptr<Scion::Core::Systems::LightingPipeline> m_pLightingPipeline;
	glm::vec3 m_PreviewAmbient{ 1.f };
	std::string m_sPreviewSceneName;
	bool m_bPreviewLighting{ true };
};
} // namespace Scion::Editor

using EditorRenderSystemPtr = std::unique_ptr<Scion::Editor::EditorRenderSystem>;
