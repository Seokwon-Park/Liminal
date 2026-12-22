#include "TestFramework.h"
#include "Win32TestWindow.h"

using namespace Liminal;

namespace
{
	LPARAM KeyDownParam(uint32_t _scancode, bool _repeat = false)
	{
		return 1 | (static_cast<LPARAM>(_scancode) << 16) | (_repeat ? 1LL << 30 : 0);
	}

	LPARAM KeyUpParam(uint32_t _scancode)
	{
		return 1 | (static_cast<LPARAM>(_scancode) << 16) | (1LL << 30) | (1LL << 31);
	}

	// GetKeyState가 돌려줄 값을 바꿈. 이 스레드에만 영향
	void SetKeyState(int _virtualKey, bool _down)
	{
		BYTE state[256];
		GetKeyboardState(state);
		state[_virtualKey] = _down ? 0x80 : 0;
		SetKeyboardState(state);
	}
}

TEST(Win32Key, DownRepeatUp)
{
	TestWindow test;
	const HWND hwnd = GetHwnd(test);

	SendMessageW(hwnd, WM_KEYDOWN, 'W', KeyDownParam(0x11));
	SendMessageW(hwnd, WM_KEYDOWN, 'W', KeyDownParam(0x11, true));
	CHECK(test.window->IsKeyDown(Key::W));
	SendMessageW(hwnd, WM_KEYUP, 'W', KeyUpParam(0x11));
	CHECK(!test.window->IsKeyDown(Key::W));

	const std::vector<Event> events = test.Pump();
	REQUIRE(events.size() == 3);
	CHECK(events[0].type == EventType::KeyDown && events[0].key.key == Key::W && !events[0].key.repeat);
	CHECK(events[1].type == EventType::KeyDown && events[1].key.repeat);
	CHECK(events[2].type == EventType::KeyUp);
}

TEST(Win32Key, ExtendedBitSeparatesKeys)
{
	CHECK(Win32::ScancodeToKey(0x01C) == Key::Enter);
	CHECK(Win32::ScancodeToKey(0x11C) == Key::KPEnter);
	CHECK(Win32::ScancodeToKey(0x048) == Key::KP8);
	CHECK(Win32::ScancodeToKey(0x148) == Key::Up);
	CHECK(Win32::ScancodeToKey(0x1FF) == Key::Unknown);
	CHECK(Win32::ScancodeToKey(0x200) == Key::Unknown);
}

// 매크로 프로그램처럼 스캔코드 없이 보내는 입력
TEST(Win32Key, MissingScancodeUsesVirtualKey)
{
	TestWindow test;
	SendMessageW(GetHwnd(test), WM_KEYDOWN, VK_UP, KeyDownParam(0));
	SendMessageW(GetHwnd(test), WM_KEYDOWN, VK_RETURN, KeyDownParam(0x100));

	const std::vector<Event> events = test.Pump();
	REQUIRE(events.size() == 2);
	CHECK(events[0].key.key == Key::Up);
	CHECK(events[1].key.key == Key::KPEnter);

	CHECK(Win32::ScancodeToKey(Win32::VirtualKeyToScancode(VK_NUMLOCK)) == Key::NumLock);
	CHECK(Win32::ScancodeToKey(Win32::VirtualKeyToScancode(VK_PAUSE)) == Key::Pause);
	CHECK(Win32::ScancodeToKey(Win32::VirtualKeyToScancode(VK_DIVIDE)) == Key::KPDivide);
	CHECK(Win32::ScancodeToKey(Win32::VirtualKeyToScancode(VK_RMENU)) == Key::RightAlt);
}

TEST(Win32Key, PrintScreenGetsKeyDown)
{
	TestWindow test;
	SendMessageW(GetHwnd(test), WM_KEYUP, VK_SNAPSHOT, KeyUpParam(0x137));

	const std::vector<Event> events = test.Pump();
	REQUIRE(events.size() == 2);
	CHECK(events[0].type == EventType::KeyDown && events[0].key.key == Key::PrintScreen);
	CHECK(events[1].type == EventType::KeyUp);
}

