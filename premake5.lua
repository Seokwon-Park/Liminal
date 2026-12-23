-- Liminal 라이브러리 프로젝트
-- 단독 빌드: Standalone.lua (GenProjects.bat)
-- 엔진에서 사용: include "../Liminal" 후 links { "Liminal" }, includedirs { "../Liminal/Include" }
project "Liminal"
	kind "StaticLib"
	language "C++"
	cppdialect "C++20"
	staticruntime "off"
	characterset "Unicode"               -- UNICODE/_UNICODE 정의 (W 계열 API)

	-- 어느 워크스페이스에서 include 되어도 Liminal/Build 아래에 출력
	targetdir "Build/Bin/%{cfg.buildcfg}/%{prj.name}"
	objdir    "Build/Intermediate/%{cfg.buildcfg}/%{prj.name}"

    files
    {
        "Include/**.h",
        "Source/*.h",
        "Source/Common/**.h",
        "Source/Common/**.cpp",
    }

	includedirs
	{
		"Include",
		"Source",
	}

	warnings "Extra"

	-- OS마다 해당 구현 폴더만 빌드에 포함
	filter "system:windows"
		systemversion "latest"
		files
		{
			"Source/Win32/**.h",
			"Source/Win32/**.cpp",
		}
		defines
		{
			"LM_PLATFORM_WIN32",
			"WIN32_LEAN_AND_MEAN",
			"NOMINMAX",
		}
		-- 시스템 lib(user32 등)은 Source/Win32/Win32Platform.cpp의 #pragma comment(lib)로 링크
		-- (StaticLib에 links를 쓰면 import lib이 Liminal.lib에 병합되어 LNK4006 발생)

	filter "system:macosx"
		files
		{
			"Source/Cocoa/**.h",
			"Source/Cocoa/**.mm",        -- Objective-C++
			"Source/Cocoa/**.cpp", 
		}
		defines { "LM_PLATFORM_COCOA" }
		systemversion "11.0"             -- 지원하는 가장 낮은 macOS
		buildoptions { "-fobjc-arc" }    -- Objective-C 객체를 컴파일러가 해제
		links
		{
			"Cocoa.framework",
			"QuartzCore.framework",      -- CAMetalLayer
			"IOKit.framework",
		}

	filter "system:linux"
		pic "On"                         -- 공유 라이브러리에 링크될 경우 대비
		files
		{
			"Source/X11/**.h",
			"Source/X11/**.cpp",
		}
		defines { "LM_PLATFORM_X11" }
		links 
		{
			"X11", 
			"Xrandr", 
			"Xi", 
			"Xcursor", 
			"dl",
			"pthread"
		}

	filter "action:vs*"
		multiprocessorcompile "On"
		conformancemode "On"
		buildoptions { "/utf-8", "/Zc:__cplusplus", "/Zc:preprocessor" }   -- 한글 주석/문자열 대비 /utf-8

	filter "configurations:Debug"
		defines { "LM_DEBUG" }
		runtime "Debug"
		symbols "On"

	filter "configurations:Release"
		defines { "LM_RELEASE", "NDEBUG" }
		runtime "Release"
		optimize "On"
		symbols "On"

	filter {}
