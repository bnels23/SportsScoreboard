@echo off
setlocal
where pyw >nul 2>&1
if not errorlevel 1 (
  start "" pyw -3 "%~dp0simulator\matrix_sim.py" %*
  exit /b
)
python "%~dp0simulator\matrix_sim.py" %*
if errorlevel 1 pause
