#include "TestFramework.h"
#include "Win32TestWindow.h"

using namespace Liminal;

namespace
{
	Extent GetClientSize(HWND _hwnd)
	{
		RECT client{};
		GetClientRect(_hwnd, &client);
		return { client.right, client.bottom };
	}

	std::vector<EventType> GetTypes(const std::vector<Event>& _events)
	{
		std::vector<EventType> types;
		for (const Event& event : _events)
		{
			types.push_back(event.type);
		}
		return types;
	}

	void SendSize(HWND _hwnd, WPARAM _state, Extent _pixels)
	{
		SendMessageW(_hwnd, WM_SIZE, _state, MAKELPARAM(_pixels.width, _pixels.height));
	}
}

TEST(Win32Window, CreatedWithRequestedLogicalSize)
{
	Window* window = Window::Create({ "Liminal.Tests", 320, 200, true, false });
	REQUIRE(window != nullptr);

	const float contentScale = window->GetContentScale();
	CHECK(window->GetSize() == Extent(320, 200));
	CHECK(window->GetFramebufferSize().width == static_cast<int32_t>(320 * contentScale + 0.5f));

	Event event;
	CHECK(!NextEvent(event));       // 만들 때의 크기는 이벤트가 아니라 GetSize로 확인
	Window::Destroy(window);
}

TEST(Win32Window, SetSizeAndPosition)
{
	TestWindow test;
	test.window->SetSize({ 401, 303 });
	CHECK(test.window->GetSize() == Extent(401, 303));
	CHECK(test.window->GetFramebufferSize() == GetClientSize(GetHwnd(test)));

	int32_t x = 0;
	int32_t y = 0;
	test.Pump();
	test.window->SetPosition(123, 145);
	test.window->SetPosition(123, 145);     // 같은 값이면 이벤트 없음
	test.window->GetPosition(x, y);
	CHECK(x == 123 && y == 145);

	const std::vector<Event> events = test.Pump();
	REQUIRE(events.size() == 1);
	CHECK(events[0].type == EventType::WindowMove);
	CHECK(events[0].position.x == 123 && events[0].position.y == 145);
}

TEST(Win32Window, FramebufferSizeAndContentPosition)
{
	TestWindow test;
	test.window->SetFramebufferSize({ 401, 303 });      // 배율 150%에서는 논리 정수로 나타낼 수 없는 크기
	CHECK(test.window->GetFramebufferSize() == Extent(401, 303));
	CHECK(GetClientSize(GetHwnd(test)) == Extent(401, 303));

	int32_t x = 0;
	int32_t y = 0;
	test.window->SetContentPosition(234, 156);
	test.window->GetContentPosition(x, y);
	CHECK(x == 234 && y == 156);

	int32_t outerX = 0;
	int32_t outerY = 0;
	test.window->GetPosition(outerX, outerY);
	CHECK(outerX < x && outerY < y);                    // 테두리와 제목줄만큼 바깥
}

// 실제 최소화. SW_SHOWMINNOACTIVE는 쓰던 창의 포커스를 빼앗지 않음
TEST(Win32Window, MinimizeSendsNoSizeOrPosition)
{
	TestWindow test;
	const Extent size = test.window->GetSize();
	int32_t x = 0;
	int32_t y = 0;
	test.window->GetPosition(x, y);

	ShowWindow(GetHwnd(test), SW_SHOWMINNOACTIVE);
	CHECK(test.window->IsMinimized());
	CHECK(GetTypes(test.Pump()) == std::vector{ EventType::WindowMinimize });
	CHECK(test.window->GetSize() == size);

	test.window->SetSize({ 500, 500 });     // 최소화 중에는 무시
	CHECK(test.window->GetSize() == size);

	int32_t minimizedX = 0;
	int32_t minimizedY = 0;
	test.window->GetPosition(minimizedX, minimizedY);
	CHECK(minimizedX == x && minimizedY == y);

	ShowWindow(GetHwnd(test), SW_SHOWNOACTIVATE);
	CHECK(!test.window->IsMinimized());
	CHECK(GetTypes(test.Pump()) == std::vector{ EventType::WindowRestore });
	CHECK(test.window->GetSize() == size);
}

