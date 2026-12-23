// 사용법. Linux에서는 쓰던 화면을 건드리지 않도록 xvfb-run으로 실행 (GenProjects.sh 참고)
// macOS에는 화면을 분리할 방법이 없어 테스트 창이 잠깐 보이고 포커스를 가져감
//   Liminal.Tests.exe            모든 테스트 실행
//   Liminal.Tests.exe Text.      이름에 "Text."가 들어간 테스트만 실행
#include "TestFramework.h"

#include <Liminal/Liminal.h>

#ifdef _WIN32
#include <Windows.h>

// 화면과 클립보드가 분리된 공간으로 옮겨서 실행
// 테스트 창이 쓰던 창의 포커스를 빼앗거나 클립보드를 덮어쓰지 않음
static bool EnterPrivateDesktop()
{
	const HWINSTA station = CreateWindowStationW(nullptr, 0, WINSTA_ALL_ACCESS, nullptr);
	if (station == nullptr || !SetProcessWindowStation(station))
	{
		return false;
	}

	const HDESK desktop = CreateDesktopW(L"LiminalTests", nullptr, nullptr, 0, GENERIC_ALL, nullptr);
	return desktop != nullptr && SetThreadDesktop(desktop);
}
#endif

int main(int _argc, char** _argv)
{
#ifdef _WIN32
	if (!EnterPrivateDesktop())
	{
		std::fprintf(stderr, "EnterPrivateDesktop failed (%lu)\n", GetLastError());
		return 1;
	}
#endif

	if (!Liminal::Initialize())
	{
		std::fprintf(stderr, "Liminal::Initialize failed\n");
		return 1;
	}

	const char* filter = (_argc > 1) ? _argv[1] : nullptr;
	const int result = Liminal::Test::RunAllTests(filter);

	Liminal::Shutdown();
	return result;
}