// 한글 상태에서도 WASD가 동작해야 함
TEST(Win32Key, ImeKeyStillReportsKeyDown)
{
	TestWindow test;
	SendMessageW(GetHwnd(test), WM_KEYDOWN, VK_PROCESSKEY, KeyDownParam(0x11));
	SendMessageW(GetHwnd(test), WM_KEYUP, 'W', KeyUpParam(0x11));

	const std::vector<Event> events = test.Pump();
	REQUIRE(events.size() == 2);
	CHECK(events[0].type == EventType::KeyDown && events[0].key.key == Key::W && events[0].key.usedByIme);
	CHECK(events[1].type == EventType::KeyUp && !events[1].key.usedByIme);
}

TEST(Win32Key, FocusLossReleasesEverythingBeforeBlur)
{
	TestWindow test;
	const HWND hwnd = GetHwnd(test);

	SendMessageW(hwnd, WM_KEYDOWN, 'W', KeyDownParam(0x11));
	SendMessageW(hwnd, WM_LBUTTONDOWN, MK_LBUTTON, 0);
	CHECK(GetCapture() == hwnd);
	test.Pump();

	SendMessageW(hwnd, WM_KILLFOCUS, 0, 0);
	std::vector<Event> events = test.Pump();
	REQUIRE(events.size() == 3);
	CHECK(events[0].type == EventType::KeyUp);
	CHECK(events[1].type == EventType::MouseButtonUp && events[1].button.canceled);
	CHECK(events[2].type == EventType::WindowBlur);
	CHECK(GetCapture() == nullptr);

	// 누른 채로 돌아오면 OS는 반복이라고 하지만 첫 KeyDown으로 봐야 함
	SendMessageW(hwnd, WM_KEYDOWN, 'W', KeyDownParam(0x11, true));
	events = test.Pump();
	REQUIRE(events.size() == 1);
	CHECK(!events[0].key.repeat);
}

TEST(Win32Key, MissedShiftUpIsRepaired)
{
	TestWindow test;
	SendMessageW(GetHwnd(test), WM_SETFOCUS, 0, 0);
	SetKeyState(VK_SHIFT, true);
	SetKeyState(VK_RSHIFT, true);
	SendMessageW(GetHwnd(test), WM_KEYDOWN, VK_SHIFT, KeyDownParam(0x36));
	test.Pump();
	CHECK(test.window->IsKeyDown(Key::RightShift));

	SetKeyState(VK_SHIFT, false);
	SetKeyState(VK_RSHIFT, false);
	const std::vector<Event> events = test.Pump();
	REQUIRE(events.size() == 1);
	CHECK(events[0].type == EventType::KeyUp && events[0].key.key == Key::RightShift);
}

TEST(Win32Mouse, CaptureLastsUntilLastButton)
{
	TestWindow test;
	const HWND hwnd = GetHwnd(test);

	SendMessageW(hwnd, WM_LBUTTONDOWN, 0, 0);
	SendMessageW(hwnd, WM_RBUTTONDOWN, 0, 0);
	SendMessageW(hwnd, WM_LBUTTONUP, 0, 0);
	CHECK(GetCapture() == hwnd);
	SendMessageW(hwnd, WM_RBUTTONUP, 0, 0);
	CHECK(GetCapture() == nullptr);

	// 사용자가 직접 뗀 것은 취소가 아님
	for (const Event& event : test.Pump())
	{
		CHECK(event.type != EventType::MouseButtonUp || !event.button.canceled);
	}
}

TEST(Win32Mouse, LosingCaptureReleasesButtons)
{
	TestWindow test;
	TestWindow other;
	CHECK(SendMessageW(GetHwnd(test), WM_XBUTTONDOWN, MAKEWPARAM(0, XBUTTON2), 0) == TRUE);
	CHECK(test.window->IsMouseButtonDown(MouseButton::X2));

	SetCapture(GetHwnd(other));
	CHECK(!test.window->IsMouseButtonDown(MouseButton::X2));
	ReleaseCapture();
}

