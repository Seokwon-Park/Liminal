#include "TestFramework.h"
#include "TestWindow.h"
#include "Cocoa/CocoaCommon.h"

#include <algorithm>
#include <initializer_list>
#include <string>

using namespace Liminal;

namespace
{
	LiminalView* GetView(const TestWindow& _test)
	{
		return (__bridge LiminalView*)_test.window->GetNativeHandle().cocoa.nsView;
	}

	// 다르면 실제로 온 이벤트의 번호를 출력
	bool HasTypes(std::vector<Event> _events, std::initializer_list<EventType> _expected)
	{
		// 프로그램을 시작하고 조금 뒤에 OS가 모니터 알림을 보내기도 함. 창과는 관계없음
		std::erase_if(_events, [](const Event& _event) { return _event.type == EventType::MonitorsChanged; });

		if (std::equal(_events.begin(), _events.end(), _expected.begin(), _expected.end(),
			[](const Event& _event, EventType _type) { return _event.type == _type; }))
		{
			return true;
		}

		std::printf("    FAILED: received events:");
		for (const Event& event : _events)
		{
			std::printf(" %d", static_cast<int>(event.type));
		}
		std::printf("\n");
		return false;
	}

	NSEvent* MakeKeyEvent(const TestWindow& _test, NSEventType _type, uint16_t _keycode, NSString* _characters, NSEventModifierFlags _flags = 0)
	{
		return [NSEvent keyEventWithType:_type
								location:NSZeroPoint
						   modifierFlags:_flags
							   timestamp:0.0
							windowNumber:GetView(_test).window.windowNumber
								 context:nil
							  characters:_characters
			 charactersIgnoringModifiers:_characters
							   isARepeat:NO
								 keyCode:_keycode];
	}

	// _x, _y는 클라이언트 영역 논리 좌표
	NSEvent* MakeMouseEvent(const TestWindow& _test, NSEventType _type, float _x, float _y, NSTimeInterval _time)
	{
		LiminalView* view = GetView(_test);
		return [NSEvent mouseEventWithType:_type
								  location:[view convertPoint:NSMakePoint(_x, _y) toView:nil]
							 modifierFlags:0
								 timestamp:_time
							  windowNumber:view.window.windowNumber
								   context:nil
							   eventNumber:0
								clickCount:1
								  pressure:1.0f];
	}
}

TEST(CocoaWindow, SizeAndPosition)
{
	TestWindow test;
	const float contentScale = test.window->GetContentScale();
	CHECK(test.window->GetSize() == Extent(320, 200));
	CHECK(test.window->GetFramebufferSize() == Extent(static_cast<int32_t>(320 * contentScale), static_cast<int32_t>(200 * contentScale)));

	test.window->SetPosition(150, 160);
	int32_t x = 0;
	int32_t y = 0;
	test.window->GetPosition(x, y);
	CHECK(x == 150 && y == 160);

	// 크기를 바꿔도 왼쪽 위는 그대로
	test.window->SetSize({ 401, 303 });
	test.window->GetPosition(x, y);
	CHECK(x == 150 && y == 160);
	CHECK(test.window->GetSize() == Extent(401, 303));
	CHECK((HasTypes(test.Pump(), { EventType::WindowMove, EventType::WindowResize, EventType::FramebufferResize })));

	test.window->SetContentPosition(200, 220);
	test.window->GetContentPosition(x, y);
	CHECK(x == 200 && y == 220);
}

TEST(CocoaWindow, SizeLimits)
{
	TestWindow test;
	test.window->SetSizeLimits({ 400, 0 }, { 0, 500 });
	CHECK(test.window->GetSize() == Extent(400, 200));
	test.window->SetSize({ 100, 900 });
	CHECK(test.window->GetSize() == Extent(400, 500));
	test.window->SetSizeLimits({}, {});
	test.window->SetSize({ 300, 600 });
	CHECK(test.window->GetSize() == Extent(300, 600));
}

