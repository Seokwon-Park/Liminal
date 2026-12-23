#include "X11/X11Common.h"

#include <X11/Xcursor/Xcursor.h>
#include <X11/cursorfont.h>

#include <iterator>

namespace Liminal::X11
{
	namespace
	{
		constexpr size_t ShapeCount = static_cast<size_t>(CursorShape::Count);

		std::array<::Cursor, ShapeCount> shapes{};      // 처음 쓸 때 만듦
		::Cursor blankCursor = 0;

		// 지금 실제로 커서를 고정하고 있는 창. Locked이면서 포커스를 가진 창만 해당
		Window::Impl* lockedImpl = nullptr;
		int restoreX = 0;       // 고정하기 전의 자리. lockedImpl의 클라이언트 영역, 픽셀
		int restoreY = 0;

		// 장치 번호마다 이동량을 보내는지 물어본 결과. 번호는 다시 쓰일 수 있어 고정할 때마다 비움
		enum class DeviceKind : uint8_t
		{
			Unknown,
			Relative,
			Absolute,
		};
		std::array<DeviceKind, 256> deviceKinds{};

		DeviceKind QueryDeviceKind(int _device)
		{
			const ErrorTrap trap;       // 막 뽑힌 장치이면 오류
			int count = 0;
			XIDeviceInfo* info = XIQueryDevice(connection.display, _device, &count);
			if (info == nullptr)
			{
				return DeviceKind::Absolute;
			}

			DeviceKind kind = DeviceKind::Relative;
			for (int i = 0; count > 0 && i < info->num_classes; ++i)
			{
				if (info->classes[i]->type != XIValuatorClass)
				{
					continue;
				}
				const auto* valuator = reinterpret_cast<const XIValuatorClassInfo*>(info->classes[i]);
				if (valuator->number == 0 && valuator->mode == XIModeAbsolute)
				{
					kind = DeviceKind::Absolute;
				}
			}
			XIFreeDeviceInfo(info);
			return kind;
		}

		bool IsRelativeDevice(int _device)
		{
			if (_device < 0 || static_cast<size_t>(_device) >= deviceKinds.size())
			{
				return false;
			}

			DeviceKind& kind = deviceKinds[static_cast<size_t>(_device)];
			if (kind == DeviceKind::Unknown)
			{
				kind = QueryDeviceKind(_device);
			}
			return kind == DeviceKind::Relative;
		}

		void SelectRawMotion(bool _enabled)
		{
			if (connection.xinputOpcode < 0)
			{
				return;
			}

			unsigned char bits[XIMaskLen(XI_RawMotion)] = {};
			if (_enabled)
			{
				XISetMask(bits, XI_RawMotion);
			}

			XIEventMask mask{};
			mask.deviceid = XIAllMasterDevices;
			mask.mask_len = sizeof(bits);
			mask.mask     = bits;
			XISelectEvents(connection.display, connection.root, &mask, 1);
		}

		bool Lock(Window::Impl* _impl)
		{
			::Window root  = 0;
			::Window child = 0;
			int rootX = 0;
			int rootY = 0;
			int x = 0;
			int y = 0;
			unsigned int state = 0;
			XQueryPointer(connection.display, _impl->handle, &root, &child, &rootX, &rootY, &x, &y, &state);

			// 마지막 창 핸들은 커서가 나갈 수 없는 범위. 창을 띄우는 중이거나 다른 프로그램이 잡고 있으면 실패
			const int result = XGrabPointer(connection.display, _impl->handle, True,
				ButtonPressMask | ButtonReleaseMask | PointerMotionMask | EnterWindowMask | LeaveWindowMask,
				GrabModeAsync, GrabModeAsync, _impl->handle, blankCursor, CurrentTime);
			if (result != GrabSuccess)
			{
				return false;
			}

			const bool inside = x >= 0 && y >= 0 && x < _impl->pixelSize.width && y < _impl->pixelSize.height;
			restoreX = inside ? x : _impl->pixelSize.width / 2;
			restoreY = inside ? y : _impl->pixelSize.height / 2;

			deviceKinds.fill(DeviceKind::Unknown);
			SelectRawMotion(true);
			return true;
		}

		void Unlock(const Window::Impl* _impl)
		{
			SelectRawMotion(false);

			// 고정한 동안 보이지 않는 커서는 창 안을 돌아다녔으므로 원래 자리로 되돌림
			XWarpPointer(connection.display, NoneValue, _impl->handle, 0, 0, 0, 0, restoreX, restoreY);
			XUngrabPointer(connection.display, CurrentTime);
		}
	}

