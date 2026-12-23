#include "Cocoa/CocoaCommon.h"

#include <ctime>

@interface LiminalAppDelegate : NSObject <NSApplicationDelegate>
@end

@implementation LiminalAppDelegate

// Command+Q나 Dock 메뉴의 종료. 그대로 두면 정리할 틈 없이 프로그램이 끝나므로 닫기 요청으로 바꿈
- (NSApplicationTerminateReply)applicationShouldTerminate:(NSApplication*)_sender
{
	if (Liminal::Cocoa::windows.empty())
	{
		return NSTerminateNow;
	}

	for (const Liminal::Window::Impl* impl : Liminal::Cocoa::windows)
	{
		Liminal::Internal::PushSimple(impl->owner, Liminal::EventType::WindowClose);
	}
	Liminal::Cocoa::WakePump();
	return NSTerminateCancel;
}

- (BOOL)applicationSupportsSecureRestorableState:(NSApplication*)_application
{
	return YES;
}

@end

namespace Liminal::Cocoa
{
	namespace
	{
		LiminalAppDelegate* appDelegate    = nil;   // NSApp이 붙잡아 두지 않으므로 직접 보관
		id                  screenObserver = nil;
		bool                launched       = false; // finishLaunching은 프로그램에서 한 번만 부름
		bool                waiting        = false; // PumpEvents가 NSEvent를 기다리며 잠든 상태

		// 메뉴가 없으면 Command+Q와 Command+H가 동작하지 않음
		void CreateMenuBar()
		{
			NSString* name    = NSProcessInfo.processInfo.processName;
			NSMenu*   appMenu = [[NSMenu alloc] init];
			[appMenu addItemWithTitle:[@"Hide " stringByAppendingString:name] action:@selector(hide:) keyEquivalent:@"h"];
			[appMenu addItem:[NSMenuItem separatorItem]];
			[appMenu addItemWithTitle:[@"Quit " stringByAppendingString:name] action:@selector(terminate:) keyEquivalent:@"q"];

			NSMenuItem* appItem = [[NSMenuItem alloc] init];
			appItem.submenu = appMenu;

			NSMenu* menuBar = [[NSMenu alloc] init];
			[menuBar addItem:appItem];
			NSApp.mainMenu = menuBar;
		}

		bool IsHighSurrogate(unichar _unit) { return _unit >= 0xD800 && _unit <= 0xDBFF; }
		bool IsLowSurrogate(unichar _unit)  { return _unit >= 0xDC00 && _unit <= 0xDFFF; }
	}

	NSString* ToNSString(const char* _utf8)
	{
		NSString* text = _utf8 != nullptr ? [NSString stringWithUTF8String:_utf8] : nil;
		return text != nil ? text : @"";
	}

	std::u32string ToUtf32(NSString* _text)
	{
		std::u32string result;
		const NSUInteger length = _text.length;
		for (NSUInteger i = 0; i < length; ++i)
		{
			const unichar unit = [_text characterAtIndex:i];
			const unichar next = i + 1 < length ? [_text characterAtIndex:i + 1] : static_cast<unichar>(0);
			if (IsHighSurrogate(unit) && IsLowSurrogate(next))
			{
				// U+10000 이상(이모지 등)은 UTF-16에서 앞뒤 두 개로 나뉨. 각각 10비트씩 담고 있음
				result.push_back(0x10000 + ((static_cast<char32_t>(unit) - 0xD800) << 10) + (static_cast<char32_t>(next) - 0xDC00));
				++i;
			}
			else
			{
				result.push_back(unit);
			}
		}
		return result;
	}

	void WakePump()
	{
		if (!waiting)
		{
			return;
		}

		NSEvent* event = [NSEvent otherEventWithType:NSEventTypeApplicationDefined
											location:NSZeroPoint
									   modifierFlags:0
										   timestamp:0.0
										windowNumber:0
											 context:nil
											 subtype:0
											   data1:0
											   data2:0];
		[NSApp postEvent:event atStart:YES];
	}
}

