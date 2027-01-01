return { main = { shell = 'cmd.exe /d /c set "NO_COLOR=" && if defined NO_COLOR (exit /b 41) else (exit /b 37)' } }
