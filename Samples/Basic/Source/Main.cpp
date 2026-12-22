#include <Liminal/Liminal.h>

#include <cstdio>
#include <iterator>

#ifdef _WIN32
#include <Windows.h>    // SetConsoleOutputCP
#endif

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
		Liminal::WaitEvents();  // 게임 루프라면 PollEvents()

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
