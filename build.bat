@echo off
REM build.bat - Windows build script for ConcurrentCache C++

echo Building ConcurrentCache C++ implementation...
echo.

set CXX=g++
set CXXFLAGS=-std=c++14 -O2 -Wall

REM Check if g++ is available
where /q g++
if errorlevel 1 (
    echo ERROR: g++ not found in PATH
    echo Please install MinGW-w64 or MSYS2 with g++
    exit /b 1
)

echo Compiling basic_test...
%CXX% %CXXFLAGS% -o basic_test.exe basic_test.cpp
if errorlevel 1 (
    echo ERROR: Failed to compile basic_test
    exit /b 1
)

echo Compiling benchmark...
%CXX% %CXXFLAGS% -o benchmark.exe benchmark.cpp
if errorlevel 1 (
    echo ERROR: Failed to compile benchmark
    exit /b 1
)

echo Compiling example_usage...
%CXX% %CXXFLAGS% -o example_usage.exe example_usage.cpp
if errorlevel 1 (
    echo ERROR: Failed to compile example_usage
    exit /b 1
)

echo.
echo Build complete! Executables created:
echo   - basic_test.exe
echo   - benchmark.exe
echo   - example_usage.exe
echo.
echo Run "basic_test.exe" to verify the implementation
echo Run "benchmark.exe" to measure performance
echo Run "example_usage.exe" to see usage examples
