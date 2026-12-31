#pragma once

#include "Rendering/Buffers/UniformBufferTypes.h"
#include <glad/glad.h>

namespace Scion::Rendering
{
class Camera2D;

class UniformBufferManager
{
  public:
	UniformBufferManager();
	~UniformBufferManager();

	UniformBufferManager( const UniformBufferManager& ) = delete;
	UniformBufferManager& operator=( const UniformBufferManager& ) = delete;

	/*
	 * @brief Uploads the camera block (binding 0). Call before drawing with any engine shader.
	 * The upload is skipped when the block is the same as the last one sent.
	 */
	void SetCamera( const Camera2D& camera );
	void SetCamera( const glm::mat4& projection, int width, int height );

	// Uploads the frame block (binding 1)
	void SetFrame( const glm::vec3& ambient, bool bLightingEnabled, bool bNormalMapsEnabled, float timeInSeconds );

  private:
	GLuint m_CameraUBO;
	GLuint m_FrameUBO;
	CameraBlock m_LastCamera;
	bool m_bHasCamera;
};
} // namespace Scion::Rendering
