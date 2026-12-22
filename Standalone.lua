workspace "Liminal"
    architecture "x64"
    configurations { "Debug", "Release" }
    startproject "LiminalSample"

include "premake5.lua"
include "Samples/Basic"
include "Tests"
