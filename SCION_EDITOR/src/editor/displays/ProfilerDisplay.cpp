#include "editor/displays/ProfilerDisplay.h"
#include "editor/utilities/EditorState.h"
#include "editor/utilities/fonts/IconsFontAwesome5.h"
#include "editor/utilities/imgui/ImGuiUtils.h"

#include "editor/systems/EditorRenderSystem.h"

#include "Core/ECS/MainRegistry.h"
#include "Core/CoreUtilities/CoreEngineData.h"
#include "Core/Systems/LightingPipeline.h"
#include "Core/Systems/RenderSystem.h"

#include <cstdio>
#include <string>

using namespace Scion::Core;

namespace Scion::Editor
{
ProfilerDisplay::ProfilerDisplay()
{
}

ProfilerDisplay::~ProfilerDisplay()
{
}

void ProfilerDisplay::Draw()
{
	if ( auto& pEditorState = MAIN_REGISTRY().GetContext<EditorStatePtr>() )
	{
		if ( !pEditorState->IsDisplayOpen( EDisplay::ProfilerDisplay ) )
		{
			SetGpuTiming( false );
			return;
		}
	}

	if ( !ImGui::Begin( ICON_FA_TACHOMETER_ALT " Profiler###ProfilerDisplay" ) )
	{
		SetGpuTiming( false );
		ImGui::End();
		return;
	}

	auto& collector = PROFILE_COLLECTOR();

	// Refresh cached stats once per frame (unless paused)
	int curIdx = collector.GetCurrentIndex();
	if ( !m_bPaused && curIdx != m_LastStatsFrame )
	{
		m_CachedStats = collector.ComputeStats( m_FrameWindow );
		m_LastStatsFrame = curIdx;
	}

	DrawToolbar();
	ImGui::Separator();

	// Determine which frame to show in flame/stats
	const FrameProfile& activeFrame =
		( m_SelectedFrame >= 0 ) ? collector.GetHistory()[ m_SelectedFrame ] : collector.GetHistory()[ curIdx ];

	bool bLightingTabShowing{ false };

	if ( ImGui::BeginTabBar( "##profiler_tabs" ) )
	{
		if ( ImGui::BeginTabItem( "Zone Stats" ) )
		{
			DrawStatsTable( m_CachedStats );
			ImGui::EndTabItem();
		}

		if ( ImGui::BeginTabItem( "Lighting" ) )
		{
			bLightingTabShowing = true;
			DrawLightingTab();
			ImGui::EndTabItem();
		}

		ImGui::EndTabBar();
	}

	SetGpuTiming( bLightingTabShowing && m_bMeasureGpu );

	ImGui::End();
}

void ProfilerDisplay::Update()
{
}

void ProfilerDisplay::DrawToolbar()
{
	auto& collector = PROFILE_COLLECTOR();

	// FPS / frame time badge
	float fps = collector.GetFPS();
	int curIdx = collector.GetCurrentIndex();
	float lastMs = collector.GetHistory()[ curIdx ].totalMs;

	ImGui::TextColored( FrameTimeColor( lastMs ), "%.1f FPS  |  %.2f ms", fps, lastMs );

	ImGui::SameLine( 0.f, 20.f );

	// Pause toggle
	if ( m_bPaused )
	{
		ImGui::PushStyleColor( ImGuiCol_Button, ImVec4( 0.2f, 0.6f, 0.2f, 1.f ) );
		if ( ImGui::Button( "  Resume  " ) )
		{
			m_bPaused = false;
		}

		ImGui::PopStyleColor();
	}
	else
	{
		if ( ImGui::Button( "  Pause  " ) )
		{
			m_bPaused = true;
			m_SelectedFrame = curIdx;
		}
	}

	ImGui::SameLine();
	ImGui::SetNextItemWidth( 100.f );
	ImGui::SliderInt( "Window", &m_FrameWindow, 10, PROFILE_HISTORY_SIZE, "%d frames" );

	ImGui::SameLine();
	ImGui::SetNextItemWidth( 80.f );
	ImGui::InputFloat( "Budget ms", &m_TargetFrameMs, 0.f, 0.f, "%.2f" );
}

void ProfilerDisplay::DrawFrameGraph()
{
	auto& collector = PROFILE_COLLECTOR();
	int count = collector.GetFrameCount();
	int curIdx = collector.GetCurrentIndex();

	if ( count == 0 )
	{
		ImGui::TextDisabled( "No frame data yet." );
		return;
	}

	// Build float array for PlotHistogram (most-recent on the right)
	static float values[ PROFILE_HISTORY_SIZE ];
	for ( int i = 0; i < count; ++i )
	{
		int idx = ( curIdx - i + PROFILE_HISTORY_SIZE ) % PROFILE_HISTORY_SIZE;
		values[ count - 1 - i ] = collector.GetHistory()[ idx ].totalMs;
	}

	ImVec2 graphSize( ImGui::GetContentRegionAvail().x, 80.f );

	// Draw budget line as an overlay
	ImVec2 p0 = ImGui::GetCursorScreenPos();
	ImGui::PlotHistogram( "##framegraph", values, count, 0, nullptr, 0.f, m_TargetFrameMs * 2.f, graphSize );

	// Budget line overlay
	float barH = graphSize.y;
	float barW = graphSize.x;
	float lineY = p0.y + barH - ( m_TargetFrameMs / ( m_TargetFrameMs * 2.f ) ) * barH;
	ImGui::GetWindowDrawList()->AddLine(
		ImVec2( p0.x, lineY ), ImVec2( p0.x + barW, lineY ), IM_COL32( 255, 80, 80, 180 ), 1.5f );

	// Click to select a frame
	if ( ImGui::IsItemHovered() && ImGui::IsMouseClicked( ImGuiMouseButton_Left ) )
	{
		float mouseX = ImGui::GetIO().MousePos.x - p0.x;
		int clickedBucket = static_cast<int>( mouseX / barW * static_cast<float>( count ) );
		clickedBucket = std::clamp( clickedBucket, 0, count - 1 );
		// Map back from display order to ring-buffer index
		m_SelectedFrame = ( curIdx - ( count - 1 - clickedBucket ) + PROFILE_HISTORY_SIZE ) % PROFILE_HISTORY_SIZE;
		m_bPaused = true;
	}

	ImGui::TextDisabled( "Click a bar to freeze and inspect that frame. Red line = %.2f ms budget.", m_TargetFrameMs );
}

void ProfilerDisplay::DrawStatsTable( const std::vector<ZoneStat>& stats )
{
	if ( stats.empty() )
	{
		ImGui::TextDisabled( "No zones recorded. Add SCION_SYSTEM_ZONE() macros to your systems." );
		return;
	}

	constexpr ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY |
									  ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_Sortable;

	float tableH = ImGui::GetContentRegionAvail().y - 30.f;

	if ( ImGui::BeginTable( "##zone_stats", 6, flags, ImVec2( 0.f, tableH ) ) )
	{
		ImGui::TableSetupScrollFreeze( 0, 1 );
		ImGui::TableSetupColumn( "Zone", ImGuiTableColumnFlags_WidthStretch );
		ImGui::TableSetupColumn( "Avg ms", ImGuiTableColumnFlags_WidthFixed, 70.f );
		ImGui::TableSetupColumn( "Min ms", ImGuiTableColumnFlags_WidthFixed, 70.f );
		ImGui::TableSetupColumn( "Max ms", ImGuiTableColumnFlags_WidthFixed, 70.f );
		ImGui::TableSetupColumn( "Last ms", ImGuiTableColumnFlags_WidthFixed, 70.f );
		ImGui::TableSetupColumn( "Bar", ImGuiTableColumnFlags_WidthFixed, 120.f );
		ImGui::TableHeadersRow();

		// Find max avg for relative bar scaling
		float maxAvg = 0.01f;
		for ( const auto& zone : stats )
			maxAvg = std::max( maxAvg, zone.avgMs );

		for ( const auto& zone : stats )
		{
			ImGui::TableNextRow();

			// Zone name — indent by depth
			ImGui::TableSetColumnIndex( 0 );
			ImGui::Indent( static_cast<float>( zone.depth ) * 14.f );
			ImGui::TextColored( ZoneDepthColor( zone.depth ), "%s", zone.name.c_str() );
			ImGui::Unindent( static_cast<float>( zone.depth ) * 14.f );

			ImGui::TableSetColumnIndex( 1 );
			ImGui::TextColored( FrameTimeColor( zone.avgMs ), "%.3f", zone.avgMs );

			ImGui::TableSetColumnIndex( 2 );
			ImGui::TextDisabled( "%.3f", zone.minMs );

			ImGui::TableSetColumnIndex( 3 );
			ImGui::TextColored( FrameTimeColor( zone.maxMs ), "%.3f", zone.maxMs );

			ImGui::TableSetColumnIndex( 4 );
			ImGui::Text( "%.3f", zone.lastMs );

			// Relative bar
			ImGui::TableSetColumnIndex( 5 );
			float frac = zone.avgMs / maxAvg;
			ImVec4 barCol = FrameTimeColor( zone.avgMs );
			ImGui::PushStyleColor( ImGuiCol_PlotHistogram, barCol );
			ImGui::ProgressBar( frac, ImVec2( -1.f, 0.f ), "" );
			ImGui::PopStyleColor();
		}

		ImGui::EndTable();
	}
}

void ProfilerDisplay::SetGpuTiming( bool bEnabled )
{
	auto& mainRegistry = MAIN_REGISTRY();

	if ( auto& pEditRenderSystem = mainRegistry.GetContext<EditorRenderSystemPtr>() )
		pEditRenderSystem->SetGpuTimingEnabled( bEnabled );

	mainRegistry.GetRenderSystem().SetGpuTimingEnabled( bEnabled );
}

namespace
{
constexpr double BYTES_PER_MB = 1024.0 * 1024.0;

// One view that can be lit: the edit view or the play view
struct LightingRow
{
	const char* pName{ "" };
	const Scion::Core::Systems::LightingStats* pStats{ nullptr };
	// True when the view was drawn since the last time the tab was drawn
	bool bRendering{ false };
	bool bHasGpuMs{ false };
	float gpuMs{ 0.f };
};

std::string RowAsText( const LightingRow& row, bool bProjectLighting, float fps, float frameMs )
{
	char buffer[ 256 ];
	const auto& stats = *row.pStats;
	const bool bLit = row.bRendering && stats.bActive;

	std::snprintf(
		buffer,
		sizeof( buffer ),
		"%s, lighting %s, lights found %zu, drawn %zu, max %zu, %dx%d, targets %.2f MB, light buffer %.2f KB, "
		"scene GPU %.3f ms, frame %.2f ms (%.1f FPS)",
		row.pName,
		bProjectLighting && bLit ? ( stats.bNormalMaps ? "on with normals" : "on" ) : "off",
		bLit ? stats.lightsFound : std::size_t{ 0 },
		bLit ? stats.lightsDrawn : std::size_t{ 0 },
		bLit ? stats.maxLights : std::size_t{ 0 },
		bLit ? stats.width : 0,
		bLit ? stats.height : 0,
		bLit ? static_cast<double>( stats.targetBytes ) / BYTES_PER_MB : 0.0,
		bLit ? static_cast<double>( stats.instanceBufferBytes ) / 1024.0 : 0.0,
		row.bHasGpuMs ? static_cast<double>( row.gpuMs ) : 0.0,
		frameMs,
		fps );

	return std::string{ buffer };
}
} // namespace

void ProfilerDisplay::DrawLightingTab()
{
	auto& mainRegistry = MAIN_REGISTRY();
	auto& coreGlobals = CORE_GLOBALS();
	auto& collector = PROFILE_COLLECTOR();

	const bool bProjectLighting = coreGlobals.IsLightingEnabled();

	ImGui::Text( "Enable Lighting: %s    Max Lights: %d", bProjectLighting ? "On" : "Off", coreGlobals.GetMaxLights() );
	ImGui::TextDisabled( "Both are in Project Settings > Graphics. The edit view also needs Preview Lighting on." );

	ImGui::Checkbox( "Measure GPU time", &m_bMeasureGpu );
	ImGui::ItemToolTip( "Times the whole scene draw on the GPU, lit or not, with a timer query. Only runs while "
						"this tab is showing. Results arrive a few frames late." );

	ImGui::Separator();

	auto& pEditRenderSystem = mainRegistry.GetContext<EditorRenderSystemPtr>();
	auto& renderSystem = mainRegistry.GetRenderSystem();

	LightingRow rows[ 2 ];
	rows[ 0 ].pName = "Edit view";
	rows[ 1 ].pName = "Play view";

	static const Scion::Core::Systems::LightingStats emptyStats{};
	rows[ 0 ].pStats = pEditRenderSystem ? &pEditRenderSystem->GetLightingStats() : &emptyStats;
	rows[ 1 ].pStats = &renderSystem.GetLightingStats();

	rows[ 0 ].bRendering = rows[ 0 ].pStats->frames != m_LastEditFrames;
	rows[ 1 ].bRendering = rows[ 1 ].pStats->frames != m_LastPlayFrames;
	m_LastEditFrames = rows[ 0 ].pStats->frames;
	m_LastPlayFrames = rows[ 1 ].pStats->frames;

	if ( m_bMeasureGpu )
	{
		if ( pEditRenderSystem )
			rows[ 0 ].bHasGpuMs = pEditRenderSystem->GetGpuMs( rows[ 0 ].gpuMs );

		rows[ 1 ].bHasGpuMs = renderSystem.GetGpuMs( rows[ 1 ].gpuMs );
	}

	const float fps = collector.GetFPS();
	const float frameMs = collector.GetHistory()[ collector.GetCurrentIndex() ].totalMs;

	constexpr ImGuiTableFlags flags =
		ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp;

	if ( ImGui::BeginTable( "##lighting_stats", 8, flags ) )
	{
		ImGui::TableSetupColumn( "View", ImGuiTableColumnFlags_WidthFixed, 80.f );
		ImGui::TableSetupColumn( "Lighting" );
		ImGui::TableSetupColumn( "Lights found" );
		ImGui::TableSetupColumn( "Drawn / Max" );
		ImGui::TableSetupColumn( "Size" );
		ImGui::TableSetupColumn( "Targets" );
		ImGui::TableSetupColumn( "Light buffer" );
		ImGui::TableSetupColumn( "Scene GPU ms" );
		ImGui::TableHeadersRow();

		for ( const auto& row : rows )
		{
			const auto& stats = *row.pStats;
			const bool bLit = row.bRendering && stats.bActive;

			ImGui::TableNextRow();

			ImGui::TableSetColumnIndex( 0 );
			ImGui::TextUnformatted( row.pName );

			ImGui::TableSetColumnIndex( 1 );
			if ( !row.bRendering )
				ImGui::TextDisabled( "not drawn" );
			else
				ImGui::TextUnformatted( bLit ? ( stats.bNormalMaps ? "On + normals" : "On" ) : "Off" );

			if ( bLit )
			{
				ImGui::TableSetColumnIndex( 2 );
				ImGui::Text( "%zu", stats.lightsFound );

				ImGui::TableSetColumnIndex( 3 );
				const bool bCut = stats.lightsFound > stats.lightsDrawn;
				ImGui::TextColored( bCut ? ImVec4{ 1.f, 0.5f, 0.1f, 1.f } : ImVec4{ 1.f, 1.f, 1.f, 1.f },
									"%zu / %zu",
									stats.lightsDrawn,
									stats.maxLights );

				ImGui::TableSetColumnIndex( 4 );
				ImGui::Text( "%d x %d", stats.width, stats.height );

				ImGui::TableSetColumnIndex( 5 );
				ImGui::Text( "%.2f MB", static_cast<double>( stats.targetBytes ) / BYTES_PER_MB );

				ImGui::TableSetColumnIndex( 6 );
				ImGui::Text( "%.2f KB", static_cast<double>( stats.instanceBufferBytes ) / 1024.0 );
			}

			ImGui::TableSetColumnIndex( 7 );
			if ( !m_bMeasureGpu )
				ImGui::TextDisabled( "off" );
			else if ( !row.bRendering )
				ImGui::TextDisabled( "-" );
			else if ( row.bHasGpuMs )
				ImGui::TextColored( FrameTimeColor( row.gpuMs ), "%.3f", row.gpuMs );
			else
				ImGui::TextDisabled( "waiting" );
		}

		ImGui::EndTable();
	}

	ImGui::AddSpaces( 1 );

	if ( ImGui::Button( "Copy edit view" ) )
		ImGui::SetClipboardText( RowAsText( rows[ 0 ], bProjectLighting, fps, frameMs ).c_str() );

	ImGui::SameLine();

	if ( ImGui::Button( "Copy play view" ) )
		ImGui::SetClipboardText( RowAsText( rows[ 1 ], bProjectLighting, fps, frameMs ).c_str() );

	ImGui::TextDisabled( "Targets are the scene color (RGBA8), the scene normals (RGBA8, only with normal maps) and "
						 "the light buffer (RGBA16F), at the size of the view." );
	ImGui::TextDisabled(
		"To measure: lighting off, then lighting on with 0, 16, 64 and 256 lights, at 1280x720 and 1920x1080." );
	ImGui::TextDisabled( "CPU time of the light passes is in the Zone Stats tab (Lights and LightComposite)." );
}

ImVec4 ProfilerDisplay::FrameTimeColor( float ms )
{
	if ( ms < 8.f )
		return ImVec4( 0.3f, 0.9f, 0.3f, 1.f ); // green  < 8 ms
	if ( ms < 16.f )
		return ImVec4( 0.9f, 0.8f, 0.1f, 1.f ); // yellow 8–16 ms
	if ( ms < 33.f )
		return ImVec4( 1.0f, 0.5f, 0.1f, 1.f ); // orange 16–33 ms
	return ImVec4( 1.0f, 0.2f, 0.2f, 1.f );		// red    > 33 ms
}

ImVec4 ProfilerDisplay::ZoneDepthColor( int depth )
{
	static const ImVec4 palette[] = {
		{ 0.25f, 0.55f, 0.90f, 1.f }, // depth 0 — blue     (engine systems)
		{ 0.20f, 0.75f, 0.60f, 1.f }, // depth 1 — teal     (sub-systems)
		{ 0.40f, 0.85f, 0.35f, 1.f }, // depth 2 — green    (Lua zones)
		{ 0.85f, 0.70f, 0.20f, 1.f }, // depth 3 — gold     (detail)
		{ 0.75f, 0.35f, 0.75f, 1.f }, // depth 4 — purple   (micro)
	};
	int idx = std::clamp( depth, 0, 4 );
	return palette[ idx ];
}

} // namespace Scion::Editor
