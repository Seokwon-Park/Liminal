#include <Liminal/Liminal.h>

#include <cstdio>
#include <Windows.h>

// 엔진에서는 GUI가 할 일. 여기서는 가장 짧은 GDI로 그림
namespace
{
	enum class Button
	{
		None,
		Minimize,
		Maximize,
		Close,
	};

	// 논리 단위
	constexpr float BarHeight   = 32.0f;
	constexpr float ButtonWidth = 46.0f;

	struct TitleBar
	{
		Button hovered = Button::None;
		Button pressed = Button::None;
	};

	Button FindButton(const Liminal::Window& _window, float _x, float _y)
	{
		const float fromRight = static_cast<float>(_window.GetSize().width) - _x;
		if (_y < 0.0f || _y >= BarHeight || fromRight <= 0.0f || fromRight > ButtonWidth * 3)
		{
			return Button::None;
		}
		if (fromRight <= ButtonWidth)
		{
			return Button::Close;
		}
		return fromRight <= ButtonWidth * 2 ? Button::Maximize : Button::Minimize;
	}

	// Liminal이 "여기는 어디인가"를 물어볼 때 불림
	Liminal::WindowArea OnHitTest(const Liminal::Window& _window, float _x, float _y, void*)
	{
		switch (FindButton(_window, _x, _y))
		{
		case Button::Maximize: return Liminal::WindowArea::MaximizeButton;
		case Button::None:     return _y < BarHeight ? Liminal::WindowArea::Caption : Liminal::WindowArea::Client;
		default:               return Liminal::WindowArea::Client;
		}
	}

