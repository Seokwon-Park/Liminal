#include "Internal.h"

namespace Liminal
{
	namespace
	{
		WindowID nextWindowID = 1;  // 0은 "창 없음"
	}

	Window* Window::Create(const WindowDesc& _desc)
	{
		Window* window = new Window();

		// OS 창을 만드는 도중에도 이벤트가 들어오므로 ID를 먼저 정함
		window->id   = nextWindowID++;
		window->impl = Platform::CreateWindowImpl(window, _desc);

		if (window->impl == nullptr)
		{
			delete window;
			return nullptr;
		}

		return window;
	}

	void Window::Destroy(Window* _window)
	{
		if (_window == nullptr)
		{
			return;
		}

		Platform::DestroyWindowImpl(_window->impl);
		delete _window;
	}

	NativeHandle Window::GetNativeHandle() const
	{
		return Platform::GetNativeHandle(impl);
	}

	Extent Window::GetSize() const
	{
		return Platform::GetWindowSize(impl);
	}

	void Window::SetTitle(const char* _title)
	{
		Platform::SetWindowTitle(impl, _title);
	}
}
