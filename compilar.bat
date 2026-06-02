@echo off
cd /d "%~dp0"
gcc -Wall -Wextra -std=c99 -o simulador.exe main.c
if %ERRORLEVEL% equ 0 (
    echo.
    echo Compilado com sucesso: simulador.exe
) else (
    echo.
    echo Erro na compilacao. Instale o compilador com:
    echo   winget install BrechtSanders.WinLibs.POSIX.UCRT
    echo Depois feche e abra o terminal novamente.
)
pause
