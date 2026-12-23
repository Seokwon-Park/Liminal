#include "TestFramework.h"
#include "Win32TestWindow.h"

using namespace Liminal;

namespace
{
	constexpr Extent Size = { 400, 240 };       // 논리

	// 위쪽 32가 제목줄, 그 안에서 오른쪽 끝 40이 최대화 버튼
	WindowArea TestArea(const Window& _window, float _x, float _y, void* _userData)
	{
		if (_userData != nullptr)
		{
			++*static_cast<int*>(_userData);
		}
		if (_y >= 32.0f)
		{
			return WindowArea::Client;
		}
		return _x >= static_cast<float>(_window.GetSize().width - 40) ? WindowArea::MaximizeButton : WindowArea::Caption;
	}

	struct TitleBarWindow
	{
		Window* window = nullptr;
		HWND    hwnd   = nullptr;

		explicit TitleBarWindow(bool _resizable = true)
		{
			WindowDesc desc;
			desc.title          = "Liminal.Tests";
			desc.width          = Size.width;
			desc.height         = Size.height;
			desc.resizable      = _resizable;
			desc.visible        = false;
			desc.customTitleBar = true;
			window = Window::Create(desc);
			hwnd   = static_cast<HWND>(window->GetNativeHandle().win32.hwnd);
			window->SetHitTest(TestArea);
		}

		~TitleBarWindow()
		{
			Window::Destroy(window);
			Internal::ClearEvents();
		}

		TitleBarWindow(const TitleBarWindow&) = delete;
		TitleBarWindow& operator=(const TitleBarWindow&) = delete;

		RECT GetOuter() const
		{
			RECT rect{};
			GetWindowRect(hwnd, &rect);
			return rect;
		}

		// 클라이언트 영역의 논리 좌표를 메시지에 넣을 화면 좌표로 바꿈
		LPARAM ToScreen(float _x, float _y) const
		{
			const float scale = window->GetContentScale();
			POINT point = { static_cast<LONG>(_x * scale), static_cast<LONG>(_y * scale) };
			ClientToScreen(hwnd, &point);
			return MAKELPARAM(point.x, point.y);
		}

		LRESULT HitTest(float _x, float _y) const
		{
			return SendMessageW(hwnd, WM_NCHITTEST, 0, ToScreen(_x, _y));
		}

		// OS 메시지는 처리하지 않고 쌓인 이벤트만 꺼냄
		// 실제 커서는 창 밖에 있으므로 메시지를 처리하면 MouseLeave가 섞임
		std::vector<EventType> TakeTypes()
		{
			std::vector<EventType> types;
			Event event;
			while (Internal::PopEvent(event))
			{
				types.push_back(event.type);
			}
			return types;
		}
	};
}

TEST(Win32TitleBar, ClientCoversTitleBar)
{
	TitleBarWindow test;
	CHECK(test.window->HasCustomTitleBar());
	CHECK(test.window->GetSize() == Size);
	CHECK(test.TakeTypes().empty());        // 만들 때의 크기는 이벤트로 오지 않음

	// 위쪽 테두리만 없고 나머지는 보통 창과 같음
	const RECT outer = test.GetOuter();
	int32_t x = 0;
	int32_t y = 0;
	test.window->GetContentPosition(x, y);
	RECT frame{};
	AdjustWindowRectExForDpi(&frame, WS_OVERLAPPEDWINDOW, FALSE, WS_EX_APPWINDOW, GetDpiForWindow(test.hwnd));
	const Extent pixels = test.window->GetFramebufferSize();
	CHECK(y == outer.top);
	CHECK(x == outer.left - frame.left);
	CHECK(outer.right - outer.left == pixels.width + frame.right - frame.left);
	CHECK(outer.bottom - outer.top == pixels.height + frame.bottom);

	test.window->SetSize({ 501, 303 });
	CHECK(test.window->GetSize() == Extent(501, 303));
	test.window->SetContentPosition(140, 150);
	test.window->GetContentPosition(x, y);
	CHECK(x == 140 && y == 150);

	// 테두리가 없는 창에는 적용되지 않음
	WindowDesc desc;
	desc.decorated      = false;
	desc.visible        = false;
	desc.customTitleBar = true;
	Window* borderless = Window::Create(desc);
	CHECK(!borderless->HasCustomTitleBar());
	Window::Destroy(borderless);

	TestWindow normal;
	CHECK(!normal.window->HasCustomTitleBar());
}

