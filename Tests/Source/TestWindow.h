#pragma once

#include "Internal.h"

#include <vector>

// 테스트마다 새로 만드는 숨긴 창
struct TestWindow
{
	Liminal::Window* window = nullptr;

	TestWindow()
	{
		Liminal::WindowDesc desc;
		desc.title   = "Liminal.Tests";
		desc.width   = 320;
		desc.height  = 200;
		desc.visible = false;
		window = Liminal::Window::Create(desc);
		Pump();     // 창을 만들면서 생긴 이벤트는 버림
	}

	~TestWindow()
	{
		Liminal::Window::Destroy(window);
		Liminal::Internal::ClearEvents();
	}

	TestWindow(const TestWindow&) = delete;
	TestWindow& operator=(const TestWindow&) = delete;

	// OS 메시지를 처리하고 쌓인 이벤트를 모두 꺼냄
	std::vector<Liminal::Event> Pump()
	{
		Liminal::PollEvents();

		std::vector<Liminal::Event> events;
		Liminal::Event event;
		while (Liminal::NextEvent(event))
		{
			events.push_back(event);
		}
		return events;
	}
};
