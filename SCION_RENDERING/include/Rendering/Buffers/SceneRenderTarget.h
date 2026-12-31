#pragma once
#include <glad/glad.h>
#include <glm/glm.hpp>
#include <vector>

namespace Scion::Rendering
{
// Offscreen target for the lighting path: scene color (RGBA8), an optional scene normal attachment (RGBA8,
// second color attachment) and a light buffer (RGBA16F).
// Callers only bind, clear and sample it, so more scene attachments can be added inside this class.
class SceneRenderTarget
{
  public:
	SceneRenderTarget() = default;
	~SceneRenderTarget();
	SceneRenderTarget( const SceneRenderTarget& ) = delete;
	SceneRenderTarget& operator=( const SceneRenderTarget& ) = delete;

	// Does nothing when the size and the normals flag are unchanged. Otherwise the old objects are deleted and new
	// ones created. bNormals adds the scene normal attachment.
	bool Resize( int width, int height, bool bNormals = false );

	// Both also set the viewport to the full target
	void BindScene() const;
	void BindLight() const;

	void ClearScene() const;
	void ClearLight( const glm::vec3& ambient ) const;

	void BindTextures( GLuint sceneUnit, GLuint lightUnit ) const;
	// Does nothing when the target has no normal attachment
	void BindNormals( GLuint normalUnit ) const;

	[[nodiscard]] bool IsValid() const { return m_SceneFbo != 0 && m_LightFbo != 0; }
	[[nodiscard]] int Width() const { return m_Width; }
	[[nodiscard]] int Height() const { return m_Height; }
	[[nodiscard]] bool HasNormals() const { return m_SceneTextures.size() > 1; }
	// 0 when the target has no normal attachment
	[[nodiscard]] GLuint GetNormalTexture() const { return HasNormals() ? m_SceneTextures[ 1 ] : 0; }
	// Bytes of the scene color, the optional normals and the light buffer
	[[nodiscard]] size_t GetTextureBytes() const;
	[[nodiscard]] GLuint GetSceneTexture() const { return m_SceneTextures.empty() ? 0 : m_SceneTextures.front(); }
	[[nodiscard]] GLuint GetLightTexture() const { return m_LightTexture; }

  private:
	void Destroy();

	static GLuint CreateTexture( GLenum format, int width, int height, const char* label );
	static GLuint CreateFramebuffer( const std::vector<GLuint>& textures, const char* label );

  private:
	std::vector<GLuint> m_SceneTextures;
	GLuint m_LightTexture{ 0 };
	GLuint m_SceneFbo{ 0 };
	GLuint m_LightFbo{ 0 };
	int m_Width{ 0 };
	int m_Height{ 0 };
};
} // namespace Scion::Rendering
