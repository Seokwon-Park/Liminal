-- 제목줄을 직접 그리는 창. Windows 전용
project "LiminalTitleBar"
    kind "ConsoleApp"
    language "C++"
    cppdialect "C++20"
    staticruntime "off"
    systemversion "latest"
    defines { "WIN32_LEAN_AND_MEAN", "NOMINMAX" }

    targetdir "%{wks.location}/Build/Bin/%{cfg.buildcfg}/%{prj.name}"
    objdir    "%{wks.location}/Build/Intermediate/%{cfg.buildcfg}/%{prj.name}"

    files       { "Source/**.h", "Source/**.cpp" }
    includedirs { "../../Include" }
    links       { "Liminal" }

    filter "toolset:msc*"
        buildoptions { "/utf-8" }

    filter "configurations:Debug"
        runtime "Debug"
        symbols "On"

    filter "configurations:Release"
        runtime "Release"
        optimize "On"

    filter {}
