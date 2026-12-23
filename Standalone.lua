workspace "Liminal"
    architecture "x64"
    configurations { "Debug", "Release" }
    startproject "LiminalSample"

    filter "system:macosx"
        architecture "universal"    -- 빌드하는 맥의 CPU에 맞춤 (Apple Silicon 또는 Intel)
    filter {}

include "premake5.lua"
include "Samples/Basic"
include "Tests"
