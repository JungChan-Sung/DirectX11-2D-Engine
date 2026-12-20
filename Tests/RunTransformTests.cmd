@echo off
setlocal
rem Run from an x64 Native Tools Command Prompt for Visual Studio.
where cl.exe >nul 2>&1 || (echo Open an x64 Native Tools Command Prompt first. & exit /b 1)
pushd "%~dp0.." || exit /b 1
set "buildDir=%TEMP%\DirectX11-TransformTests-%RANDOM%-%RANDOM%"
mkdir "%buildDir%" || (popd & exit /b 1)

cl.exe /nologo /std:c++20 /EHsc /MD /DNDEBUG /DUNICODE /D_UNICODE /DNOMINMAX /FIvector /I. ^
    /Fo"%buildDir%\\" /Fe"%buildDir%\TransformTests.exe" ^
    Tests\TransformTests.cpp ^
    Engine\GameObject\Component\Transform.cpp Engine\GameObject\Component\Component.cpp ^
    Engine\GameObject\GameObject.cpp CommonUtility\Utility\DirectXMathExtend.cpp ^
    CommonUtility\Utility\ConfigParser.cpp CommonUtility\Utility\StringUtility.cpp ^
    CommonUtility\Log\Log.cpp /link user32.lib comsuppw.lib oleaut32.lib
if errorlevel 1 goto done

"%buildDir%\TransformTests.exe"
:done
set "result=%errorlevel%"
popd
if "%result%"=="0" echo Transform checks completed.
endlocal & exit /b %result%