TEST(CocoaWindow, CloseIsOnlyRequested)
{
	TestWindow test;
	[GetView(test).window performClose:nil];
	CHECK((HasTypes(test.Pump(), { EventType::WindowClose })));

	// Command+Q도 닫기 요청으로 바뀜
	CHECK([NSApp.delegate applicationShouldTerminate:NSApp] == NSTerminateCancel);
	CHECK((HasTypes(test.Pump(), { EventType::WindowClose })));
}

TEST(CocoaWindow, Fullscreen)
{
	TestWindow test;
	NSWindow* window = GetView(test).window;
	test.window->SetSizeLimits({}, { 640, 480 });
	const NSRect            frame = window.frame;
	const NSWindowStyleMask style = window.styleMask;

	test.window->SetFullscreen(true);
	CHECK(test.window->IsFullscreen() && !test.window->IsMaximized());
	NSScreen* screen = window.screen != nil ? window.screen : NSScreen.mainScreen;     // 숨긴 창은 화면이 없을 수 있음
	CHECK(NSEqualRects(window.frame, screen.frame));
	CHECK(window.firstResponder == GetView(test));

	test.window->SetFullscreen(false);
	CHECK(!test.window->IsFullscreen());
	CHECK(NSEqualRects(window.frame, frame) && window.styleMask == style);
	CHECK([window.title isEqualToString:@"Liminal.Tests"]);
	CHECK(window.firstResponder == GetView(test));
}

TEST(CocoaKey, DownAndUp)
{
	TestWindow test;
	test.window->StopTextInput();
	[GetView(test) keyDown:MakeKeyEvent(test, NSEventTypeKeyDown, 0x00, @"a")];
	CHECK(test.window->IsKeyDown(Key::A));
	[GetView(test) keyUp:MakeKeyEvent(test, NSEventTypeKeyUp, 0x00, @"a")];

	const std::vector<Event> events = test.Pump();
	REQUIRE(events.size() == 2);
	CHECK(events[0].type == EventType::KeyDown && events[0].key.key == Key::A && events[0].key.scancode == 0x00);
	CHECK(events[1].type == EventType::KeyUp && !test.window->IsKeyDown(Key::A));
}

TEST(CocoaKey, ModifiersAndCapsLock)
{
	TestWindow test;
	const auto change = [&](uint16_t _keycode, NSUInteger _flags)
	{
		[GetView(test) flagsChanged:MakeKeyEvent(test, NSEventTypeFlagsChanged, _keycode, @"", _flags)];
	};
	change(0x38, NSEventModifierFlagShift | 0x0002);
	CHECK(test.window->IsKeyDown(Key::LeftShift) && !test.window->IsKeyDown(Key::RightShift));
	change(0x38, 0);
	CHECK(!test.window->IsKeyDown(Key::LeftShift));
	change(0x39, NSEventModifierFlagCapsLock);

	CHECK((HasTypes(test.Pump(), { EventType::KeyDown, EventType::KeyUp, EventType::KeyDown, EventType::KeyUp })));
}

TEST(CocoaMouse, ButtonMoveAndLeave)
{
	TestWindow test;
	LiminalView* view = GetView(test);
	view->impl->cursorInside = true;
	Cocoa::UpdateHover(view->impl);

	[view mouseMoved:MakeMouseEvent(test, NSEventTypeMouseMoved, 30.0f, 40.0f, 1.0)];
	[view mouseMoved:MakeMouseEvent(test, NSEventTypeMouseMoved, 30.0f, 40.0f, 1.0)];     // 같은 이벤트가 두 번 와도 한 번만
	float x = 0.0f;
	float y = 0.0f;
	test.window->GetCursorPosition(x, y);
	CHECK(x == 30.0f && y == 40.0f);

	// 누른 채 나가면 뗄 때 MouseLeave가 옴
	[view mouseDown:MakeMouseEvent(test, NSEventTypeLeftMouseDown, 30.0f, 40.0f, 2.0)];
	view->impl->cursorInside = false;
	Cocoa::UpdateHover(view->impl);
	[view mouseUp:MakeMouseEvent(test, NSEventTypeLeftMouseUp, -5.0f, 40.0f, 3.0)];

	CHECK((HasTypes(test.Pump(), { EventType::MouseEnter, EventType::MouseMove,
		EventType::MouseButtonDown, EventType::MouseButtonUp, EventType::MouseLeave })));
}

