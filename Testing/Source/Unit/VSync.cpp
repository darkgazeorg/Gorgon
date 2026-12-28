#include <catch2/catch_test_macros.hpp>

#include <Gorgon/Main.h>

using namespace Gorgon;

//These run without a window. The effect of the modes on a display is tested by the manual test DepthVSync.

TEST_CASE("VSync mode", "[VSync]") {
	SECTION("Mailbox is the default") {
		REQUIRE(GetVSync() == VSync::Mailbox);
	}

	SECTION("Can be changed before a window is created") {
		for(auto mode : {VSync::On, VSync::Off, VSync::Mailbox}) {
			SetVSync(mode);
			REQUIRE(GetVSync() == mode);

			//setting the same mode again should have no effect
			SetVSync(mode);
			REQUIRE(GetVSync() == mode);
		}
	}

	SECTION("Does not change the frame rate limit") {
		auto limit = GetMinimumFrameDuration();

		SetVSync(VSync::Off);
		REQUIRE(GetMinimumFrameDuration() == limit);

		SetVSync(VSync::On);
		REQUIRE(GetMinimumFrameDuration() == limit);
	}

	SetVSync(VSync::Mailbox);
}
