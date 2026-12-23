#include "Win32/Win32Common.h"

namespace Liminal::Win32
{
	namespace
	{
		// 지금 실제로 커서를 고정하고 있는 창. Locked이면서 포커스를 가진 창만 해당
		Window::Impl* lockedImpl = nullptr;

		// 마우스 장치의 이동량을 WM_INPUT으로 받겠다고 등록. nullptr이면 해제
		void RegisterRawMouse(HWND _hwnd)
		{
			RAWINPUTDEVICE device{};
			device.usUsagePage = 0x01;      // Generic Desktop
			device.usUsage     = 0x02;      // Mouse
			device.dwFlags     = _hwnd != nullptr ? 0 : RIDEV_REMOVE;
			device.hwndTarget  = _hwnd;
			RegisterRawInputDevices(&device, 1, sizeof(device));
		}

		// 커서를 지금 있는 자리에 고정. 창 밖이면 가운데로 옮김
		void PinCursor(HWND _hwnd)
		{
			RECT client{};
			GetClientRect(_hwnd, &client);
			if (IsRectEmpty(&client))
			{
				return;
			}
			MapWindowPoints(_hwnd, nullptr, reinterpret_cast<POINT*>(&client), 2);

			POINT point{};
			GetCursorPos(&point);
			if (!PtInRect(&client, point))
			{
				point = { (client.left + client.right) / 2, (client.top + client.bottom) / 2 };
			}

			const RECT pin = { point.x, point.y, point.x + 1, point.y + 1 };
			RECT current{};
			GetClipCursor(&current);
			if (!EqualRect(&pin, &current))
			{
				ClipCursor(&pin);
			}
		}
	}

	void UpdateCursorLock()
	{
		Window::Impl* target = GetFocusedImpl();
		if (target != nullptr && target->owner->GetCursorMode() != CursorMode::Locked)
		{
			target = nullptr;
		}

		if (target != lockedImpl)
		{
			lockedImpl = target;
			RegisterRawMouse(target != nullptr ? target->hwnd : nullptr);
			if (target == nullptr)
			{
				ClipCursor(nullptr);
			}
		}

		// 창이 움직이거나 다른 프로그램이 고정을 풀었을 수 있으므로 매번 확인
		if (target != nullptr)
		{
			PinCursor(target->hwnd);
		}
	}

	void ApplyCursor(const Window::Impl* _impl)
	{
		// Locked여도 포커스가 없으면 고정하지 않은 상태이므로 보여야 함
		const CursorMode mode = _impl->owner->GetCursorMode();
		const bool visible = mode == CursorMode::Normal || (mode == CursorMode::Locked && lockedImpl != _impl);
		SetCursor(visible ? _impl->cursor : nullptr);
	}

	void OnRawInput(const Window::Impl* _impl, LPARAM _lParam)
	{
		if (lockedImpl != _impl)
		{
			return;
		}

		RAWINPUT raw{};
		UINT size = sizeof(raw);
		const UINT read = GetRawInputData(reinterpret_cast<HRAWINPUT>(_lParam), RID_INPUT, &raw, &size, sizeof(RAWINPUTHEADER));
		if (read == static_cast<UINT>(-1) || raw.header.dwType != RIM_TYPEMOUSE)
		{
			return;
		}

		// 원격 데스크톱이나 펜 태블릿은 이동량이 아니라 절대 좌표를 보냄. 이동량으로 쓰면 카메라가 튐
		const RAWMOUSE& mouse = raw.data.mouse;
		if ((mouse.usFlags & MOUSE_MOVE_ABSOLUTE) != 0 || (mouse.lLastX == 0 && mouse.lLastY == 0))
		{
			return;
		}

		Internal::PushMouseDelta(_impl->owner, static_cast<float>(mouse.lLastX), static_cast<float>(mouse.lLastY));
	}
}

namespace Liminal::Platform
{
	void SetCursorShape(Window::Impl* _impl, CursorShape _shape)
	{
		const LPCWSTR names[] =
		{
			IDC_ARROW, IDC_IBEAM, IDC_CROSS, IDC_HAND,
			IDC_SIZEWE, IDC_SIZENS, IDC_SIZENWSE, IDC_SIZENESW, IDC_SIZEALL,
			IDC_NO, IDC_WAIT,
		};
		static_assert(std::size(names) == static_cast<size_t>(CursorShape::Count));

		// 시스템 커서는 공유 자원이므로 해제하지 않음
		_impl->cursor = LoadCursorW(nullptr, names[static_cast<size_t>(_shape)]);

		// WM_SETCURSOR는 마우스가 움직여야 오므로 창 위에 있으면 바로 바꿈
		if (_impl->cursorTracking != 0)
		{
			Win32::ApplyCursor(_impl);
		}
	}

	void UpdateCursorMode(Window::Impl* _impl)
	{
		Win32::UpdateCursorLock();
		if (_impl->cursorTracking != 0)
		{
			Win32::ApplyCursor(_impl);
		}
	}

	void GetGlobalCursorPosition(int32_t& _outX, int32_t& _outY)
	{
		POINT point{};
		GetCursorPos(&point);
		_outX = point.x;
		_outY = point.y;
	}
}