TEST(Win32Mouse, NegativePositionAndWheel)
{
	TestWindow test;
	SendMessageW(GetHwnd(test), WM_MOUSEMOVE, 0, MAKELPARAM(-25, -40));
	float x = 0.0f;
	float y = 0.0f;
	test.window->GetCursorPosition(x, y);
	const float contentScale = test.window->GetContentScale();
	CHECK(x == -25.0f / contentScale && y == -40.0f / contentScale);
	test.Pump();

	SendMessageW(GetHwnd(test), WM_MOUSEWHEEL, MAKEWPARAM(0, -120), 0);
	SendMessageW(GetHwnd(test), WM_MOUSEHWHEEL, MAKEWPARAM(0, 60), 0);
	std::vector<Event> wheels;
	for (const Event& event : test.Pump())
	{
		if (event.type == EventType::MouseWheel)
		{
			wheels.push_back(event);
		}
	}
	REQUIRE(wheels.size() == 2);
	CHECK(wheels[0].wheel.dy == -1.0f);
	CHECK(wheels[1].wheel.dx == 0.5f);
}

TEST(Win32Text, SurrogatePairBecomesOneCharacter)
{
	TestWindow test;
	const HWND hwnd = GetHwnd(test);
	SendMessageW(hwnd, WM_CHAR, 0xD83D, 0);
	SendMessageW(hwnd, WM_CHAR, 0xDE00, 0);
	SendMessageW(hwnd, WM_CHAR, 0xDE00, 0);     // 짝이 없으면 버림
	SendMessageW(hwnd, WM_CHAR, 0xD55C, 0);

	const std::vector<Event> events = test.Pump();
	REQUIRE(events.size() == 2);
	CHECK(events[0].text.codepoint == U'😀' && std::strcmp(events[0].text.utf8, "😀") == 0);
	CHECK(events[1].text.codepoint == U'한' && std::strcmp(events[1].text.utf8, "한") == 0);
}

TEST(Win32Text, ControlCharactersAreNotText)
{
	TestWindow test;
	for (const WPARAM control : { 0x01, 0x08, 0x09, 0x0D, 0x1B, 0x7F })
	{
		SendMessageW(GetHwnd(test), WM_CHAR, control, 0);
	}
	CHECK(test.Pump().empty());
}

TEST(Win32Text, StopBlocksTextAndStartRestoresIt)
{
	TestWindow test;
	const HWND hwnd = GetHwnd(test);

	// Main.cpp가 만드는 테스트용 데스크톱에는 IME가 없어서 다시 켜지는지 확인할 수 없음
	const bool hasIme = ImmGetDefaultIMEWnd(hwnd) != nullptr;

	test.window->StopTextInput();
	CHECK(ImmGetContext(hwnd) == nullptr);      // IME가 창에서 떨어짐
	SendMessageW(hwnd, WM_CHAR, 'a', 0);
	CHECK(test.Pump().empty());

	test.window->StartTextInput();
	const HIMC context = ImmGetContext(hwnd);
	CHECK(context != nullptr || !hasIme);
	ImmReleaseContext(hwnd, context);
	SendMessageW(hwnd, WM_CHAR, 'a', 0);
	CHECK(test.Pump().size() == 1);
}

TEST(Win32Text, CompositionEndsBeforePressAndBlur)
{
	TestWindow test;
	for (const UINT message : { static_cast<UINT>(WM_LBUTTONDOWN), static_cast<UINT>(WM_KILLFOCUS) })
	{
		Internal::PushComposition(test.window, U"하", 1, 1);
		test.Pump();

		SendMessageW(GetHwnd(test), message, 0, 0);
		const std::vector<Event> events = test.Pump();
		REQUIRE(events.size() >= 2);
		CHECK(events[0].type == EventType::TextComposition && events[0].text.utf8[0] == '\0');
		CHECK(events[1].type != EventType::TextComposition);
	}

	test.window->CommitComposition();       // 조합 중이 아니면 아무 일도 없음
	CHECK(test.Pump().empty());
}

TEST(Win32Text, UniChar)
{
	TestWindow test;
	CHECK(SendMessageW(GetHwnd(test), WM_UNICHAR, UNICODE_NOCHAR, 0) == TRUE);
	SendMessageW(GetHwnd(test), WM_UNICHAR, 0x1F600, 0);

	const std::vector<Event> events = test.Pump();
	REQUIRE(events.size() == 1);
	CHECK(events[0].text.codepoint == U'😀');
}
