@echo off
cd /d "%~dp0"
title Mesin Air - pratinjau aplikasi
set PYTHONUNBUFFERED=1

echo.
echo Pratinjau aplikasi: http://127.0.0.1:8090/
echo PIN pengaturan: 2580
echo Tutup jendela ini untuk menghentikan pratinjau.
echo.

py preview\server.py
echo.
echo Pratinjau berhenti.
pause
