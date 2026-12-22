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

	Extent Window::GetFramebufferSize() const
	{
		return Platform::GetFramebufferSize(impl);
	}

	float Window::GetContentScale() const
	{
		return Platform::GetContentScale(impl);
	}

	void Window::GetPosition(int32_t& _outX, int32_t& _outY) const
	{
		Platform::GetWindowPosition(impl, _outX, _outY);
	}

	void Window::SetSize(Extent _size)
	{
		if (Platform::GetWindowState(impl) == Platform::WindowState::Normal)
		{
			Platform::SetWindowSize(impl, _size);
		}
	}

	void Window::SetPosition(int32_t _x, int32_t _y)
	{
		if (Platform::GetWindowState(impl) == Platform::WindowState::Normal)
		{
			Platform::SetWindowPosition(impl, _x, _y);
		}
	}

	void Window::Show()
	{
		Platform::ApplyWindowCommand(impl, Platform::WindowCommand::Show);
	}

	void Window::Hide()
	{
		Platform::ApplyWindowCommand(impl, Platform::WindowCommand::Hide);
	}

	void Window::Focus()
	{
		Platform::ApplyWindowCommand(impl, Platform::WindowCommand::Focus);
	}

	void Window::Minimize()
	{
		Platform::ApplyWindowCommand(impl, Platform::WindowCommand::Minimize);
	}

	void Window::Maximize()
	{
		Platform::ApplyWindowCommand(impl, Platform::WindowCommand::Maximize);
	}

	void Window::Restore()
	{
		Platform::ApplyWindowCommand(impl, Platform::WindowCommand::Restore);
	}

	bool Window::IsMinimized() const
	{
		return Platform::GetWindowState(impl) == Platform::WindowState::Minimized;
	}

	bool Window::IsMaximized() const
	{
		return Platform::GetWindowState(impl) == Platform::WindowState::Maximized;
	}

	bool Window::IsFocused() const
	{
		return Platform::IsWindowFocused(impl);
	}

	void Window::SetTitle(const char* _title)
	{
		Platform::SetWindowTitle(impl, _title);
	}

	bool Window::IsKeyDown(Key _key) const
	{
		const size_t index = static_cast<size_t>(_key);
		return index < keys.size() && keys[index];
	}

	bool Window::IsMouseButtonDown(MouseButton _button) const
	{
		const size_t index = static_cast<size_t>(_button);
		return index < buttons.size() && buttons[index];
	}

	void Window::GetCursorPosition(float& _outX, float& _outY) const
	{
		_outX = cursorX;
		_outY = cursorY;
	}

	void Window::StartTextInput()
	{
		if (textInputActive)
		{
			return;
		}

		textInputActive = true;
		Platform::SetTextInputActive(impl, true);
	}

	void Window::StopTextInput()
	{
		if (!textInputActive)
		{
			return;
		}

		// 조합이 취소되었다는 이벤트까지 나간 뒤에 꺼야 함
		Platform::SetTextInputActive(impl, false);
		textInputActive = false;
	}

	void Window::SetTextInputRect(int32_t _x, int32_t _y, int32_t _width, int32_t _height)
	{
		Platform::SetTextInputRect(impl, _x, _y, _width, _height);
	}
}
