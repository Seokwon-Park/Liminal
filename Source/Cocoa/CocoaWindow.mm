#include "Cocoa/CocoaCommon.h"

#include <algorithm>
#include <cmath>
#include <cstring>

using namespace Liminal;

namespace
{
	Window::Impl* focusedImpl = nullptr;

	Extent ToExtent(NSSize _size)
	{
		return { static_cast<int32_t>(std::lround(_size.width)), static_cast<int32_t>(std::lround(_size.height)) };
	}

	Extent ToPixels(Extent _logical, float _contentScale)
	{
		return ToExtent(NSMakeSize(_logical.width * _contentScale, _logical.height * _contentScale));
	}

	// 이벤트를 보내지 않고 현재 크기와 위치를 읽음
	void ReadGeometry(const Window::Impl* _impl, Extent& _outLogical, Extent& _outPixels, int32_t& _outX, int32_t& _outY)
	{
		const NSRect frame   = _impl->window.frame;
		const NSRect content = _impl->view.bounds;
		_outLogical = ToExtent(content.size);
		_outPixels  = ToExtent([_impl->view convertRectToBacking:content].size);
		_outX = static_cast<int32_t>(std::lround(NSMinX(frame)));
		_outY = static_cast<int32_t>(std::lround(Cocoa::FlipY(NSMaxY(frame))));
	}

	Platform::WindowState ReadState(const Window::Impl* _impl)
	{
		if (_impl->window.miniaturized)
		{
			return Platform::WindowState::Minimized;
		}

		// 크기를 바꿀 수 없는 창은 zoomed가 늘 YES로 나와 믿을 수 없음
		const bool canZoom = (_impl->window.styleMask & NSWindowStyleMaskResizable) != 0;
		return canZoom && !_impl->fullscreen && _impl->window.zoomed ? Platform::WindowState::Maximized : Platform::WindowState::Normal;
	}

	// 전체 화면인 창이 보이는 동안 메뉴 막대와 Dock을 숨김. 프로그램 전체에 하나뿐인 설정
	void UpdatePresentation()
	{
		bool hide = false;
		for (const Window::Impl* impl : Cocoa::windows)
		{
			hide |= impl->fullscreen && impl->window.visible && !impl->window.miniaturized;
		}

		const NSApplicationPresentationOptions options = hide
			? NSApplicationPresentationHideDock | NSApplicationPresentationHideMenuBar
			: NSApplicationPresentationDefault;
		if (NSApp.presentationOptions != options)
		{
			NSApp.presentationOptions = options;
		}
	}

	// 숨긴 창에는 mouseExited가 오지 않음
	void ForceMouseLeave(Window::Impl* _impl)
	{
		_impl->cursorInside = false;
		Cocoa::UpdateHover(_impl);
		Cocoa::ApplyCursor(_impl);
	}

	// 왼쪽 위를 그대로 두고 크기만 바꿈. AppKit은 왼쪽 아래가 기준이라 아래쪽 좌표도 함께 옮겨야 함
	void ResizeContent(Window::Impl* _impl, NSSize _size)
	{
		const NSRect content = NSMakeRect(0.0, 0.0, std::max(_size.width, 1.0), std::max(_size.height, 1.0));
		const NSSize outer   = [_impl->window frameRectForContentRect:content].size;

		NSRect frame = _impl->window.frame;
		frame.origin.y += frame.size.height - outer.height;
		frame.size = outer;
		[_impl->window setFrame:frame display:YES];
		Cocoa::Refresh(_impl);
	}
}

@implementation LiminalWindow

// 테두리 없는 창은 기본적으로 포커스를 받지 못함
- (BOOL)canBecomeKeyWindow  { return YES; }
- (BOOL)canBecomeMainWindow { return YES; }

@end

@implementation LiminalWindowDelegate

- (BOOL)windowShouldClose:(NSWindow*)_sender
{
	// 이벤트만 보내고 결정은 사용하는 쪽에 맡김
	Internal::PushSimple(impl->owner, EventType::WindowClose);
	Cocoa::WakePump();
	return NO;
}

- (void)windowDidResize:(NSNotification*)_notification                  { Cocoa::Refresh(impl); }
- (void)windowDidMove:(NSNotification*)_notification                    { Cocoa::Refresh(impl); }
- (void)windowDidChangeBackingProperties:(NSNotification*)_notification { Cocoa::Refresh(impl); }

