ANILECTION ICON PACK v2

Main version: Anilection_Main.ico / Anilection_Main_1024.png / Anilection_Main_512.png
Small-size simplified version: Anilection_Small.ico / Anilection_Small_1024.png / Anilection_Small_512.png
Both ICO files contain 16, 24, 32, 48, 64, 128 and 256 px representations.
PNG files have transparency outside the rounded-square icon plate.

Windows / Qt C++:
1. Put the chosen .ico and .rc file beside your project sources.
2. The included Anilection_Main.rc references Anilection_Main.ico.
3. Add this to CMake if your executable target is named Anilection:
   target_sources(Anilection PRIVATE Anilection_Main.rc)
4. For the simplified icon, use Anilection_Small.rc instead.
If the target name differs, replace Anilection in CMake with your actual target name.
