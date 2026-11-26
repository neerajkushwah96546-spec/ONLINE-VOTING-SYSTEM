@echo off
setlocal
cd /d "%~dp0"
if not exist "build\voting_server.exe" (
  echo Server binary not found. Build the project first.
  exit /b 1
)
echo Online Voting System: http://127.0.0.1:8080/login.html
echo Admin page: http://127.0.0.1:8080/admin.html
echo Keep this window open while using the website. Press Ctrl+C to stop it.
build\voting_server.exe
