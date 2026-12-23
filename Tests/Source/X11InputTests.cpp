#include "TestFramework.h"
#include "X11TestWindow.h"

// X.h에도 전역 Window가 있으므로 using namespace Liminal을 쓰지 않음
using Liminal::Event;
using Liminal::EventType;
using Liminal::Key;
using Liminal::MouseButton;
namespace Mod = Liminal::Mod;

namespace
{
	constexpr uint32_t KeycodeW          = 25;      // evdev 17 + 8
	constexpr uint32_t KeycodeBackspace  = 22;
	constexpr uint32_t KeycodeLeftShift  = 50;
	constexpr uint32_t KeycodeRightShift = 62;

	size_t Count(const std::vector<Event>& _events, EventType _type)
	{
		size_t count = 0;
		for (const Event& event : _events)
		{
			count += event.type == _type ? 1 : 0;
		}
		return count;
	}

	void DrawPreedit(const TestWindow& _test, int _first, int _length, const char* _text, unsigned short _count, int _caret)
	{
		XIMText text{};
		text.length = _count;
		text.string.multi_byte = const_cast<char*>(_text);

		XIMPreeditDrawCallbackStruct change{};
		change.caret      = _caret;
		change.chg_first  = _first;
		change.chg_length = _length;
		change.text       = _text != nullptr ? &text : nullptr;
		Liminal::X11::ChangePreedit(GetImpl(_test), change);
	}
}

TEST(X11Key, Table)
{
	using Liminal::X11::KeycodeToKey;
	CHECK(KeycodeToKey(9) == Key::Escape);
	CHECK(KeycodeToKey(36) == Key::Enter && KeycodeToKey(104) == Key::KPEnter);
	CHECK(KeycodeToKey(111) == Key::Up && KeycodeToKey(80) == Key::KP8);
	CHECK(KeycodeToKey(191) == Key::F13 && KeycodeToKey(202) == Key::F24);
	CHECK(KeycodeToKey(130) == Key::Lang1 && KeycodeToKey(131) == Key::Lang2);
	CHECK(KeycodeToKey(0) == Key::Unknown && KeycodeToKey(7) == Key::Unknown && KeycodeToKey(5000) == Key::Unknown);
}

TEST(X11Key, DownRepeatUp)
{
	TestWindow test;
	test.window->StopTextInput();

	SendKey(test, KeyPress, KeycodeW);
	SendKey(test, KeyPress, KeycodeW);
	CHECK(test.window->IsKeyDown(Key::W));
	SendKey(test, KeyRelease, KeycodeW);

	const std::vector<Event> events = test.Pump();
	REQUIRE(events.size() == 3);
	CHECK(events[0].type == EventType::KeyDown && events[0].key.key == Key::W && !events[0].key.repeat);
	CHECK(events[1].type == EventType::KeyDown && events[1].key.repeat);
	CHECK(events[2].type == EventType::KeyUp);
}

// X의 state에는 방금 누른 수정자 키가 빠져 있음
TEST(X11Key, ModifierIncludesItself)
{
	TestWindow test;
	test.window->StopTextInput();

	SendKey(test, KeyPress, KeycodeLeftShift, 0);
	SendKey(test, KeyPress, KeycodeRightShift, ShiftMask);
	SendKey(test, KeyRelease, KeycodeLeftShift, ShiftMask);     // 오른쪽 Shift는 아직 눌려 있음
	SendKey(test, KeyRelease, KeycodeRightShift, ShiftMask);

	const std::vector<Event> events = test.Pump();
	REQUIRE(events.size() == 4);
	CHECK(events[0].key.mods == Mod::Shift);
	CHECK(events[2].key.mods == Mod::Shift);
	CHECK(events[3].key.mods == Mod::None);
}

// 입력기가 가져갔다가 돌려보낸 키를 두 번 알리면 안 됨
TEST(X11Key, ReturnedKeyIsReportedOnce)
{
	TestWindow test;
	test.window->StopTextInput();

	SendKey(test, KeyPress, KeycodeW, 0, 1000);
	SendKey(test, KeyRelease, KeycodeW, 0, 1050);
	SendKey(test, KeyPress, KeycodeW, 0, 1000);
	SendKey(test, KeyRelease, KeycodeW, 0, 1050);
	SendKey(test, KeyPress, KeycodeW, 0, 1100);

	const std::vector<Event> events = test.Pump();
	CHECK(events.size() == 3);
	CHECK(test.window->IsKeyDown(Key::W));
}

// 입력기에서 돌아오기 전에 뗀 키가 눌린 채로 남으면 안 됨
TEST(X11Key, LatePressIsReleased)
{
	TestWindow test;
	test.window->StopTextInput();
	SendKey(test, KeyRelease, KeycodeW, 0, 1050);
	SendKey(test, KeyPress, KeycodeW, 0, 1000);

	const std::vector<Event> events = test.Pump();
	REQUIRE(events.size() == 2);
	CHECK(events[0].type == EventType::KeyDown && events[1].type == EventType::KeyUp);
	CHECK(!test.window->IsKeyDown(Key::W));
}

TEST(X11Key, FocusLossReleasesEverythingBeforeBlur)
{
	TestWindow test;
	test.window->StopTextInput();
	SendFocus(test, FocusIn);
	SendKey(test, KeyPress, KeycodeW);
	SendButton(test, ButtonPress, 1);
	test.Pump();

	SendFocus(test, FocusOut);
	const std::vector<Event> events = test.Pump();
	REQUIRE(events.size() == 3);
	CHECK(events[0].type == EventType::KeyUp);
	CHECK(events[1].type == EventType::MouseButtonUp && events[1].button.canceled);
	CHECK(events[2].type == EventType::WindowBlur);
}

