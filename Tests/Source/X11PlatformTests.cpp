#include "TestFramework.h"
#include "X11TestWindow.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <string>
#include <thread>

using Liminal::CursorMode;
using Liminal::Event;
using Liminal::EventType;
using Liminal::Extent;
using Liminal::WindowDesc;
namespace X11 = Liminal::X11;

namespace
{
	::Window GetHandle(const TestWindow& _test)
	{
		return _test.window->GetNativeHandle().x11.window;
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

	bool Contains(const std::vector<long>& _values, Atom _atom)
	{
		return std::find(_values.begin(), _values.end(), static_cast<long>(_atom)) != _values.end();
	}

	// 클립보드의 주인인 다른 프로그램. 연결을 따로 열고 다른 스레드에서 응답
	class ClipboardOwner
	{
	public:
		ClipboardOwner(std::string _text, bool _inPieces)
			: text(std::move(_text)), inPieces(_inPieces)
		{
			display = XOpenDisplay(nullptr);
			window  = XCreateSimpleWindow(display, DefaultRootWindow(display), 0, 0, 1, 1, 0, 0, 0);
			XSetSelectionOwner(display, X11::atoms.clipboard, window, CurrentTime);
			XSync(display, False);
			thread = std::thread([this] { Run(); });
		}

		~ClipboardOwner()
		{
			stopping = true;
			thread.join();
			XCloseDisplay(display);
		}

	private:
		void Run()
		{
			while (!stopping)
			{
				XEvent event;
				if (XPending(display) == 0)
				{
					std::this_thread::sleep_for(std::chrono::milliseconds(1));
					continue;
				}
				XNextEvent(display, &event);
				if (event.type == SelectionRequest)
				{
					Reply(event.xselectionrequest);
				}
				else if (event.type == PropertyNotify && event.xproperty.state == PropertyDelete && event.xproperty.window == requestor)
				{
					SendPiece();
				}
			}
		}

		void Write(Atom _type, int _format, const void* _data, size_t _count)
		{
			XChangeProperty(display, requestor, property, _type, _format, PropModeReplace,
				static_cast<const unsigned char*>(_data), static_cast<int>(_count));
		}

		void Reply(const XSelectionRequestEvent& _request)
		{
			requestor = _request.requestor;
			property  = _request.property;
			if (inPieces)
			{
				XSelectInput(display, requestor, PropertyChangeMask);
				const long size = static_cast<long>(text.size());
				Write(X11::atoms.incr, 32, &size, 1);
			}
			else
			{
				Write(_request.target, 8, text.data(), text.size());
			}

			XEvent reply{};
			reply.xselection.type      = SelectionNotify;
			reply.xselection.requestor = requestor;
			reply.xselection.selection = _request.selection;
			reply.xselection.target    = _request.target;
			reply.xselection.property  = property;
			reply.xselection.time      = _request.time;
			XSendEvent(display, requestor, False, NoEventMask, &reply);
			XFlush(display);
		}

		void SendPiece()
		{
			if (finished)
			{
				return;
			}
			const size_t length = std::min<size_t>(text.size() - sent, 1000);
			Write(X11::atoms.utf8String, 8, text.data() + sent, length);
			XFlush(display);
			sent += length;
			finished = length == 0;     // 빈 조각이 끝을 뜻함
		}

		std::string       text;
		bool              inPieces;
		Display*          display   = nullptr;
		::Window          window    = 0;
		::Window          requestor = 0;
		Atom              property  = 0;
		size_t            sent      = 0;
		bool              finished  = false;
		std::atomic<bool> stopping  = false;
		std::thread       thread;
	};

	// 다른 프로그램이 이 창에서 마우스를 잡고 있는지 확인
	bool IsPointerGrabbed()
	{
		Display* other  = XOpenDisplay(nullptr);
		const int result = XGrabPointer(other, DefaultRootWindow(other), False, 0, GrabModeAsync, GrabModeAsync, 0, 0, CurrentTime);
		XCloseDisplay(other);
		return result == AlreadyGrabbed;
	}
}

TEST(X11Window, CreatedWithRequestedLogicalSize)
{
	Liminal::Window* window = Liminal::Window::Create({ "Liminal.Tests", 320, 200, true, false });
	REQUIRE(window != nullptr);
	CHECK(window->GetSize() == Extent(320, 200));

	Event event;
	CHECK(!Liminal::NextEvent(event));      // 만들 때의 크기는 이벤트가 아니라 GetSize로 확인
	Liminal::Window::Destroy(window);
}

TEST(X11Window, SetSizeAndPosition)
{
	TestWindow test;
	std::vector<Event> events;
	test.window->SetFramebufferSize({ 401, 303 });
	CHECK(WaitUntil(test, events, [&] { return test.window->GetFramebufferSize() == Extent(401, 303); }));
	CHECK((GetTypes(events) == std::vector{ EventType::WindowResize, EventType::FramebufferResize }));

	int32_t x = 0;
	int32_t y = 0;
	events.clear();
	test.window->SetPosition(123, 145);
	CHECK(WaitUntil(test, events, [&] { test.window->GetPosition(x, y); return x == 123 && y == 145; }));
	REQUIRE(events.size() == 1);
	CHECK(events[0].type == EventType::WindowMove && events[0].position.x == 123 && events[0].position.y == 145);
}

// 창 관리자가 테두리를 붙여도 지정한 자리에 놓여야 함
TEST(X11Window, PositionWithFrame)
{
	WindowDesc desc;
	desc.width  = 300;
	desc.height = 200;
	desc.x      = 100;
	desc.y      = 120;

	TestWindow test;
	Liminal::Window* window = Liminal::Window::Create(desc);
	REQUIRE(window != nullptr);

	std::vector<Event> events;
	const ::Window handle = window->GetNativeHandle().x11.window;
	const bool framed = X11::HasWindowManager() && WaitUntil(test, events,
		[&] { return !X11::ReadLongs(handle, X11::atoms.netFrameExtents, XA_CARDINAL).empty(); });

	int32_t x = 0;
	int32_t y = 0;
	CHECK(WaitUntil(test, events, [&] { window->GetPosition(x, y); return x == 100 && y == 120; }));

	window->SetContentPosition(234, 156);
	CHECK(WaitUntil(test, events, [&] { window->GetContentPosition(x, y); return x == 234 && y == 156; }));
	window->GetPosition(x, y);
	CHECK(framed ? y < 156 : y == 156);

	window->SetPosition(150, 160);
	CHECK(WaitUntil(test, events, [&] { window->GetPosition(x, y); return x == 150 && y == 160; }));
	Liminal::Window::Destroy(window);
}

TEST(X11Window, CloseRequest)
{
	TestWindow test;
	XEvent event = MakeEvent(test, ClientMessage);
	event.xclient.message_type = X11::atoms.wmProtocols;
	event.xclient.format       = 32;
	event.xclient.data.l[0]    = static_cast<long>(X11::atoms.wmDeleteWindow);
	X11::Dispatch(event);
	CHECK(GetTypes(test.Pump()) == std::vector{ EventType::WindowClose });
}

TEST(X11Window, StatesNeedWindowManager)
{
	if (!X11::HasWindowManager())
	{
		std::printf("    skipped: no window manager\n");
		return;
	}

	TestWindow test;
	std::vector<Event> events;
	const Extent size = test.window->GetSize();
	test.window->Show();
	REQUIRE(WaitUntil(test, events, [&] { return !X11::ReadLongs(GetHandle(test), X11::atoms.wmState, X11::atoms.wmState).empty(); }));

	events.clear();
	test.window->Maximize();
	CHECK(WaitUntil(test, events, [&] { return test.window->IsMaximized() && test.window->GetSize() != size; }));
	CHECK(std::count_if(events.begin(), events.end(), [](const Event& _event) { return _event.type == EventType::WindowMaximize; }) == 1);

	// 창 관리자가 최소화를 끝내기 전에 복원을 요청하는 경우가 가끔 생기므로 여러 번 반복
	for (int i = 0; i < 50; ++i)
	{
		test.window->Minimize();
		REQUIRE(WaitUntil(test, events, [&] { return test.window->IsMinimized(); }));
		test.window->Restore();     // 최대화 상태로 돌아가야 함
		REQUIRE(WaitUntil(test, events, [&] { return test.window->IsMaximized(); }));
	}

	test.window->Restore();
	CHECK(WaitUntil(test, events, [&] { return !test.window->IsMaximized() && test.window->GetSize() == size; }));
}

TEST(X11Window, PanelOptions)
{
	WindowDesc desc;
	desc.title       = "Panel";
	desc.width       = 300;
	desc.height      = 200;
	desc.visible     = false;
	desc.resizable   = false;
	desc.decorated   = false;
	desc.taskbar     = false;
	desc.focusOnShow = false;
	desc.topmost     = true;

	Liminal::Window* panel = Liminal::Window::Create(desc);
	REQUIRE(panel != nullptr);
	const ::Window handle = panel->GetNativeHandle().x11.window;

	const std::vector<long> states = X11::ReadLongs(handle, X11::atoms.netWmState, XA_ATOM);
	CHECK(Contains(states, X11::atoms.netWmStateAbove) && Contains(states, X11::atoms.netWmStateSkipTaskbar));
	const std::vector<long> motif = X11::ReadLongs(handle, X11::atoms.motifWmHints, X11::atoms.motifWmHints);
	CHECK(motif.size() == 5 && motif[0] == 2 && motif[2] == 0);
	CHECK(X11::ReadLongs(handle, X11::atoms.netWmUserTime, XA_CARDINAL) == std::vector<long>{ 0 });

	// 크기를 고정한 창도 SetSize로는 바꿀 수 있어야 함
	panel->SetFramebufferSize({ 350, 250 });
	XSizeHints hints{};
	long supplied = 0;
	CHECK(XGetWMNormalHints(X11::connection.display, handle, &hints, &supplied) != 0);
	CHECK(hints.min_width == 350 && hints.max_width == 350 && hints.min_height == 250);
	Liminal::Window::Destroy(panel);
}

TEST(X11Window, TitleAndOpacity)
{
	TestWindow test;
	test.window->SetTitle("한글 제목");
	CHECK(X11::ReadBytes(GetHandle(test), X11::atoms.netWmName, X11::atoms.utf8String) == "한글 제목");

	test.window->SetOpacity(0.5f);
	const std::vector<long> opacity = X11::ReadLongs(GetHandle(test), X11::atoms.netWmWindowOpacity, XA_CARDINAL);
	CHECK(opacity.size() == 1 && static_cast<uint32_t>(opacity[0]) == 0x80000000u);
	test.window->SetOpacity(1.0f);
	CHECK(X11::ReadLongs(GetHandle(test), X11::atoms.netWmWindowOpacity, XA_CARDINAL).empty());
}

// 배율 설정을 바꾸면 픽셀 크기는 그대로이고 논리 크기가 바뀜
TEST(X11Window, ContentScaleChange)
{
	TestWindow test;
	const std::string original = X11::ReadBytes(X11::connection.root, X11::atoms.resourceManager, XA_STRING);
	const float       previous = test.window->GetContentScale();
	const Extent      pixels   = test.window->GetFramebufferSize();

	std::vector<Event> events;
	X11::WriteBytes(X11::connection.root, X11::atoms.resourceManager, XA_STRING, "Xft.dpi:\t240\n");
	CHECK(WaitUntil(test, events, [&] { return test.window->GetContentScale() == 2.5f; }));
	CHECK(test.window->GetFramebufferSize() == pixels);
	CHECK(test.window->GetSize() == X11::ToLogical(pixels));
	CHECK((GetTypes(events) == std::vector{ EventType::ContentScaleChange, EventType::WindowResize, EventType::MonitorsChanged }));

	X11::WriteBytes(X11::connection.root, X11::atoms.resourceManager, XA_STRING, original);
	CHECK(WaitUntil(test, events, [&] { return test.window->GetContentScale() == previous; }));
}

TEST(X11Clipboard, RoundTrip)
{
	const char* text = "Liminal 클립보드 😀\n둘째 줄";
	CHECK(Liminal::SetClipboardText(text));
	CHECK(std::strcmp(Liminal::GetClipboardText(), text) == 0);
	CHECK(Liminal::SetClipboardText(""));
	CHECK(std::strcmp(Liminal::GetClipboardText(), "") == 0);
}

TEST(X11Clipboard, FromAnotherProgram)
{
	{
		const ClipboardOwner owner("다른 프로그램의 글 😀", false);
		CHECK(std::strcmp(Liminal::GetClipboardText(), "다른 프로그램의 글 😀") == 0);
	}

	std::string large;
	for (int i = 0; i < 2000; ++i)
	{
		large += "큰 글";
	}
	const ClipboardOwner owner(large, true);
	CHECK(large == Liminal::GetClipboardText());
}

TEST(X11Clipboard, ToAnotherProgram)
{
	TestWindow test;
	CHECK(Liminal::SetClipboardText("내보내는 글"));

	Display* other = XOpenDisplay(nullptr);
	const ::Window window = XCreateSimpleWindow(other, DefaultRootWindow(other), 0, 0, 1, 1, 0, 0, 0);
	XConvertSelection(other, X11::atoms.clipboard, X11::atoms.utf8String, X11::atoms.liminalSelection, window, CurrentTime);
	XSync(other, False);

	XEvent event{};
	std::vector<Event> events;
	CHECK(WaitUntil(test, events, [&] { return XCheckTypedWindowEvent(other, window, SelectionNotify, &event) != 0; }));
	CHECK(event.xselection.property == X11::atoms.liminalSelection);
	CHECK(X11::ReadBytes(window, X11::atoms.liminalSelection, X11::atoms.utf8String) == "내보내는 글");
	XCloseDisplay(other);
}

// 요청한 프로그램이 답을 받기 전에 꺼져도 멈추거나 종료되면 안 됨
TEST(X11Clipboard, VanishedRequestorIsIgnored)
{
	TestWindow test;
	Liminal::SetClipboardText("글");

	Display* other = XOpenDisplay(nullptr);
	const ::Window window = XCreateSimpleWindow(other, DefaultRootWindow(other), 0, 0, 1, 1, 0, 0, 0);
	XConvertSelection(other, X11::atoms.clipboard, X11::atoms.utf8String, X11::atoms.liminalSelection, window, CurrentTime);
	XSync(other, False);
	XCloseDisplay(other);

	XSync(X11::connection.display, False);
	test.Pump();
	CHECK(std::strcmp(Liminal::GetClipboardText(), "글") == 0);
}

TEST(X11Monitor, ListIsConsistent)
{
	Liminal::MonitorInfo monitors[16];
	const size_t count = Liminal::GetMonitors(monitors, 16);
	REQUIRE(count >= 1 && count <= 16);
	CHECK(Liminal::GetMonitors(nullptr, 0) == count);

	int primaryCount = 0;
	for (size_t i = 0; i < count; ++i)
	{
		const Liminal::MonitorInfo& monitor = monitors[i];
		primaryCount += monitor.primary ? 1 : 0;
		CHECK(monitor.name[0] != '\0');
		CHECK(monitor.width > 0 && monitor.height > 0 && monitor.contentScale > 0.0f);
		CHECK(monitor.workX >= monitor.x && monitor.workX + monitor.workWidth <= monitor.x + monitor.width);
		CHECK(monitor.workY >= monitor.y && monitor.workY + monitor.workHeight <= monitor.y + monitor.height);
	}
	CHECK(primaryCount == 1);
}

TEST(X11Monitor, ChangeIsReportedOnce)
{
	TestWindow test;
	XEvent event = MakeEvent(test, PropertyNotify);
	event.xproperty.window = X11::connection.root;
	event.xproperty.atom   = X11::atoms.netWorkarea;
	X11::Dispatch(event);
	X11::Dispatch(event);

	const std::vector<Event> events = test.Pump();
	REQUIRE(events.size() == 1);
	CHECK(events[0].type == EventType::MonitorsChanged && events[0].window == 0);
}

TEST(X11Cursor, LockFollowsFocus)
{
	TestWindow test;
	std::vector<Event> events;
	test.window->SetCursorMode(CursorMode::Locked);
	test.window->Show();
	XWindowAttributes attributes{};
	REQUIRE(WaitUntil(test, events, [&]
	{
		XGetWindowAttributes(X11::connection.display, GetHandle(test), &attributes);
		return attributes.map_state == IsViewable;
	}));

	SendFocus(test, FocusIn);
	CHECK(WaitUntil(test, events, [] { return IsPointerGrabbed(); }));

	SendMotion(test, 5, 5);
	for (const Event& event : test.Pump())
	{
		CHECK(event.type != EventType::MouseMove);      // 이동은 XI_RawMotion으로만 받음
	}

	SendFocus(test, FocusOut);
	XSync(X11::connection.display, False);
	CHECK(!IsPointerGrabbed());         // 바로 풀림
	CHECK(test.window->GetCursorMode() == CursorMode::Locked);

	SendFocus(test, FocusIn);
	test.Pump();
	CHECK(IsPointerGrabbed());          // 돌아오면 다시 고정
	test.window->SetCursorMode(CursorMode::Normal);
	XSync(X11::connection.display, False);
	CHECK(!IsPointerGrabbed());
}

TEST(X11Cursor, EveryShapeExists)
{
	TestWindow test;
	for (int i = 0; i < static_cast<int>(Liminal::CursorShape::Count); ++i)
	{
		test.window->SetCursorShape(static_cast<Liminal::CursorShape>(i));
		CHECK(GetImpl(test)->cursor != 0);
	}
}

TEST(X11Window, SizeLimits)
{
	TestWindow test;
	std::vector<Event> events;
	test.window->SetSizeLimits({ 400, 0 }, { 0, 500 });
	CHECK(WaitUntil(test, events, [&] { return test.window->GetSize() == Extent(400, 200); }));

	XSizeHints hints{};
	long supplied = 0;
	CHECK(XGetWMNormalHints(X11::connection.display, GetHandle(test), &hints, &supplied) != 0);
	CHECK((hints.flags & (PMinSize | PMaxSize)) == (PMinSize | PMaxSize));
	CHECK(hints.min_width == X11::ToPixels({ 400, 0 }).width && hints.max_height == X11::ToPixels({ 0, 500 }).height);

	test.window->SetSize({ 100, 900 });
	CHECK(WaitUntil(test, events, [&] { return test.window->GetSize() == Extent(400, 500); }));
}

TEST(X11Window, FullscreenNeedsWindowManager)
{
	if (!X11::HasWindowManager())
	{
		std::printf("    skipped: no window manager\n");
		return;
	}

	TestWindow test;
	std::vector<Event> events;
	const Extent size = test.window->GetSize();
	test.window->SetSizeLimits({}, { 640, 480 });
	test.window->Show();
	REQUIRE(WaitUntil(test, events, [&] { return !X11::ReadLongs(GetHandle(test), X11::atoms.wmState, X11::atoms.wmState).empty(); }));

	Liminal::MonitorInfo monitor{};
	REQUIRE(Liminal::GetMonitors(&monitor, 1) >= 1);

	test.window->SetFullscreen(true);
	CHECK(WaitUntil(test, events, [&]
	{
		const Extent pixels = test.window->GetFramebufferSize();
		return test.window->IsFullscreen() && pixels.width >= monitor.width && pixels.height >= monitor.height;
	}));

	test.window->SetFullscreen(false);
	CHECK(WaitUntil(test, events, [&] { return !test.window->IsFullscreen() && test.window->GetSize() == size; }));
}

TEST(X11Window, Icon)
{
	TestWindow test;
	const uint8_t pixels[] = { 10, 20, 30, 255,  1, 2, 3, 128 };
	const Liminal::IconImage image = { 2, 1, pixels };
	test.window->SetIcon(&image, 1);

	// 32비트 값이 부호가 붙은 채 돌아올 수 있어 아래 32비트만 비교
	const std::vector<long> icon = X11::ReadLongs(GetHandle(test), X11::atoms.netWmIcon, XA_CARDINAL);
	REQUIRE(icon.size() == 4);
	CHECK(icon[0] == 2 && icon[1] == 1);
	CHECK(static_cast<uint32_t>(icon[2]) == 0xFF0A141Eu && static_cast<uint32_t>(icon[3]) == 0x80010203u);

	test.window->SetIcon(nullptr, 0);
	CHECK(X11::ReadLongs(GetHandle(test), X11::atoms.netWmIcon, XA_CARDINAL).empty());
}

TEST(X11Drop, ParseUriList)
{
	const std::vector<std::string> paths = X11::ParseUriList(
		"# 주석\r\nfile:///home/a/%EA%B0%80%20b.png\r\nfile://computer/tmp/c%2\r\nhttps://example.com/d.png\r\n");
	CHECK((paths == std::vector<std::string>{ "/home/a/가 b.png", "/tmp/c%2" }));
	CHECK(X11::ParseUriList("").empty());
}

// 다른 연결이 파일 관리자 역할을 함
TEST(X11Drop, FromAnotherProgram)
{
	TestWindow test;
	CHECK(X11::ReadLongs(GetHandle(test), X11::atoms.xdndAware, XA_ATOM) == std::vector<long>{ 5 });

	Display* other = XOpenDisplay(nullptr);
	REQUIRE(other != nullptr);
	const ::Window source = XCreateSimpleWindow(other, DefaultRootWindow(other), 0, 0, 1, 1, 0, 0, 0);
	XSetSelectionOwner(other, X11::atoms.xdndSelection, source, CurrentTime);
	XSync(other, False);

	const auto send = [&](Atom _message, std::array<long, 4> _data)
	{
		XEvent event{};
		event.xclient.type         = ClientMessage;
		event.xclient.window       = GetHandle(test);
		event.xclient.message_type = _message;
		event.xclient.format       = 32;
		event.xclient.data.l[0]    = static_cast<long>(source);
		std::copy(_data.begin(), _data.end(), event.xclient.data.l + 1);
		XSendEvent(other, GetHandle(test), False, NoEventMask, &event);
		XSync(other, False);
	};

	XEvent reply{};
	std::vector<Event> events;
	const auto waitForMessage = [&](Atom _message)
	{
		return WaitUntil(test, events, [&]
		{
			return XCheckTypedWindowEvent(other, source, ClientMessage, &reply) != 0 && reply.xclient.message_type == _message;
		});
	};

	const int32_t x = GetImpl(test)->contentX + 30;
	const int32_t y = GetImpl(test)->contentY + 40;
	send(X11::atoms.xdndEnter, { 5L << 24, static_cast<long>(X11::atoms.uriList), 0, 0 });
	send(X11::atoms.xdndPosition, { 0, (static_cast<long>(x) << 16) | y, CurrentTime, static_cast<long>(X11::atoms.xdndActionCopy) });
	REQUIRE(waitForMessage(X11::atoms.xdndStatus));
	CHECK((reply.xclient.data.l[1] & 1) == 1);

	send(X11::atoms.xdndDrop, { 0, CurrentTime, 0, 0 });
	XEvent request{};
	REQUIRE(WaitUntil(test, events, [&] { return XCheckTypedWindowEvent(other, source, SelectionRequest, &request) != 0; }));
	const std::string_view uris = "file:///tmp/a.png\r\nfile:///tmp/%EA%B0%80.png\r\n";
	const XSelectionRequestEvent& wanted = request.xselectionrequest;
	XChangeProperty(other, wanted.requestor, wanted.property, wanted.target, 8, PropModeReplace,
		reinterpret_cast<const unsigned char*>(uris.data()), static_cast<int>(uris.size()));
	XEvent answer{};
	answer.xselection.type      = SelectionNotify;
	answer.xselection.requestor = wanted.requestor;
	answer.xselection.selection = wanted.selection;
	answer.xselection.target    = wanted.target;
	answer.xselection.property  = wanted.property;
	answer.xselection.time      = wanted.time;
	XSendEvent(other, wanted.requestor, False, NoEventMask, &answer);
	XSync(other, False);

	REQUIRE(waitForMessage(X11::atoms.xdndFinished));
	CHECK((reply.xclient.data.l[1] & 1) == 1);
	XCloseDisplay(other);

	const auto drop = std::find_if(events.begin(), events.end(), [](const Event& _event) { return _event.type == EventType::FileDrop; });
	REQUIRE(drop != events.end());
	const float contentScale = test.window->GetContentScale();
	CHECK(drop->drop.count == 2 && drop->drop.x == 30.0f / contentScale && drop->drop.y == 40.0f / contentScale);
	CHECK(std::string_view(Liminal::GetDroppedFile(1)) == "/tmp/가.png");
}
