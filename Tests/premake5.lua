-- 창에 메시지를 직접 보내고 나오는 이벤트를 검사
project "Liminal.Tests"
	kind "ConsoleApp"
	language "C++"
	cppdialect "C++20"
	staticruntime "off"
	characterset "Unicode"

	targetdir "%{wks.location}/Build/Bin/%{cfg.buildcfg}/%{prj.name}"
	objdir    "%{wks.location}/Build/Intermediate/%{cfg.buildcfg}/%{prj.name}"

	files
	{
		"Source/*.h",
		"Source/*.cpp",
	}

	includedirs
	{
		"../Include",
		"../Source",    -- 이벤트 큐와 키맵은 내부 함수로 검사
	}

	links { "Liminal" }

	warnings "Extra"

	filter "system:windows"
		systemversion "latest"
		defines { "WIN32_LEAN_AND_MEAN", "NOMINMAX" }

	filter "not system:windows"
		removefiles { "Source/Win32*.cpp" }

	filter "action:vs*"
		conformancemode "On"
		buildoptions { "/utf-8", "/Zc:__cplusplus", "/Zc:preprocessor" }

	filter "configurations:Debug"
		runtime "Debug"
		symbols "On"

	filter "configurations:Release"
		runtime "Release"
		optimize "On"

	filter {}
