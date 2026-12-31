#pragma once
#include "IDisplay.h"
#include "Core/Profiling/ProfileCollector.h"
#include <imgui.h>
#include <cstdint>

namespace Scion::Editor
{
class ProfilerDisplay : public IDisplay
{
  public:
	ProfilerDisplay();
	~ProfilerDisplay() override;

	virtual void Draw() override;
	virtual void Update() override;

  protected:
	virtual void DrawToolbar() override;

  private:
	// -- Sub-panels
	void DrawFrameGraph();
	void DrawStatsTable( const std::vector<Scion::Core::ZoneStat>& stats );
	void DrawLightingTab();
	static void SetGpuTiming( bool bEnabled );

	// -- Helpers
	static ImVec4 FrameTimeColor( float ms );
	static ImVec4 ZoneDepthColor( int depth );

  private:
	bool m_bPaused{ false };
	int m_FrameWindow{ 60 };		 // How many frames to average stats over
	int m_SelectedFrame{ -1 };		 // Frame index clicked in the graph
	float m_TargetFrameMs{ 16.67f }; // Budget line (default 60 FPS)

	// Cache stats so we don't recompute every frame
	std::vector<Scion::Core::ZoneStat> m_CachedStats{};
	int m_LastStatsFrame{ -1 };

	// Lighting tab. GPU timing only runs while the tab is showing.
	bool m_bMeasureGpu{ false };
	std::uint64_t m_LastEditFrames{ 0 };
	std::uint64_t m_LastPlayFrames{ 0 };
};

} // namespace Scion::Editor
