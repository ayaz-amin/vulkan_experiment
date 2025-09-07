@echo off

mkdir debug
pushd debug

set SRC=../src/*.c
set SRCPP=../src/*.cpp
set VKINC=C:\VulkanSDK\1.4.321.1\Include
set VKLIB=C:\VulkanSDK\1.4.321.1\Lib\vulkan-1.lib
set SDLINC=../inc/
set SDLLIB=../lib/SDL3/x64/SDL3.lib ../lib/SDL3_image/x64/SDL3_image.lib
set CLLIBS=kernel32.lib user32.lib

cl /I%VKINC% /I%SDLINC% %SRC% %SRCPP% %CLLIBS% %SDLLIB% %VKLIB% /link /SUBSYSTEM:CONSOLE /OUT:main.exe

popd
