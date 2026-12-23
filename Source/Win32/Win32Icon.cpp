#include "Win32/Win32Common.h"

#include <vector>

namespace Liminal::Win32
{
	namespace
	{
		HICON CreateIconFromImage(const IconImage& _image)
		{
			if (_image.width <= 0 || _image.height <= 0 || _image.pixels == nullptr)
			{
				return nullptr;
			}

			BITMAPV5HEADER header{};
			header.bV5Size        = sizeof(header);
			header.bV5Width       = _image.width;
			header.bV5Height      = -_image.height;     // 음수면 위에서 아래로
			header.bV5Planes      = 1;
			header.bV5BitCount    = 32;
			header.bV5Compression = BI_BITFIELDS;
			header.bV5RedMask     = 0x00FF0000;
			header.bV5GreenMask   = 0x0000FF00;
			header.bV5BlueMask    = 0x000000FF;
			header.bV5AlphaMask   = 0xFF000000;

			void* bits = nullptr;
			const HBITMAP color = CreateDIBSection(nullptr, reinterpret_cast<const BITMAPINFO*>(&header), DIB_RGB_COLORS, &bits, nullptr, 0);
			if (color == nullptr)
			{
				return nullptr;
			}

			// GDI의 비트맵은 B, G, R, A 순서
			const size_t   pixelCount = static_cast<size_t>(_image.width) * static_cast<size_t>(_image.height);
			const uint8_t* source     = _image.pixels;
			auto*          target     = static_cast<uint8_t*>(bits);
			for (size_t i = 0; i < pixelCount; ++i, source += 4, target += 4)
			{
				target[0] = source[2];
				target[1] = source[1];
				target[2] = source[0];
				target[3] = source[3];
			}

			// 알파가 있으면 쓰이지 않지만 없으면 아이콘을 만들 수 없음. 한 줄은 2바이트 단위
			const size_t maskStride = (static_cast<size_t>(_image.width) + 15) / 16 * 2;
			const std::vector<uint8_t> maskBits(maskStride * static_cast<size_t>(_image.height));
			const HBITMAP mask = CreateBitmap(_image.width, _image.height, 1, 1, maskBits.data());

			ICONINFO info{};
			info.fIcon    = TRUE;
			info.hbmColor = color;
			info.hbmMask  = mask;
			const HICON icon = CreateIconIndirect(&info);

			// 아이콘이 복사본을 가지므로 바로 지움
			DeleteObject(mask);
			DeleteObject(color);
			return icon;
		}
	}

	void DestroyIcons(Window::Impl* _impl)
	{
		if (_impl->bigIcon != nullptr)
		{
			DestroyIcon(_impl->bigIcon);
		}
		if (_impl->smallIcon != nullptr)
		{
			DestroyIcon(_impl->smallIcon);
		}
		_impl->bigIcon   = nullptr;
		_impl->smallIcon = nullptr;
	}
}

namespace Liminal::Platform
{
	void SetWindowIcon(Window::Impl* _impl, const IconImage* _images, size_t _count)
	{
		HICON bigIcon   = nullptr;
		HICON smallIcon = nullptr;
		if (_count > 0)
		{
			const int bigSize   = GetSystemMetricsForDpi(SM_CXICON, _impl->dpi);
			const int smallSize = GetSystemMetricsForDpi(SM_CXSMICON, _impl->dpi);
			bigIcon   = Win32::CreateIconFromImage(Internal::ChooseIcon(_images, _count, bigSize));
			smallIcon = Win32::CreateIconFromImage(Internal::ChooseIcon(_images, _count, smallSize));
		}

		// nullptr이면 창 클래스의 기본 아이콘으로 돌아감. 창이 쓰는 아이콘은 바꾼 뒤에 지워야 함
		SendMessageW(_impl->hwnd, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(bigIcon));
		SendMessageW(_impl->hwnd, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(smallIcon));
		Win32::DestroyIcons(_impl);
		_impl->bigIcon   = bigIcon;
		_impl->smallIcon = smallIcon;
	}
}
