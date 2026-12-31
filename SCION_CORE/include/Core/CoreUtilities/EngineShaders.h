#pragma once
#include <string>
#include <string_view>

// Camera uniform block, binding 0. Must match CameraBlock and UBO_BINDING_CAMERA in UniformBufferTypes.h
#define SCION_CAMERA_BLOCK_GLSL                                                                                        \
	"layout( std140, binding = 0 ) uniform CameraBlock\n{\n\tmat4 uProjection;\n\tvec4 uViewport;\n};\n"

namespace Scion::Core::Shaders
{
static const char* basicShaderVert = R"(
#version 450 core
layout (location = 0) in vec2 aPosition;
layout (location = 1) in vec2 aTexCoords;
layout (location = 2) in vec4 aColor;

out vec2 fragUVs;
out vec4 fragColor;
)" SCION_CAMERA_BLOCK_GLSL R"(

void main()
{
	gl_Position = uProjection * vec4(aPosition.x, aPosition.y, 0.0, 1.0);
	fragUVs = aTexCoords;
	fragColor = aColor;
}
)";

static const char* basicShaderFrag = R"(
#version 450 core

in vec2 fragUVs;
in vec4 fragColor;
layout( location = 0 ) out vec4 color;
uniform sampler2D uTexture;

#ifdef USE_NORMALS
layout( location = 1 ) out vec4 normalOut;
layout( binding = 1 ) uniform sampler2D tNormal;
#endif

void main()
{
	vec4 textureColor = texture(uTexture, fragUVs);
	color = textureColor * fragColor; 

#ifdef USE_NORMALS
	// Turn the normal from texture space into screen space, so rotated and flipped sprites are lit correctly
	vec3 normal = clamp( ( texture( tNormal, fragUVs ).rgb * 255.0 - 128.0 ) / 127.0, -1.0, 1.0 );

	vec2 uvDx = dFdx( fragUVs );
	vec2 uvDy = dFdy( fragUVs );
	float det = uvDx.x * uvDy.y - uvDy.x * uvDx.y;

	if ( det != 0.0 )
	{
		// Screen directions of +u (right) and -v (up in the normal map)
		vec2 right = normalize( vec2( uvDy.y, -uvDx.y ) * sign( det ) );
		vec2 up = normalize( vec2( uvDy.x, -uvDx.x ) * sign( det ) );
		normal.xy = right * normal.x + up * normal.y;
	}

	// The alpha is the alpha of the lit pixel, so a transparent pixel has no normal
	normalOut = vec4( ( normal * 127.0 + 128.0 ) / 255.0, color.a );
#endif
}
)";

static const char* circleShaderVert = R"(
#version 450 core

layout (location = 0) in vec2 aPosition;
layout (location = 1) in vec2 aUVs;
layout (location = 2) in vec4 aColor;
layout (location = 3) in float aLineThickness;

out vec2 fragUVs;
out vec4 fragColor;
out float fragLineThickness;

)" SCION_CAMERA_BLOCK_GLSL R"(

void main()
{
	gl_Position = uProjection * vec4(aPosition, 0.0, 1.0);
	fragUVs = aUVs;
	fragColor = aColor;
	fragLineThickness = aLineThickness;
}
)";

static const char* circleShaderFrag = R"(
#version 450 core

in vec2 fragUVs;
in vec4 fragColor;
in float fragLineThickness;

out vec4 color;

void main()
{
	// length calculates the length of the given vector
	float distance = 1 - length(fragUVs);

	// fwidth - return the sum of the absolute value of derivatives in x and y
	float wd = fwidth(distance);

	// smoothstep will perform an interpolation between the two values
	float circle = smoothstep(0, wd, distance); 

	circle *= smoothstep(fragLineThickness + wd, fragLineThickness, distance);
    
	if (circle == 0.0)
		discard;

	color = fragColor;
	color.a *= circle;
}
)";

static const char* fontShaderVert = R"(
#version 450 core

