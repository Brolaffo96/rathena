@echo off
rem Project NT: server delle patch per il patcher (rpatchur).
rem Rende disponibile C:\ProjectNT\PatchServer agli amici, sull'indirizzo Radmin, porta 8090.
rem Va lasciato aperto mentre gli amici giocano (come runserver.bat). Per chiuderlo: Ctrl+C.
title Project NT - server delle patch
rem Al massimo 2 patch scaricate alla volta (server_patch.py): rpatchur ne apre fino a 32 e si ferma se una salta.
python "%~dp0server_patch.py" 26.56.177.219 8090 C:\ProjectNT\PatchServer
pause
