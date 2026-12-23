#include "TestFramework.h"
#include "Win32TestWindow.h"

using namespace Liminal;

namespace
{
	std::vector<Event> GetMoves(TestWindow& _test)
	{
		std::vector<Event> moves;
		for (const Event& event : _test.Pump())
		{
			if (event.type == EventType::MouseMove)
			{
				moves.push_back(event);
			}
		}
		return moves;
	}

	bool IsMouseRegisteredTo(HWND _hwnd)
	{
		RAWINPUTDEVICE devices[8]{};
		UINT capacity = 8;
		const UINT count = GetRegisteredRawInputDevices(devices, &capacity, sizeof(RAWINPUTDEVICE));
		for (UINT i = 0; i < count && i < 8; ++i)
		{
			if (devices[i].hwndTarget == _hwnd)
			{
				return true;
			}
		}
		return false;
	}
}

TEST(Win32Clipboard, RoundTrip)
{
	const char* text = "Liminal 클립보드 😀\r\n둘째 줄";
	CHECK(SetClipboardText(text));
	CHECK(std::strcmp(GetClipboardText(), text) == 0);

	CHECK(SetClipboardText(""));
	CHECK(std::strcmp(GetClipboardText(), "") == 0);
}

TEST(Win32Clipboard, NoTextIsEmptyString)
{
	REQUIRE(OpenClipboard(nullptr));
	EmptyClipboard();
	CloseClipboard();
	CHECK(std::strcmp(GetClipboardText(), "") == 0);
}

TEST(Win32Monitor, ListIsConsistent)
{
	MonitorInfo monitors[16];
	const size_t count = GetMonitors(monitors, 16);
	REQUIRE(count >= 1 && count <= 16);
	CHECK(GetMonitors(nullptr, 0) == count);

	int primaryCount = 0;
	for (size_t i = 0; i < count; ++i)
	{
		const MonitorInfo& monitor = monitors[i];
		primaryCount += monitor.primary ? 1 : 0;
		CHECK(monitor.name[0] != '\0');
		CHECK(monitor.width > 0 && monitor.height > 0 && monitor.contentScale >= 1.0f);
		CHECK(monitor.workX >= monitor.x && monitor.workX + monitor.workWidth <= monitor.x + monitor.width);
		CHECK(monitor.workY >= monitor.y && monitor.workY + monitor.workHeight <= monitor.y + monitor.height);
	}
	CHECK(primaryCount == 1);
}

TEST(Win32Monitor, ChangeIsReportedOnce)
{
	TestWindow first;
	TestWindow second;
	SendMessageW(GetHwnd(first), WM_DISPLAYCHANGE, 32, 0);
	SendMessageW(GetHwnd(second), WM_DISPLAYCHANGE, 32, 0);
	SendMessageW(GetHwnd(first), WM_SETTINGCHANGE, SPI_SETWORKAREA, 0);

	const std::vector<Event> events = first.Pump();
	REQUIRE(events.size() == 1);
	CHECK(events[0].type == EventType::MonitorsChanged && events[0].window == 0);
}

TEST(Win32Cursor, MoveDelta)
{
	TestWindow test;
	const HWND  hwnd  = GetHwnd(test);
	const float scale = test.window->GetContentScale();

	SendMessageW(hwnd, WM_MOUSEMOVE, 0, MAKELPARAM(30, 30));
	SendMessageW(hwnd, WM_MOUSEMOVE, 0, MAKELPARAM(60, 48));
	SendMessageW(hwnd, WM_MOUSEMOVE, 0, MAKELPARAM(60, 48));    // 움직이지 않았으면 이벤트 없음
	SendMessageW(hwnd, WM_MOUSELEAVE, 0, 0);
	SendMessageW(hwnd, WM_MOUSEMOVE, 0, MAKELPARAM(90, 90));

	const std::vector<Event> moves = GetMoves(test);
	REQUIRE(moves.size() == 3);
	CHECK(moves[0].motion.dx == 0.0f && moves[0].motion.dy == 0.0f);
	CHECK(moves[1].motion.dx == 30 / scale && moves[1].motion.dy == 18 / scale);
	CHECK(moves[2].motion.dx == 0.0f && moves[2].motion.dy == 0.0f);
}

// 창이 커서를 따라 움직이면 창 안의 좌표가 같아도 이동 이벤트가 와야 함
TEST(Win32Cursor, MoveAfterWindowMoved)
{
	TestWindow test;
	const HWND hwnd = GetHwnd(test);

	SendMessageW(hwnd, WM_MOUSEMOVE, 0, MAKELPARAM(30, 30));
	test.window->SetPosition(200, 210);
	test.Pump();
	SendMessageW(hwnd, WM_MOUSEMOVE, 0, MAKELPARAM(30, 30));
	CHECK(GetMoves(test).size() == 1);
}

TEST(Win32Cursor, LockFollowsFocus)
{
	TestWindow test;
	const HWND hwnd = GetHwnd(test);

	test.window->SetCursorMode(CursorMode::Locked);
	test.Pump();
	CHECK(!IsMouseRegisteredTo(hwnd));      // 포커스가 없으면 고정하지 않음

	SendMessageW(hwnd, WM_SETFOCUS, 0, 0);
	CHECK(!IsMouseRegisteredTo(hwnd));      // 메시지 처리가 끝난 뒤에 고정
	test.Pump();
	CHECK(IsMouseRegisteredTo(hwnd));

	SendMessageW(hwnd, WM_MOUSEMOVE, 0, MAKELPARAM(5, 5));
	CHECK(GetMoves(test).empty());          // 이동은 WM_INPUT으로만 받음

	SendMessageW(hwnd, WM_KILLFOCUS, 0, 0);
	CHECK(!IsMouseRegisteredTo(hwnd));      // 바로 풀림
	CHECK(test.window->GetCursorMode() == CursorMode::Locked);

	SendMessageW(hwnd, WM_SETFOCUS, 0, 0);
	test.Pump();
	CHECK(IsMouseRegisteredTo(hwnd));       // 돌아오면 다시 고정
	test.window->SetCursorMode(CursorMode::Normal);
	CHECK(!IsMouseRegisteredTo(hwnd));
}

