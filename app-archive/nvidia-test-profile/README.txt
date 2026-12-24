NVIDIA test profile (2026-12-23; approved and kept at the user's request; written by Opus 5.6)

Profile "OptiScaler tests (DLSS overrides off)" in the NVIDIA driver, only for ngx_dlss_demo.exe and optiscaler_rr_test.exe
(the minimal NGX program; "rr.exe" already belongs to a game profile of the driver).
It turns the driver's DLSS Super Resolution and Ray Reconstruction overrides off for these two programs, so that the DLL and
the preset asked by the program are the ones used. The global profile and the games are not changed.

Build (x64 developer prompt, in this folder):
  cl /nologo /EHsc /O1 /I ..\..\external\nvapi nvidia_test_profile.cpp /link ..\..\external\nvapi\amd64\nvapi64.lib advapi32.lib user32.lib
Use:
  nvidia_test_profile.exe show | backup <new file> | create | delete
"backup" writes ALL driver settings of the PC: keep that file out of the repository. Do not commit the .exe / .obj.
A driver clean install removes the profile; "create" makes it again.
