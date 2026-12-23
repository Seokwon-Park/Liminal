#include <Liminal/Liminal.h>

#include <cstdio>
#include <cstring>
#include <iterator>
#include <vector>

#ifdef _WIN32
#include <Windows.h>    // SetConsoleOutputCP
#endif

// 가운데가 비어 있는 고리 모양 아이콘
static void SetRingIcon(Liminal::Window* _window)
{
	constexpr int32_t Size = 64;
	std::vector<uint8_t> pixels(Size * Size * 4);
	for (int32_t y = 0; y < Size; ++y)
	{
		for (int32_t x = 0; x < Size; ++x)
		{
			const int32_t dx = x - Size / 2;
			const int32_t dy = y - Size / 2;
			const int32_t distance = dx * dx + dy * dy;
			if (distance < 30 * 30 && distance > 16 * 16)
			{
				uint8_t* pixel = &pixels[static_cast<size_t>(y * Size + x) * 4];
				pixel[0] = 120;
				pixel[1] = 100;
				pixel[2] = 240;
				pixel[3] = 255;
			}
		}
	}

	const Liminal::IconImage image = { Size, Size, pixels.data() };
	_window->SetIcon(&image, 1);
}

// 버튼과 스틱이 바뀌었을 때만 출력
static void PrintGamepad(uint32_t _index)
{
	constexpr const char* Names[] =
	{
		"A", "B", "X", "Y", "LB", "RB", "Back", "Start", "LS", "RS", "Up", "Down", "Left", "Right",
	};
	static_assert(std::size(Names) == static_cast<size_t>(Liminal::GamepadButton::Count));
	static char previous[Liminal::MaxGamepads][256];

	Liminal::GamepadState state;
	if (!Liminal::GetGamepadState(_index, state))
	{
		return;
	}

	char text[256];
	int length = std::snprintf(text, sizeof(text), "L(%+.1f, %+.1f) R(%+.1f, %+.1f) LT %.1f RT %.1f ",
		state.leftX, state.leftY, state.rightX, state.rightY, state.leftTrigger, state.rightTrigger);
	for (size_t i = 0; i < std::size(Names); ++i)
	{
		if (state.buttons[i])
		{
			length += std::snprintf(text + length, sizeof(text) - static_cast<size_t>(length), " %s", Names[i]);
		}
	}

	if (std::strcmp(text, previous[_index]) != 0)
	{
		std::snprintf(previous[_index], sizeof(previous[_index]), "%s", text);
		std::printf("[%8.3f] gamepad %u %s\n", Liminal::GetTime(), _index, text);
	}
}

// 큐를 거치지 않고 바로 불림. 창 테두리를 끄는 동안에도 계속 출력되는지 큐 이벤트와 비교
static void OnEvent(const Liminal::Event& _event, void*)
{
	if (_event.type == Liminal::EventType::FramebufferResize)
	{
		std::printf("[%8.3f] watcher   Framebuffer %d x %d\n", _event.time, _event.size.width, _event.size.height);
	}
}

