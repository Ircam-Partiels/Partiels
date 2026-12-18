; Windows Error Reporting saves a dump in %LOCALAPPDATA%\CrashDumps when Partiels crashes so that the user can send it to
; the developers (the installer is 32-bit so the key is written explicitly in the 64-bit view of the registry)
[Registry]
Root: HKLM64; Subkey: "SOFTWARE\Microsoft\Windows\Windows Error Reporting\LocalDumps\Partiels.exe"; ValueType: dword; ValueName: "DumpType"; ValueData: 1; Flags: uninsdeletekey; Check: IsWin64
