#pragma once
#include "Rendering/Buffers/LightTypes.h"
#include <glad/glad.h>
#include <cstddef>
#include <span>

namespace Scion::Rendering
{
class Shader;

// Draws lights as instanced quads, one instance per light, into the bound light buffer.
// The quad corners come from gl_VertexID in the shader, so the only buffer is the instance buffer.
class LightBatchRenderer
{
  public:
	LightBatchRenderer();
	~LightBatchRenderer();
	LightBatchRenderer( const LightBatchRenderer& ) = delete;
	LightBatchRenderer& operator=( const LightBatchRenderer& ) = delete;

	// Most lights drawn in one call. Does nothing when the capacity is the same.
	// A different value reallocates the instance buffer. No shader is touched.
	void SetCapacity( size_t maxLights );
	[[nodiscard]] size_t GetCapacity() const { return m_Capacity; }
	// Size of the instance buffer on the GPU
	[[nodiscard]] size_t GetBufferBytes() const { return m_Capacity * sizeof( LightInstance ); }

	// Adds the lights on top of what is in the light buffer. Lights past the capacity are not drawn.
	// Returns how many were drawn.
	size_t Render( const Shader& shader, std::span<const LightInstance> lights );

  private:
	GLuint m_VAO{ 0 };
	GLuint m_InstanceBuffer{ 0 };
	size_t m_Capacity{ 0 };
};
} // namespace Scion::Rendering
