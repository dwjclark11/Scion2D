#include <gtest/gtest.h>
#include "Core/CoreUtilities/EngineShaders.h"

#include <string>

namespace
{
TEST( CompositeShaderTests, UseGlsl450Core )
{
	for ( const std::string source :
		  { Scion::Core::Shaders::compositeShaderVert, Scion::Core::Shaders::compositeShaderFrag } )
	{
		EXPECT_NE( source.find( "#version 450 core" ), std::string::npos ) << source;
		EXPECT_EQ( source.find( "#version 460" ), std::string::npos ) << source;
	}
}

TEST( CompositeShaderTests, SamplersUseTheUnitsTheTargetBindsTo )
{
	const std::string frag{ Scion::Core::Shaders::compositeShaderFrag };
	EXPECT_NE( frag.find( "layout( binding = 0 ) uniform sampler2D uScene" ), std::string::npos );
	EXPECT_NE( frag.find( "layout( binding = 1 ) uniform sampler2D uLight" ), std::string::npos );
}

TEST( CompositeShaderTests, FragmentReadsTexelsWithoutFiltering )
{
	const std::string frag{ Scion::Core::Shaders::compositeShaderFrag };
	EXPECT_NE( frag.find( "texelFetch( uScene" ), std::string::npos );
	EXPECT_NE( frag.find( "texelFetch( uLight" ), std::string::npos );
	EXPECT_EQ( frag.find( "texture(" ), std::string::npos );
}

TEST( CompositeShaderTests, VertexNeedsNoVertexBufferOrCameraBlock )
{
	const std::string vert{ Scion::Core::Shaders::compositeShaderVert };
	EXPECT_NE( vert.find( "gl_VertexID" ), std::string::npos );
	EXPECT_EQ( vert.find( "in vec" ), std::string::npos );
	EXPECT_EQ( vert.find( "CameraBlock" ), std::string::npos );
}
} // namespace
