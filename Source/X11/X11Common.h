#pragma once

// 공통 헤더를 X 헤더보다 먼저 포함할 것
// Xlib의 None 매크로(0L)가 Mod::None과 EventType::None을 망가뜨림
#include "Internal.h"

#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <X11/Xutil.h>
#include <X11/extensions/XInput2.h>

#include <array>
#include <string>
#include <string_view>
#include <vector>

#undef None             // 아래부터는 X11::NoneValue를 사용
#undef CursorShape      // XQueryBestSize용 상수(0). Liminal::CursorShape와 겹침

namespace Liminal
{
	struct Window::Impl
	{
		Window*  owner    = nullptr;    // 이벤트에 창 ID를 넣기 위해 필요
		::Window handle   = 0;
		Colormap colormap = 0;

		// 마지막으로 알린 값. 바뀐 것만 이벤트를 보내기 위해 저장
		Platform::WindowState state = Platform::WindowState::Normal;
		Extent  logicalSize;            // 클라이언트 영역
		Extent  pixelSize;
		Extent  normalSize;             // 전체 화면이 아닐 때의 픽셀 크기
		int32_t x = 0;                  // 바깥 테두리, 화면 픽셀
		int32_t y = 0;
		int32_t contentX = 0;           // 클라이언트 영역, 화면 픽셀
		int32_t contentY = 0;

		// 창 관리자에게 알려 주는 힌트 (WM_NORMAL_HINTS)
		bool    resizable   = true;     // WindowDesc::resizable
		Extent  minSize;                // 논리. 0이면 제한 없음
		Extent  maxSize;
		bool    hasPosition = false;    // 위치를 직접 정함. false면 창 관리자가 고름
		int     gravity     = NorthWestGravity;     // 이동 좌표가 가리키는 곳

		bool    focusOnShow = true;     // WindowDesc::focusOnShow
		bool    shown       = false;    // Show를 부른 상태. 최소화해도 true
		bool    remapOnUnmap = false;           // 최소화가 끝나기 전에 복원을 요청함. 창이 내려가면 다시 띄움
		bool    fullscreen  = false;    // 창 관리자가 알려 준 상태
		bool    fullscreenRequested = false;    // SetFullscreen으로 마지막에 요청한 값

		bool     cursorInside   = false;    // 커서가 실제로 창 안에 있음
		bool     cursorReported = false;    // 마지막으로 보낸 것이 MouseEnter
		::Cursor cursor         = 0;        // 클라이언트 영역에서 보일 모양

		// 글자 입력 (X11Ime.cpp)
		bool           systemImeUI    = true;       // WindowDesc::systemImeUI
		XIC            inputContext   = nullptr;    // 창마다 하나씩 두는 입력기 상태
		bool           tracksPreedit  = false;      // 조합 중인 글자를 입력기가 알려 줌
		XPoint         textSpot{};                  // 조합 창을 둘 위치 (픽셀)
		std::u32string preedit;                     // 조합 중인 글자
		std::u32string ignoredCommit;               // 이미 직접 확정해서 다시 오면 버릴 글자

		// 입력기는 쓰지 않은 키를 같은 시각의 이벤트로 돌려보냄. 이미 알린 키인지 가려내기 위해 저장
		std::array<Time, 256> keyPressTimes{};
		std::array<Time, 256> keyReleaseTimes{};
		std::array<bool, 256> keyUsedByIme{};
	};
}

namespace Liminal::X11
{
	inline constexpr XID NoneValue = 0;

	// X 서버 연결. Init에서 만들고 Shutdown에서 닫음
	struct Connection
	{
		Display*  display = nullptr;
		int       screen  = 0;
		::Window  root    = 0;          // 화면 전체를 덮는 창
		::Window  helper  = 0;          // 클립보드의 소유자가 될 보이지 않는 창
		XContext  implContext = 0;      // ::Window로 Window::Impl*를 찾는 열쇠
		XIM       inputMethod = nullptr;
		float     contentScale = 1.0f;  // X11에는 모니터별 배율이 없음
		int       xinputOpcode = -1;    // XInput2. 없으면 -1
		int       randrEvent   = -1;    // XRandR 이벤트 번호의 시작. 없으면 -1

		std::vector<Window::Impl*> windows;
	};
	inline Connection connection;

