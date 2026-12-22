// 사용법
//   Liminal.Tests.exe            모든 테스트 실행
//   Liminal.Tests.exe Text.      이름에 "Text."가 들어간 테스트만 실행
#include "TestFramework.h"

#include <Liminal/Liminal.h>

int main(int _argc, char** _argv)
{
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
