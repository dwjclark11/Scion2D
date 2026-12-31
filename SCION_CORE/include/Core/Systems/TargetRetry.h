#pragma once

#include <optional>

namespace Scion::Core::Systems
{
struct TargetConfig
{
	int width{ 0 };
	int height{ 0 };
	bool bNormals{ false };

	bool operator==( const TargetConfig& ) const = default;
};

// Stops a failing render target from being rebuilt every frame. Any other configuration is tried at once.
class TargetRetry
{
  public:
	[[nodiscard]] bool ShouldSkip( const TargetConfig& config ) const { return m_Failed == config; }
	void Failed( const TargetConfig& config ) { m_Failed = config; }
	void Reset() { m_Failed.reset(); }

  private:
	std::optional<TargetConfig> m_Failed{};
};
} // namespace Scion::Core::Systems

