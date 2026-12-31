#pragma once
#include <glad/glad.h>
#include <array>
#include <cstdint>

namespace Scion::Rendering
{
// Measures the GPU time of the GL calls between Begin and End with GL_TIME_ELAPSED.
// Results arrive a few frames late. The queries are a small ring and nothing ever waits for the GPU.
// Only one GL_TIME_ELAPSED query can be active at a time, so timers must not overlap.
class GpuTimer
{
  public:
	GpuTimer() { glCreateQueries( GL_TIME_ELAPSED, static_cast<GLsizei>( QUERY_COUNT ), m_Queries.data() ); }
	~GpuTimer() { glDeleteQueries( static_cast<GLsizei>( QUERY_COUNT ), m_Queries.data() ); }
	GpuTimer( const GpuTimer& ) = delete;
	GpuTimer& operator=( const GpuTimer& ) = delete;

	// Does nothing when every query is still waiting for its result. That frame is simply not measured.
	void Begin()
	{
		if ( m_bRunning )
			return;

		Poll();

		if ( m_Pending[ m_Next ] )
			return;

		glBeginQuery( GL_TIME_ELAPSED, m_Queries[ m_Next ] );
		m_bRunning = true;
	}

	void End()
	{
		if ( !m_bRunning )
			return;

		glEndQuery( GL_TIME_ELAPSED );
		m_Pending[ m_Next ] = true;
		m_Next = ( m_Next + 1 ) % QUERY_COUNT;
		m_bRunning = false;
	}

	[[nodiscard]] bool HasResult() const { return m_bHasResult; }
	// The newest finished measurement
	[[nodiscard]] float LastMs() const { return m_LastMs; }
	// Smoothed over the last few measurements, steadier to read
	[[nodiscard]] float AverageMs() const { return m_AverageMs; }

	// Forgets the old numbers, used when the thing being measured changed
	void ResetAverage() { m_bHasResult = false; }

	// Begin on creation, End on destruction. A null timer measures nothing.
	class Scope
	{
	  public:
		explicit Scope( GpuTimer* pTimer )
			: m_pTimer{ pTimer }
		{
			if ( m_pTimer )
				m_pTimer->Begin();
		}
		~Scope()
		{
			if ( m_pTimer )
				m_pTimer->End();
		}
		Scope( const Scope& ) = delete;
		Scope& operator=( const Scope& ) = delete;

	  private:
		GpuTimer* m_pTimer{ nullptr };
	};

  private:
	// Reads every query that has finished, oldest first
	void Poll()
	{
		for ( std::size_t i = 0; i < QUERY_COUNT; ++i )
		{
			const std::size_t index = ( m_Next + i ) % QUERY_COUNT;
			if ( !m_Pending[ index ] )
				continue;

			GLint available{ 0 };
			glGetQueryObjectiv( m_Queries[ index ], GL_QUERY_RESULT_AVAILABLE, &available );
			if ( available == GL_FALSE )
				break;

			GLuint64 nanoseconds{ 0 };
			glGetQueryObjectui64v( m_Queries[ index ], GL_QUERY_RESULT, &nanoseconds );
			m_Pending[ index ] = false;

			m_LastMs = static_cast<float>( static_cast<double>( nanoseconds ) * 1.0e-6 );
			m_AverageMs = m_bHasResult ? m_AverageMs * 0.9f + m_LastMs * 0.1f : m_LastMs;
			m_bHasResult = true;
		}
	}

  private:
	static constexpr std::size_t QUERY_COUNT{ 4 };

	std::array<GLuint, QUERY_COUNT> m_Queries{};
	std::array<bool, QUERY_COUNT> m_Pending{};
	std::size_t m_Next{ 0 };
	float m_LastMs{ 0.f };
	float m_AverageMs{ 0.f };
	bool m_bHasResult{ false };
	bool m_bRunning{ false };
};
} // namespace Scion::Rendering
