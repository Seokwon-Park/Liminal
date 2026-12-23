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
		"Source/*.mm",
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
		removefiles { "Source/Win32*" }

	filter "not system:linux"
		removefiles { "Source/X11*" }

	filter "not system:macosx"
		removefiles { "Source/Cocoa*" }

	filter "system:macosx"
		systemversion "11.0"
		buildoptions { "-fobjc-arc" }                       -- 라이브러리와 같아야 Impl의 모양이 같음
		links { "Cocoa.framework", "QuartzCore.framework" }

	filter "system:linux"
		links { "X11", "Xrandr", "Xi", "Xcursor", "pthread" }    -- gmake는 정적 라이브러리의 links를 넘겨주지 않음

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
