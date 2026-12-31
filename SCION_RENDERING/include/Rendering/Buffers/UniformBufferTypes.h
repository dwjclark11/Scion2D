#pragma once

#include <glm/glm.hpp>
#include <cstddef>
#include <cstdint>

namespace Scion::Rendering
{
// Binding points. The same numbers are written in the GLSL layout( binding = N ) of every engine shader.
constexpr uint32_t UBO_BINDING_CAMERA = 0;
constexpr uint32_t UBO_BINDING_FRAME = 1;

// std140, only mat4 and vec4 members so no padding is needed

// binding 0
struct alignas( 16 ) CameraBlock
{
	glm::mat4 projection;
	glm::vec4 viewport; // x = width, y = height, z = 1 / width, w = 1 / height
};

// binding 1
struct alignas( 16 ) FrameBlock
{
	glm::vec4 ambient; // rgb = scene ambient, a = lighting enabled (0 or 1)
	glm::vec4 flags;   // x = normal maps enabled, y = time in seconds, zw unused
};

static_assert( sizeof( CameraBlock ) == 80, "CameraBlock must match the std140 layout" );
static_assert( offsetof( CameraBlock, projection ) == 0, "CameraBlock::projection offset" );
static_assert( offsetof( CameraBlock, viewport ) == 64, "CameraBlock::viewport offset" );

static_assert( sizeof( FrameBlock ) == 32, "FrameBlock must match the std140 layout" );
static_assert( offsetof( FrameBlock, ambient ) == 0, "FrameBlock::ambient offset" );
static_assert( offsetof( FrameBlock, flags ) == 16, "FrameBlock::flags offset" );

[[nodiscard]] inline CameraBlock MakeCameraBlock( const glm::mat4& projection, int width, int height )
{
	const float fWidth = static_cast<float>( width );
	const float fHeight = static_cast<float>( height );

	return CameraBlock{
		projection,
		glm::vec4{ fWidth, fHeight, fWidth > 0.f ? 1.f / fWidth : 0.f, fHeight > 0.f ? 1.f / fHeight : 0.f } };
}

[[nodiscard]] inline FrameBlock MakeFrameBlock( const glm::vec3& ambient, bool bLightingEnabled,
												bool bNormalMapsEnabled, float timeInSeconds )
{
	return FrameBlock{ glm::vec4{ ambient, bLightingEnabled ? 1.f : 0.f },
					   glm::vec4{ bNormalMapsEnabled ? 1.f : 0.f, timeInSeconds, 0.f, 0.f } };
}
} // namespace Scion::Rendering