// 창 관리자가 키보드를 잠깐 가져가는 것은 포커스를 잃은 것이 아님
TEST(X11Key, KeyboardGrabReleasesKeysOnly)
{
	TestWindow test;
	test.window->StopTextInput();
	SendFocus(test, FocusIn);
	SendKey(test, KeyPress, KeycodeW);
	test.Pump();

	SendFocus(test, FocusOut, NotifyGrab);
	SendFocus(test, FocusIn, NotifyUngrab);
	const std::vector<Event> events = test.Pump();
	REQUIRE(events.size() == 1);
	CHECK(events[0].type == EventType::KeyUp);
	CHECK(test.window->IsFocused());
}

TEST(X11Mouse, ButtonsAndWheel)
{
	TestWindow test;
	SendButton(test, ButtonPress, 2);
	CHECK(test.window->IsMouseButtonDown(MouseButton::Middle));
	SendButton(test, ButtonRelease, 2);
	SendButton(test, ButtonPress, 9);
	SendButton(test, ButtonRelease, 9);
	SendButton(test, ButtonPress, 5);
	SendButton(test, ButtonRelease, 5);
	SendButton(test, ButtonPress, 7);
	SendButton(test, ButtonRelease, 7);

	const std::vector<Event> events = test.Pump();
	REQUIRE(events.size() == 6);
	CHECK(events[2].button.button == MouseButton::X2);
	CHECK(events[4].type == EventType::MouseWheel && events[4].wheel.dy == -1.0f);
	CHECK(events[5].type == EventType::MouseWheel && events[5].wheel.dx == 1.0f);
}

TEST(X11Mouse, LeaveWaitsForButton)
{
	TestWindow test;
	SendCrossing(test, EnterNotify, 10, 10);
	SendButton(test, ButtonPress, 1);
	SendCrossing(test, LeaveNotify, -5, 10);
	SendMotion(test, -25, 10);
	std::vector<Event> events = test.Pump();
	CHECK(Count(events, EventType::MouseEnter) == 1);
	CHECK(Count(events, EventType::MouseLeave) == 0);
	CHECK(Count(events, EventType::MouseMove) == 2);
	CHECK(events.back().type == EventType::MouseMove && events.back().motion.x == -25.0f / test.window->GetContentScale());

	SendButton(test, ButtonRelease, 1);
	events = test.Pump();
	REQUIRE(events.size() == 2);
	CHECK(events[0].type == EventType::MouseButtonUp && events[1].type == EventType::MouseLeave);
}

TEST(X11Text, DecodeUtf8)
{
	using Liminal::X11::DecodeUtf8;
	CHECK(DecodeUtf8("aé한😀") == U"aé한😀");
	CHECK(DecodeUtf8("a\xED\x95") == U"a");             // 잘린 글자
	CHECK(DecodeUtf8("\xFF\x80""b") == U"b");           // 잘못된 바이트
	CHECK(DecodeUtf8("").empty());
}

TEST(X11Text, PreeditChanges)
{
	TestWindow test;
	DrawPreedit(test, 0, 0, "ㅎ", 1, 1);
	DrawPreedit(test, 0, 1, "하", 1, 1);
	DrawPreedit(test, 1, 0, "나", 1, 2);
	DrawPreedit(test, 0, 1, nullptr, 0, 1);
	DrawPreedit(test, 0, 100, nullptr, 0, 0);           // 범위를 벗어난 값

	const std::vector<Event> events = test.Pump();
	REQUIRE(events.size() == 5);
	const char* expected[] = { "ㅎ", "하", "하나", "나", "" };
	for (size_t i = 0; i < 5; ++i)
	{
		CHECK(events[i].type == EventType::TextComposition && std::strcmp(events[i].text.utf8, expected[i]) == 0);
	}
	CHECK(events[2].text.cursor == 2);
}

// 조합 중인 글자를 버리는 입력기에서도 글자가 사라지면 안 됨
TEST(X11Text, CommitKeepsPreedit)
{
	TestWindow test;
	REQUIRE(GetImpl(test)->inputContext != nullptr);
	DrawPreedit(test, 0, 0, "한글", 2, 2);
	test.Pump();

	test.window->CommitComposition();
	const std::vector<Event> events = test.Pump();
	REQUIRE(events.size() == 3);
	CHECK(events[0].type == EventType::TextInput && events[0].text.codepoint == U'한');
	CHECK(events[1].type == EventType::TextInput && events[1].text.codepoint == U'글');
	CHECK(events[2].type == EventType::TextComposition && events[2].text.utf8[0] == '\0');
}

TEST(X11Text, KeyProducesText)
{
	TestWindow test;
	const uint32_t keycode = XKeysymToKeycode(Liminal::X11::connection.display, 'a');
	REQUIRE(keycode != 0);

	SendKey(test, KeyPress, keycode);
	std::vector<Event> events = test.Pump();
	CHECK(Count(events, EventType::KeyDown) == 1);
	CHECK(Count(events, EventType::TextInput) == 1);

	test.window->StopTextInput();
	SendKey(test, KeyRelease, keycode);
	SendKey(test, KeyPress, keycode);
	events = test.Pump();
	CHECK(Count(events, EventType::KeyDown) == 1);
	CHECK(Count(events, EventType::TextInput) == 0);
}

// Backspace는 KeyDown으로 처리하는 키. 제어 문자가 글자로 나오면 안 됨
TEST(X11Text, BackspaceIsNotText)
{
	TestWindow test;
	SendKey(test, KeyPress, KeycodeBackspace);
	const std::vector<Event> events = test.Pump();
	REQUIRE(events.size() == 1);
	CHECK(events[0].type == EventType::KeyDown && events[0].key.key == Key::Backspace);
}
