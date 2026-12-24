# Python

PB-X uses Python for `|PY` codes, Python prompts, doors and events. Which one:

1. PBX.INI `[Paths] Python` (pbxcfg, Options, Paths): `python.exe` or its folder;
2. the PATH (the Microsoft Store stand-in in `WindowsApps` is passed over);
3. the usual places: `%LOCALAPPDATA%\Programs\Python\Python3*`,
   `Program Files\Python3*`, `C:\Python3*`, newest first.

`pbx` and `pbxd` put that folder in front of their own PATH, so batch files and
doors that just say `python` get the same one. A command that starts with a
script (`TOOL.PY one two`) is run by Python.
