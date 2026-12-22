#include "TestFramework.h"
#include "TestWindow.h"

using namespace Liminal;

TEST(Queue, DropsMouseMoveBeforeKeyUp)
{
	TestWindow test;
	Internal::PushKey(test.window, { Key::A, 0, Mod::None, false, false }, true);
	Internal::PushMouseMove(test.window, 0, 0);
	Internal::PushKey(test.window, { Key::A, 0, Mod::None, false, false }, false);
	for (int i = 1; i <= 5000; ++i)
	{
		Internal::PushMouseMove(test.window, static_cast<float>(i), 0);
	}

	const std::vector<Event> events = test.Pump();
	REQUIRE(events.size() > 2);
	CHECK(events[0].type == EventType::KeyDown);
	CHECK(events[1].type == EventType::KeyUp);
	CHECK(events.back().motion.x == 5000.0f);
}

// 창 테두리를 오래 끄는 상황. 크기는 마지막 값이 남아야 하고 KeyUp은 사라지면 안 됨
TEST(Queue, KeepsLatestGeometryAndKeyUp)
{
	TestWindow test;
	Internal::PushKey(test.window, { Key::A, 0, Mod::None, false, false }, true);
	Internal::PushKey(test.window, { Key::A, 0, Mod::None, false, false }, false);
	Internal::PushFramebufferResize(test.window, { 300, 200 });
	for (int i = 1; i <= 5000; ++i)
	{
		Internal::PushMove(test.window, i, 0);
	}

	const std::vector<Event> events = test.Pump();
	REQUIRE(events.size() > 3);
	CHECK(events[0].type == EventType::KeyDown);
	CHECK(events[1].type == EventType::KeyUp);
	CHECK(events[2].type == EventType::FramebufferResize);
	CHECK(events.back().position.x == 5000);
}

TEST(Text, EncodesEveryUtf8Length)
{
	char out[4];
	CHECK(Internal::EncodeUtf8(U'A', out) == 1 && std::memcmp(out, "A", 1) == 0);
	CHECK(Internal::EncodeUtf8(U'é', out) == 2 && std::memcmp(out, "é", 2) == 0);
	CHECK(Internal::EncodeUtf8(U'한', out) == 3 && std::memcmp(out, "한", 3) == 0);
	CHECK(Internal::EncodeUtf8(U'😀', out) == 4 && std::memcmp(out, "😀", 4) == 0);
	CHECK(Internal::EncodeUtf8(0xD800, out) == 0);      // 서로게이트
	CHECK(Internal::EncodeUtf8(0x110000, out) == 0);    // 범위 밖
}

TEST(Text, LongCompositionIsCutAtCharacterBoundary)
{
	TestWindow test;
	const std::vector<char32_t> text(40, U'한');         // 120바이트
	Internal::PushComposition(test.window, text.data(), text.size(), 40);

	const std::vector<Event> events = test.Pump();
	REQUIRE(events.size() == 1);
	CHECK(std::strlen(events[0].text.utf8) == 63);
	CHECK(events[0].text.cursor == 21);
}

TEST(Text, CompositionEndIsReportedOnce)
{
	TestWindow test;
	Internal::PushComposition(test.window, nullptr, 0, 0);  // 조합한 적이 없으면 무시
	CHECK(test.Pump().empty());

	Internal::PushComposition(test.window, U"ㅎ", 1, 1);
	Internal::PushComposition(test.window, nullptr, 0, 0);
	Internal::PushComposition(test.window, nullptr, 0, 0);
	const std::vector<Event> events = test.Pump();
	REQUIRE(events.size() == 2);
	CHECK(std::strcmp(events[0].text.utf8, "ㅎ") == 0);
	CHECK(events[1].text.utf8[0] == '\0');
}

TEST(Text, StopEndsComposition)
{
	TestWindow test;
	Internal::PushComposition(test.window, U"ㅎ", 1, 1);
	test.Pump();

	test.window->StopTextInput();
	const std::vector<Event> events = test.Pump();
	REQUIRE(events.size() == 1);
	CHECK(events[0].type == EventType::TextComposition && events[0].text.utf8[0] == '\0');
}
