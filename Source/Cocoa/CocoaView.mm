#include "Cocoa/CocoaCommon.h"

#include <algorithm>
#include <utility>

using namespace Liminal;

namespace
{
	void PushTextAction(Window::Impl* _impl, const Window::Impl::TextAction& _action)
	{
		if (_action.composition)
		{
			Internal::PushComposition(_impl->owner, _action.text.data(), _action.text.size(), _action.cursor);
			return;
		}
		for (const char32_t codepoint : _action.text)
		{
			Internal::PushText(_impl->owner, codepoint);
		}
	}

	void SendTextAction(Window::Impl* _impl, Window::Impl::TextAction _action)
	{
		if (_impl->collectingText)
		{
			_impl->pendingText.push_back(std::move(_action));
			return;
		}
		PushTextAction(_impl, _action);
		Cocoa::WakePump();      // 이모지 창처럼 키보드를 거치지 않은 입력
	}

	// 모아 둔 글자를 보냄
	void FlushText(Window::Impl* _impl)
	{
		const std::vector<Window::Impl::TextAction> actions = std::exchange(_impl->pendingText, {});
		for (const Window::Impl::TextAction& action : actions)
		{
			PushTextAction(_impl, action);
		}
	}

	void ClearComposition(Window::Impl* _impl)
	{
		_impl->composition.clear();
		_impl->compositionLength = 0;
	}

	// 입력기도 조합 중이던 글자를 잊게 함
	void DiscardComposition(Window::Impl* _impl)
	{
		ClearComposition(_impl);
		_impl->ignoringIme = true;
		[_impl->view.inputContext discardMarkedText];
		_impl->ignoringIme = false;
	}

	// 입력기는 NSString이나 NSAttributedString을 넘김
	NSString* GetPlainString(id _string)
	{
		return [_string isKindOfClass:[NSAttributedString class]] ? static_cast<NSAttributedString*>(_string).string : _string;
	}
}

@implementation LiminalView

- (instancetype)initWithImpl:(Window::Impl*)_impl
{
	self = [super initWithFrame:NSZeroRect];
	if (self == nil)
	{
		return nil;
	}
	impl = _impl;

	// 포커스가 없는 창에서도 마우스 이동을 받음
	const NSTrackingAreaOptions hoverOptions =
		NSTrackingMouseEnteredAndExited | NSTrackingMouseMoved | NSTrackingActiveAlways | NSTrackingInVisibleRect;
	[self addTrackingArea:[[NSTrackingArea alloc] initWithRect:NSZeroRect options:hoverOptions owner:self userInfo:nil]];

	// 커서 모양을 물어보는 cursorUpdate는 ActiveAlways와 함께 쓸 수 없어 따로 등록
	const NSTrackingAreaOptions cursorOptions =
		NSTrackingCursorUpdate | NSTrackingActiveInKeyWindow | NSTrackingInVisibleRect;
	[self addTrackingArea:[[NSTrackingArea alloc] initWithRect:NSZeroRect options:cursorOptions owner:self userInfo:nil]];

	[self registerForDraggedTypes:@[ NSPasteboardTypeFileURL ]];
	return self;
}

- (BOOL)isFlipped             { return YES; }       // 왼쪽 위를 원점으로 사용
- (BOOL)isOpaque              { return YES; }
- (BOOL)acceptsFirstResponder { return YES; }       // 키보드 입력을 받음
- (BOOL)wantsUpdateLayer      { return YES; }       // 내용은 렌더러가 그림

- (void)updateLayer
{
}

// 포커스가 없는 창을 누른 첫 클릭도 받음
- (BOOL)acceptsFirstMouse:(NSEvent*)_event
{
	return YES;
}

// ---- 마우스

- (void)cursorUpdate:(NSEvent*)_event
{
	if (impl != nullptr)
	{
		Cocoa::ApplyCursor(impl);
	}
}

- (void)setCursorInside:(bool)_inside
{
	if (impl == nullptr)
	{
		return;
	}
	impl->cursorInside = _inside;
	Cocoa::UpdateHover(impl);
	Cocoa::ApplyCursor(impl);
}

