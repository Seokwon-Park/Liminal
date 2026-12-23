#include "TestFramework.h"
#include "TestWindow.h"

#include <string>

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

// 경로는 큐 밖에 따로 보관되므로 이벤트와 짝이 맞아야 함
TEST(Drop, PathsFollowTheirEvent)
{
	TestWindow test;
	CHECK(GetDroppedFile(0) == nullptr);

	Internal::PushFileDrop(test.window, { "C:/가.png", "C:/나.png" }, 10.0f, 20.0f);
	Internal::PushFileDrop(test.window, { "C:/다.png" }, 30.0f, 40.0f);
	Internal::PushFileDrop(test.window, {}, 0.0f, 0.0f);    // 파일이 없으면 이벤트도 없음

	Event event;
	REQUIRE(NextEvent(event));
	CHECK(event.type == EventType::FileDrop && event.window == test.window->GetID());
	CHECK(event.drop.count == 2 && event.drop.x == 10.0f && event.drop.y == 20.0f);
	CHECK(std::strcmp(GetDroppedFile(0), "C:/가.png") == 0);
	CHECK(std::strcmp(GetDroppedFile(1), "C:/나.png") == 0);
	CHECK(GetDroppedFile(2) == nullptr);

	REQUIRE(NextEvent(event));
	CHECK(event.drop.count == 1 && std::strcmp(GetDroppedFile(0), "C:/다.png") == 0);
	CHECK(!NextEvent(event));
	CHECK(std::strcmp(GetDroppedFile(0), "C:/다.png") == 0);    // 다음 FileDrop까지 유효
}

// 큐가 넘쳐 오래된 FileDrop이 버려지면 경로도 함께 버려져야 함
TEST(Drop, OverflowKeepsPathsInOrder)
{
	TestWindow test;
	constexpr int Count = 5000;
	for (int i = 0; i < Count; ++i)
	{
		Internal::PushFileDrop(test.window, { std::to_string(i) }, static_cast<float>(i), 0.0f);
	}

	int   received = 0;
	bool  matches  = true;
	float last     = -1.0f;
	Event event;
	while (NextEvent(event))
	{
		++received;
		last = event.drop.x;
		matches &= std::to_string(static_cast<int>(last)) == GetDroppedFile(0);
	}
	CHECK(received > 0 && received < Count);
	CHECK(matches && last == static_cast<float>(Count - 1));
}

TEST(Window, ClampSize)
{
	CHECK(Internal::ClampSize({ 100, 900 }, { 200, 0 }, { 0, 800 }) == Extent(200, 800));
	CHECK(Internal::ClampSize({ 100, 900 }, {}, {}) == Extent(100, 900));
}

TEST(Window, ChooseIcon)
{
	const IconImage images[] = { { 256, 256, nullptr }, { 16, 16, nullptr }, { 48, 48, nullptr } };
	CHECK(Internal::ChooseIcon(images, 3, 16).width == 16);
	CHECK(Internal::ChooseIcon(images, 3, 32).width == 48);
	CHECK(Internal::ChooseIcon(images, 3, 48).width == 48);
	CHECK(Internal::ChooseIcon(images, 3, 512).width == 256);
	CHECK(Internal::ChooseIcon(images + 1, 2, 512).width == 48);
}
