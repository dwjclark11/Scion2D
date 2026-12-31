#pragma once

#include <chrono>
#include <thread>

namespace Scion::Core
{
// Caps the frame rate. Call Wait once per frame, before the delta time is updated.
class FramePacer
{
  public:
	using Clock = std::chrono::steady_clock;

	explicit FramePacer( double frameSeconds )
		: m_FrameTime{ std::chrono::duration_cast<Clock::duration>( std::chrono::duration<double>( frameSeconds ) ) }
	{
	}

	void Wait()
	{
		std::this_thread::sleep_until( m_Next );

		// Scheduled from the last deadline so sleep error does not add up. A late frame starts over.
		const auto now = Clock::now();
		m_Next = ( now - m_Next < m_FrameTime ) ? m_Next + m_FrameTime : now + m_FrameTime;
	}

  private:
	Clock::duration m_FrameTime;
	Clock::time_point m_Next{};
};
} // namespace Scion::Core
