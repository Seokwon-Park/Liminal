#pragma once

#include "Liminal/Event.h"
#include "Liminal/Keys.h"
#include "Liminal/NativeHandle.h"
#include "Liminal/Window.h"

// Liminal 공개 API 진입점
// 모든 함수는 메인 스레드(Initialize를 호출한 스레드)에서만 호출할 것
namespace Liminal
{
	const char* GetVersionString();

	bool Initialize();
	void Shutdown();        // 모든 Window를 Destroy한 뒤에 호출

	void PollEvents();                              // 기다리지 않음 (게임 루프용)
	void WaitEvents(double _timeoutSeconds = -1.0); // OS 메시지가 올 때까지 대기 (툴용). 음수면 무한 대기
	bool NextEvent(Event& _outEvent);               // 큐에서 하나 꺼냄. 비어 있으면 false

	double GetTime();       // Initialize 이후 경과 시간(초). 초기화 전에는 0
}
