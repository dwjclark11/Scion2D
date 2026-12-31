#pragma once
#include "Rendering/Essentials/Vertex.h"
#include "Rendering/Utils/GLDebugLabel.h"
#include <vector>
#include <memory>
#include <cstdint>

namespace Scion::Rendering
{
constexpr size_t NUM_SPRITE_VERTICES = 4;
constexpr size_t NUM_SPRITE_INDICES = 6;
constexpr size_t MAX_SPRITES = 10000;
constexpr size_t MAX_INDICES = MAX_SPRITES * NUM_SPRITE_INDICES;
constexpr size_t MAX_VERTICES = MAX_SPRITES * NUM_SPRITE_VERTICES;

template <typename TBatch, typename TGlyph>
class Batcher
{
  public:
	Batcher();
	Batcher( bool bUseIBO );
	virtual ~Batcher();

	void Begin();

	virtual void End() = 0;
	virtual void Render() = 0;

  protected:
	std::vector<std::unique_ptr<TGlyph>> m_Glyphs;
	std::vector<std::unique_ptr<TBatch>> m_Batches;
	int m_CurrentObject;
	int m_CurrentVertex;
	GLuint m_Offset;

  protected:
	void SetVertexAttribute( GLuint layoutPosition, GLuint numComponents, GLenum type, GLsizei stride, void* offset,
							 GLboolean normalized = GL_FALSE );

	void SetVertexIAttribute( GLuint layoutPosition, GLuint numComponents, GLenum type, GLsizei stride, void* offset );

	inline GLuint GetVBO() const { return m_VBO; }
	inline GLuint GetIBO() const { return m_IBO; }
	inline void EnableVAO() { glBindVertexArray( m_VAO ); }
	inline void DisableVAO() { glBindVertexArray( 0 ); }

	virtual void GenerateBatches() = 0;

	template <typename TVertex>
	void Flush( std::vector<TVertex>& vertices );

  private:
	void Initialize();

  private:
	GLuint m_VAO;
	GLuint m_VBO;
	GLuint m_IBO;
	bool m_bUseIBO;
};

template <typename TBatch, typename TGlyph>
inline void Batcher<TBatch, TGlyph>::Initialize()
{
	glCreateVertexArrays( 1, &m_VAO );
	glCreateBuffers( 1, &m_VBO );

	SetGLLabel( GL_VERTEX_ARRAY, m_VAO, "BatcherVAO" );
	SetGLLabel( GL_BUFFER, m_VBO, "BatcherVBO" );

	glNamedBufferData( m_VBO, MAX_VERTICES * sizeof( Vertex ), nullptr, GL_DYNAMIC_DRAW );

	if ( !m_bUseIBO )
		return;

	GLuint offset{ 0 };
	GLuint indices[ NUM_SPRITE_INDICES ]{ 0, 1, 2, 2, 3, 0 };

	auto indicesArr = std::make_unique_for_overwrite<GLuint[]>( MAX_INDICES );

	for ( size_t i = 0; i < MAX_INDICES; i += NUM_SPRITE_INDICES )
	{
		for ( size_t j = 0; j < NUM_SPRITE_INDICES; j++ )
			indicesArr[ i + j ] = indices[ j ] + offset;

		offset += NUM_SPRITE_VERTICES;
	}

	glCreateBuffers( 1, &m_IBO );
	SetGLLabel( GL_BUFFER, m_IBO, "BatcherIBO" );
	glNamedBufferData( m_IBO, sizeof( GLuint ) * MAX_INDICES, indicesArr.get(), GL_DYNAMIC_DRAW );

	glVertexArrayElementBuffer( m_VAO, m_IBO );
}

// All attributes of one batcher read from binding 0, so the stride must match for every call
template <typename TBatch, typename TGlyph>
inline void Batcher<TBatch, TGlyph>::SetVertexAttribute( GLuint layoutPosition, GLuint numComponents, GLenum type,
														 GLsizei stride, void* offset, GLboolean normalized )
{
	glVertexArrayVertexBuffer( m_VAO, 0, m_VBO, 0, stride );
	glEnableVertexArrayAttrib( m_VAO, layoutPosition );
	glVertexArrayAttribFormat( m_VAO,
							   layoutPosition,
							   numComponents,
							   type,
							   normalized,
							   static_cast<GLuint>( reinterpret_cast<uintptr_t>( offset ) ) );
	glVertexArrayAttribBinding( m_VAO, layoutPosition, 0 );
}

template <typename TBatch, typename TGlyph>
inline void Batcher<TBatch, TGlyph>::SetVertexIAttribute( GLuint layoutPosition, GLuint numComponents, GLenum type,
														  GLsizei stride, void* offset )
{
	glVertexArrayVertexBuffer( m_VAO, 0, m_VBO, 0, stride );
	glEnableVertexArrayAttrib( m_VAO, layoutPosition );
	glVertexArrayAttribIFormat(
		m_VAO, layoutPosition, numComponents, type, static_cast<GLuint>( reinterpret_cast<uintptr_t>( offset ) ) );
	glVertexArrayAttribBinding( m_VAO, layoutPosition, 0 );
}

template <typename TBatch, typename TGlyph>
inline Batcher<TBatch, TGlyph>::Batcher()
	: Batcher( true )
{
}

template <typename TBatch, typename TGlyph>
inline Batcher<TBatch, TGlyph>::Batcher( bool bUseIBO )
	: m_Glyphs{}
	, m_Batches{}
	, m_CurrentObject{ 0 }
	, m_CurrentVertex{ 0 }
	, m_Offset{ 0 }
	, m_VAO{ 0 }
	, m_VBO{ 0 }
	, m_IBO{ 0 }

	, m_bUseIBO{ bUseIBO }
{
	Initialize();
}

template <typename TBatch, typename TGlyph>
inline Batcher<TBatch, TGlyph>::~Batcher()
{
	if ( m_VAO )
		glDeleteVertexArrays( 1, &m_VAO );
	if ( m_VBO )
		glDeleteBuffers( 1, &m_VBO );
	if ( m_IBO )
		glDeleteBuffers( 1, &m_IBO );
}

template <typename TBatch, typename TGlyph>
inline void Batcher<TBatch, TGlyph>::Begin()
{
	m_Glyphs.clear();
	m_Batches.clear();
	m_CurrentObject = 0;
	m_CurrentVertex = 0;
	m_Offset = 0;
}

template <typename TBatch, typename TGlyph>
template <typename TVertex>
inline void Batcher<TBatch, TGlyph>::Flush( std::vector<TVertex>& vertices )
{
	// Orphan the buffer
	glNamedBufferData( GetVBO(), vertices.size() * sizeof( TVertex ), nullptr, GL_DYNAMIC_DRAW );
	// Upload the data
	glNamedBufferSubData( GetVBO(), 0, vertices.size() * sizeof( TVertex ), vertices.data() );

	Render();
	m_Batches.clear();
	vertices.clear();
	vertices.resize( MAX_SPRITES * NUM_SPRITE_VERTICES );
	m_CurrentObject = 0;
	m_CurrentVertex = 0;
	m_Offset = 0;
}

} // namespace Scion::Rendering