- (void)mouseEntered:(NSEvent*)_event { [self setCursorInside:true]; }
- (void)mouseExited:(NSEvent*)_event  { [self setCursorInside:false]; }

- (void)onMotion:(NSEvent*)_event
{
	// 추적 영역과 acceptsMouseMovedEvents가 같은 이벤트를 한 번씩 전달할 수 있음
	if (impl == nullptr || _event.timestamp == impl->lastMotionTime)
	{
		return;
	}
	impl->lastMotionTime = _event.timestamp;

	if (impl->owner->GetCursorMode() == CursorMode::Locked)
	{
		Cocoa::OnLockedMotion(impl, static_cast<float>(_event.deltaX), static_cast<float>(_event.deltaY));
		return;
	}

	// 포커스를 가진 창에는 커서가 제목줄이나 다른 창 위에 있을 때도 이동이 옴
	if (!impl->cursorInside && !Internal::AnyMouseButtonDown(impl->owner))
	{
		return;
	}

	const NSPoint point = [self convertPoint:_event.locationInWindow fromView:nil];
	Internal::PushMouseMove(impl->owner, static_cast<float>(point.x), static_cast<float>(point.y));
}

- (void)mouseMoved:(NSEvent*)_event        { [self onMotion:_event]; }
- (void)mouseDragged:(NSEvent*)_event      { [self onMotion:_event]; }
- (void)rightMouseDragged:(NSEvent*)_event { [self onMotion:_event]; }
- (void)otherMouseDragged:(NSEvent*)_event { [self onMotion:_event]; }

// 누른 창이 뗄 때까지의 이벤트를 모두 받으므로 마우스를 따로 잡아 둘 필요가 없음
- (void)onButton:(NSEvent*)_event down:(bool)_down
{
	const NSInteger number = _event.buttonNumber;
	if (impl == nullptr || number < 0 || number >= static_cast<NSInteger>(MouseButton::Count))
	{
		return;
	}

	// 누른 곳으로 입력란이 바뀌기 전에 조합하던 글자가 원래 입력란에 들어가야 함
	if (_down)
	{
		impl->owner->CommitComposition();
	}

	// 번호의 순서가 MouseButton과 같음 (왼쪽, 오른쪽, 가운데, 뒤로, 앞으로)
	Internal::PushMouseButton(impl->owner, static_cast<MouseButton>(number), Cocoa::FlagsToModifiers(_event.modifierFlags), _down);
	Cocoa::UpdateHover(impl);
}

- (void)mouseDown:(NSEvent*)_event      { [self onButton:_event down:true]; }
- (void)mouseUp:(NSEvent*)_event        { [self onButton:_event down:false]; }
- (void)rightMouseDown:(NSEvent*)_event { [self onButton:_event down:true]; }
- (void)rightMouseUp:(NSEvent*)_event   { [self onButton:_event down:false]; }
- (void)otherMouseDown:(NSEvent*)_event { [self onButton:_event down:true]; }
- (void)otherMouseUp:(NSEvent*)_event   { [self onButton:_event down:false]; }

- (void)scrollWheel:(NSEvent*)_event
{
	const bool precise = _event.hasPreciseScrollingDeltas;

	// 트랙패드는 화면 이동 거리로 옴. 휠 한 칸과 비슷한 크기로 줄임
	const float scale = precise ? 0.1f : 1.0f;

	// 가로는 왼쪽이 양수라 부호를 뒤집음
	const float dx = -static_cast<float>(_event.scrollingDeltaX) * scale;
	const float dy = static_cast<float>(_event.scrollingDeltaY) * scale;

	// 손가락을 대거나 뗄 때는 이동량 없이 옴
	if (impl != nullptr && (dx != 0.0f || dy != 0.0f))
	{
		Internal::PushWheel(impl->owner, dx, dy, precise);
	}
}

// ---- 키보드

