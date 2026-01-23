@echo off
setlocal enabledelayedexpansion

REM ========================================
REM Basilisk II GB300 FrogUI Build Script
REM For use with sf2000_multicore (Trademarked69)
REM Platform: GB300V2 (FROGGY_TYPE=GB300V2)
REM ========================================

for %%I in (.) do set FOLDER_NAME=%%~nxI

echo ========================================
echo Building %FOLDER_NAME% - Macintosh 68k Emulator for GB300 FrogUI
echo Using Trademarked69/sf2000_multicore
echo ========================================

set MULTICORE_DIR=C:\Temp_FrogUI\sf2000_multicore
set PROJECT_DIR=%~dp0

REM Convert Windows path to WSL path
set DRIVE_LETTER=%PROJECT_DIR:~0,1%
for %%a in (a b c d e f g h i j k l m n o p q r s t u v w x y z) do call set DRIVE_LETTER=%%DRIVE_LETTER:%%a=%%a%%
set PROJECT_PATH_TAIL=%PROJECT_DIR:~2,-1%
set PROJECT_PATH_TAIL=%PROJECT_PATH_TAIL:\=/%
set WSL_PROJECT_PATH=/mnt/%DRIVE_LETTER%%PROJECT_PATH_TAIL%
set WSL_MULTICORE=/mnt/c/Temp_FrogUI/sf2000_multicore

echo WSL Path: %WSL_PROJECT_PATH%
echo Multicore: %MULTICORE_DIR%

echo.
echo [1/6] Cleaning previous build...
wsl -e bash -c "cd '%WSL_PROJECT_PATH%' && find . -name '*.o' -delete 2>/dev/null; rm -f basilisk_libretro_sf2000.a core_87000000 2>/dev/null; true"

echo.
echo [2/6] Compiling Basilisk II library...
wsl -e bash -c "cd '%WSL_PROJECT_PATH%' && export PATH=/opt/mips32-mti-elf/2019.09-03-2/bin:/tmp/mips32-mti-elf/2019.09-03-2/bin:$PATH && make -f Makefile.libretro clean platform=sf2000 2>/dev/null; make -f Makefile.libretro platform=sf2000 -j4"

if %errorlevel% neq 0 (
    echo.
    echo *** COMPILATION FAILED ***
    pause
    exit /b 1
)

if not exist "%PROJECT_DIR%basilisk_libretro_sf2000.a" (
    echo.
    echo *** ERROR: basilisk_libretro_sf2000.a not created! ***
    pause
    exit /b 1
)

echo.
echo [3/6] Building multicore support files...
wsl -e bash -c "cd '%WSL_MULTICORE%' && export PATH=/opt/mips32-mti-elf/2019.09-03-2/bin:/tmp/mips32-mti-elf/2019.09-03-2/bin:$PATH && make -C libs/libretro-common 2>/dev/null || true"

echo.
echo [4/6] Copying multicore linker files (GB300V2)...
copy /Y "%MULTICORE_DIR%\linker_scripts\core.ld" "%PROJECT_DIR%" >nul
copy /Y "%MULTICORE_DIR%\linker_scripts\bisrv_GB300_V2-core.ld" "%PROJECT_DIR%" >nul
copy /Y "%MULTICORE_DIR%\libs\libretro-common\libretro-common.a" "%PROJECT_DIR%" >nul 2>nul

echo.
echo [5/6] Linking core_87000000 (GB300V2 FrogUI)...
wsl -e bash -c "cd '%WSL_PROJECT_PATH%' && chmod +x link_multicore.sh && ./link_multicore.sh GB300V2"

if %errorlevel% neq 0 (
    echo.
    echo *** LINKING FAILED ***
    pause
    exit /b 1
)

if not exist "%PROJECT_DIR%core_87000000" (
    echo.
    echo *** ERROR: core_87000000 not created! ***
    pause
    exit /b 1
)

echo.
echo [6/6] Done!

echo.
echo ========================================
echo BUILD SUCCESSFUL!
echo ========================================
echo.
echo Platform: GB300 V2 FrogUI (Trademarked69 multicore)
echo FROGGY_TYPE: GB300V2
echo.
echo Output: %PROJECT_DIR%core_87000000
for %%A in ("%PROJECT_DIR%core_87000000") do echo Size: %%~zA bytes
echo.
echo To deploy: copy core_87000000 to SD:\cores\macintosh\
echo Required: mac.rom in SD:\bios\
echo.
pause