namespace Liminal::Platform
{
	bool Init()
	{
		// AppKit은 메인 스레드에서만 쓸 수 있음
		if (!NSThread.isMainThread)
		{
			return false;
		}

		@autoreleasepool
		{
			[NSApplication sharedApplication];

			// .app 묶음이 아닌 실행 파일은 기본적으로 Dock 아이콘이 없고 키보드 포커스도 받지 못함
			if (NSApp.activationPolicy == NSApplicationActivationPolicyProhibited)
			{
				[NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
			}

			// 이미 AppKit을 쓰는 프로그램이면 그쪽 설정을 그대로 둠
			if (NSApp.delegate == nil)
			{
				Cocoa::appDelegate = [[LiminalAppDelegate alloc] init];
				NSApp.delegate = Cocoa::appDelegate;
			}
			if (NSApp.mainMenu == nil)
			{
				Cocoa::CreateMenuBar();
			}

			// 글자 키를 누르고 있으면 악센트를 고르는 창이 떠서 키 반복이 오지 않음
			[NSUserDefaults.standardUserDefaults registerDefaults:@{ @"ApplePressAndHoldEnabled" : @NO }];

			if (!Cocoa::launched && !NSRunningApplication.currentApplication.finishedLaunching)
			{
				Cocoa::launched = true;
				[NSApp finishLaunching];
			}

			Cocoa::screenObserver = [NSNotificationCenter.defaultCenter
				addObserverForName:NSApplicationDidChangeScreenParametersNotification
							object:nil
							 queue:nil
						usingBlock:^(NSNotification*)
			{
				Cocoa::MarkMonitorsChanged();
				Cocoa::FitFullscreenWindows();      // 해상도가 바뀌어도 화면을 채워야 함
				Cocoa::WakePump();
			}];
		}
		return true;
	}

	void Shutdown()
	{
		@autoreleasepool
		{
			[NSNotificationCenter.defaultCenter removeObserver:Cocoa::screenObserver];
			Cocoa::screenObserver = nil;

			if (Cocoa::appDelegate != nil && NSApp.delegate == Cocoa::appDelegate)
			{
				NSApp.delegate = nil;
			}
			Cocoa::appDelegate = nil;
		}
	}

	void PumpEvents(double _timeoutSeconds)
	{
		@autoreleasepool
		{
			NSDate* deadline = NSDate.distantPast;
			if (_timeoutSeconds != 0.0)
			{
				deadline = _timeoutSeconds < 0.0 ? NSDate.distantFuture : [NSDate dateWithTimeIntervalSinceNow:_timeoutSeconds];
			}

			Cocoa::waiting = _timeoutSeconds != 0.0;
			while (true)
			{
				NSEvent* event = [NSApp nextEventMatchingMask:NSEventMaskAny
													untilDate:deadline
													   inMode:NSDefaultRunLoopMode
													  dequeue:YES];
				Cocoa::waiting = false;
				if (event == nil)
				{
					break;
				}
				deadline = NSDate.distantPast;      // 첫 이벤트를 받은 뒤에는 기다리지 않음

				// Command를 누른 동안에는 다른 키의 KeyUp을 창에 전달하지 않으므로 직접 넘김
				// 두 번 전달되더라도 이미 뗀 키는 PushKey가 걸러 냄
				if (event.type == NSEventTypeKeyUp && (event.modifierFlags & NSEventModifierFlagCommand) != 0)
				{
					[NSApp.keyWindow sendEvent:event];
				}
				[NSApp sendEvent:event];
			}

			Cocoa::FlushMonitorsChanged();

			// 포커스를 얻는 순간이 아니라 여기서 고정
			// 제목줄을 눌러 돌아온 경우 바로 고정하면 창을 끌 수 없음
			Cocoa::UpdateCursorLock();
		}
	}

	uint64_t GetTimerValue()
	{
		return clock_gettime_nsec_np(CLOCK_UPTIME_RAW);     // 되돌아가지 않는 시계. 잠자기 중에는 멈춤
	}

	uint64_t GetTimerFrequency()
	{
		return 1'000'000'000;
	}

	GamepadState ReadGamepad(uint32_t)
	{
		return {};      // 아직 구현하지 않음
	}
}