	void InitCursor()
	{
		// 1x1 투명 비트맵으로 만든 보이지 않는 커서
		const char   empty  = 0;
		const Pixmap pixmap = XCreateBitmapFromData(connection.display, connection.root, &empty, 1, 1);
		XColor black{};
		blankCursor = XCreatePixmapCursor(connection.display, pixmap, pixmap, &black, &black, 0, 0);
		XFreePixmap(connection.display, pixmap);

		// 2.1부터는 커서를 잡고 있는 동안에도 XI_RawMotion이 항상 옴
		int event = 0;
		int error = 0;
		int major = 2;
		int minor = 2;
		if (!XQueryExtension(connection.display, "XInputExtension", &connection.xinputOpcode, &event, &error) ||
			XIQueryVersion(connection.display, &major, &minor) != Success)
		{
			connection.xinputOpcode = -1;
		}
	}

	void ShutdownCursor()
	{
		for (::Cursor& cursor : shapes)
		{
			if (cursor != 0)
			{
				XFreeCursor(connection.display, cursor);
				cursor = 0;
			}
		}
		XFreeCursor(connection.display, blankCursor);
		blankCursor = 0;
	}

	void UpdateCursorLock()
	{
		Window::Impl* target = GetFocusedImpl();
		if (target != nullptr && target->owner->GetCursorMode() != CursorMode::Locked)
		{
			target = nullptr;
		}
		if (target == lockedImpl)
		{
			return;
		}

		if (lockedImpl != nullptr)
		{
			Window::Impl* previous = lockedImpl;
			lockedImpl = nullptr;
			Unlock(previous);
			ApplyCursor(previous);
		}

		// 실패하면 다음 PumpEvents에서 다시 시도
		if (target != nullptr && Lock(target))
		{
			lockedImpl = target;
			ApplyCursor(target);
		}
	}

	void ApplyCursor(const Window::Impl* _impl)
	{
		// Locked여도 포커스가 없으면 고정하지 않은 상태이므로 보여야 함
		const CursorMode mode = _impl->owner->GetCursorMode();
		const bool visible = mode == CursorMode::Normal || (mode == CursorMode::Locked && lockedImpl != _impl);
		XDefineCursor(connection.display, _impl->handle, visible ? _impl->cursor : blankCursor);
	}

	void OnRawMotion(const XIRawEvent& _event)
	{
		// 가상 머신이나 펜 태블릿은 이동량이 아니라 절대 좌표를 보냄. 이동량으로 쓰면 카메라가 튐
		if (lockedImpl == nullptr || !IsRelativeDevice(_event.sourceid))
		{
			return;
		}

		// 값이 있는 축만 순서대로 들어 있음. 0번이 가로, 1번이 세로, 나머지는 휠
		const double* value = _event.raw_values;
		double delta[2] = {};
		for (int axis = 0; axis < 2; ++axis)
		{
			if (axis < _event.valuators.mask_len * 8 && XIMaskIsSet(_event.valuators.mask, axis))
			{
				delta[axis] = *value++;
			}
		}

		if (delta[0] != 0.0 || delta[1] != 0.0)
		{
			Internal::PushMouseDelta(lockedImpl->owner, static_cast<float>(delta[0]), static_cast<float>(delta[1]));
		}
	}
}

namespace Liminal::Platform
{
	void SetCursorShape(Window::Impl* _impl, CursorShape _shape)
	{
		struct ShapeSource
		{
			const char*  name;      // 데스크톱 커서 테마의 이름
			unsigned int glyph;     // 테마에 없을 때 쓸 X 서버 기본 커서
		};
		constexpr ShapeSource sources[] =
		{
			{ "default",     XC_left_ptr },
			{ "text",        XC_xterm },
			{ "crosshair",   XC_crosshair },
			{ "pointer",     XC_hand2 },
			{ "ew-resize",   XC_sb_h_double_arrow },
			{ "ns-resize",   XC_sb_v_double_arrow },
			{ "nwse-resize", XC_bottom_right_corner },
			{ "nesw-resize", XC_bottom_left_corner },
			{ "all-scroll",  XC_fleur },
			{ "not-allowed", XC_X_cursor },
			{ "wait",        XC_watch },
		};
		static_assert(std::size(sources) == X11::ShapeCount);

		const ShapeSource& source = sources[static_cast<size_t>(_shape)];
		::Cursor&          cursor = X11::shapes[static_cast<size_t>(_shape)];
		if (cursor == 0)
		{
			cursor = XcursorLibraryLoadCursor(X11::connection.display, source.name);
		}
		if (cursor == 0)
		{
			cursor = XCreateFontCursor(X11::connection.display, source.glyph);
		}

		_impl->cursor = cursor;
		X11::ApplyCursor(_impl);
	}

	void UpdateCursorMode(Window::Impl* _impl)
	{
		X11::UpdateCursorLock();
		X11::ApplyCursor(_impl);
	}

	void GetGlobalCursorPosition(int32_t& _outX, int32_t& _outY)
	{
		::Window root  = 0;
		::Window child = 0;
		int x = 0;
		int y = 0;
		int windowX = 0;
		int windowY = 0;
		unsigned int state = 0;
		XQueryPointer(X11::connection.display, X11::connection.root, &root, &child, &x, &y, &windowX, &windowY, &state);
		_outX = x;
		_outY = y;
	}
}
