#!/bin/bash
# wb_test.sh with pictures drawn by the processor, so the graphics card stays free. Usage: wb_test_cpu.sh builder|play|... [extra args]
# Slow: the whole builder takes about 40 minutes. The settings below are what the processor can draw; TSR and full lighting fail.
# WB_RES="1280 720" for another size, WB_FRAMES=<n> frames before a picture, WB_3D=<n> percent of the size of the 3D view.
cd "$(dirname "$0")" || exit 1
export WB_EDITOR=${WB_EDITOR--Win64-DebugGame}
export WB_RHI="-warp -RenderOffscreen -dpcvars=r.AntiAliasingMethod=1,r.DynamicGlobalIlluminationMethod=0,r.ReflectionMethod=0,r.MotionBlurQuality=0,r.ScreenPercentage=${WB_3D:-40},r.Shadow.Virtual.Enable=0,r.Shadow.MaxResolution=1024,r.Shadow.CSM.MaxCascades=1,r.VolumetricFog=0,r.VolumetricCloud=0,r.AmbientOcclusionLevels=0,r.BloomQuality=0,r.DepthOfFieldQuality=0,r.SSR.Quality=0,r.Nanite.MaxPixelsPerEdge=4,r.LocalExposure=0,foliage.DensityScale=0.3,grass.DensityScale=0.3"
TEST=${1:?builder, play, mission, lose, losehq or menu}; shift
nice -n 15 bash wb_test.sh editor "$TEST" "${WB_THEME:-Highlands}" -RTSWorldBuilderTestFrames="${WB_FRAMES:-12}" "$@"
