#pragma once

#include "Internal.h"

#include <string>
#include <vector>

// Objective-C를 쓰지 않는 부분 (CocoaKeymap.cpp)
namespace Liminal::Cocoa
{
	Key       KeycodeToKey(uint16_t _keycode);          // NSEvent.keyCode
	Modifiers FlagsToModifiers(uint64_t _flags);        // NSEvent.modifierFlags

	// Shift, Control, Option, Command는 눌림과 뗌이 아니라 "수정자 상태가 바뀜"으로만 옴
	// 바뀐 키가 지금 눌려 있는지 판단. _wasDown은 바뀌기 전의 상태
	bool IsModifierKey(Key _key);
	bool IsModifierDown(Key _key, uint64_t _flags, bool _wasDown);
}

#ifdef __OBJC__
#import <Cocoa/Cocoa.h>

// Objective-C 클래스는 네임스페이스에 넣을 수 없어 이름 앞에 Liminal을 붙임
@interface LiminalWindow : NSWindow
@end

// 창의 상태 변화를 받음 (CocoaWindow.mm)
@interface LiminalWindowDelegate : NSObject <NSWindowDelegate>
{
@public
	Liminal::Window::Impl* impl;
}
@end

// 클라이언트 영역. 키보드, 마우스, 입력기, 파일 끌어 놓기를 받음 (CocoaView.mm)
@interface LiminalView : NSView <NSTextInputClient>
{
@public
	Liminal::Window::Impl* impl;    // 창을 지운 뒤에도 AppKit이 뷰를 잠시 들고 있을 수 있음. 이때는 nullptr
}
- (instancetype)initWithImpl:(Liminal::Window::Impl*)_impl;
@end

namespace Liminal
{
	// 객체 포인터는 -fobjc-arc 덕분에 Impl을 지울 때 함께 해제됨
	struct Window::Impl
	{
		Window*                owner    = nullptr;  // 이벤트에 창 ID를 넣기 위해 필요
		LiminalWindow*         window   = nil;
		LiminalView*           view     = nil;
		LiminalWindowDelegate* delegate = nil;      // NSWindow가 붙잡아 두지 않으므로 직접 보관

		// 마지막으로 알린 값. 바뀐 것만 이벤트를 보내기 위해 저장
		Platform::WindowState state = Platform::WindowState::Normal;
		float   contentScale = 1.0f;    // Retina는 2
		Extent  logicalSize;            // 클라이언트 영역. AppKit의 단위(포인트)와 같음
		Extent  pixelSize;
		int32_t x = 0;                  // 바깥 테두리의 왼쪽 위
		int32_t y = 0;

		bool    resizable     = true;   // WindowDesc::resizable
		bool    focusOnShow   = true;   // WindowDesc::focusOnShow
		bool    refreshPaused = false;  // 여러 단계로 바꾸는 동안 중간 크기를 알리지 않음
		Extent  minSize;                // 논리. 0이면 제한 없음
		Extent  maxSize;

		// 전체 화면에서 돌아갈 상태
		bool              fullscreen = false;
		NSWindowStyleMask savedStyle = 0;
		NSRect            savedFrame{};

		CursorShape    cursorShape      = CursorShape::Arrow;
		bool           cursorInside     = false;    // 커서가 실제로 창 안에 있음
		bool           cursorReported   = false;    // 마지막으로 보낸 것이 MouseEnter
		bool           lockAfterRelease = false;    // 버튼을 누른 채 포커스를 얻음. 뗀 뒤에 커서를 고정
		NSTimeInterval lastMotionTime   = 0.0;

		// 글자 입력
		struct TextAction
		{
			bool           composition;     // false면 확정된 글자
			std::u32string text;
			int32_t        cursor;
		};
		NSRect                  textInputRect{};            // 뷰 좌표
		std::u32string          composition;                // 조합 중인 글자
		NSUInteger              compositionLength = 0;      // 위와 같은 글자의 UTF-16 길이
		std::vector<TextAction> pendingText;                // KeyDown보다 먼저 나온 글자를 잠시 보관
		bool                    collectingText = false;     // 키 하나를 입력기에 넘기고 결과를 기다리는 중
		bool                    ignoringIme    = false;     // Liminal이 직접 조합을 끝내는 중
		bool                    commandHeld    = false;     // Command와 함께 누른 키를 처리하는 중
		bool                    keyWasCommand  = false;     // 입력기가 글자가 아니라 명령으로 돌려준 키
	};
}

namespace Liminal::Cocoa
{
	inline std::vector<Window::Impl*> windows;

	NSString*      ToNSString(const char* _utf8);   // nullptr이거나 올바른 UTF-8이 아니면 빈 문자열
	std::u32string ToUtf32(NSString* _text);

	// WaitEvents는 NSEvent가 와야 깨어남. NSEvent 없이 생긴 Liminal 이벤트를 넣은 뒤에 호출
	void WakePump();

	// 화면 좌표. AppKit은 주 모니터의 왼쪽 아래가 원점이고 위로 갈수록 커짐. 양방향 변환이 같은 식
	CGFloat FlipY(CGFloat _y);

	// 창 (CocoaWindow.mm)
	Window::Impl* GetFocusedImpl();                 // 키보드 포커스를 가진 Liminal 창. 없으면 nullptr
	void          Refresh(Window::Impl* _impl);     // 배율, 상태, 크기, 위치를 다시 읽고 바뀐 것을 알림
	void          FitFullscreenWindows();

	// 커서 (CocoaCursor.mm)
	void UpdateCursorLock();                        // 포커스와 CursorMode에 맞게 고정하거나 풂
	void ApplyCursor(const Window::Impl* _impl);    // 모양과 숨김을 OS에 적용
	void UpdateHover(Window::Impl* _impl);          // cursorInside가 바뀐 것을 알림
	void OnLockedMotion(const Window::Impl* _impl, float _dx, float _dy);

	// 모니터 (CocoaMonitor.mm)
	void MarkMonitorsChanged();
	void FlushMonitorsChanged();
}
#endif
