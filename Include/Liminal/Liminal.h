#pragma once

#include "Liminal/Event.h"
#include "Liminal/Gamepad.h"
#include "Liminal/Keys.h"
#include "Liminal/Monitor.h"
#include "Liminal/NativeHandle.h"
#include "Liminal/Window.h"

// Liminal 공개 API 진입점
// 모든 함수는 메인 스레드(Initialize를 호출한 스레드)에서만 호출할 것. 예외는 Window::SetCloaked
namespace Liminal
{
	const char* GetVersionString();

	bool Initialize();
	void Shutdown();        // 모든 Window를 Destroy한 뒤에 호출

	void PollEvents();                              // 기다리지 않음 (게임 루프용)
	void WaitEvents(double _timeoutSeconds = -1.0); // OS 메시지가 올 때까지 대기 (툴용). 음수면 무한 대기
	bool NextEvent(Event& _outEvent);               // 큐에서 하나 꺼냄. 비어 있으면 false

	// 이벤트가 생기는 순간, 큐에 들어가기 전에 바로 불림
	// Windows에서 창 테두리나 제목줄을 끄는 동안에는 PollEvents가 돌아오지 않지만 이 콜백은 계속 불림
	// => FramebufferResize를 받아 그 자리에서 다시 그리거나 렌더 스레드에 새 크기를 넘기는 데 사용
	// 주의: OS 콜백 안에서 불리므로 여기서 창을 만들거나 Destroy하면 안 됨
	using EventWatcher = void (*)(const Event& _event, void* _userData);
	void SetEventWatcher(EventWatcher _watcher, void* _userData = nullptr);     // nullptr이면 해제

	// NextEvent로 마지막에 꺼낸 FileDrop의 경로 (UTF-8). _index가 event.drop.count 이상이면 nullptr
	// 다음 FileDrop을 꺼낼 때까지 유효. 이벤트 콜백 안에서는 아직 읽을 수 없음
	const char* GetDroppedFile(size_t _index);

	// UTF-8. 줄바꿈은 변환하지 않으므로 다른 프로그램에서 복사한 글에는 "\r\n"이 들어 있을 수 있음
	bool        SetClipboardText(const char* _text);
	const char* GetClipboardText();     // 다음 호출 전까지 유효. 글자가 없으면 ""

	// 화면 픽셀 좌표. 커서가 창 밖에 있어도 동작
	void GetGlobalCursorPosition(int32_t& _outX, int32_t& _outY);

	// 화면 좌표(창 위치, 모니터, 전역 커서)의 단위가 픽셀인지. Windows와 X11은 true
	// macOS는 화면 좌표도 논리 단위라 false. 화면 좌표와 창 크기를 함께 계산하는 GUI 백엔드에서 사용
	bool DesktopUsesPixels();

	double GetTime();       // Initialize 이후 경과 시간(초). 초기화 전에는 0
}