- (void)windowDidMiniaturize:(NSNotification*)_notification
{
	ForceMouseLeave(impl);
	Cocoa::Refresh(impl);
	UpdatePresentation();
}

- (void)windowDidDeminiaturize:(NSNotification*)_notification
{
	Cocoa::Refresh(impl);
	UpdatePresentation();
}

- (void)windowDidBecomeKey:(NSNotification*)_notification
{
	focusedImpl = impl;
	impl->lockAfterRelease = NSEvent.pressedMouseButtons != 0;
	Internal::PushSimple(impl->owner, EventType::WindowFocus);
	Cocoa::WakePump();
}

- (void)windowDidResignKey:(NSNotification*)_notification
{
	impl->owner->CommitComposition();

	// 누른 채로 포커스를 잃으면 Up이 오지 않으므로 직접 모두 뗌 (Command+Tab 등)
	Internal::ReleaseAllKeys(impl->owner);
	Internal::ReleaseAllMouseButtons(impl->owner);
	Cocoa::UpdateHover(impl);
	if (focusedImpl == impl)
	{
		focusedImpl = nullptr;
	}
	Cocoa::UpdateCursorLock();      // 다른 프로그램으로 간 커서를 붙잡고 있으면 안 됨
	Internal::PushSimple(impl->owner, EventType::WindowBlur);
	Cocoa::WakePump();
}

@end

namespace Liminal::Cocoa
{
	Window::Impl* GetFocusedImpl()
	{
		return focusedImpl;
	}

	void Refresh(Window::Impl* _impl)
	{
		if (_impl->refreshPaused)
		{
			return;
		}

		using Platform::WindowState;
		const Window*     owner    = _impl->owner;
		const WindowState previous = _impl->state;
		const WindowState state    = ReadState(_impl);
		_impl->state = state;

		if (state == WindowState::Minimized)
		{
			if (previous != state)
			{
				Internal::PushSimple(owner, EventType::WindowMinimize);
				WakePump();
			}
			return;
		}

		const float contentScale = static_cast<float>(_impl->window.backingScaleFactor);
		Extent  logical;
		Extent  pixels;
		int32_t x = 0;
		int32_t y = 0;
		ReadGeometry(_impl, logical, pixels, x, y);

		const bool scaleChanged   = contentScale != _impl->contentScale;
		const bool logicalChanged = logical != _impl->logicalSize;
		const bool pixelsChanged  = pixels != _impl->pixelSize;
		const bool moved          = x != _impl->x || y != _impl->y;

		// 이벤트를 받은 와처가 크기나 상태를 조회할 수 있으므로 모두 갱신한 뒤에 보냄
		_impl->contentScale = contentScale;
		_impl->logicalSize  = logical;
		_impl->pixelSize    = pixels;
		_impl->x            = x;
		_impl->y            = y;

		if (scaleChanged)
		{
			Internal::PushContentScale(owner, contentScale);
		}
		if (previous != state && previous != WindowState::Normal)
		{
			Internal::PushSimple(owner, EventType::WindowRestore);
		}
		if (previous != state && state == WindowState::Maximized)
		{
			Internal::PushSimple(owner, EventType::WindowMaximize);
		}
		if (logicalChanged)
		{
			Internal::PushResize(owner, logical);
		}
		if (pixelsChanged)
		{
			Internal::PushFramebufferResize(owner, pixels);
		}
		if (moved)
		{
			Internal::PushMove(owner, x, y);
		}
		WakePump();
	}

	void FitFullscreenWindows()
	{
		for (Window::Impl* impl : windows)
		{
			if (impl->fullscreen)
			{
				NSScreen* screen = impl->window.screen != nil ? impl->window.screen : NSScreen.mainScreen;
				[impl->window setFrame:screen.frame display:YES];
				Refresh(impl);
			}
		}
	}
}