TEST(Win32TitleBar, HitTest)
{
	TitleBarWindow test;
	CHECK(test.HitTest(100, 20) == HTCAPTION);
	CHECK(test.HitTest(380, 20) == HTMAXBUTTON);
	CHECK(test.HitTest(100, 100) == HTCLIENT);

	// 테두리는 Liminal과 OS가 처리
	CHECK(test.HitTest(100, 1) == HTTOP);
	CHECK(test.HitTest(-3, 100) == HTLEFT);
	CHECK(test.HitTest(static_cast<float>(Size.width + 3), 100) == HTRIGHT);
	CHECK(test.HitTest(100, static_cast<float>(Size.height + 3)) == HTBOTTOM);
	CHECK(test.HitTest(-3, 1) == HTTOPLEFT);

	int calls = 0;
	test.window->SetHitTest(TestArea, &calls);
	test.HitTest(100, 20);
	CHECK(calls == 1);

	test.window->SetHitTest(nullptr);
	CHECK(test.HitTest(100, 20) == HTCLIENT);
	test.window->SetHitTest(TestArea);

	// 카메라를 돌리는 중에 누른 버튼이 창을 끌면 안 됨
	test.window->SetCursorMode(CursorMode::Locked);
	CHECK(test.HitTest(100, 20) == HTCLIENT);
	test.window->SetCursorMode(CursorMode::Normal);

	TitleBarWindow fixed(false);
	CHECK(fixed.window->GetSize() == Size);
	CHECK(fixed.HitTest(100, 1) == HTCAPTION);      // 크기를 바꿀 수 없는 창
}

TEST(Win32TitleBar, MaximizeAndFullscreen)
{
	TitleBarWindow test;
	test.window->SetPosition(120, 130);
	test.window->Show();
	const RECT before = test.GetOuter();

	MONITORINFO monitor{};
	monitor.cbSize = sizeof(monitor);
	GetMonitorInfoW(MonitorFromWindow(test.hwnd, MONITOR_DEFAULTTONEAREST), &monitor);

	// 최대화한 창의 테두리는 화면 밖에 있고 클라이언트 영역은 화면 안에 꼭 맞아야 함
	// 자동으로 숨긴 작업 표시줄이 있으면 그쪽을 2픽셀 비움
	const auto near2 = [](LONG _a, LONG _b)
	{
		return _a - _b <= 2 && _b - _a <= 2;
	};
	test.window->Maximize();
	int32_t x = 0;
	int32_t y = 0;
	test.window->GetContentPosition(x, y);
	const Extent maximized = test.window->GetFramebufferSize();
	const RECT&  work      = monitor.rcWork;
	CHECK(test.window->IsMaximized());
	CHECK(near2(x, work.left) && near2(y, work.top));
	CHECK(near2(x + maximized.width, work.right) && near2(y + maximized.height, work.bottom));
	CHECK(test.HitTest(100, 1) == HTCAPTION);       // 화면 맨 위에서 끌 수 있어야 함

	test.window->SetFullscreen(true);
	test.window->GetContentPosition(x, y);
	CHECK(x == monitor.rcMonitor.left && y == monitor.rcMonitor.top);
	CHECK(test.window->GetFramebufferSize().height == monitor.rcMonitor.bottom - monitor.rcMonitor.top);
	CHECK(test.HitTest(100, 20) == HTCLIENT);
	CHECK(test.HitTest(100, 1) == HTCLIENT);

	test.window->SetFullscreen(false);
	CHECK(test.window->IsMaximized() && test.window->GetFramebufferSize() == maximized);
	test.window->Minimize();
	test.window->Restore();
	CHECK(test.window->IsMaximized() && test.window->GetFramebufferSize() == maximized);
	test.window->Restore();
	const RECT after = test.GetOuter();
	CHECK(EqualRect(&before, &after));
	CHECK(test.window->GetSize() == Size);
}