int main()
{
#ifdef _WIN32
	SetConsoleOutputCP(CP_UTF8);    // 콘솔이 UTF-8 한글을 제대로 보여 주도록
#endif

	std::printf("%s\n", Liminal::GetVersionString());

	if (!Liminal::Initialize())
	{
		std::fprintf(stderr, "Liminal::Initialize failed\n");
		return 1;
	}

	Liminal::WindowDesc desc;
	desc.title = "Liminal 샘플 - 한글 제목 확인";

	Liminal::Window* window = Liminal::Window::Create(desc);
	if (window == nullptr)
	{
		std::fprintf(stderr, "Liminal::Window::Create failed\n");
		Liminal::Shutdown();
		return 1;
	}

	SetRingIcon(window);
	window->SetSizeLimits({ 480, 320 }, {});

	const Liminal::Extent size        = window->GetSize();
	const Liminal::Extent framebuffer = window->GetFramebufferSize();
	std::printf("size %d x %d, framebuffer %d x %d, scale %.2f\n",
		size.width, size.height, framebuffer.width, framebuffer.height, window->GetContentScale());

	Liminal::MonitorInfo monitors[8];
	const size_t monitorCount = Liminal::GetMonitors(monitors, std::size(monitors));
	for (size_t i = 0; i < monitorCount && i < std::size(monitors); ++i)
	{
		const Liminal::MonitorInfo& monitor = monitors[i];
		std::printf("monitor %s  %d, %d  %d x %d  work %d x %d  scale %.2f%s\n",
			monitor.name, monitor.x, monitor.y, monitor.width, monitor.height,
			monitor.workWidth, monitor.workHeight, monitor.contentScale, monitor.primary ? " (primary)" : "");
	}

	Liminal::SetEventWatcher(OnEvent);

	// (40, 40)에 입력란이 있다고 가정. 조합 창과 한자 후보 창이 이 근처에 뜸
	window->SetTextInputRect(40, 40, 400, 28);

	int  cursorShape = 0;
	bool running = true;
	while (running)
	{
		// 게임 루프라면 PollEvents(). 패드를 조작해도 깨어나지 않으므로 0.01초까지만 기다림
		Liminal::WaitEvents(0.01);
		for (uint32_t i = 0; i < Liminal::MaxGamepads; ++i)
		{
			PrintGamepad(i);
		}

		Liminal::Event event;
		while (Liminal::NextEvent(event))
		{
			switch (event.type)
			{
			case Liminal::EventType::WindowClose:
				std::printf("[%8.3f] window %u  Close\n", event.time, event.window);
				running = false;
				break;

			case Liminal::EventType::WindowResize:
				std::printf("[%8.3f] window %u  Resize %d x %d (logical)\n", event.time, event.window, event.size.width, event.size.height);
				break;

			case Liminal::EventType::FramebufferResize:
				std::printf("[%8.3f] window %u  Framebuffer %d x %d (pixels)\n", event.time, event.window, event.size.width, event.size.height);
				break;

			case Liminal::EventType::WindowMove:
				std::printf("[%8.3f] window %u  Move %d, %d\n", event.time, event.window, event.position.x, event.position.y);
				break;

			case Liminal::EventType::ContentScaleChange:
				std::printf("[%8.3f] window %u  Scale %.2f\n", event.time, event.window, event.contentScale);
				break;

			case Liminal::EventType::MonitorsChanged:
				std::printf("[%8.3f] MonitorsChanged\n", event.time);
				break;

			case Liminal::EventType::GamepadConnected:
				std::printf("[%8.3f] gamepad %u connected\n", event.time, event.gamepad);
				break;

			case Liminal::EventType::GamepadDisconnected:
				std::printf("[%8.3f] gamepad %u disconnected\n", event.time, event.gamepad);
				break;

			case Liminal::EventType::WindowMinimize:
				std::printf("[%8.3f] window %u  Minimize\n", event.time, event.window);
				break;

			case Liminal::EventType::WindowMaximize:
				std::printf("[%8.3f] window %u  Maximize\n", event.time, event.window);
				break;

			case Liminal::EventType::WindowRestore:
				std::printf("[%8.3f] window %u  Restore\n", event.time, event.window);
				break;

			case Liminal::EventType::WindowFocus:
				std::printf("[%8.3f] window %u  Focus\n", event.time, event.window);
				break;

			case Liminal::EventType::WindowBlur:
				std::printf("[%8.3f] window %u  Blur\n", event.time, event.window);
				break;

			case Liminal::EventType::KeyDown:
				std::printf("[%8.3f] window %u  KeyDown  key=0x%02X scancode=0x%03X mods=0x%02X%s%s\n",
					event.time, event.window, static_cast<unsigned>(event.key.key), event.key.scancode, event.key.mods,
					event.key.repeat ? " (repeat)" : "", event.key.usedByIme ? " (IME)" : "");

				// 상태 조회 확인용: W를 누른 채 Space
				if (event.key.key == Liminal::Key::Space)
				{
					std::printf("            W held: %s\n", window->IsKeyDown(Liminal::Key::W) ? "yes" : "no");
				}
				// F1: 글자 입력 켜기/끄기. 끄면 한글 상태에서도 IME를 거치지 않음
				if (event.key.key == Liminal::Key::F1)
				{
					if (window->IsTextInputActive())
					{
						window->StopTextInput();
					}
					else
					{
						window->StartTextInput();
					}
					std::printf("            text input: %s\n", window->IsTextInputActive() ? "on" : "off");
				}
				// F2: 최대화/복원, F3: 논리 크기 800 x 600
				if (event.key.key == Liminal::Key::F2)
				{
					if (window->IsMaximized())
					{
						window->Restore();
					}
					else
					{
						window->Maximize();
					}
				}
				if (event.key.key == Liminal::Key::F3)
				{
					window->SetSize({ 800, 600 });
				}
				// F4: 카메라 조작 모드 (커서를 숨기고 고정)
				if (event.key.key == Liminal::Key::F4)
				{
					const bool locked = window->GetCursorMode() == Liminal::CursorMode::Locked;
					window->SetCursorMode(locked ? Liminal::CursorMode::Normal : Liminal::CursorMode::Locked);
					std::printf("            cursor: %s\n", locked ? "normal" : "locked");
				}
				// F5: 클립보드의 글자 출력, F6: 커서 모양 바꾸기
				if (event.key.key == Liminal::Key::F5)
				{
					std::printf("            clipboard: %s\n", Liminal::GetClipboardText());
				}
				if (event.key.key == Liminal::Key::F6)
				{
					cursorShape = (cursorShape + 1) % static_cast<int>(Liminal::CursorShape::Count);
					window->SetCursorShape(static_cast<Liminal::CursorShape>(cursorShape));
					std::printf("            cursor shape: %d\n", cursorShape);
				}
				// F11: 전체 화면
				if (event.key.key == Liminal::Key::F11 && !event.key.repeat)
				{
					window->SetFullscreen(!window->IsFullscreen());
				}
				if (event.key.key == Liminal::Key::Escape)
				{
					running = false;
				}
				break;

			case Liminal::EventType::KeyUp:
				std::printf("[%8.3f] window %u  KeyUp    key=0x%02X scancode=0x%03X mods=0x%02X\n",
					event.time, event.window, static_cast<unsigned>(event.key.key), event.key.scancode, event.key.mods);
				break;

			case Liminal::EventType::TextInput:
				std::printf("[%8.3f] window %u  Text      U+%04X \"%s\"\n",
					event.time, event.window, static_cast<unsigned>(event.text.codepoint), event.text.utf8);
				break;

			case Liminal::EventType::TextComposition:
				std::printf("[%8.3f] window %u  Compose   \"%s\" cursor=%d\n", event.time, event.window, event.text.utf8, event.text.cursor);
				break;

			case Liminal::EventType::FileDrop:
				std::printf("[%8.3f] window %u  FileDrop at %.0f, %.0f\n", event.time, event.window, event.drop.x, event.drop.y);
				for (uint32_t i = 0; i < event.drop.count; ++i)
				{
					std::printf("            %s\n", Liminal::GetDroppedFile(i));
				}
				break;

			case Liminal::EventType::MouseButtonDown:
				std::printf("[%8.3f] window %u  MouseDown button=%u mods=0x%02X\n",
					event.time, event.window, static_cast<unsigned>(event.button.button), event.button.mods);
				break;

			case Liminal::EventType::MouseButtonUp:
				std::printf("[%8.3f] window %u  MouseUp   button=%u mods=0x%02X\n",
					event.time, event.window, static_cast<unsigned>(event.button.button), event.button.mods);
				break;

			case Liminal::EventType::MouseMove:
				// 이동은 너무 많으므로 카메라 조작 모드이거나 왼쪽 버튼으로 끌 때만 출력
				if (window->GetCursorMode() == Liminal::CursorMode::Locked)
				{
					std::printf("[%8.3f] window %u  Look dx=%+.0f dy=%+.0f\n", event.time, event.window, event.motion.dx, event.motion.dy);
				}
				else if (window->IsMouseButtonDown(Liminal::MouseButton::Left))
				{
					std::printf("[%8.3f] window %u  Drag %.0f, %.0f\n", event.time, event.window, event.motion.x, event.motion.y);
				}
				break;

			case Liminal::EventType::MouseWheel:
				std::printf("[%8.3f] window %u  Wheel dx=%+.2f dy=%+.2f\n", event.time, event.window, event.wheel.dx, event.wheel.dy);
				break;

			case Liminal::EventType::MouseEnter:
				std::printf("[%8.3f] window %u  MouseEnter\n", event.time, event.window);
				break;

			case Liminal::EventType::MouseLeave:
				std::printf("[%8.3f] window %u  MouseLeave\n", event.time, event.window);
				break;

			default:
				break;
			}
		}
	}

	Liminal::Window::Destroy(window);
	Liminal::Shutdown();
	return 0;
}