namespace Liminal::Platform
{
	Window::Impl* CreateWindowImpl(Window* _owner, const WindowDesc& _desc)
	{
		@autoreleasepool
		{
			// 테두리가 없는 창도 Miniaturizable이 있어야 최소화할 수 있음
			NSWindowStyleMask style = NSWindowStyleMaskBorderless | NSWindowStyleMaskMiniaturizable;
			if (_desc.decorated)
			{
				style |= NSWindowStyleMaskTitled | NSWindowStyleMaskClosable;
				if (_desc.resizable)
				{
					style |= NSWindowStyleMaskResizable;
				}
			}

			LiminalWindow* window = [[LiminalWindow alloc] initWithContentRect:NSMakeRect(0, 0, _desc.width, _desc.height)
																	 styleMask:style
																	   backing:NSBackingStoreBuffered
																		 defer:NO];
			if (window == nil)
			{
				return nullptr;
			}

			auto* impl = new Window::Impl();
			impl->owner       = _owner;
			impl->window      = window;
			impl->resizable   = _desc.resizable;
			impl->focusOnShow = _desc.focusOnShow;
			impl->view        = [[LiminalView alloc] initWithImpl:impl];
			impl->delegate    = [[LiminalWindowDelegate alloc] init];
			impl->delegate->impl = impl;

			window.releasedWhenClosed      = NO;    // ARC가 해제하므로 닫을 때 또 해제되면 안 됨
			window.restorable              = NO;    // 다음 실행 때 AppKit이 창을 되살리지 않게 함
			window.acceptsMouseMovedEvents = YES;
			window.tabbingMode             = NSWindowTabbingModeDisallowed;     // 여러 창을 탭으로 합치지 않음

			// 초록 버튼이 별도 공간을 쓰는 전체 화면 대신 최대화로 동작하게 함
			NSWindowCollectionBehavior behavior = NSWindowCollectionBehaviorFullScreenNone;
			if (!_desc.taskbar)
			{
				// 창마다 있는 Dock 아이콘은 원래 없음. Command+`의 창 순환과 Mission Control에서 뺌
				behavior |= NSWindowCollectionBehaviorIgnoresCycle | NSWindowCollectionBehaviorTransient;
				window.excludedFromWindowsMenu = YES;
			}
			window.collectionBehavior = behavior;
			if (_desc.topmost)
			{
				window.level = NSFloatingWindowLevel;
			}

			impl->view.wantsLayer = YES;            // 렌더러가 CAMetalLayer를 붙일 수 있게 함
			window.contentView    = impl->view;
			[window makeFirstResponder:impl->view];
			window.title = Cocoa::ToNSString(_desc.title);

			[window center];
			if (_desc.x != WindowDesc::DefaultPosition && _desc.y != WindowDesc::DefaultPosition)
			{
				[window setFrameTopLeftPoint:NSMakePoint(_desc.x, Cocoa::FlipY(_desc.y))];
			}

			// 처음 크기는 이벤트로 알리지 않으므로 delegate는 다 읽은 뒤에 연결
			impl->contentScale = static_cast<float>(window.backingScaleFactor);
			ReadGeometry(impl, impl->logicalSize, impl->pixelSize, impl->x, impl->y);
			window.delegate = impl->delegate;
			Cocoa::windows.push_back(impl);

			if (_desc.visible)
			{
				ApplyWindowCommand(impl, WindowCommand::Show);
			}
			return impl;
		}
	}

	void DestroyWindowImpl(Window::Impl* _impl)
	{
		if (_impl == nullptr)
		{
			return;
		}

		@autoreleasepool
		{
			// 닫는 중에 오는 알림이 곧 지워질 impl을 건드리지 않도록 먼저 떼어 냄
			_impl->window.delegate = nil;
			_impl->view->impl      = nullptr;
			std::erase(Cocoa::windows, _impl);
			if (focusedImpl == _impl)
			{
				focusedImpl = nullptr;
			}

			_impl->cursorInside = false;
			Cocoa::UpdateCursorLock();
			Cocoa::ApplyCursor(_impl);
			UpdatePresentation();

			[_impl->window orderOut:nil];
			[_impl->window close];
			delete _impl;
		}
	}

	NativeHandle GetNativeHandle(const Window::Impl* _impl)
	{
		NativeHandle handle{};
		handle.type  = NativeHandleType::Cocoa;
		handle.cocoa = { (__bridge void*)_impl->window, (__bridge void*)_impl->view };     // 소유권은 넘기지 않음
		return handle;
	}