	// 이름에 해당하는 번호. Init에서 한 번에 받아 둠
	struct Atoms
	{
		Atom wmProtocols;
		Atom wmDeleteWindow;
		Atom wmState;
		Atom netWmPing;
		Atom netWmName;
		Atom netWmIconName;
		Atom netWmState;
		Atom netWmStateAbove;
		Atom netWmStateHidden;
		Atom netWmStateMaximizedVert;
		Atom netWmStateMaximizedHorz;
		Atom netWmStateFullscreen;
		Atom netWmStateSkipTaskbar;
		Atom netWmStateSkipPager;
		Atom netWmWindowType;
		Atom netWmWindowTypeNormal;
		Atom netWmWindowTypeUtility;
		Atom netWmWindowOpacity;
		Atom netWmUserTime;
		Atom netWmIcon;
		Atom netActiveWindow;
		Atom netFrameExtents;
		Atom netSupportingWmCheck;
		Atom netWorkarea;
		Atom motifWmHints;
		Atom resourceManager;
		Atom utf8String;
		Atom clipboard;
		Atom targets;
		Atom incr;
		Atom liminalSelection;
		Atom uriList;
		Atom xdndAware;
		Atom xdndEnter;
		Atom xdndPosition;
		Atom xdndStatus;
		Atom xdndLeave;
		Atom xdndDrop;
		Atom xdndFinished;
		Atom xdndSelection;
		Atom xdndTypeList;
		Atom xdndActionCopy;
	};
	inline Atoms atoms{};

	// 이 객체가 있는 동안 생긴 X 오류를 붙잡음
	// 기본 처리는 프로그램 종료. 다른 프로그램의 창이 막 사라진 경우처럼 막을 수 없는 오류에 사용
	class ErrorTrap
	{
	public:
		ErrorTrap();
		~ErrorTrap();

		ErrorTrap(const ErrorTrap&) = delete;
		ErrorTrap& operator=(const ErrorTrap&) = delete;

		bool Failed() const;    // 서버가 지금까지의 요청을 처리할 때까지 기다림

	private:
		XErrorHandler previous;
	};

	// 창의 속성. 없거나 형식이 다르면 빈 값
	std::vector<long> ReadLongs(::Window _window, Atom _property, Atom _type);
	std::string       ReadBytes(::Window _window, Atom _property, Atom _type);
	void              WriteLongs(::Window _window, Atom _property, Atom _type, const std::vector<long>& _values);
	void              WriteBytes(::Window _window, Atom _property, Atom _type, std::string_view _bytes);

	bool WaitForData(int _milliseconds);    // 음수면 무한 대기. 읽을 것이 생기면 true
	bool HasWindowManager();
	void RefreshContentScale();             // 배율 설정이 바뀌었으면 모든 창에 알림

	Extent ToPixels(Extent _logical);
	Extent ToLogical(Extent _pixels);

	// 창 (X11Window.cpp)
	void          Dispatch(XEvent& _event);
	Window::Impl* FindImpl(::Window _window);
	Window::Impl* GetFocusedImpl();         // 키보드 포커스를 가진 Liminal 창. 없으면 nullptr
	void          WriteSizeHints(const Window::Impl* _impl, Extent _pixels);

	// 키보드 (X11Keymap.cpp)
	Key       KeycodeToKey(uint32_t _keycode);
	Modifiers StateToModifiers(uint32_t _state);

	// 커서 (X11Cursor.cpp)
	void InitCursor();
	void ShutdownCursor();
	void UpdateCursorLock();                        // 포커스와 CursorMode에 맞게 고정하거나 풂
	void ApplyCursor(const Window::Impl* _impl);    // 모양과 숨김을 창에 적용
	void OnRawMotion(const XIRawEvent& _event);

	// 클립보드 (X11Clipboard.cpp)
	bool InitClipboard();
	void ShutdownClipboard();
	void OnSelectionRequest(const XSelectionRequestEvent& _event);
	void OnSelectionClear(const XSelectionClearEvent& _event);

	// 파일 끌어 놓기 (X11Drop.cpp)
	void EnableDrop(const Window::Impl* _impl);
	void ForgetDrop(const Window::Impl* _impl);     // 창을 지우기 전에 호출
	bool HandleDropMessage(const Window::Impl* _impl, const XClientMessageEvent& _event);
	void OnDropData(const Window::Impl* _impl, const XSelectionEvent& _event);
	std::vector<std::string> ParseUriList(std::string_view _text);

	// 모니터 (X11Monitor.cpp)
	// 한 번 바뀔 때 여러 이벤트가 오므로 표시만 해 두고 PumpEvents 끝에서 한 번만 알림
	void InitMonitors();
	bool HandleMonitorEvent(XEvent& _event);
	void MarkMonitorsChanged();
	void FlushMonitorsChanged();

	// 글자 입력 (X11Ime.cpp)
	void OpenInputMethod();
	void CloseInputMethod();
	void ReopenLostInputMethod();
	void CreateInputContext(Window::Impl* _impl);
	void SetInputContextFocus(const Window::Impl* _impl, bool _focused);
	void UpdateImePosition(Window::Impl* _impl);
	void LookupText(Window::Impl* _impl, XKeyEvent& _event);
	void ChangePreedit(Window::Impl* _impl, const XIMPreeditDrawCallbackStruct& _change);
	std::u32string DecodeUtf8(std::string_view _utf8);
}
