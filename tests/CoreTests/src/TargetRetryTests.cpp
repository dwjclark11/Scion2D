#include <gtest/gtest.h>
#include "Core/Systems/TargetRetry.h"

using Scion::Core::Systems::TargetConfig;
using Scion::Core::Systems::TargetRetry;

namespace
{
TEST( TargetRetryTests, SkipsOnlyTheConfigurationThatFailed )
{
	TargetRetry retry;
	const TargetConfig failed{ 1920, 1080, true };
	retry.Failed( failed );

	EXPECT_TRUE( retry.ShouldSkip( failed ) );
	EXPECT_FALSE( retry.ShouldSkip( { 1920, 1080, false } ) );
	EXPECT_FALSE( retry.ShouldSkip( { 1280, 720, true } ) );
}

TEST( TargetRetryTests, ResetAllowsTheSameConfigurationAgain )
{
	TargetRetry retry;
	retry.Failed( { 640, 480, false } );
	retry.Reset();

	EXPECT_FALSE( retry.ShouldSkip( { 640, 480, false } ) );
}
} // namespace