- (void)keyDown:(NSEvent*)_event
{
	if (impl == nullptr)
	{
		return;
	}

	// 입력기가 이 키를 썼는지는 넘겨 본 뒤에야 알 수 있으므로 그동안 나온 글자는 모아 둠
	const bool wasComposing = !impl->composition.empty();
	const bool commandHeld  = (_event.modifierFlags & NSEventModifierFlagCommand) != 0;
	impl->keyWasCommand = false;
	if (impl->owner->IsTextInputActive())
	{
		impl->commandHeld    = commandHeld;
		impl->collectingText = true;
		[self interpretKeyEvents:@[ _event ]];
		impl->collectingText = false;
		impl->commandHeld    = false;
	}

	// Enter나 단축키 때문에 조합이 끝났으면 확정된 글자가 먼저 나가야 함. 아니면 마지막 글자가 빠진 채로 처리됨
	const bool isCommand = impl->keyWasCommand || commandHeld;
	if (isCommand)
	{
		FlushText(impl);
	}

	const bool usedByIme = !isCommand && (wasComposing || !impl->composition.empty());
	Internal::PushKey(impl->owner,
		{ Cocoa::KeycodeToKey(_event.keyCode), _event.keyCode, Cocoa::FlagsToModifiers(_event.modifierFlags), static_cast<bool>(_event.ARepeat), usedByIme },
		true);
	FlushText(impl);
}

- (void)keyUp:(NSEvent*)_event
{
	if (impl != nullptr)
	{
		Internal::PushKey(impl->owner,
			{ Cocoa::KeycodeToKey(_event.keyCode), _event.keyCode, Cocoa::FlagsToModifiers(_event.modifierFlags), false, false }, false);
	}
}

- (void)flagsChanged:(NSEvent*)_event
{
	if (impl == nullptr)
	{
		return;
	}

	const Key     key  = Cocoa::KeycodeToKey(_event.keyCode);
	const KeyData data = { key, _event.keyCode, Cocoa::FlagsToModifiers(_event.modifierFlags), false, false };
	if (key == Key::CapsLock)
	{
		// 눌렀을 때 한 번만 옴
		Internal::PushKey(impl->owner, data, true);
		Internal::PushKey(impl->owner, data, false);
		return;
	}

	const bool wasDown = impl->owner->IsKeyDown(key);
	if (Cocoa::IsModifierKey(key) && Cocoa::IsModifierDown(key, _event.modifierFlags, wasDown) != wasDown)
	{
		Internal::PushKey(impl->owner, data, !wasDown);
	}
}

// ---- 입력기가 부르는 함수 (NSTextInputClient)

- (void)insertText:(id)_string replacementRange:(NSRange)_range
{
	if (impl == nullptr || impl->ignoringIme)
	{
		return;
	}

	// Command+C의 c는 글자가 아님. 조합하던 글자를 확정하는 경우는 살림
	if (impl->commandHeld && impl->composition.empty())
	{
		return;
	}

	// 방향키나 기능 키를 U+F700부터의 사용자 정의 영역 글자로 넘기기도 함
	std::u32string text = Cocoa::ToUtf32(GetPlainString(_string));
	std::erase_if(text, [](char32_t _codepoint) { return _codepoint >= 0xF700 && _codepoint <= 0xF8FF; });

	ClearComposition(impl);
	SendTextAction(impl, { false, std::move(text), 0 });
	SendTextAction(impl, { true, {}, 0 });
}

- (void)setMarkedText:(id)_string selectedRange:(NSRange)_selected replacementRange:(NSRange)_range
{
	if (impl == nullptr || impl->ignoringIme)
	{
		return;
	}

	NSString* text = GetPlainString(_string);
	impl->composition       = Cocoa::ToUtf32(text);
	impl->compositionLength = text.length;

	// 커서 위치는 UTF-16 단위로 오므로 글자 단위로 바꿈. 위치를 알려 주지 않으면(NSNotFound) 맨 끝
	const NSUInteger cursor = std::min(_selected.location, text.length);
	SendTextAction(impl, { true, impl->composition, static_cast<int32_t>(Cocoa::ToUtf32([text substringToIndex:cursor]).size()) });
}

