@echo off
chcp 65001 >nul
net session >nul 2>&1
if %errorlevel% neq 0 (
  powershell -NoProfile -Command "Start-Process -FilePath %~f0 -Verb RunAs"
  exit /b
)
cd /d "%~dp0"
set "DEST=%CommonProgramFiles%\VST3"
if not exist "%DEST%" mkdir "%DEST%"
if exist "%DEST%\TubeSampler.vst3" rmdir /s /q "%DEST%\TubeSampler.vst3"
if exist "%DEST%\TubeSampler.vst3" (
  echo FL Studio acik oldugu icin eski surum silinemedi. FL Studio yu kapatip tekrar dene.
  pause
  exit /b
)
xcopy "TubeSampler.vst3" "%DEST%\TubeSampler.vst3\" /E /I /Y /Q >nul
echo.
echo Kuruldu: %DEST%\TubeSampler.vst3
echo.
echo FL Studio: Options ^> Manage plugins ^> Find installed plugins
echo Sonra mixer da Master a ya da bos bir insert e TubeSampler ekle.
echo.
pause