	void Fill(HDC _dc, const RECT& _rect, COLORREF _color)
	{
		SetDCBrushColor(_dc, _color);
		FillRect(_dc, &_rect, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
	}

	void DrawButton(HDC _dc, const RECT& _rect, Button _button, const TitleBar& _bar, float _scale, bool _maximized)
	{
		const bool hovered = _bar.hovered == _button;
		if (hovered)
		{
			const COLORREF color = _button == Button::Close ? RGB(196, 43, 28) : RGB(62, 62, 74);
			Fill(_dc, _rect, _bar.pressed == _button ? RGB(90, 90, 104) : color);
		}

		const int size = static_cast<int>(10 * _scale);
		const int x    = (_rect.left + _rect.right - size) / 2;
		const int y    = (_rect.top + _rect.bottom - size) / 2;
		switch (_button)
		{
		case Button::Minimize:
			MoveToEx(_dc, x, y + size / 2, nullptr);
			LineTo(_dc, x + size, y + size / 2);
			break;
		case Button::Maximize:
			Rectangle(_dc, x, y, x + size, y + size);
			if (_maximized)
			{
				const int gap = size / 4;
				MoveToEx(_dc, x + gap, y - gap, nullptr);
				LineTo(_dc, x + size + gap, y - gap);
				LineTo(_dc, x + size + gap, y + size - gap);
			}
			break;
		case Button::Close:
			MoveToEx(_dc, x, y, nullptr);
			LineTo(_dc, x + size, y + size);
			MoveToEx(_dc, x + size - 1, y, nullptr);
			LineTo(_dc, x - 1, y + size);
			break;
		default:
			break;
		}
	}

	void Draw(const Liminal::Window& _window, const TitleBar& _bar)
	{
		const HWND  hwnd  = static_cast<HWND>(_window.GetNativeHandle().win32.hwnd);
		const float scale = _window.GetContentScale();
		const Liminal::Extent size = _window.GetFramebufferSize();
		const int barHeight   = static_cast<int>(BarHeight * scale);
		const int buttonWidth = static_cast<int>(ButtonWidth * scale);

		// 깜빡이지 않도록 메모리에 모두 그린 뒤 한 번에 복사
		const HDC     windowDc = GetDC(hwnd);
		const HDC     dc       = CreateCompatibleDC(windowDc);
		const HBITMAP bitmap   = CreateCompatibleBitmap(windowDc, size.width, size.height);
		const HGDIOBJ oldBitmap = SelectObject(dc, bitmap);

		Fill(dc, { 0, 0, size.width, size.height }, RGB(24, 24, 30));
		Fill(dc, { 0, 0, size.width, barHeight }, _window.IsFocused() ? RGB(44, 40, 72) : RGB(36, 36, 42));

		const HFONT font = CreateFontW(-static_cast<int>(12 * scale), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
			DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Malgun Gothic");
		const HGDIOBJ oldFont = SelectObject(dc, font);
		SetBkMode(dc, TRANSPARENT);
		SetTextColor(dc, RGB(230, 230, 236));
		RECT titleRect = { static_cast<int>(12 * scale), 0, size.width - buttonWidth * 3, barHeight };
		DrawTextW(dc, L"직접 그린 제목줄", -1, &titleRect, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
		RECT bodyRect = { 0, barHeight, size.width, size.height };
		DrawTextW(dc, L"제목줄을 끌거나 두 번 눌러 보세요", -1, &bodyRect, DT_SINGLELINE | DT_VCENTER | DT_CENTER);

		const HPEN    pen      = CreatePen(PS_SOLID, scale >= 2.0f ? 2 : 1, RGB(230, 230, 236));
		const HGDIOBJ oldPen   = SelectObject(dc, pen);
		const HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(NULL_BRUSH));
		const Button  buttons[] = { Button::Close, Button::Maximize, Button::Minimize };
		int right = size.width;
		for (const Button button : buttons)
		{
			DrawButton(dc, { right - buttonWidth, 0, right, barHeight }, button, _bar, scale, _window.IsMaximized());
			right -= buttonWidth;
		}

		BitBlt(windowDc, 0, 0, size.width, size.height, dc, 0, 0, SRCCOPY);

		SelectObject(dc, oldBrush);
		SelectObject(dc, oldPen);
		SelectObject(dc, oldFont);
		SelectObject(dc, oldBitmap);
		DeleteObject(pen);
		DeleteObject(font);
		DeleteObject(bitmap);
		DeleteDC(dc);
		ReleaseDC(hwnd, windowDc);
	}

	struct App
	{
		Liminal::Window* window = nullptr;
		TitleBar         bar;
	};

	// 창 테두리를 끄는 동안에는 메인 루프가 멈추므로 여기서 다시 그림
	void OnEvent(const Liminal::Event& _event, void* _userData)
	{
		const App& app = *static_cast<const App*>(_userData);
		if (_event.type == Liminal::EventType::FramebufferResize && app.window != nullptr)
		{
			Draw(*app.window, app.bar);
		}
	}

	// 닫기를 눌렀으면 false
	bool Click(Liminal::Window& _window, Button _button)
	{
		switch (_button)
		{
		case Button::Minimize:
			_window.Minimize();
			break;
		case Button::Maximize:
			if (_window.IsMaximized())
			{
				_window.Restore();
			}
			else
			{
				_window.Maximize();
			}
			break;
		case Button::Close:
			return false;
		default:
			break;
		}
		return true;
	}

	bool HandleEvent(App& _app, const Liminal::Event& _event)
	{
		TitleBar& bar = _app.bar;
		switch (_event.type)
		{
		case Liminal::EventType::WindowClose:
			return false;

		case Liminal::EventType::KeyDown:
			if (_event.key.key == Liminal::Key::F11 && !_event.key.repeat)
			{
				_app.window->SetFullscreen(!_app.window->IsFullscreen());
			}
			return _event.key.key != Liminal::Key::Escape;

		case Liminal::EventType::MouseMove:
			bar.hovered = FindButton(*_app.window, _event.motion.x, _event.motion.y);
			return true;

		case Liminal::EventType::MouseLeave:
			bar.hovered = Button::None;
			return true;

		case Liminal::EventType::MouseButtonDown:
			if (_event.button.button == Liminal::MouseButton::Left)
			{
				bar.pressed = bar.hovered;
			}
			return true;

		case Liminal::EventType::MouseButtonUp:
		{
			// 누른 버튼 위에서 떼었을 때만 동작
			const Button clicked = bar.pressed == bar.hovered ? bar.pressed : Button::None;
			bar.pressed = Button::None;
			return _event.button.button != Liminal::MouseButton::Left || Click(*_app.window, clicked);
		}

		default:
			return true;
		}
	}
}

int main()
{
	SetConsoleOutputCP(CP_UTF8);
	if (!Liminal::Initialize())
	{
		std::fprintf(stderr, "Liminal::Initialize failed\n");
		return 1;
	}

	Liminal::WindowDesc desc;
	desc.title          = "직접 그린 제목줄";
	desc.width          = 900;
	desc.height         = 560;
	desc.customTitleBar = true;

	App app;
	app.window = Liminal::Window::Create(desc);
	if (app.window == nullptr)
	{
		std::fprintf(stderr, "Liminal::Window::Create failed\n");
		Liminal::Shutdown();
		return 1;
	}

	app.window->SetSizeLimits({ 360, 200 }, {});
	app.window->SetHitTest(OnHitTest);
	app.window->StopTextInput();
	Liminal::SetEventWatcher(OnEvent, &app);
	Draw(*app.window, app.bar);

	bool running = true;
	while (running)
	{
		Liminal::WaitEvents();
		Liminal::Event event;
		while (Liminal::NextEvent(event))
		{
			running = HandleEvent(app, event) && running;
		}
		if (!app.window->IsMinimized())
		{
			Draw(*app.window, app.bar);
		}
	}

	Liminal::SetEventWatcher(nullptr);
	Liminal::Window::Destroy(app.window);
	Liminal::Shutdown();
	return 0;
}
