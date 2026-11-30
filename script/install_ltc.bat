@echo off
rem ============================================================
rem  install_ltc.bat
rem  Clone Linearly-Transformed-Cosine (headers + shaders, no build)
rem  into vendor/Linearly-Transformed-Cosine. Nothing is copied into
rem  vendor/dist - include the vendored directory directly.
rem  Requires: git.
rem
rem  Usage:
rem    install_ltc.bat                                 clone the default branch (master)
rem    install_ltc.bat <branch-or-tag>                 clone a specific branch/tag
rem    install_ltc.bat master -f                       overwrite an existing vendor dir
rem    install_ltc.bat -proxy http://127.0.0.1:7890    clone through an HTTP/HTTPS proxy
rem
rem  Proxy can also be set with the LTC_PROXY environment variable.
rem ============================================================
setlocal EnableExtensions

rem Capture the script path before parsing: SHIFT also shifts %0
set "SCRIPT_DIR=%~dp0"

set "LTC_REF="
set "LTC_PROXY="
set "FORCE=0"

:parse_args
if "%~1"=="" goto :args_parsed
if /i "%~1"=="-f" (
    set "FORCE=1"
    shift
    goto :parse_args
)
if /i "%~1"=="--force" (
    set "FORCE=1"
    shift
    goto :parse_args
)
if /i "%~1"=="-proxy" goto :parse_proxy
if /i "%~1"=="--proxy" goto :parse_proxy
set "LTC_REF=%~1"
shift
goto :parse_args

:parse_proxy
shift
if "%~1"=="" (
    echo [ltc] ERROR: -proxy requires an address, e.g. -proxy http://127.0.0.1:7890
    exit /b 1
)
set "LTC_PROXY=%~1"
shift
goto :parse_args

:args_parsed
if "%LTC_REF%"=="" set "LTC_REF=master"

rem Repo root (this script lives in <repo>/script)
for %%I in ("%SCRIPT_DIR%..") do set "REPO_ROOT=%%~fI"

set "VENDOR_DIR=%REPO_ROOT%\vendor"
set "LTC_DIR=%VENDOR_DIR%\Linearly-Transformed-Cosine"
set "REPO_URL=https://github.com/HanetakaChou/Linearly-Transformed-Cosine.git"

echo [ltc] ref     : %LTC_REF%
if defined LTC_PROXY (
    echo [ltc] proxy   : %LTC_PROXY%
) else (
    echo [ltc] proxy   : not set - use -proxy or the HTTPS_PROXY env var
)
echo [ltc] url     : %REPO_URL%
echo [ltc] target  : %LTC_DIR%

rem Check required tools
where git >nul 2>nul
if errorlevel 1 (
    echo [ltc] ERROR: git not found - install Git or add it to PATH
    exit /b 1
)

rem Handle an existing target directory
if exist "%LTC_DIR%" (
    if "%FORCE%"=="1" (
        echo [ltc] removing existing directory...
        rmdir /s /q "%LTC_DIR%"
        if exist "%LTC_DIR%" (
            echo [ltc] ERROR: failed to remove %LTC_DIR%
            exit /b 1
        )
    ) else (
        echo [ltc] directory already exists: %LTC_DIR%
        echo [ltc] use -f to reinstall, or delete it manually
        exit /b 1
    )
)

rem Temp dir sits next to vendor/ so the final move is a same-volume rename
if not exist "%VENDOR_DIR%" mkdir "%VENDOR_DIR%"
set "TMP_DIR=%VENDOR_DIR%\.install_ltc_%RANDOM%%RANDOM%"
mkdir "%TMP_DIR%"
if errorlevel 1 (
    echo [ltc] ERROR: cannot create temp dir %TMP_DIR%
    exit /b 1
)

echo [ltc] cloning...
if defined LTC_PROXY (
    git -c "http.proxy=%LTC_PROXY%" clone --depth 1 --single-branch --branch "%LTC_REF%" "%REPO_URL%" "%TMP_DIR%\repo"
) else (
    git clone --depth 1 --single-branch --branch "%LTC_REF%" "%REPO_URL%" "%TMP_DIR%\repo"
)
if errorlevel 1 goto :fail_clone

rem Vendored sources are a plain snapshot: drop git metadata
if exist "%TMP_DIR%\repo\.git" rmdir /s /q "%TMP_DIR%\repo\.git"

rem Move into place
move "%TMP_DIR%\repo" "%LTC_DIR%" >nul
if errorlevel 1 goto :fail_move

if not exist "%LTC_DIR%\include\*.h" goto :fail_verify
if not exist "%LTC_DIR%\shaders" goto :fail_verify

echo.
echo [ltc] installed
echo [ltc] sources : %LTC_DIR%
echo [ltc] headers : include\*.h
echo [ltc] shaders : shaders\
echo [ltc] note    : not copied to vendor/dist - point include/shader paths at the vendor dir
set "RESULT=0"
goto :cleanup

:fail_clone
echo [ltc] ERROR: clone failed - check network or ref "%LTC_REF%"
echo [ltc] hint: behind a proxy? try -proxy http://127.0.0.1:7890
set "RESULT=1"
goto :cleanup

:fail_move
echo [ltc] ERROR: could not move files to %LTC_DIR%
set "RESULT=1"
goto :cleanup

:fail_verify
echo [ltc] ERROR: incomplete clone - include\*.h or shaders\ missing
rmdir /s /q "%LTC_DIR%"
set "RESULT=1"
goto :cleanup

:cleanup
if exist "%TMP_DIR%" rmdir /s /q "%TMP_DIR%"
endlocal & exit /b %RESULT%