// 입력기가 부르는 순서 그대로. "한"을 조합하다가 확정하고 다음 글자를 시작
TEST(CocoaText, CompositionThenCommit)
{
	TestWindow test;
	LiminalView*  view = GetView(test);
	const NSRange none = NSMakeRange(NSNotFound, 0);
	[view setMarkedText:@"한" selectedRange:NSMakeRange(1, 0) replacementRange:none];
	CHECK(view.hasMarkedText && NSEqualRanges(view.markedRange, NSMakeRange(0, 1)));
	[view insertText:@"한" replacementRange:none];
	CHECK(!view.hasMarkedText);
	[view setMarkedText:@"ㄱ" selectedRange:NSMakeRange(1, 0) replacementRange:none];

	const std::vector<Event> events = test.Pump();
	REQUIRE(events.size() == 4);
	CHECK(events[0].type == EventType::TextComposition && std::string(events[0].text.utf8) == "한" && events[0].text.cursor == 1);
	CHECK(events[1].type == EventType::TextInput && events[1].text.codepoint == U'한');
	CHECK(events[2].type == EventType::TextComposition && events[2].text.utf8[0] == '\0');
	CHECK(events[3].type == EventType::TextComposition && std::string(events[3].text.utf8) == "ㄱ");
}

TEST(CocoaText, CommitAndStop)
{
	TestWindow test;
	LiminalView*  view = GetView(test);
	const NSRange none = NSMakeRange(NSNotFound, 0);
	[view setMarkedText:@"가" selectedRange:NSMakeRange(1, 0) replacementRange:none];
	test.window->CommitComposition();
	std::vector<Event> events = test.Pump();
	CHECK((HasTypes(events, { EventType::TextComposition, EventType::TextInput, EventType::TextComposition })));
	CHECK(!view.hasMarkedText);

	[view setMarkedText:@"나" selectedRange:NSMakeRange(1, 0) replacementRange:none];
	test.window->StopTextInput();       // 취소되므로 TextInput은 오지 않음
	events = test.Pump();
	CHECK((HasTypes(events, { EventType::TextComposition, EventType::TextComposition })));
}

TEST(CocoaText, SurrogatePairAndFunctionKey)
{
	TestWindow test;
	const NSRange none = NSMakeRange(NSNotFound, 0);
	[GetView(test) insertText:@"\U0001F600" replacementRange:none];
	[GetView(test) insertText:@"\uF700" replacementRange:none];     // 위쪽 방향키

	const std::vector<Event> events = test.Pump();
	REQUIRE(events.size() == 1);
	CHECK(events[0].text.codepoint == 0x1F600);
}

TEST(CocoaClipboard, RoundTrip)
{
	const std::string original = GetClipboardText();
	CHECK(SetClipboardText("한글 text 😀"));
	CHECK(std::string(GetClipboardText()) == "한글 text 😀");
	SetClipboardText(original.c_str());
}

TEST(CocoaMonitor, ListIsConsistent)
{
	MonitorInfo monitors[16];
	const size_t count = GetMonitors(monitors, 16);
	REQUIRE(count >= 1 && count <= 16);
	CHECK(GetMonitors(nullptr, 0) == count);
	CHECK(monitors[0].primary && monitors[0].x == 0 && monitors[0].y == 0);
	for (size_t i = 0; i < count; ++i)
	{
		const MonitorInfo& monitor = monitors[i];
		CHECK(monitor.name[0] != '\0' && monitor.contentScale >= 1.0f);
		CHECK(monitor.workX >= monitor.x && monitor.workX + monitor.workWidth <= monitor.x + monitor.width);
		CHECK(monitor.workY >= monitor.y && monitor.workY + monitor.workHeight <= monitor.y + monitor.height);
	}
}
