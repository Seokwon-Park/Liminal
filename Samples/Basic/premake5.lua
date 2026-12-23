project "LiminalSample"
    kind "ConsoleApp"
    language "C++"
    cppdialect "C++20"
    staticruntime "off"

    targetdir "%{wks.location}/Build/Bin/%{cfg.buildcfg}/%{prj.name}"
    objdir    "%{wks.location}/Build/Intermediate/%{cfg.buildcfg}/%{prj.name}"

    files       { "Source/**.h", "Source/**.cpp" }
    includedirs { "../../Include" }     -- 이 파일 기준 상대 경로. wks.location을 쓰면 엔진 솔루션에서 깨진다
    links       { "Liminal" }

    filter "toolset:msc*"
        buildoptions { "/utf-8" }

    filter "system:windows"
        systemversion "latest"

    filter "system:macosx"
        systemversion "11.0"
        links { "Cocoa.framework", "QuartzCore.framework" }

    filter "system:linux"
        links { "X11", "Xrandr", "Xi", "Xcursor" }     -- gmake는 정적 라이브러리의 links를 넘겨주지 않음

    filter "configurations:Debug"
        runtime "Debug"
        symbols "On"

    filter "configurations:Release"
        runtime "Release"
        optimize "On"

    filter {} 