layout(location = 0) in vec2 position;
layout(location = 1) in vec4 color;
layout(location = 2) in vec2 uvs;

)" SCION_CAMERA_BLOCK_GLSL R"(

out vec4 vertexColor;
out vec2 vertexUVs;

void main()
{
	gl_Position = uProjection * vec4(position.x, position.y, 0.0, 1.0);
	vertexColor = color;
	vertexUVs = uvs;
}
)";

static const char* fontShaderFrag = R"(
#version 450 core

in vec4 vertexColor;
in vec2 vertexUVs;

uniform sampler2D atlas;

out vec4 finalColor;

void main()
{
	vec4 pixelColor = vec4(1, 1, 1, texture(atlas, vertexUVs).r);
	finalColor = pixelColor * vertexColor;
}
)";

static const char* colorShaderVert = R"(
#version 450 core

layout(location = 0) in vec2 vertexPosition;
layout(location = 1) in vec4 vertexColor;

out vec4 fragmentColor;
)" SCION_CAMERA_BLOCK_GLSL R"(

void main()
{
	gl_Position.xy = (uProjection * vec4(vertexPosition, 0.0, 1.0)).xy;
	gl_Position.z = 0.0;
	gl_Position.w = 1.0;

	fragmentColor = vertexColor;
}
)";

static const char* colorShaderFrag = R"(
#version 450 core

in vec4 fragmentColor;

out vec4 color;

void main()
{
	color = fragmentColor;
}
)";

static const char* pickingShaderVert = R"(
#version 450 core

layout(location = 0) in vec2 vertexPosition;
layout(location = 1) in vec2 vertexUV;
layout(location = 2) in int inEntityID;

out vec2 fragmentUV;
flat out int outEntityID;

)" SCION_CAMERA_BLOCK_GLSL R"(

void main()
{
	gl_Position = uProjection *  vec4(vertexPosition, 0.0, 1.0);
	
	fragmentUV = vertexUV;
	outEntityID = inEntityID;
}
)";

static const char* pickingShaderFrag = R"(
#version 450 core

in vec2 fragmentUV;
flat in int outEntityID;

out int color;

uniform sampler2D uSpriteTexture;

void main()
{
	
	vec4 textureColor = texture(uSpriteTexture, fragmentUV);

	if (textureColor.a < 0.5)
	{
		discard;
	}

	color = outEntityID;
}
)";

static const char* lightShaderVert = R"(
#version 450 core
layout (location = 0) in vec4 aPositionRadiusFalloff;
layout (location = 1) in vec4 aColorType;
layout (location = 2) in vec4 aSpot;

)" SCION_CAMERA_BLOCK_GLSL R"(

out vec2 fragOffset;
out vec2 fragWorld;
flat out vec2 fragCenter;
flat out vec3 fragColor;
flat out float fragFalloff;
flat out float fragType;
flat out vec2 fragDirection;
flat out vec2 fragCone;
flat out float fragHeight;

void main()
{
	vec2 corner = vec2( float( gl_VertexID & 1 ), float( gl_VertexID >> 1 ) ) * 2.0 - 1.0;
	vec2 world = aPositionRadiusFalloff.xy + corner * aPositionRadiusFalloff.z;
	gl_Position = uProjection * vec4( world, 0.0, 1.0 );

	fragOffset = corner;
	fragWorld = world;
	fragCenter = aPositionRadiusFalloff.xy;
	fragHeight = aSpot.w;
	fragColor = aColorType.rgb;
	fragFalloff = aPositionRadiusFalloff.w;
	fragType = aColorType.w;
	fragDirection = vec2( cos( aSpot.x ), sin( aSpot.x ) );
	fragCone = aSpot.yz;
}
)";

static const char* lightShaderFrag = R"(
#version 450 core

in vec2 fragOffset;
in vec2 fragWorld;
flat in vec2 fragCenter;
flat in vec3 fragColor;
flat in float fragFalloff;
flat in float fragType;
flat in vec2 fragDirection;
flat in vec2 fragCone;
flat in float fragHeight;

out vec4 color;

// The scene normal attachment. Only read when uNormalMaps is 1.
layout( binding = 0 ) uniform sampler2D uNormals;
uniform int uNormalMaps;