// 최대화 버튼 위의 마우스도 보통 마우스 이벤트로 와야 함
TEST(Win32TitleBar, MaximizeButtonMouse)
{
	TitleBarWindow test;
	const float  scale  = test.window->GetContentScale();
	const LPARAM button = test.ToScreen(380, 20);
	test.TakeTypes();

	SendMessageW(test.hwnd, WM_NCMOUSEMOVE, HTMAXBUTTON, button);
	float x = 0.0f;
	float y = 0.0f;
	test.window->GetCursorPosition(x, y);
	CHECK(test.TakeTypes() == std::vector({ EventType::MouseEnter, EventType::MouseMove }));
	CHECK(x == static_cast<float>(static_cast<LONG>(380 * scale)) / scale);

	// 두 번째 누름은 두 번 누르기로 옴
	const UINT presses[] = { WM_NCLBUTTONDOWN, WM_NCLBUTTONDBLCLK };
	for (const UINT press : presses)
	{
		SendMessageW(test.hwnd, press, HTMAXBUTTON, button);
		CHECK(test.window->IsMouseButtonDown(MouseButton::Left));
		CHECK(GetCapture() == test.hwnd);
		SendMessageW(test.hwnd, WM_LBUTTONUP, 0, MAKELPARAM(380, 20));
		CHECK(!test.window->IsMouseButtonDown(MouseButton::Left));
		CHECK(test.TakeTypes() == std::vector({ EventType::MouseButtonDown, EventType::MouseButtonUp }));
	}

	// 버튼에서 제목줄로 옮기면 창에서 나간 것으로 취급
	SendMessageW(test.hwnd, WM_NCMOUSEMOVE, HTCAPTION, test.ToScreen(100, 20));
	CHECK(test.TakeTypes() == std::vector({ EventType::MouseLeave }));
	SendMessageW(test.hwnd, WM_NCMOUSELEAVE, 0, 0);
	CHECK(test.TakeTypes().empty());

	// 클라이언트 영역에서 버튼으로 옮길 때는 나갔다 들어온 것이 아님
	SendMessageW(test.hwnd, WM_MOUSEMOVE, 0, MAKELPARAM(50, 100));
	SendMessageW(test.hwnd, WM_NCMOUSEMOVE, HTMAXBUTTON, button);
	SendMessageW(test.hwnd, WM_MOUSELEAVE, 0, 0);       // 늦게 온 메시지
	CHECK(test.TakeTypes() == std::vector({ EventType::MouseEnter, EventType::MouseMove, EventType::MouseMove }));
	SendMessageW(test.hwnd, WM_NCMOUSELEAVE, 0, 0);
	CHECK(test.TakeTypes() == std::vector({ EventType::MouseLeave }));
}

namespace
{
	// 메뉴가 열려 있는 동안 불림
	struct MenuState
	{
		int  opened     = 0;
		bool canSize    = false;
		bool canRestore = false;
	};
	MenuState menuState;

	void CALLBACK CloseMenu(HWND _hwnd, UINT, UINT_PTR _timer, DWORD)
	{
		GUITHREADINFO info{};
		info.cbSize = sizeof(info);
		GetGUIThreadInfo(GetCurrentThreadId(), &info);
		if ((info.flags & GUI_POPUPMENUMODE) == 0)
		{
			return;
		}

		const HMENU menu = GetSystemMenu(_hwnd, FALSE);
		++menuState.opened;
		menuState.canSize    = (GetMenuState(menu, SC_SIZE, MF_BYCOMMAND) & MF_GRAYED) == 0;
		menuState.canRestore = (GetMenuState(menu, SC_RESTORE, MF_BYCOMMAND) & MF_GRAYED) == 0;
		KillTimer(_hwnd, _timer);
		EndMenu();
	}

	void RightClick(const TitleBarWindow& _test, float _x, float _y)
	{
		menuState = {};
		SetTimer(_test.hwnd, 1, USER_TIMER_MINIMUM, CloseMenu);
		SendMessageW(_test.hwnd, WM_NCRBUTTONDOWN, HTCAPTION, _test.ToScreen(_x, _y));
		SendMessageW(_test.hwnd, WM_NCRBUTTONUP, HTCAPTION, _test.ToScreen(_x, _y));
		KillTimer(_test.hwnd, 1);
	}
}

TEST(Win32TitleBar, RightClickOpensWindowMenu)
{
	TitleBarWindow test;
	test.window->Show();
	RightClick(test, 100, 20);
	CHECK(menuState.opened == 1);
	CHECK(menuState.canSize && !menuState.canRestore);

	test.window->Maximize();
	RightClick(test, 100, 20);
	CHECK(menuState.opened == 1);
	CHECK(!menuState.canSize && menuState.canRestore);
}
