@echo off
rem ============================================================
rem  install_cxxopts.bat
rem  Download cxxopts sources (header-only) and extract them into
rem  vendor/cxxopts, then copy include/cxxopts.hpp into
rem  vendor/dist/include (use it as: #include <cxxopts.hpp>).
rem  Requires: curl (built into Windows 10+), 7-Zip.
rem
rem  Usage:
rem    install_cxxopts.bat                              install default version 3.3.1
rem    install_cxxopts.bat 3.3.1                        install a specific version/tag
rem    install_cxxopts.bat 3.3.1 -f                     overwrite existing vendor/cxxopts
rem    install_cxxopts.bat -proxy http://127.0.0.1:7890  download through an HTTP/HTTPS proxy
rem
rem  Proxy can also be set with the CXXOPTS_PROXY environment variable.
rem ============================================================
setlocal EnableExtensions

rem Capture the script path before parsing: SHIFT also shifts %0
set "SCRIPT_DIR=%~dp0"

set "CXXOPTS_VERSION="
set "CXXOPTS_PROXY="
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
set "CXXOPTS_VERSION=%~1"
shift
goto :parse_args

:parse_proxy
shift
if "%~1"=="" (
    echo [cxxopts] ERROR: -proxy requires an address, e.g. -proxy http://127.0.0.1:7890
    exit /b 1
)
set "CXXOPTS_PROXY=%~1"
shift
goto :parse_args

:args_parsed
if "%CXXOPTS_VERSION%"=="" set "CXXOPTS_VERSION=3.3.1"
rem Accept both "3.3.1" and "v3.3.1"
if /i "%CXXOPTS_VERSION:~0,1%"=="v" set "CXXOPTS_VERSION=%CXXOPTS_VERSION:~1%"
if "%CXXOPTS_VERSION%"=="" (
    echo [cxxopts] ERROR: empty version
    exit /b 1
)
set "CXXOPTS_TAG=v%CXXOPTS_VERSION%"

rem Repo root (this script lives in <repo>/script)
for %%I in ("%SCRIPT_DIR%..") do set "REPO_ROOT=%%~fI"

set "VENDOR_DIR=%REPO_ROOT%\vendor"
set "CXXOPTS_DIR=%VENDOR_DIR%\cxxopts"
set "ARCHIVE_URL=https://github.com/jarro2783/cxxopts/archive/refs/tags/%CXXOPTS_TAG%.zip"
set "DIST_INCLUDE_DIR=%VENDOR_DIR%\dist\include"

echo [cxxopts] version : %CXXOPTS_TAG%
if defined CXXOPTS_PROXY (
    echo [cxxopts] proxy   : %CXXOPTS_PROXY%
) else (
    echo [cxxopts] proxy   : not set - use -proxy or the HTTPS_PROXY env var
)
echo [cxxopts] url     : %ARCHIVE_URL%
echo [cxxopts] target  : %CXXOPTS_DIR%

rem Check required tools
where curl >nul 2>nul
if errorlevel 1 (
    echo [cxxopts] ERROR: curl not found
    exit /b 1
)

rem Locate 7-Zip (PATH or common install location)
set "SEVENZIP="
where 7z.exe >nul 2>nul
if not errorlevel 1 set "SEVENZIP=7z.exe"
if not defined SEVENZIP if exist "%ProgramFiles%\7-Zip\7z.exe" set "SEVENZIP=%ProgramFiles%\7-Zip\7z.exe"
if not defined SEVENZIP if exist "%ProgramW6432%\7-Zip\7z.exe" set "SEVENZIP=%ProgramW6432%\7-Zip\7z.exe"
if not defined SEVENZIP (
    echo [cxxopts] ERROR: 7z not found - install 7-Zip or add it to PATH
    exit /b 1
)

rem Handle an existing target directory
if exist "%CXXOPTS_DIR%" (
    if "%FORCE%"=="1" (
        echo [cxxopts] removing existing directory...
        rmdir /s /q "%CXXOPTS_DIR%"
        if exist "%CXXOPTS_DIR%" (
            echo [cxxopts] ERROR: failed to remove %CXXOPTS_DIR%
            exit /b 1
        )
    ) else (
        echo [cxxopts] directory already exists: %CXXOPTS_DIR%
        echo [cxxopts] use -f to reinstall, or delete it manually
        exit /b 1
    )
)

rem Temp dir sits next to vendor/ so the final move is a same-volume rename
if not exist "%VENDOR_DIR%" mkdir "%VENDOR_DIR%"
set "TMP_DIR=%VENDOR_DIR%\.install_cxxopts_%RANDOM%%RANDOM%"
mkdir "%TMP_DIR%"
if errorlevel 1 (
    echo [cxxopts] ERROR: cannot create temp dir %TMP_DIR%
    exit /b 1
)

echo [cxxopts] downloading...
if defined CXXOPTS_PROXY (
    curl -L --fail --retry 3 --retry-all-errors --connect-timeout 15 -x "%CXXOPTS_PROXY%" -# -o "%TMP_DIR%\cxxopts.zip" "%ARCHIVE_URL%"
) else (
    curl -L --fail --retry 3 --retry-all-errors --connect-timeout 15 -# -o "%TMP_DIR%\cxxopts.zip" "%ARCHIVE_URL%"
)
if errorlevel 1 goto :fail_download

echo [cxxopts] extracting...
mkdir "%TMP_DIR%\extract"
"%SEVENZIP%" x -y -bso0 -bsp0 -o"%TMP_DIR%\extract" "%TMP_DIR%\cxxopts.zip"
rem 7z exit codes: 0 = OK, 1 = warning (still usable), 2 and above = failure
if errorlevel 2 goto :fail_extract

rem The GitHub archive contains a single top-level dir (cxxopts-<version>/)
set "SRC_DIR="
for /d %%D in ("%TMP_DIR%\extract\*") do if not defined SRC_DIR set "SRC_DIR=%%~fD"
if not defined SRC_DIR goto :fail_extract

rem Move into place
move "%SRC_DIR%" "%CXXOPTS_DIR%" >nul
if errorlevel 1 goto :fail_move

if not exist "%CXXOPTS_DIR%\include\cxxopts.hpp" goto :fail_verify

rem Copy the public header to vendor/dist/include (include path: vendor/dist/include)
if not exist "%DIST_INCLUDE_DIR%" mkdir "%DIST_INCLUDE_DIR%"
echo [cxxopts] copying header to %DIST_INCLUDE_DIR%...
copy /y "%CXXOPTS_DIR%\include\cxxopts.hpp" "%DIST_INCLUDE_DIR%\cxxopts.hpp" >nul
if errorlevel 1 goto :fail_copy

echo.
echo [cxxopts] installed
echo [cxxopts] sources : %CXXOPTS_DIR%
echo [cxxopts] header  : include\cxxopts.hpp
echo [cxxopts] dist    : %DIST_INCLUDE_DIR%\cxxopts.hpp
set "RESULT=0"
goto :cleanup

:fail_download
echo [cxxopts] ERROR: download failed - check network or tag "%CXXOPTS_TAG%"
echo [cxxopts] hint: behind a proxy? try -proxy http://127.0.0.1:7890
set "RESULT=1"
goto :cleanup

:fail_extract
echo [cxxopts] ERROR: extraction failed
set "RESULT=1"
goto :cleanup

:fail_move
echo [cxxopts] ERROR: could not move files to %CXXOPTS_DIR%
set "RESULT=1"
goto :cleanup

:fail_verify
echo [cxxopts] ERROR: incomplete install - include\cxxopts.hpp missing
rmdir /s /q "%CXXOPTS_DIR%"
set "RESULT=1"
goto :cleanup

:fail_copy
echo [cxxopts] ERROR: failed to copy header to %DIST_INCLUDE_DIR%
set "RESULT=1"
goto :cleanup

:cleanup
if exist "%TMP_DIR%" rmdir /s /q "%TMP_DIR%"
endlocal & exit /b %RESULT%
