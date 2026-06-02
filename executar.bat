@echo off
cd /d "%~dp0"
if not exist simulador.exe (
    echo simulador.exe nao encontrado. Execute compilar.bat primeiro.
    pause
    exit /b 1
)
simulador.exe
