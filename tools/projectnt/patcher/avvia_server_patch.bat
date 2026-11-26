@echo off
rem Project NT: server delle patch per il patcher (rpatchur).
rem Rende disponibile C:\ProjectNT\PatchServer agli amici, sull'indirizzo Radmin, porta 8090.
rem Va lasciato aperto mentre gli amici giocano (come runserver.bat). Per chiuderlo: Ctrl+C.
title Project NT - server delle patch
python -m http.server 8090 --bind 26.56.177.219 --directory C:\ProjectNT\PatchServer
pause
