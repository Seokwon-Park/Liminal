#include "TestFramework.h"
#include "Win32TestWindow.h"

#include <algorithm>
#include <cstring>
#include <shellapi.h>   // HDROP
#include <shlobj_core.h>   // DROPFILES
#include <thread>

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

TEST(Win32Window, ContentRectChangesOnceAndKeepsPixels)
{
	struct Watched
	{
		Window* window;
		int     moves;
		int     sizes;
		bool    together;       // 옮긴 순간에 크기도 이미 바뀌어 있음
		bool    changeDpi;
	};

	WindowDesc desc;
	desc.visible   = false;
	desc.decorated = false;     // 흉내 낸 배율은 OS가 그리는 테두리 두께를 바꾸지 못함
	Window* window = Window::Create(desc);
	REQUIRE(window != nullptr);
	Watched watched = { window, 0, 0, true, false };
	SetEventWatcher([](const Event& _event, void* _userData)
	{
		auto& data = *static_cast<Watched*>(_userData);
		const HWND hwnd = static_cast<HWND>(data.window->GetNativeHandle().win32.hwnd);
		if (_event.type == EventType::WindowMove)
		{
			++data.moves;
			data.together &= GetClientSize(hwnd) == Extent(401, 303);
		}
		if (_event.type == EventType::FramebufferResize)
		{
			++data.sizes;
		}
		if (data.changeDpi)
		{
			// 배율이 다른 모니터로 옮겨졌을 때처럼 SetWindowPos가 끝나기 전에 옴
			data.changeDpi = false;
			const RECT suggested = { 10, 20, 1010, 1020 };
			SendMessageW(hwnd, WM_DPICHANGED, MAKEWPARAM(192, 192), reinterpret_cast<LPARAM>(&suggested));
		}
	}, &watched);

	int32_t x = 0;
	int32_t y = 0;
	window->SetContentRect(234, 156, { 401, 303 });
	CHECK(watched.moves == 1 && watched.sizes == 1 && watched.together);
	window->GetContentPosition(x, y);
	CHECK(x == 234 && y == 156 && window->GetFramebufferSize() == Extent(401, 303));

	watched.changeDpi = true;
	window->SetContentRect(300, 200, { 501, 403 });
	SetEventWatcher(nullptr);
	CHECK(window->GetContentScale() == 2.0f);
	window->GetContentPosition(x, y);
	CHECK(x == 300 && y == 200 && window->GetFramebufferSize() == Extent(501, 403));

	Window::Destroy(window);
	Internal::ClearEvents();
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

// Win+D처럼 다른 스레드가 최소화하면 메시지를 처리하기 전에 창이 이미 화면 밖에 있음
TEST(Win32Window, MinimizedByOthersIsKnownBeforeEvents)
{
	TestWindow test;
	const HWND hwnd = GetHwnd(test);
	std::thread other([hwnd] { ShowWindow(hwnd, SW_SHOWMINNOACTIVE); });
	for (int i = 0; i < 200 && !IsIconic(hwnd); ++i)
	{
		Sleep(5);
	}
	const bool iconic    = IsIconic(hwnd) != FALSE;
	const bool minimized = test.window->IsMinimized();

	std::vector<Event> events;
	for (int i = 0; i < 200 && events.empty(); ++i)
	{
		events = test.Pump();
		Sleep(5);
	}
	other.join();

	CHECK(iconic);
	CHECK(minimized);
	CHECK(GetTypes(events) == std::vector{ EventType::WindowMinimize });
	CHECK(test.window->IsMinimized());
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

TEST(Win32Window, SizeLimits)
{
	TestWindow test;
	const HWND hwnd = GetHwnd(test);
	test.window->SetSizeLimits({ 400, 0 }, { 0, 500 });
	CHECK(test.window->GetSize() == Extent(400, 200));      // 벗어난 크기는 바로 맞춤

	test.window->SetSize({ 100, 900 });
	CHECK(test.window->GetSize() == Extent(400, 500));

	// 사용자가 끌 때처럼 OS를 거쳐 크기를 바꿔도 제한이 적용됨
	SetWindowPos(hwnd, nullptr, 0, 0, 200, 3000, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
	CHECK(test.window->GetSize() == Extent(400, 500));

	test.window->SetSizeLimits({}, {});
	test.window->SetSize({ 300, 600 });
	CHECK(test.window->GetSize() == Extent(300, 600));
}

TEST(Win32Window, Fullscreen)
{
	TestWindow test;
	const HWND hwnd = GetHwnd(test);
	test.window->SetSizeLimits({}, { 640, 480 });
	test.window->SetPosition(120, 130);
	const Extent size  = test.window->GetSize();
	const LONG   style = GetWindowLongW(hwnd, GWL_STYLE);
	RECT before{};
	GetWindowRect(hwnd, &before);

	MONITORINFO monitor{};
	monitor.cbSize = sizeof(monitor);
	GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &monitor);
	const RECT& screen = monitor.rcMonitor;

	// 크기 제한이 있어도 화면을 가득 채워야 함
	test.window->SetFullscreen(true);
	RECT client{};
	GetClientRect(hwnd, &client);
	POINT origin{};
	ClientToScreen(hwnd, &origin);
	CHECK(test.window->IsFullscreen());
	CHECK(client.right == screen.right - screen.left && client.bottom == screen.bottom - screen.top);
	CHECK(origin.x == screen.left && origin.y == screen.top);
	CHECK(test.window->GetFramebufferSize() == GetClientSize(hwnd));

	test.window->SetSize({ 200, 200 });     // 무시됨
	test.window->Maximize();
	CHECK(!test.window->IsMaximized());
	CHECK(GetClientSize(hwnd) == Extent(client.right, client.bottom));

	test.window->SetFullscreen(false);
	RECT after{};
	GetWindowRect(hwnd, &after);
	CHECK(!test.window->IsFullscreen());
	CHECK(EqualRect(&before, &after));
	CHECK(GetWindowLongW(hwnd, GWL_STYLE) == style);
	CHECK(test.window->GetSize() == size);
}

TEST(Win32Window, FullscreenReturnsToMaximized)
{
	TestWindow test;
	const Extent normal = test.window->GetSize();
	test.window->Show();
	test.window->Maximize();
	REQUIRE(test.window->IsMaximized());
	const Extent maximized = test.window->GetSize();

	test.window->SetFullscreen(true);
	CHECK(test.window->IsFullscreen() && !test.window->IsMaximized());

	// 전체 화면인 채로 최소화했다가 되살려도 유지됨
	test.window->Minimize();
	CHECK(test.window->IsMinimized());
	test.window->SetFullscreen(false);      // 최소화 중에는 무시됨
	CHECK(test.window->IsFullscreen());
	test.window->Restore();
	CHECK(test.window->IsFullscreen() && !test.window->IsMinimized());

	test.window->SetFullscreen(false);
	CHECK(test.window->IsMaximized() && test.window->GetSize() == maximized);
	test.window->Restore();
	CHECK(!test.window->IsMaximized() && test.window->GetSize() == normal);
}

TEST(Win32Window, Icon)
{
	TestWindow test;
	const HWND hwnd = GetHwnd(test);
	const auto getIcon = [hwnd](WPARAM _kind) { return reinterpret_cast<HICON>(SendMessageW(hwnd, WM_GETICON, _kind, 0)); };
	const auto getWidth = [](HICON _icon)
	{
		ICONINFO info{};
		GetIconInfo(_icon, &info);
		BITMAP bitmap{};
		GetObjectW(info.hbmColor, sizeof(bitmap), &bitmap);
		DeleteObject(info.hbmColor);
		DeleteObject(info.hbmMask);
		return static_cast<int>(bitmap.bmWidth);
	};

	std::vector<uint8_t> smallPixels(16 * 16 * 4, 255);
	std::vector<uint8_t> largePixels(256 * 256 * 4);
	for (size_t i = 0; i < largePixels.size(); i += 4)
	{
		largePixels[i]     = 200;     // R
		largePixels[i + 1] = 100;     // G
		largePixels[i + 2] = 50;      // B
		largePixels[i + 3] = 255;     // A
	}
	std::fill(largePixels.begin(), largePixels.begin() + 4, static_cast<uint8_t>(0));   // 왼쪽 위 한 픽셀은 투명

	const IconImage images[] = { { 16, 16, smallPixels.data() }, { 256, 256, largePixels.data() } };
	test.window->SetIcon(images, 2);
	const HICON bigIcon = getIcon(ICON_BIG);
	REQUIRE(bigIcon != nullptr && getIcon(ICON_SMALL) != nullptr);
	CHECK(getWidth(bigIcon) == 256);

	// 색 순서와 투명도는 실제로 그려서 확인
	const HDC     screen = GetDC(nullptr);
	const HDC     dc     = CreateCompatibleDC(screen);
	const HBITMAP canvas = CreateCompatibleBitmap(screen, 256, 256);
	const HGDIOBJ old    = SelectObject(dc, canvas);
	DrawIconEx(dc, 0, 0, bigIcon, 256, 256, 0, nullptr, DI_NORMAL);
	CHECK(GetPixel(dc, 0, 0) == RGB(0, 0, 0));
	CHECK(GetPixel(dc, 128, 128) == RGB(200, 100, 50));
	SelectObject(dc, old);
	DeleteObject(canvas);
	DeleteDC(dc);
	ReleaseDC(nullptr, screen);

	test.window->SetIcon(nullptr, 0);
	CHECK(getIcon(ICON_BIG) == nullptr);
}

TEST(Win32Window, FileDrop)
{
	TestWindow test;
	const HWND hwnd = GetHwnd(test);
	CHECK((GetWindowLongW(hwnd, GWL_EXSTYLE) & WS_EX_ACCEPTFILES) != 0);

	// 탐색기가 보내는 것과 같은 형식. 헤더 뒤에 경로를 L'\0'으로 구분해 적고 끝에 하나 더 붙임
	const wchar_t paths[] = L"C:\\에셋\\나무 1.png\0D:\\model.fbx\0";
	const HGLOBAL memory = GlobalAlloc(GHND, sizeof(DROPFILES) + sizeof(paths));
	REQUIRE(memory != nullptr);
	auto* header = static_cast<DROPFILES*>(GlobalLock(memory));
	header->pFiles = sizeof(DROPFILES);
	header->pt     = { 90, 60 };
	header->fWide  = TRUE;
	std::memcpy(header + 1, paths, sizeof(paths));
	GlobalUnlock(memory);
	SendMessageW(hwnd, WM_DROPFILES, reinterpret_cast<WPARAM>(memory), 0);     // memory는 창이 해제함

	const std::vector<Event> events = test.Pump();
	REQUIRE(events.size() == 1 && events[0].type == EventType::FileDrop);
	const float contentScale = test.window->GetContentScale();
	CHECK(events[0].drop.count == 2);
	CHECK(events[0].drop.x == 90.0f / contentScale && events[0].drop.y == 60.0f / contentScale);
	CHECK(std::strcmp(GetDroppedFile(0), "C:\\에셋\\나무 1.png") == 0);
	CHECK(std::strcmp(GetDroppedFile(1), "D:\\model.fbx") == 0);
}
