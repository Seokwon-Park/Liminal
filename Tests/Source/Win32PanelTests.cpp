#include "TestFramework.h"
#include "Win32TestWindow.h"

#include <dwmapi.h>
#include <thread>

using namespace Liminal;

// 메인 창 밖으로 꺼낸 패널처럼 다른 창에 딸린 창
// 테스트가 쓰는 분리된 화면은 모니터에 나오지 않아 IsWindowVisible과 WindowFromPoint가 항상 실패하고 포커스도 옮겨지지 않음
// => 표시 여부는 스타일로, 마우스가 갈 곳은 WM_NCHITTEST로 검사
namespace
{
	HWND ToHwnd(const Window* _window)
	{
		return static_cast<HWND>(_window->GetNativeHandle().win32.hwnd);
	}

	// 메인 창 하나와 거기에 딸린 패널 둘. 모두 같은 자리에 겹쳐 있음
	struct PanelWindows
	{
		Window* main   = nullptr;
		Window* first  = nullptr;
		Window* second = nullptr;

		PanelWindows()
		{
			WindowDesc desc;
			desc.title  = "Liminal.Tests";
			desc.width  = 400;
			desc.height = 300;
			desc.x      = 100;
			desc.y      = 100;
			main = Window::Create(desc);

			desc.decorated = false;
			desc.taskbar   = false;
			desc.focusable = false;
			desc.owner     = main;
			first  = Window::Create(desc);
			second = Window::Create(desc);
			Pump();
		}

		~PanelWindows()
		{
			Window::Destroy(second);
			Window::Destroy(first);
			Window::Destroy(main);
			Internal::ClearEvents();
		}

		PanelWindows(const PanelWindows&) = delete;
		PanelWindows& operator=(const PanelWindows&) = delete;

		std::vector<Event> Pump()
		{
			PollEvents();
			std::vector<Event> events;
			Event event;
			while (NextEvent(event))
			{
				events.push_back(event);
			}
			return events;
		}
	};

	bool IsShown(const Window* _window)
	{
		return (GetWindowLongW(ToHwnd(_window), GWL_STYLE) & WS_VISIBLE) != 0;
	}

	// _front가 _back보다 앞에 있는지
	bool IsInFront(const Window* _front, const Window* _back)
	{
		const HWND back = ToHwnd(_back);
		for (HWND hwnd = ToHwnd(_front); hwnd != nullptr; hwnd = GetWindow(hwnd, GW_HWNDNEXT))
		{
			if (hwnd == back)
			{
				return true;
			}
		}
		return false;
	}
}

TEST(Win32Panel, StaysInFrontOfOwner)
{
	PanelWindows test;
	CHECK(GetWindow(ToHwnd(test.first), GW_OWNER) == ToHwnd(test.main));
	CHECK(IsInFront(test.first, test.main) && IsInFront(test.second, test.main));

	test.main->BringToFront();
	test.main->Focus();
	CHECK(IsInFront(test.first, test.main) && IsInFront(test.second, test.main));
}

TEST(Win32Panel, MinimizesWithOwner)
{
	PanelWindows test;
	test.main->Minimize();
	CHECK(!IsShown(test.first) && !IsShown(test.second));
	test.main->Restore();
	CHECK(IsShown(test.first) && IsShown(test.second));
}

TEST(Win32Panel, NeverTakesFocus)
{
	PanelWindows test;
	const HWND panel = ToHwnd(test.first);
	test.main->Focus();
	REQUIRE(test.main->IsFocused());

	test.first->Hide();
	test.first->Show();
	test.first->Focus();
	CHECK(test.main->IsFocused() && !test.first->IsFocused());

	const LPARAM press = MAKELPARAM(HTCLIENT, WM_LBUTTONDOWN);
	CHECK(SendMessageW(panel, WM_MOUSEACTIVATE, reinterpret_cast<WPARAM>(panel), press) == MA_NOACTIVATE);
	CHECK(SendMessageW(ToHwnd(test.main), WM_MOUSEACTIVATE, reinterpret_cast<WPARAM>(ToHwnd(test.main)), press) == MA_ACTIVATE);
	CHECK(test.main->IsFocused());
}

// 메인 창에서 조합하던 글자는 패널을 눌러 입력란이 바뀌기 전에 확정되어야 함
TEST(Win32Panel, PressEndsCompositionOfFocusedWindow)
{
	PanelWindows test;
	test.main->Focus();
	Internal::PushComposition(test.main, U"하", 1, 1);
	test.Pump();

	SendMessageW(ToHwnd(test.first), WM_LBUTTONDOWN, MK_LBUTTON, 0);
	const std::vector<Event> events = test.Pump();
	REQUIRE(events.size() == 2);
	CHECK(events[0].type == EventType::TextComposition && events[0].window == test.main->GetID() && events[0].text.utf8[0] == '\0');
	CHECK(events[1].type == EventType::MouseButtonDown && events[1].window == test.first->GetID());
}

// 패널을 끌다가 Alt+Tab을 누르면 메인 창만 포커스를 잃음. 패널의 버튼도 떼어져야 함
TEST(Win32Panel, OwnerBlurCancelsPress)
{
	PanelWindows test;
	const HWND panel = ToHwnd(test.first);
	test.main->Focus();
	SendMessageW(panel, WM_LBUTTONDOWN, MK_LBUTTON, 0);
	REQUIRE(GetCapture() == panel);
	test.Pump();

	SendMessageW(ToHwnd(test.main), WM_KILLFOCUS, 0, 0);
	CHECK(GetCapture() == nullptr && !test.first->IsMouseButtonDown(MouseButton::Left));

	const std::vector<Event> events = test.Pump();
	REQUIRE(!events.empty());
	CHECK(events[0].type == EventType::MouseButtonUp && events[0].window == test.first->GetID() && events[0].button.canceled);
}

TEST(Win32Panel, BringToFrontKeepsFocus)
{
	PanelWindows test;
	test.main->Focus();

	test.first->BringToFront();
	CHECK(IsInFront(test.first, test.second));
	test.second->BringToFront();
	CHECK(IsInFront(test.second, test.first) && IsInFront(test.first, test.main));
	CHECK(test.main->IsFocused());
}

TEST(Win32Panel, MousePassthrough)
{
	PanelWindows test;
	int32_t x = 0;
	int32_t y = 0;
	test.first->GetContentPosition(x, y);
	const auto hitTest = [&] { return SendMessageW(ToHwnd(test.first), WM_NCHITTEST, 0, MAKELPARAM(x + 50, y + 100)); };
	CHECK(hitTest() == HTCLIENT);

	test.first->SetMousePassthrough(true);
	CHECK(hitTest() == HTTRANSPARENT);
	test.first->SetMousePassthrough(false);
	CHECK(hitTest() == HTCLIENT);
}

// 렌더 스레드에서 풀어도 창을 만든 스레드를 기다리지 않아야 함. 기다리면 이 테스트는 끝나지 않음
TEST(Win32Panel, CloakFromOtherThread)
{
	PanelWindows test;
	const auto isCloaked = [&]
	{
		DWORD value = 0;
		DwmGetWindowAttribute(ToHwnd(test.first), DWMWA_CLOAKED, &value, sizeof(value));
		return value != 0;
	};

	test.first->SetCloaked(true);
	CHECK(isCloaked());
	CHECK(IsShown(test.first));     // 떠 있는 상태는 그대로

	std::thread([&] { test.first->SetCloaked(false); }).join();
	CHECK(!isCloaked());
}
