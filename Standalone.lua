workspace "Liminal"
    architecture "x64"
    configurations { "Debug", "Release" }
    startproject "LiminalSample"

    filter "system:macosx"
        architecture "universal"    -- 빌드하는 맥의 CPU에 맞춤 (Apple Silicon 또는 Intel)
    filter {}

include "premake5.lua"
include "Samples/Basic"
if os.istarget("windows") then
    include "Samples/TitleBar"      -- 그리기에 GDI를 사용
end
include "Tests"
