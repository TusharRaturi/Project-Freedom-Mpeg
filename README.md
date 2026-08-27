# Project-Freedom-Mpeg
This repo builds a replacement mpeg.dll for the game 'Project Freedom' that works on Windows 10/11. The original mpeg.dll was designed for older Windows versions. This prevented the cutscenes from working on Windows 10/11, and users had to play the game without cutscenes by manually deleting the Movies Folder!

To use this replacement mpeg.dll, compile this project (targeting x86, not x64) and generate the DLL, then replace the original mpeg.dll with this newly generated one in a FRESH install of Project Freedom (I suggest a fresh install so that the Movies folder is in its correct place with all the movies).

When you test this DLL, please lower your volume (only) for the first time, so that even if it doesn't work well, the audio issues are harmless to those hearing!

If it doesn't work, you can find a file called mpeg_err.txt, which would contain errors. The file is created in the game folder if it doesn't require admin rights, otherwise in AppData\Local\VirtualStore\... (or env path: %LOCALAPPDATA%\VirtualStore\...)

A note about the implementation:
The mpeg.dll, as the name suggests, plays the movie files in the Movies folder, which are 'MPEG' encoded videos. It seems (not completely sure) that the old mpeg.dll tries to use the MPEG codec, which used to come bundled with older versions of Windows. However, this functionality doesn't work in newer Windows versions.
Thus, our new mpeg.dll also includes an MPEG codec decoder implementation (external library). I have used winmm.dll (for audio playing) and a library called pl_mpeg (for decoding the MPEG audio and video) to play the videos. The video is directly rendered to the HWND (window) that is received by the DLL from the main game executable when the main program calls into the DLL.

A user has informed that you might get errors for missing DLL files, VCRUNTIME140.dll and MSVCP140.dll.
To fix it, you have to install the 32-bit Microsoft Visual C++ 2015 - 2022 Redistributable from here:
https://learn.microsoft.com/en-us/cpp/windows/latest-supported-vc-redist?view=msvc-170

What happens at runtime:
At runtime, Project Freedom looks for mpeg.dll in the same folder as the main executable. It then loads the DLL and calls its exported play function. This replacement DLL exports the same function, so the game can use it without modification.

Exported Function in the replacement mpeg.dll:
__declspec(dllexport) bool __stdcall play(char const*, HWND);

NOTICE. For MPEG handling, this project uses PL_MPEG by Dominic Szablewski:

PL_MPEG - MPEG1 Video decoder, MP2 Audio decoder, MPEG-PS demuxer
SPDX-License-Identifier: MIT
Link to Repo: https://github.com/phoboslab/pl_mpeg.git

Dominic Szablewski - https://phoboslab.org