	Extent GetWindowSize(const Window::Impl* _impl)
	{
		return _impl->logicalSize;
	}

	Extent GetFramebufferSize(const Window::Impl* _impl)
	{
		return _impl->pixelSize;
	}

	float GetContentScale(const Window::Impl* _impl)
	{
		return _impl->contentScale;
	}

	void SetWindowSize(Window::Impl* _impl, Extent _size)
	{
		@autoreleasepool
		{
			const Extent size = Internal::ClampSize(_size, _impl->minSize, _impl->maxSize);
			ResizeContent(_impl, NSMakeSize(size.width, size.height));
		}
	}

	void SetFramebufferSize(Window::Impl* _impl, Extent _size)
	{
		@autoreleasepool
		{
			const float  scale = _impl->contentScale;
			const Extent size  = Internal::ClampSize(_size, ToPixels(_impl->minSize, scale), ToPixels(_impl->maxSize, scale));
			ResizeContent(_impl, NSMakeSize(size.width / scale, size.height / scale));
		}
	}

	void GetWindowPosition(const Window::Impl* _impl, int32_t& _outX, int32_t& _outY)
	{
		_outX = _impl->x;
		_outY = _impl->y;
	}

	void SetWindowPosition(Window::Impl* _impl, int32_t _x, int32_t _y)
	{
		@autoreleasepool
		{
			[_impl->window setFrameTopLeftPoint:NSMakePoint(_x, Cocoa::FlipY(_y))];
			Cocoa::Refresh(_impl);
		}
	}

	void GetContentPosition(const Window::Impl* _impl, int32_t& _outX, int32_t& _outY)
	{
		@autoreleasepool
		{
			const NSRect content = [_impl->window contentRectForFrameRect:_impl->window.frame];
			_outX = static_cast<int32_t>(std::lround(NSMinX(content)));
			_outY = static_cast<int32_t>(std::lround(Cocoa::FlipY(NSMaxY(content))));
		}
	}

	void SetContentPosition(Window::Impl* _impl, int32_t _x, int32_t _y)
	{
		int32_t contentX = 0;
		int32_t contentY = 0;
		GetContentPosition(_impl, contentX, contentY);
		SetWindowPosition(_impl, _impl->x + _x - contentX, _impl->y + _y - contentY);
	}

	void SetContentRect(Window::Impl* _impl, int32_t _x, int32_t _y, Extent _size)
	{
		SetFramebufferSize(_impl, _size);
		SetContentPosition(_impl, _x, _y);
	}

	bool DesktopUsesPixels()
	{
		return false;
	}

	WindowState GetWindowState(const Window::Impl* _impl)
	{
		return _impl->state;
	}

	bool IsWindowFocused(const Window::Impl* _impl)
	{
		return focusedImpl == _impl;
	}

	void ApplyWindowCommand(Window::Impl* _impl, WindowCommand _command)
	{
		@autoreleasepool
		{
			LiminalWindow* window = _impl->window;
			switch (_command)
			{
			case WindowCommand::Show:
				if (!_impl->focusOnShow)
				{
					[window orderFront:nil];
					break;
				}
				[[fallthrough]];

			case WindowCommand::Focus:
				[NSApp activateIgnoringOtherApps:YES];
				[window makeKeyAndOrderFront:nil];
				break;

			case WindowCommand::Hide:
				[window orderOut:nil];
				ForceMouseLeave(_impl);
				break;

			case WindowCommand::Minimize:
				[window miniaturize:nil];
				break;

			case WindowCommand::Maximize:
				if (window.miniaturized)
				{
					[window deminiaturize:nil];
				}
				if (_impl->resizable && !window.zoomed)
				{
					[window zoom:nil];
				}
				break;

			case WindowCommand::Restore:
				// 최소화된 창을 되살릴 때는 최대화 상태를 그대로 둠
				if (window.miniaturized)
				{
					[window deminiaturize:nil];
				}
				else if (_impl->state == WindowState::Maximized)
				{
					[window zoom:nil];      // 최대화된 창에서 부르면 원래 크기로 돌아감
				}
				break;
			}
			Cocoa::Refresh(_impl);
			UpdatePresentation();
		}
	}