TEST(Win32Window, StateTransitions)
{
	TestWindow test;
	const HWND   hwnd   = GetHwnd(test);
	const Extent normal = test.window->GetFramebufferSize();
	const Extent large  = { 3000, 1500 };

	SendSize(hwnd, SIZE_MAXIMIZED, large);
	CHECK(test.window->IsMaximized());
	CHECK((GetTypes(test.Pump()) == std::vector{ EventType::WindowMaximize, EventType::WindowResize, EventType::FramebufferResize }));

	SendSize(hwnd, SIZE_MINIMIZED, {});
	CHECK(GetTypes(test.Pump()) == std::vector{ EventType::WindowMinimize });

	SendSize(hwnd, SIZE_MAXIMIZED, large);
	CHECK((GetTypes(test.Pump()) == std::vector{ EventType::WindowRestore, EventType::WindowMaximize }));

	SendSize(hwnd, SIZE_RESTORED, normal);
	CHECK(!test.window->IsMaximized());
	CHECK((GetTypes(test.Pump()) == std::vector{ EventType::WindowRestore, EventType::WindowResize, EventType::FramebufferResize }));
}

// 200% 모니터로 옮겨진 것처럼 메시지를 보냄
// 실제 모니터의 배율은 그대로라 테두리 두께가 달라 논리 크기는 몇 픽셀 어긋날 수 있음
TEST(Win32Window, DpiChange)
{
	TestWindow test;
	const HWND hwnd = GetHwnd(test);
	const UINT newDpi = 192;

	SIZE scaled{};
	CHECK(SendMessageW(hwnd, WM_GETDPISCALEDSIZE, newDpi, reinterpret_cast<LPARAM>(&scaled)) == TRUE);
	RECT expected = { 0, 0, 640, 400 };     // 논리 320 x 200
	AdjustWindowRectExForDpi(&expected, WS_OVERLAPPEDWINDOW, FALSE, WS_EX_APPWINDOW, newDpi);
	CHECK(scaled.cx == expected.right - expected.left && scaled.cy == expected.bottom - expected.top);

	// 추천 크기가 몇 픽셀 어긋나 있어도 직접 계산한 크기를 사용해야 함
	const RECT suggested = { 100, 100, 100 + scaled.cx + 7, 100 + scaled.cy + 7 };
	SendMessageW(hwnd, WM_DPICHANGED, MAKEWPARAM(newDpi, newDpi), reinterpret_cast<LPARAM>(&suggested));

	RECT outer{};
	GetWindowRect(hwnd, &outer);
	CHECK(outer.right - outer.left == scaled.cx && outer.bottom - outer.top == scaled.cy);

	const std::vector<Event> events = test.Pump();
	REQUIRE(!events.empty());
	CHECK(events[0].type == EventType::ContentScaleChange && events[0].contentScale == 2.0f);

	const Extent pixels = test.window->GetFramebufferSize();
	CHECK(pixels == GetClientSize(hwnd));
	CHECK(test.window->GetSize() == Extent(MulDiv(pixels.width, 96, 192), MulDiv(pixels.height, 96, 192)));

	SendMessageW(hwnd, WM_MOUSEMOVE, 0, MAKELPARAM(200, 100));
	float x = 0.0f;
	float y = 0.0f;
	test.window->GetCursorPosition(x, y);
	CHECK(x == 100.0f && y == 50.0f);
}

TEST(Win32Window, WatcherRunsImmediatelyWithUpdatedState)
{
	struct Watched
	{
		Window* window;
		int     logical;
		int     pixels;
		bool    sizesMatch;
	};

	TestWindow test;
	Watched watched = { test.window, 0, 0, true };
	SetEventWatcher([](const Event& _event, void* _userData)
	{
		auto& data = *static_cast<Watched*>(_userData);
		const Extent framebuffer = data.window->GetFramebufferSize();
		if (_event.type == EventType::WindowResize)
		{
			++data.logical;
			data.sizesMatch &= framebuffer == GetClientSize(static_cast<HWND>(data.window->GetNativeHandle().win32.hwnd));
		}
		if (_event.type == EventType::FramebufferResize)
		{
			++data.pixels;
			data.sizesMatch &= framebuffer == Extent(_event.size.width, _event.size.height);
		}
	}, &watched);

	test.window->SetSize({ 500, 400 });
	SetEventWatcher(nullptr);
	CHECK(watched.logical == 1 && watched.pixels == 1 && watched.sizesMatch);

	test.window->SetSize({ 320, 200 });
	CHECK(watched.pixels == 1);             // 해제한 뒤에는 불리지 않음
}
