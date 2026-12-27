#pragma once

namespace Scion::Core
{
enum class EAspectRatio : uint8_t
{
	SixteenByNine,
	FourByThree,
	SixteenByTen,
	TwentyOneByNine,
	ThirtyTwoByNine
};

struct ScreenSize
{
	int width{ 0 };
	int height{ 0 };

	constexpr bool operator==( const ScreenSize& ) const = default;
};

/* Where a size sits in the preset lists. */
struct ScreenPresetMatch
{
	EAspectRatio eRatio{ EAspectRatio::SixteenByNine };
	size_t index{ 0 };
};

namespace ScreenLimits
{
inline constexpr int MIN_WINDOW_SIZE{ 64 };
inline constexpr int MAX_WINDOW_SIZE{ 16384 };
inline constexpr int DEFAULT_WINDOW_WIDTH{ 640 };
inline constexpr int DEFAULT_WINDOW_HEIGHT{ 480 };
} // namespace ScreenLimits

enum class EWindowMode : uint8_t
{
	Windowed,
	Borderless,
	Fullscreen
};

inline constexpr std::array<EAspectRatio, 5> ASPECT_RATIOS{ EAspectRatio::SixteenByNine,
															EAspectRatio::FourByThree,
															EAspectRatio::SixteenByTen,
															EAspectRatio::TwentyOneByNine,
															EAspectRatio::ThirtyTwoByNine };

/* Sizes are matched exactly. Ultrawide monitors are not true 21:9 or 32:9, so the ratio is only a way to group them. */
inline constexpr std::array<ScreenSize, 7> PRESETS_16_9{ ScreenSize{ 640, 360 },
														 ScreenSize{ 960, 540 },
														 ScreenSize{ 1280, 720 },
														 ScreenSize{ 1600, 900 },
														 ScreenSize{ 1920, 1080 },
														 ScreenSize{ 2560, 1440 },
														 ScreenSize{ 3840, 2160 } };

inline constexpr std::array<ScreenSize, 6> PRESETS_4_3{ ScreenSize{ 640, 480 },
														ScreenSize{ 800, 600 },
														ScreenSize{ 1024, 768 },
														ScreenSize{ 1280, 960 },
														ScreenSize{ 1600, 1200 },
														ScreenSize{ 2048, 1536 } };

inline constexpr std::array<ScreenSize, 5> PRESETS_16_10{ ScreenSize{ 1280, 800 },
														  ScreenSize{ 1440, 900 },
														  ScreenSize{ 1680, 1050 },
														  ScreenSize{ 1920, 1200 },
														  ScreenSize{ 2560, 1600 } };

inline constexpr std::array<ScreenSize, 3> PRESETS_21_9{
	ScreenSize{ 2560, 1080 }, ScreenSize{ 3440, 1440 }, ScreenSize{ 3840, 1600 } };

inline constexpr std::array<ScreenSize, 2> PRESETS_32_9{ ScreenSize{ 3840, 1080 }, ScreenSize{ 5120, 1440 } };

inline constexpr const char* GetAspectRatioLabel( EAspectRatio eRatio )
{
	switch ( eRatio )
	{
	case EAspectRatio::SixteenByNine: return "16:9";
	case EAspectRatio::FourByThree: return "4:3";
	case EAspectRatio::SixteenByTen: return "16:10";
	case EAspectRatio::TwentyOneByNine: return "21:9";
	case EAspectRatio::ThirtyTwoByNine: return "32:9";
	}

	return "";
}

inline constexpr std::span<const ScreenSize> GetScreenPresets( EAspectRatio eRatio )
{
	switch ( eRatio )
	{
	case EAspectRatio::SixteenByNine: return PRESETS_16_9;
	case EAspectRatio::FourByThree: return PRESETS_4_3;
	case EAspectRatio::SixteenByTen: return PRESETS_16_10;
	case EAspectRatio::TwentyOneByNine: return PRESETS_21_9;
	case EAspectRatio::ThirtyTwoByNine: return PRESETS_32_9;
	}

	return {};
}

/* Finds the preset that has exactly this width and height. Anything else is a custom size. */
inline std::optional<ScreenPresetMatch> FindScreenPreset( int width, int height )
{
	for ( const EAspectRatio eRatio : ASPECT_RATIOS )
	{
		const auto presets = GetScreenPresets( eRatio );
		for ( size_t i{ 0 }; i < presets.size(); ++i )
		{
			if ( presets[ i ].width == width && presets[ i ].height == height )
			{
				return ScreenPresetMatch{ eRatio, i };
			}
		}
	}

	return std::nullopt;
}

inline std::string FormatScreenSize( int width, int height )
{
	return std::format( "{}x{}", width, height );
}

inline std::string FormatScreenSize( const ScreenSize& size )
{
	return FormatScreenSize( size.width, size.height );
}

inline constexpr int ClampWindowDimension( int value )
{
	return std::clamp( value, ScreenLimits::MIN_WINDOW_SIZE, ScreenLimits::MAX_WINDOW_SIZE );
}

inline constexpr const char* WindowModeToString( EWindowMode eMode )
{
	switch ( eMode )
	{
	case EWindowMode::Windowed: return "windowed";
	case EWindowMode::Borderless: return "borderless";
	case EWindowMode::Fullscreen: return "fullscreen";
	}

	return "windowed";
}

/* Unknown text gives Windowed, so a damaged or newer project file still opens. */
inline constexpr EWindowMode WindowModeFromString( std::string_view sMode )
{
	if ( sMode == "borderless" )
	{
		return EWindowMode::Borderless;
	}

	if ( sMode == "fullscreen" )
	{
		return EWindowMode::Fullscreen;
	}

	return EWindowMode::Windowed;
}

/* A fullscreen window can't be resized by hand, so resizable only counts for the other modes. */
inline constexpr bool IsResizableAllowed( EWindowMode eMode )
{
	return eMode != EWindowMode::Fullscreen;
}

/* Where the logical viewport is drawn inside a panel. Offsets are from the panel's top left. */
struct FittedViewport
{
	float x{ 0.f };
	float y{ 0.f };
	float width{ 0.f };
	float height{ 0.f };
	float scale{ 0.f };
};

struct ScreenPoint
{
	float x{ 0.f };
	float y{ 0.f };
};

inline constexpr float MIN_FIT_SCALE{ 0.01f };

/* Fits the logical viewport into an available area. The aspect ratio is kept and the result is centered. */
inline FittedViewport FitViewport( int viewportWidth, int viewportHeight, float availWidth, float availHeight )
{
	if ( viewportWidth <= 0 || viewportHeight <= 0 )
	{
		return {};
	}

	const float vw{ static_cast<float>( viewportWidth ) };
	const float vh{ static_cast<float>( viewportHeight ) };

	FittedViewport fitted{};
	fitted.scale = std::max( std::min( availWidth / vw, availHeight / vh ), MIN_FIT_SCALE );
	fitted.width = vw * fitted.scale;
	fitted.height = vh * fitted.scale;
	fitted.x = std::max( ( availWidth - fitted.width ) * 0.5f, 0.f );
	fitted.y = std::max( ( availHeight - fitted.height ) * 0.5f, 0.f );
	return fitted;
}

/* Converts a point inside the drawn image into logical viewport coordinates. */
inline ScreenPoint ImageToViewport( ScreenPoint point, float imageWidth, float imageHeight, int viewportWidth,
									int viewportHeight )
{
	if ( imageWidth <= 0.f || imageHeight <= 0.f )
	{
		return point;
	}

	return ScreenPoint{ point.x * static_cast<float>( viewportWidth ) / imageWidth,
						point.y * static_cast<float>( viewportHeight ) / imageHeight };
}

} // namespace Scion::Core
