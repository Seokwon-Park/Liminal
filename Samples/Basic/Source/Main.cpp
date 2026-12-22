#include <Liminal/Liminal.h>

#include <cstdio>

#ifdef _WIN32
#include <Windows.h>    // SetConsoleOutputCP
#endif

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

	// (40, 40)에 입력란이 있다고 가정. 조합 창과 한자 후보 창이 이 근처에 뜸
	window->SetTextInputRect(40, 40, 400, 28);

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
				std::printf("[%8.3f] window %u  Resize %d x %d\n", event.time, event.window, event.size.width, event.size.height);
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
				// 이동은 너무 많으므로 왼쪽 버튼으로 끌 때만 출력
				if (window->IsMouseButtonDown(Liminal::MouseButton::Left))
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
