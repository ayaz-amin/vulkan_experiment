@echo off

set GLSLC=C:\VulkanSDK\1.4.321.1\Bin\glslc.exe

for %%f in (shaders\*) do (
	 GLSLC %%f -o compiled\%%~nxf.spv
)