// 조합 중이던 글자를 그대로 확정하라는 뜻
- (void)unmarkText
{
	if (impl == nullptr || impl->ignoringIme || impl->composition.empty())
	{
		return;
	}

	std::u32string text = impl->composition;
	ClearComposition(impl);
	SendTextAction(impl, { false, std::move(text), 0 });
	SendTextAction(impl, { true, {}, 0 });
}

- (BOOL)hasMarkedText
{
	return impl != nullptr && !impl->composition.empty();
}

- (NSRange)markedRange
{
	return [self hasMarkedText] ? NSMakeRange(0, impl->compositionLength) : NSMakeRange(NSNotFound, 0);
}

// 입력란의 내용을 모르므로 "없음"으로 답함
// 실제 위치를 돌려주면 한글 입력기가 조합 글자를 따로 알리지 않고 이미 넣은 글자를 바꾸려고 함
- (NSRange)selectedRange
{
	return NSMakeRange(NSNotFound, 0);
}

- (NSArray<NSAttributedStringKey>*)validAttributesForMarkedText
{
	return @[];
}

- (NSAttributedString*)attributedSubstringForProposedRange:(NSRange)_range actualRange:(NSRangePointer)_actual
{
	return nil;
}

- (NSUInteger)characterIndexForPoint:(NSPoint)_point
{
	return NSNotFound;
}

// 후보 창을 둘 위치. 화면 좌표로 답함
- (NSRect)firstRectForCharacterRange:(NSRange)_range actualRange:(NSRangePointer)_actual
{
	if (impl == nullptr)
	{
		return NSZeroRect;
	}
	return [self.window convertRectToScreen:[self convertRect:impl->textInputRect toView:nil]];
}

// 입력기가 쓰지 않은 Enter, Backspace, 방향키 등. KeyDown으로 보내므로 여기서는 할 일이 없음
- (void)doCommandBySelector:(SEL)_selector
{
	if (impl != nullptr)
	{
		impl->keyWasCommand = true;
	}
}

// ---- 파일 끌어 놓기

- (NSDragOperation)draggingEntered:(id<NSDraggingInfo>)_sender
{
	return NSDragOperationCopy;
}

- (BOOL)performDragOperation:(id<NSDraggingInfo>)_sender
{
	if (impl == nullptr)
	{
		return NO;
	}

	NSArray<NSURL*>* urls = [_sender.draggingPasteboard readObjectsForClasses:@[ [NSURL class] ]
																	  options:@{ NSPasteboardURLReadingFileURLsOnlyKey : @YES }];
	std::vector<std::string> paths;
	for (NSURL* url in urls)
	{
		// 경로 대신 번호로 된 주소(file:///.file/id=...)가 올 수 있음
		if (const char* path = url.filePathURL.path.UTF8String)
		{
			paths.emplace_back(path);
		}
	}
	if (paths.empty())
	{
		return NO;
	}

	const NSPoint point = [self convertPoint:_sender.draggingLocation fromView:nil];
	Internal::PushFileDrop(impl->owner, std::move(paths), static_cast<float>(point.x), static_cast<float>(point.y));
	Cocoa::WakePump();
	return YES;
}

@end

namespace Liminal::Platform
{
	void SetTextInputActive(Window::Impl* _impl, bool _active)
	{
		// 꺼져 있는 동안에는 keyDown이 키를 입력기에 넘기지 않음
		if (!_active)
		{
			@autoreleasepool
			{
				DiscardComposition(_impl);
				Internal::PushComposition(_impl->owner, nullptr, 0, 0);
			}
		}
	}

	void CommitComposition(Window::Impl* _impl)
	{
		@autoreleasepool
		{
			// 입력기에 확정을 요청하는 함수가 없으므로 지금까지의 글자를 직접 보내고 입력기는 비움
			const std::u32string text = _impl->composition;
			DiscardComposition(_impl);
			PushTextAction(_impl, { false, text, 0 });
		}
	}

	void SetTextInputRect(Window::Impl* _impl, int32_t _x, int32_t _y, int32_t _width, int32_t _height)
	{
		@autoreleasepool
		{
			_impl->textInputRect = NSMakeRect(_x, _y, _width, _height);
			[_impl->view.inputContext invalidateCharacterCoordinates];
		}
	}
}