// How much the normal at this pixel turns the light toward or away from the surface.
// A flat normal gives exactly 1, so a sprite without a normal map looks the same as with normal maps off.
float NormalFactor()
{
	if ( uNormalMaps == 0 || fragHeight <= 0.0 )
		return 1.0;

	vec4 sceneNormal = texelFetch( uNormals, ivec2( gl_FragCoord.xy ), 0 );
	if ( sceneNormal.a <= 0.0 )
		return 1.0;

	// Byte 128 is exactly 0, so the flat normal (128, 128, 255) is exactly (0, 0, 1) and gives a factor of exactly 1.
	// rgb * 2 - 1 would leave 0.004 in x and y, which grows with the distance to a low light.
	vec3 normal = clamp( ( sceneNormal.rgb * 255.0 - 128.0 ) / 127.0, -1.0, 1.0 );
	if ( dot( normal, normal ) < 0.0001 )
		return 1.0;

	// Normal maps are OpenGL style, +Y (green) points up on the screen. World y grows downward, so flip it once.
	normal.y = -normal.y;
	normal = normalize( normal );

	vec3 toLight = normalize( vec3( fragCenter - fragWorld, fragHeight ) );
	return clamp( dot( normal, toLight ) / toLight.z, 0.0, 2.0 );
}

void main()
{
	float distance = length( fragOffset );
	if ( distance >= 1.0 )
		discard;

	float attenuation = pow( 1.0 - distance, fragFalloff );

	float cone = 1.0;
	if ( fragType > 0.5 )
	{
		float cosAngle = distance > 0.00001 ? dot( fragOffset / distance, fragDirection ) : 1.0;
		cone = ( fragCone.x - fragCone.y ) > 0.00001 ? smoothstep( fragCone.y, fragCone.x, cosAngle )
													  : step( fragCone.y, cosAngle );
	}

	color = vec4( fragColor * attenuation * cone * NormalFactor(), 1.0 );
}
)";

static const char* compositeShaderVert = R"(
#version 450 core

void main()
{
	vec2 corner = vec2( float( ( gl_VertexID << 1 ) & 2 ), float( gl_VertexID & 2 ) );
	gl_Position = vec4( corner * 2.0 - 1.0, 0.0, 1.0 );
}
)";

static const char* compositeShaderFrag = R"(
#version 450 core

layout( binding = 0 ) uniform sampler2D uScene;
layout( binding = 1 ) uniform sampler2D uLight;
layout( binding = 2 ) uniform sampler2D uNormals;

uniform vec2 uOrigin;
// 1 draws the scene normal attachment instead of the lit scene, a debug view
uniform int uShowNormals;

out vec4 color;

void main()
{
	ivec2 texel = ivec2( gl_FragCoord.xy - uOrigin );

	if ( uShowNormals != 0 )
	{
		color = vec4( texelFetch( uNormals, texel, 0 ).rgb, 1.0 );
		return;
	}

	vec4 scene = texelFetch( uScene, texel, 0 );
	vec3 light = texelFetch( uLight, texel, 0 ).rgb;
	color = vec4( scene.rgb * light, scene.a );
}
)";

// Returns the shader source with "#define sDefine" on the line after #version. Returns the source unchanged if it
// has no #version line.
[[nodiscard]] inline std::string WithDefine( std::string_view sSource, std::string_view sDefine )
{
	const auto versionPos = sSource.find( "#version" );
	if ( versionPos == std::string_view::npos )
		return std::string{ sSource };

	const auto lineEnd = sSource.find( '\n', versionPos );
	if ( lineEnd == std::string_view::npos )
		return std::string{ sSource };

	std::string result;
	result.reserve( sSource.size() + sDefine.size() + 10 );
	result.append( sSource.substr( 0, lineEnd + 1 ) );
	result.append( "#define " );
	result.append( sDefine );
	result.append( "\n" );
	result.append( sSource.substr( lineEnd + 1 ) );
	return result;
}

} // namespace Scion::Core::Shaders
