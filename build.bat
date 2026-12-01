@echo off
setlocal
if exist "C:\msys64\ucrt64\bin\gcc.exe" set "PATH=C:\msys64\ucrt64\bin;%PATH%"
set CC=gcc

echo Compiling Invoice Management System (Pure C11)...
"%CC%" -std=c11 -Wall -Wextra -Werror -O2 -Iinclude src\utils.c src\security.c src\ds.c src\calc.c src\storage.c src\pdf.c src\ui.c src\main.c -o ims.exe
if errorlevel 1 exit /b 1

echo Compiling Test Suite...
"%CC%" -std=c11 -Wall -Wextra -Werror -O2 -Iinclude src\utils.c src\security.c src\ds.c src\calc.c src\storage.c src\pdf.c tests\test_ims.c -o test_ims.exe
if errorlevel 1 exit /b 1

echo Running Automated Tests...
test_ims.exe
if errorlevel 1 exit /b 1

echo Build & Tests succeeded! Run ims.exe to start.
