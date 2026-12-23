@echo off
REM @Author      ：幸运锦鲤
REM @Time        : 2026-12-05
REM @version     : bat
REM @Update time : 2026-12-21
REM @Description : Windows ZIP 绿色版升级脚本：解压新包并覆盖到程序目录








setlocal

if "%~1"=="" (
    echo Error: Please provide the program directory path as the first parameter.
    exit /b 1
)
if "%~2"=="" (
    echo Error: Please provide the ZIP file path as the second parameter.
    exit /b 1
)

set "program_dir=%~1"
set "zip_file=%~2"
if "%~3"=="" (
    set "unzip_exe=%~dp0unzip.exe"
) else (
    set "unzip_exe=%~3"
)
set "temp_dir=%program_dir%\unzip_temp"

if exist "%temp_dir%" (
    rmdir /s /q "%temp_dir%"
)


mkdir "%temp_dir%"


"%unzip_exe%" -o "%zip_file%" -d "%temp_dir%" >nul 2>&1
if errorlevel 1 (
    echo Error: Failed to extract "%zip_file%"
    rmdir /s /q "%temp_dir%"
    exit /b 1
)


xcopy /y /e /i "%temp_dir%\*" "%program_dir%" >nul
if errorlevel 1 (
    echo Error: Failed to copy files to "%program_dir%"
    rmdir /s /q "%temp_dir%"
    exit /b 1
)


rmdir /s /q "%temp_dir%"

echo Operation completed.
endlocal
exit /b 0
