@echo off
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
for %%f in (%*) do (
  echo === %%f
  cl /nologo /std:c++20 /Zs /W4 /EHsc %%f
)
