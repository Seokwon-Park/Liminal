#include "Cocoa/CocoaCommon.h"

#include <cmath>

namespace Liminal::Cocoa
{
	namespace
	{
		// 지금 실제로 커서를 고정하고 있는 창. Locked이면서 포커스를 가진 창만 해당
		Window::Impl* lockedImpl = nullptr;

		bool ignoreNextDelta = false;   // 커서를 직접 옮긴 거리가 다음 이동량에 섞여 옴
		bool cursorHidden    = false;

		// 창 크기를 조절하는 대각선 커서는 공개된 함수가 없어 이름으로 찾음. 없으면 _fallback
		NSCursor* FindCursor(NSString* _name, NSCursor* _fallback)
		{
			const SEL selector = NSSelectorFromString(_name);
			if (![NSCursor respondsToSelector:selector])
			{
				return _fallback;
			}

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Warc-performSelector-leaks"
			id cursor = [NSCursor performSelector:selector];
#pragma clang diagnostic pop
			return [cursor isKindOfClass:[NSCursor class]] ? cursor : _fallback;
		}

		NSCursor* GetCursor(CursorShape _shape)
		{
			switch (_shape)
			{
			case CursorShape::IBeam:      return NSCursor.IBeamCursor;
			case CursorShape::Crosshair:  return NSCursor.crosshairCursor;
			case CursorShape::Hand:       return NSCursor.pointingHandCursor;
			case CursorShape::ResizeEW:   return NSCursor.resizeLeftRightCursor;
			case CursorShape::ResizeNS:   return NSCursor.resizeUpDownCursor;
			case CursorShape::ResizeNWSE: return FindCursor(@"_windowResizeNorthWestSouthEastCursor", NSCursor.crosshairCursor);
			case CursorShape::ResizeNESW: return FindCursor(@"_windowResizeNorthEastSouthWestCursor", NSCursor.crosshairCursor);
			case CursorShape::ResizeAll:  return NSCursor.openHandCursor;
			case CursorShape::NotAllowed: return NSCursor.operationNotAllowedCursor;
			default:                      return NSCursor.arrowCursor;     // 대기 커서는 OS만 띄울 수 있음
			}
		}

		// 숨김은 프로그램 전체에 하나뿐이고 횟수를 세므로 상태가 바뀔 때만 한 번씩 부름
		void UpdateCursorVisibility()
		{
			bool hidden = lockedImpl != nullptr;
			for (const Window::Impl* impl : windows)
			{
				hidden |= impl->cursorInside && impl->owner->GetCursorMode() == CursorMode::Hidden;
			}

			if (hidden == cursorHidden)
			{
				return;
			}
			cursorHidden = hidden;
			if (hidden)
			{
				[NSCursor hide];
			}
			else
			{
				[NSCursor unhide];
			}
		}

		// 커서가 창 밖에 있으면 가운데로 옮김
		void MoveCursorInside(const Window::Impl* _impl)
		{
			const NSRect content = [_impl->window contentRectForFrameRect:_impl->window.frame];
			if (NSIsEmptyRect(content) || NSPointInRect(NSEvent.mouseLocation, content))
			{
				return;
			}

			CGWarpMouseCursorPosition(CGPointMake(NSMidX(content), FlipY(NSMidY(content))));
			ignoreNextDelta = true;
		}
	}

	void UpdateCursorLock()
	{
		Window::Impl* target = GetFocusedImpl();
		if (target != nullptr && NSEvent.pressedMouseButtons == 0)
		{
			target->lockAfterRelease = false;
		}
		if (target != nullptr && (target->owner->GetCursorMode() != CursorMode::Locked || target->lockAfterRelease))
		{
			target = nullptr;
		}

		// 창이 움직였을 수 있으므로 매번 확인
		if (target != nullptr)
		{
			MoveCursorInside(target);
		}

		if (target != lockedImpl)
		{
			// 마우스를 움직여도 커서가 따라가지 않게 함. 이동량은 이벤트로 계속 옴
			lockedImpl = target;
			CGAssociateMouseAndMouseCursorPosition(target == nullptr);
			UpdateCursorVisibility();
		}
	}

	void ApplyCursor(const Window::Impl* _impl)
	{
		UpdateCursorVisibility();
		if (_impl->cursorInside)
		{
			[GetCursor(_impl->cursorShape) set];
		}
	}

	void UpdateHover(Window::Impl* _impl)
	{
		if (_impl->cursorInside == _impl->cursorReported)
		{
			return;
		}

		// 버튼을 누른 채 나가면 뗄 때까지 이동 이벤트가 계속 오므로 MouseLeave를 미룸
		if (!_impl->cursorInside && Internal::AnyMouseButtonDown(_impl->owner))
		{
			return;
		}

		_impl->cursorReported = _impl->cursorInside;
		if (!_impl->cursorInside)
		{
			Internal::ForgetCursor(_impl->owner);
		}
		Internal::PushSimple(_impl->owner, _impl->cursorInside ? EventType::MouseEnter : EventType::MouseLeave);
	}

	void OnLockedMotion(const Window::Impl* _impl, float _dx, float _dy)
	{
		if (lockedImpl != _impl)
		{
			return;
		}
		if (ignoreNextDelta)
		{
			ignoreNextDelta = false;
			return;
		}
		if (_dx != 0.0f || _dy != 0.0f)
		{
			Internal::PushMouseDelta(_impl->owner, _dx, _dy);
		}
	}
}

namespace Liminal::Platform
{
	void SetCursorShape(Window::Impl* _impl, CursorShape _shape)
	{
		@autoreleasepool
		{
			_impl->cursorShape = _shape;
			Cocoa::ApplyCursor(_impl);
		}
	}

	void UpdateCursorMode(Window::Impl* _impl)
	{
		@autoreleasepool
		{
			Cocoa::UpdateCursorLock();
			Cocoa::ApplyCursor(_impl);
		}
	}

	void GetGlobalCursorPosition(int32_t& _outX, int32_t& _outY)
	{
		const NSPoint point = NSEvent.mouseLocation;
		_outX = static_cast<int32_t>(std::floor(point.x));
		_outY = static_cast<int32_t>(std::floor(Cocoa::FlipY(point.y)));
	}
}
