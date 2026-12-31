#include <gtest/gtest.h>
#include "Rendering/Buffers/UniformBufferTypes.h"
#include "Core/CoreUtilities/EngineShaders.h"

#include <glm/gtc/matrix_transform.hpp>
#include <cstddef>
#include <string>
#include <vector>

using namespace Scion::Rendering;

TEST( UniformBufferTypesTests, CameraBlockMatchesStd140Layout )
{
	EXPECT_EQ( sizeof( CameraBlock ), 80u );
	EXPECT_EQ( offsetof( CameraBlock, projection ), 0u );
	EXPECT_EQ( offsetof( CameraBlock, viewport ), 64u );
	EXPECT_EQ( alignof( CameraBlock ), 16u );
}

TEST( UniformBufferTypesTests, FrameBlockMatchesStd140Layout )
{
	EXPECT_EQ( sizeof( FrameBlock ), 32u );
	EXPECT_EQ( offsetof( FrameBlock, ambient ), 0u );
	EXPECT_EQ( offsetof( FrameBlock, flags ), 16u );
	EXPECT_EQ( alignof( FrameBlock ), 16u );
}

TEST( UniformBufferTypesTests, BindingPointsAreDistinct )
{
	EXPECT_EQ( UBO_BINDING_CAMERA, 0u );
	EXPECT_EQ( UBO_BINDING_FRAME, 1u );
}

TEST( UniformBufferTypesTests, MakeCameraBlockFillsViewport )
{
	const glm::mat4 projection = glm::translate( glm::mat4{ 1.f }, glm::vec3{ 3.f, 4.f, 0.f } );
	const CameraBlock block = MakeCameraBlock( projection, 1280, 720 );

	EXPECT_EQ( block.projection, projection );
	EXPECT_FLOAT_EQ( block.viewport.x, 1280.f );
	EXPECT_FLOAT_EQ( block.viewport.y, 720.f );
	EXPECT_FLOAT_EQ( block.viewport.z, 1.f / 1280.f );
	EXPECT_FLOAT_EQ( block.viewport.w, 1.f / 720.f );
}

TEST( UniformBufferTypesTests, MakeCameraBlockHandlesZeroSize )
{
	const CameraBlock block = MakeCameraBlock( glm::mat4{ 1.f }, 0, 0 );

	EXPECT_FLOAT_EQ( block.viewport.x, 0.f );
	EXPECT_FLOAT_EQ( block.viewport.y, 0.f );
	EXPECT_FLOAT_EQ( block.viewport.z, 0.f );
	EXPECT_FLOAT_EQ( block.viewport.w, 0.f );
}

TEST( UniformBufferTypesTests, MakeFrameBlockPacksFlags )
{
	const FrameBlock block = MakeFrameBlock( glm::vec3{ 0.25f, 0.5f, 0.75f }, true, false, 12.5f );

	EXPECT_FLOAT_EQ( block.ambient.r, 0.25f );
	EXPECT_FLOAT_EQ( block.ambient.g, 0.5f );
	EXPECT_FLOAT_EQ( block.ambient.b, 0.75f );
	EXPECT_FLOAT_EQ( block.ambient.a, 1.f );
	EXPECT_FLOAT_EQ( block.flags.x, 0.f );
	EXPECT_FLOAT_EQ( block.flags.y, 12.5f );
	EXPECT_FLOAT_EQ( block.flags.z, 0.f );
	EXPECT_FLOAT_EQ( block.flags.w, 0.f );

	const FrameBlock other = MakeFrameBlock( glm::vec3{ 1.f }, false, true, 0.f );
	EXPECT_FLOAT_EQ( other.ambient.a, 0.f );
	EXPECT_FLOAT_EQ( other.flags.x, 1.f );
}

TEST( EngineShaderTests, VertexShadersReadTheCameraBlock )
{
	const std::vector<std::string> vertexShaders{ Scion::Core::Shaders::basicShaderVert,
												  Scion::Core::Shaders::circleShaderVert,
												  Scion::Core::Shaders::fontShaderVert,
												  Scion::Core::Shaders::colorShaderVert,
												  Scion::Core::Shaders::pickingShaderVert };

	for ( const auto& source : vertexShaders )
	{
		EXPECT_NE( source.find( "uniform CameraBlock" ), std::string::npos ) << source;
		EXPECT_NE( source.find( "binding = 0" ), std::string::npos ) << source;
		EXPECT_EQ( source.find( "uniform mat4 uProjection" ), std::string::npos ) << source;
	}
}

TEST( EngineShaderTests, AllShadersUseGlsl450Core )
{
	const std::vector<std::string> shaders{ Scion::Core::Shaders::basicShaderVert,
											Scion::Core::Shaders::basicShaderFrag,
											Scion::Core::Shaders::circleShaderVert,
											Scion::Core::Shaders::circleShaderFrag,
											Scion::Core::Shaders::fontShaderVert,
											Scion::Core::Shaders::fontShaderFrag,
											Scion::Core::Shaders::colorShaderVert,
											Scion::Core::Shaders::colorShaderFrag,
											Scion::Core::Shaders::pickingShaderVert,
											Scion::Core::Shaders::pickingShaderFrag };

	for ( const auto& source : shaders )
	{
		EXPECT_NE( source.find( "#version 450 core" ), std::string::npos ) << source;
		EXPECT_EQ( source.find( "#version 460" ), std::string::npos ) << source;
	}
}
