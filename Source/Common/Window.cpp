#include "Internal.h"

#include <algorithm>

namespace Liminal
{
	namespace
	{
		WindowID nextWindowID = 1;  // 0은 "창 없음"

		// 최소화, 최대화, 전체 화면에서는 OS가 크기와 위치를 정함
		bool CanChangeGeometry(const Window::Impl* _impl)
		{
			return Platform::GetWindowState(_impl) == Platform::WindowState::Normal && !Platform::IsWindowFullscreen(_impl);
		}
	}

	Extent Internal::ClampSize(Extent _size, Extent _min, Extent _max)
	{
		const auto clamp = [](int32_t _value, int32_t _low, int32_t _high)
		{
			return std::max(_high > 0 ? std::min(_value, _high) : _value, _low);
		};
		return { clamp(_size.width, _min.width, _max.width), clamp(_size.height, _min.height, _max.height) };
	}

	WindowArea Internal::HitTest(const Window& _window, float _x, float _y)
	{
		// 커서를 고정한 동안 누른 버튼이 창을 끌면 안 됨
		const WindowHitTest hitTest = WindowAccess::HitTest(_window);
		if (hitTest == nullptr || _window.IsFullscreen() || _window.GetCursorMode() == CursorMode::Locked)
		{
			return WindowArea::Client;
		}
		return hitTest(_window, _x, _y, WindowAccess::HitTestUserData(_window));
	}

	const IconImage& Internal::ChooseIcon(const IconImage* _images, size_t _count, int32_t _size)
	{
		const IconImage* best = _images;
		for (size_t i = 1; i < _count; ++i)
		{
			const IconImage& image = _images[i];
			const bool bestFits = best->width >= _size;
			const bool better   = bestFits ? image.width >= _size && image.width < best->width : image.width > best->width;
			if (better)
			{
				best = &image;
			}
		}
		return *best;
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
		if (CanChangeGeometry(impl))
		{
			Platform::SetWindowSize(impl, _size);
		}
	}

	void Window::SetPosition(int32_t _x, int32_t _y)
	{
		if (CanChangeGeometry(impl))
		{
			Platform::SetWindowPosition(impl, _x, _y);
		}
	}

	void Window::SetFramebufferSize(Extent _size)
	{
		if (CanChangeGeometry(impl))
		{
			Platform::SetFramebufferSize(impl, _size);
		}
	}

	void Window::GetContentPosition(int32_t& _outX, int32_t& _outY) const
	{
		Platform::GetContentPosition(impl, _outX, _outY);
	}

	void Window::SetContentPosition(int32_t _x, int32_t _y)
	{
		if (CanChangeGeometry(impl))
		{
			Platform::SetContentPosition(impl, _x, _y);
		}
	}

	void Window::SetContentRect(int32_t _x, int32_t _y, Extent _size)
	{
		if (CanChangeGeometry(impl))
		{
			Platform::SetContentRect(impl, _x, _y, _size);
		}
	}

	void Window::SetSizeLimits(Extent _min, Extent _max)
	{
		Extent low  = { std::max(_min.width, 0), std::max(_min.height, 0) };
		Extent high = { std::max(_max.width, 0), std::max(_max.height, 0) };

		// 최대가 최소보다 작으면 최소를 따름
		high.width  = high.width > 0 ? std::max(high.width, low.width) : 0;
		high.height = high.height > 0 ? std::max(high.height, low.height) : 0;
		Platform::SetSizeLimits(impl, low, high);

		if (CanChangeGeometry(impl))
		{
			Platform::SetFramebufferSize(impl, Platform::GetFramebufferSize(impl));
		}
	}

	void Window::SetFullscreen(bool _fullscreen)
	{
		if (!IsMinimized())
		{
			Platform::SetWindowFullscreen(impl, _fullscreen);
		}
	}

	bool Window::IsFullscreen() const
	{
		return Platform::IsWindowFullscreen(impl);
	}

	void Window::SetIcon(const IconImage* _images, size_t _count)
	{
		Platform::SetWindowIcon(impl, _images, _images != nullptr ? _count : 0);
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
		if (!IsFullscreen())
		{
			Platform::ApplyWindowCommand(impl, Platform::WindowCommand::Maximize);
		}
	}

	void Window::Restore()
	{
		// 전체 화면을 최소화했다가 되살리는 것은 허용
		if (!IsFullscreen() || IsMinimized())
		{
			Platform::ApplyWindowCommand(impl, Platform::WindowCommand::Restore);
		}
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

	void Window::SetOpacity(float _opacity)
	{
		Platform::SetWindowOpacity(impl, std::clamp(_opacity, 0.0f, 1.0f));
	}

	void Window::BringToFront()
	{
		Platform::BringWindowToFront(impl);
	}

	void Window::SetMousePassthrough(bool _passthrough)
	{
		Platform::SetMousePassthrough(impl, _passthrough);
	}

	void Window::SetCloaked(bool _cloaked)
	{
		Platform::SetWindowCloaked(impl, _cloaked);
	}

	bool Window::HasCustomTitleBar() const
	{
		return Platform::HasCustomTitleBar(impl);
	}

	void Window::SetHitTest(WindowHitTest _hitTest, void* _userData)
	{
		hitTest         = _hitTest;
		hitTestUserData = _userData;
	}

	void Window::SetCursorShape(CursorShape _shape)
	{
		if (_shape < CursorShape::Count)
		{
			cursorShape = _shape;
			Platform::SetCursorShape(impl, _shape);
		}
	}

	void Window::SetCursorMode(CursorMode _mode)
	{
		if (_mode == cursorMode)
		{
			return;
		}

		// 고정하는 동안 커서가 가운데로 옮겨졌을 수 있음. 그 차이가 이동량으로 나가면 안 됨
		Internal::ForgetCursor(this);
		cursorMode = _mode;
		Platform::UpdateCursorMode(impl);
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

	void Window::CommitComposition()
	{
		if (!composing)
		{
			return;
		}

		Platform::CommitComposition(impl);
		Internal::PushComposition(this, nullptr, 0, 0);     // IME가 끝났다고 알리지 않은 경우를 대비
	}

	void Window::SetTextInputRect(int32_t _x, int32_t _y, int32_t _width, int32_t _height)
	{
		Platform::SetTextInputRect(impl, _x, _y, _width, _height);
	}
}
