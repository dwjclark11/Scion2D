#pragma once
#include <glad/glad.h>

namespace Scion::Rendering
{
// One triangle that covers the whole screen. The vertex shader builds the corners from gl_VertexID.
class FullscreenTriangle
{
  public:
	FullscreenTriangle();
	~FullscreenTriangle();
	FullscreenTriangle( const FullscreenTriangle& ) = delete;
	FullscreenTriangle& operator=( const FullscreenTriangle& ) = delete;

	void Draw() const;

  private:
	GLuint m_VAO{ 0 };
};
} // namespace Scion::Rendering