TEST(Win32Cursor, DestroyReleasesLock)
{
	HWND hwnd = nullptr;
	{
		TestWindow test;
		hwnd = GetHwnd(test);
		SendMessageW(hwnd, WM_SETFOCUS, 0, 0);
		test.window->SetCursorMode(CursorMode::Locked);
		CHECK(IsMouseRegisteredTo(hwnd));
	}
	CHECK(!IsMouseRegisteredTo(hwnd));
}

TEST(Win32Cursor, ShapeAppliesOnlyToClientArea)
{
	TestWindow test;
	const HWND   hwnd   = GetHwnd(test);
	const LPARAM client = MAKELPARAM(HTCLIENT, WM_MOUSEMOVE);

	test.window->SetCursorShape(CursorShape::IBeam);
	CHECK(SendMessageW(hwnd, WM_SETCURSOR, reinterpret_cast<WPARAM>(hwnd), client) == TRUE);
	CHECK(GetCursor() == LoadCursorW(nullptr, IDC_IBEAM));

	SendMessageW(hwnd, WM_SETCURSOR, reinterpret_cast<WPARAM>(hwnd), MAKELPARAM(HTRIGHT, WM_MOUSEMOVE));
	CHECK(GetCursor() == LoadCursorW(nullptr, IDC_SIZEWE));

	test.window->SetCursorMode(CursorMode::Hidden);
	SendMessageW(hwnd, WM_SETCURSOR, reinterpret_cast<WPARAM>(hwnd), client);
	CHECK(GetCursor() == nullptr);

	test.window->SetCursorMode(CursorMode::Locked);     // 포커스가 없어 고정되지 않았으므로 보여야 함
	SendMessageW(hwnd, WM_SETCURSOR, reinterpret_cast<WPARAM>(hwnd), client);
	CHECK(GetCursor() == LoadCursorW(nullptr, IDC_IBEAM));
}

TEST(Win32Window, PanelOptions)
{
	WindowDesc desc;
	desc.title       = "Panel";
	desc.width       = 300;
	desc.height      = 200;
	desc.x           = 100;
	desc.y           = 120;
	desc.visible     = false;
	desc.decorated   = false;
	desc.taskbar     = false;
	desc.focusOnShow = false;
	desc.topmost     = true;

	TestWindow main;
	SetFocus(GetHwnd(main));

	Window* panel = Window::Create(desc);
	REQUIRE(panel != nullptr);
	const HWND hwnd = static_cast<HWND>(panel->GetNativeHandle().win32.hwnd);

	RECT outer{};
	GetWindowRect(hwnd, &outer);
	CHECK(outer.left == 100 && outer.top == 120);
	CHECK(panel->GetSize() == Extent(300, 200));
	CHECK(panel->GetFramebufferSize() == Extent(outer.right - outer.left, outer.bottom - outer.top));   // 테두리 없음

	const LONG exStyle = GetWindowLongW(hwnd, GWL_EXSTYLE);
	CHECK((exStyle & WS_EX_TOOLWINDOW) != 0 && (exStyle & WS_EX_APPWINDOW) == 0 && (exStyle & WS_EX_TOPMOST) != 0);

	panel->Show();
	CHECK((GetWindowLongW(hwnd, GWL_STYLE) & WS_VISIBLE) != 0);
	CHECK(!panel->IsFocused() && main.window->IsFocused());
	Window::Destroy(panel);
}

TEST(Win32Window, Opacity)
{
	TestWindow test;
	const HWND hwnd = GetHwnd(test);
	const auto isLayered = [hwnd] { return (GetWindowLongW(hwnd, GWL_EXSTYLE) & WS_EX_LAYERED) != 0; };

	test.window->SetOpacity(0.5f);
	BYTE alpha = 0;
	CHECK(isLayered() && GetLayeredWindowAttributes(hwnd, nullptr, &alpha, nullptr) && alpha == 128);
	test.window->SetOpacity(1.0f);
	CHECK(!isLayered());
}

TEST(Win32Gamepad, ConvertsXInput)
{
	XINPUT_GAMEPAD raw{};
	raw.wButtons      = XINPUT_GAMEPAD_Y | XINPUT_GAMEPAD_DPAD_LEFT | XINPUT_GAMEPAD_RIGHT_THUMB;
	raw.sThumbLX      = -32768;
	raw.sThumbRY      = 32767;
	raw.bRightTrigger = 255;

	const GamepadState state = Win32::ToGamepadState(raw);
	CHECK(state.connected);
	CHECK(state.IsDown(GamepadButton::Y) && state.IsDown(GamepadButton::DPadLeft) && state.IsDown(GamepadButton::RightStick));
	CHECK(!state.IsDown(GamepadButton::A) && !state.IsDown(GamepadButton::LeftStick) && !state.IsDown(GamepadButton::DPadRight));
	CHECK(state.leftX == -1.0f && state.leftY == 0.0f && state.rightY == 1.0f);
	CHECK(state.leftTrigger == 0.0f && state.rightTrigger == 1.0f);
}
