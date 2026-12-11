@echo off
rem Gera dist\GhuLoader.exe: o configurador para Windows, sem precisar de Python.
rem Para gerar: pip install -r requirements.txt pyinstaller
cd /d "%~dp0"
python -m PyInstaller --noconfirm --onefile --windowed --name GhuLoader ^
  --icon "%~dp0..\assets\icone.png" ^
  --add-data "%~dp0..\lancador\bandeiras.c;lancador" ^
  --add-data "%~dp0..\lancador\opcoes.c;lancador" ^
  --add-data "%~dp0..\assets\icone.png;assets" ^
  --collect-binaries capstone ^
  --exclude-module numpy --exclude-module psutil ^
  --distpath "%~dp0..\dist" --workpath "%~dp0..\build\exe" --specpath "%~dp0..\build\exe" ^
  GhuLoader.pyw
