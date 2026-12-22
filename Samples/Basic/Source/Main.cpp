#include <Liminal/Liminal.h>

#include <cstdio>

int main()
{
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

			default:
				break;
			}
		}
	}

	Liminal::Window::Destroy(window);
	Liminal::Shutdown();
	return 0;
}
