@echo off
cd /d "%~dp0"
title Mesin Air - server laporan
set PYTHONUNBUFFERED=1

echo.
echo Situs laporan: http://127.0.0.1:8080/
echo PIN operator: 2580
echo Tutup jendela ini untuk menghentikan server.
echo.

py website\server.py
echo.
echo Server berhenti.
pause