	void SetSizeLimits(Window::Impl* _impl, Extent _min, Extent _max)
	{
		@autoreleasepool
		{
			// AppKit은 사용자가 끌 때와 최대화할 때만 지킴. SetSize에서는 직접 맞춤
			const auto toLimit = [](int32_t _value) { return _value > 0 ? static_cast<CGFloat>(_value) : CGFLOAT_MAX; };
			_impl->minSize = _min;
			_impl->maxSize = _max;
			_impl->window.contentMinSize = NSMakeSize(_min.width, _min.height);
			_impl->window.contentMaxSize = NSMakeSize(toLimit(_max.width), toLimit(_max.height));
		}
	}

	void SetWindowFullscreen(Window::Impl* _impl, bool _fullscreen)
	{
		if (_impl->fullscreen == _fullscreen)
		{
			return;
		}

		@autoreleasepool
		{
			LiminalWindow* window = _impl->window;
			NSScreen*      screen = window.screen != nil ? window.screen : NSScreen.mainScreen;
			NSString*      title  = window.title;

			_impl->refreshPaused = true;
			_impl->fullscreen    = _fullscreen;
			if (_fullscreen)
			{
				_impl->savedStyle = window.styleMask;
				_impl->savedFrame = window.frame;
				window.styleMask  = NSWindowStyleMaskBorderless | NSWindowStyleMaskMiniaturizable;
				[window setFrame:screen.frame display:YES];
			}
			else
			{
				window.styleMask = _impl->savedStyle;
				[window setFrame:_impl->savedFrame display:YES];
			}

			// styleMask를 바꾸면 제목과 키보드 입력을 받을 뷰가 초기화될 수 있음
			window.title = title;
			[window makeFirstResponder:_impl->view];
			_impl->refreshPaused = false;

			UpdatePresentation();
			Cocoa::Refresh(_impl);
		}
	}

	bool IsWindowFullscreen(const Window::Impl* _impl)
	{
		return _impl->fullscreen;
	}

	// 아직 지원하지 않음. OS의 제목줄을 그대로 사용
	// TODO: 딸린 창 기능은 아직 Windows에만 있음 (WindowDesc::owner, focusable도 마찬가지)
	void BringWindowToFront(Window::Impl*)
	{
	}

	void SetMousePassthrough(Window::Impl*, bool)
	{
	}

	void SetWindowCloaked(const Window::Impl*, bool)
	{
	}

	bool HasCustomTitleBar(const Window::Impl*)
	{
		return false;
	}

	void SetWindowIcon(Window::Impl*, const IconImage* _images, size_t _count)
	{
		@autoreleasepool
		{
			// 창마다 다른 아이콘을 쓸 수 없어 Dock 아이콘을 바꿈. nil이면 원래 아이콘으로 돌아감
			NSImage* icon = nil;
			for (size_t i = 0; i < _count; ++i)
			{
				const IconImage& image = _images[i];
				if (image.width <= 0 || image.height <= 0 || image.pixels == nullptr)
				{
					continue;
				}

				NSBitmapImageRep* bitmap = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:nullptr
																				   pixelsWide:image.width
																				   pixelsHigh:image.height
																				bitsPerSample:8
																			  samplesPerPixel:4
																					 hasAlpha:YES
																					 isPlanar:NO
																			   colorSpaceName:NSCalibratedRGBColorSpace
																				 bitmapFormat:NSBitmapFormatAlphaNonpremultiplied
																				  bytesPerRow:image.width * 4
																				 bitsPerPixel:32];
				if (bitmap == nil)
				{
					continue;
				}
				std::memcpy(bitmap.bitmapData, image.pixels, static_cast<size_t>(image.width) * static_cast<size_t>(image.height) * 4);

				if (icon == nil)
				{
					icon = [[NSImage alloc] initWithSize:NSMakeSize(image.width, image.height)];
				}
				[icon addRepresentation:bitmap];
			}
			NSApp.applicationIconImage = icon;
		}
	}

	void SetWindowTitle(Window::Impl* _impl, const char* _title)
	{
		@autoreleasepool
		{
			_impl->window.title = Cocoa::ToNSString(_title);
		}
	}

	void SetWindowOpacity(Window::Impl* _impl, float _opacity)
	{
		_impl->window.alphaValue = _opacity;
	}
}
