@echo off
setlocal

rem build.bat - Build TrayNeo plugin (x86 and x64 Release)

set "REPO_ROOT=%~dp0"
set "REPO_ROOT=%REPO_ROOT:~0,-1%"

rem Find vswhere
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" (
    echo Error: vswhere not found. Is Visual Studio installed?
    exit /b 1
)

rem Resolve MSBuild without creating a shared file in TEMP.
set "MSBUILD="
for /f "usebackq delims=" %%I in (`call "%VSWHERE%" -latest -find "MSBuild\**\Bin\MSBuild.exe"`) do if not defined MSBUILD set "MSBUILD=%%I"

if not defined MSBUILD (
    echo Error: MSBuild not found
    exit /b 1
)
echo MSBuild: %MSBUILD%

set "VCPROJ=%REPO_ROOT%\src\TrayNeo.vcxproj"

rem Both architectures use the native reader for per-interface accounting.
set "LOCAL_READER=false"
if /i "%~1"=="local" set "LOCAL_READER=true"
"%MSBUILD%" "%REPO_ROOT%\src\NetworkReader.vcxproj" /nologo /t:Build /p:Configuration=Release /p:Platform=x64 /p:TrayNeoLocal=%LOCAL_READER% /m /v:minimal
if errorlevel 1 exit /b 1

rem "build.bat local" makes incremental builds without compiler or linker PDBs.
if /i "%~1"=="local" (
    for %%P in (Win32 x64) do (
        echo Building local Release for %%P
        "%MSBUILD%" "%VCPROJ%" /nologo /t:Build /p:Configuration=Release /p:Platform=%%P /p:TrayNeoLocal=true /m /v:minimal
        if errorlevel 1 exit /b 1
    )
    copy /y "%REPO_ROOT%\Bin\local\Win32\plugins\TrayNeoNet-x64.exe" "%REPO_ROOT%\Bin\local\x64\plugins\TrayNeoNet-x64.exe" >nul
    if errorlevel 1 exit /b 1
    exit /b 0
)

rem Build Win32 Release
echo.
echo ========== Build Win32 Release ==========
"%MSBUILD%" "%VCPROJ%" /t:Rebuild /p:Configuration=Release /p:Platform=Win32 /p:SolutionDir="%REPO_ROOT%\\" /m /v:minimal
if errorlevel 1 (
    echo Build failed: Win32 Release
    exit /b 1
)
echo Build OK: Win32 Release

rem Build x64 Release
echo.
echo ========== Build x64 Release ==========
"%MSBUILD%" "%VCPROJ%" /t:Rebuild /p:Configuration=Release /p:Platform=x64 /p:SolutionDir="%REPO_ROOT%\\" /m /v:minimal
if errorlevel 1 (
    echo Build failed: x64 Release
    exit /b 1
)
copy /y "%REPO_ROOT%\Bin\Release\plugins\TrayNeoNet-x64.exe" "%REPO_ROOT%\Bin\x64\Release\plugins\TrayNeoNet-x64.exe" >nul
if errorlevel 1 exit /b 1
echo Build OK: x64 Release

echo.
echo All builds complete
echo Output:
echo   x86: %REPO_ROOT%\Bin\Release\plugins\
echo   x64: %REPO_ROOT%\Bin\x64\Release\plugins\
exit /b 0
