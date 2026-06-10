#include "pch.h"

#define PL_MPEG_IMPLEMENTATION
#include "pl_mpeg.h"

#include <windows.h>
#include <mmsystem.h>
#include <thread>
#include <chrono>
#include <string>
#include <iostream>
#include <fstream>
#include <vector>
#include <map>
#include "dllmain.h"

#pragma comment(lib, "winmm.lib")

std::ofstream errLog;

typedef struct PCMData
{
    short* frameBlock;
    int count;
}  PCM;

PCMData pcmFrameBlockBuffer[20];
int fillIdx = 17;
int feedIdx = 18;

HWAVEOUT hWaveOut;
WAVEFORMATEX waveFormat;
WAVEHDR waveHDR[20];

bool audioStartOnce = false;

typedef struct HDRData
{
    bool isPlaying;
    int idx;
};

std::map<WAVEHDR*, HDRData> waveHDRPlayingMap;

// Fwd: forward, Bck: Backward

int GetNext(int val)
{
    int valNext = val - 1;

    if (valNext == -1)
        valNext = 19;

    return valNext;
}

void FwdFeedIdx()
{
    int futureVal = GetNext(feedIdx);

    if (feedIdx == fillIdx)
    {
        errLog << "Error: Had to stop feed idx from increasing!" << "It was " << feedIdx << " and was increasing to " << futureVal << "!" << std::endl;
        return;
    }

    feedIdx = futureVal;
}

void FwdFillIdx()
{
    int futureVal = GetNext(fillIdx);

    if (futureVal == feedIdx)
    {
        errLog << "Error: Had to stop fill idx from increasing!" << "It was " << fillIdx << " and was increasing to " << futureVal << "!" << std::endl;
        return;
    }

    fillIdx = futureVal;
}

bool FeedAvailable()
{
    return (feedIdx != fillIdx);
}

bool FillAvailable()
{
    if (waveHDRPlayingMap[&waveHDR[fillIdx]].isPlaying)
        return false;

    int fillNext = GetNext(fillIdx);

    if (fillNext == feedIdx)
        return false;

    return true;
}

void DrawVideoFrame_Old(HWND hwnd, const uint8_t* frameData, int clientWidth, int clientHeight, int videoWidth, int videoHeight)
{
    HDC hdc = GetDC(hwnd);

    BITMAPINFO bmi = { 0 };

    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = videoWidth;
    bmi.bmiHeader.biHeight = -videoHeight; // Negative to flip vertically
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 24;
    bmi.bmiHeader.biCompression = BI_RGB;

    StretchDIBits(hdc, 0, 0, clientWidth, clientHeight, 0, 0, videoWidth, videoHeight, frameData, &bmi, DIB_RGB_COLORS, SRCCOPY);
    ReleaseDC(hwnd, hdc);
}

void DrawVideoFrame(HWND hwnd, const uint8_t* frameData, int clientWidth, int clientHeight, int videoWidth, int videoHeight)
{
    HDC hdc = GetDC(hwnd);
    
    if (!hdc)
    {
        errLog << "Error: While trying to draw frame the HDC was invalid!" << std::endl;
        return;
    }

    BITMAPINFO bmi = {};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = videoWidth;
    bmi.bmiHeader.biHeight = -videoHeight; // Negative to flip vertically
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 24;
    bmi.bmiHeader.biCompression = BI_RGB;

    // We are creating the Off-screen buffer each frame. This can be improved...but...
    HDC memDC = CreateCompatibleDC(hdc);
    HBITMAP memBmp = CreateCompatibleBitmap(hdc, clientWidth, clientHeight);
    HBITMAP oldBmp = (HBITMAP)SelectObject(memDC, memBmp);

    // Clear the whole buffer to black
    RECT rc = { 0, 0, clientWidth, clientHeight };
    FillRect(memDC, &rc, (HBRUSH)GetStockObject(BLACK_BRUSH));

    // Keep aspect ratio of the video intact
    int destW = clientWidth;
    int destH = (clientWidth * videoHeight) / videoWidth;

    if (destH > clientHeight)
    {
        destH = clientHeight;
        destW = (clientHeight * videoWidth) / videoHeight;
    }

    int destX = (clientWidth - destW) / 2;
    int destY = (clientHeight - destH) / 2;

    StretchDIBits(
        memDC,
        destX, destY, destW, destH,
        0, 0, videoWidth, videoHeight,
        frameData, &bmi, DIB_RGB_COLORS, SRCCOPY
    );

    BitBlt(hdc, 0, 0, clientWidth, clientHeight, memDC, 0, 0, SRCCOPY);

    // Cleanup...each frame...
    SelectObject(memDC, oldBmp);
    DeleteObject(memBmp);
    DeleteDC(memDC);
    ReleaseDC(hwnd, hdc);
}

void PlayAudioFrame()
{
    while (true)
    {
        if (!FeedAvailable())
            break;

        int tempC = feedIdx;
        PCMData currPcmFrameBlock = pcmFrameBlockBuffer[tempC];

        if (waveOutPrepareHeader(hWaveOut, &waveHDR[tempC], sizeof(WAVEHDR)) != MMSYSERR_NOERROR)
            errLog << "Error: Unable to prepare header " << tempC << "!" << std::endl;

        waveHDR[tempC].dwBufferLength = pcmFrameBlockBuffer[tempC].count * waveFormat.nBlockAlign;
        waveHDR[tempC].lpData = (LPSTR)pcmFrameBlockBuffer[tempC].frameBlock;

        if (waveOutWrite(hWaveOut, &waveHDR[tempC], sizeof(WAVEHDR)) != MMSYSERR_NOERROR)
        {
            errLog << "Error: Unable to write header " << tempC << "!" << std::endl;
        }
        else waveHDRPlayingMap[&waveHDR[tempC]].isPlaying = true;

        FwdFeedIdx();
    }
}

void CALLBACK waveOpenCallback(HWAVEOUT wave_out_handle, UINT message, DWORD_PTR instance, DWORD_PTR param1, DWORD_PTR param2)
{
    switch (message)
    {
        case WOM_CLOSE: break;
        case WOM_OPEN: break;
        case WOM_DONE:
        {
            WAVEHDR* wh = reinterpret_cast<WAVEHDR*>(param1);

            if (!wh)
            {
                errLog << "Error: Unable to get header while unpreparing!" << std::endl;
                break;
            }

            if (waveOutUnprepareHeader(hWaveOut, wh, sizeof(WAVEHDR)) != MMSYSERR_NOERROR)
            {
                errLog << "Error: Unable to unprepare header!" << std::endl;
            }
            else waveHDRPlayingMap[wh].isPlaying = false;

            if (FeedAvailable())
                PlayAudioFrame();

        }
        break;
    }
}

void FillAudioFrame(plm_samples_t* audio, bool play)
{
    int tempC = fillIdx;
    FwdFillIdx();

    int numSamplesBothChannels = audio->count * 2;
    
    if (!pcmFrameBlockBuffer[tempC].frameBlock)
    {
        pcmFrameBlockBuffer[tempC].frameBlock = new short[numSamplesBothChannels];
    }
    
    pcmFrameBlockBuffer[tempC].count = audio->count;

    // Convert the float samples to 16-bit PCM
    for (int i = 0; i < numSamplesBothChannels; i++)
        pcmFrameBlockBuffer[tempC].frameBlock[i] = (short)(audio->interleaved[i] * 32767.0f);

    if (tempC == 1 && play && !audioStartOnce)
    {
        audioStartOnce = true;
        PlayAudioFrame();
    }
}

bool __stdcall play(char const* filePath, struct HWND__* hwnd)
{
    ShowCursor(FALSE);

    errLog = std::ofstream("mpeg_err.txt", std::ios::app);

    fillIdx = 19;
    feedIdx = 19;
    audioStartOnce = false;

    RECT clientRect;
    GetClientRect(hwnd, &clientRect);
    int clientWidth = clientRect.right - clientRect.left;
    int clientHeight = clientRect.bottom - clientRect.top;

    plm_t* plm = plm_create_with_filename(filePath);

    if (!plm)
    {
        errLog << "Error: Couldn't open audio file " << filePath << "!" << std::endl;
        ShowCursor(TRUE);
        return false;
    }

    int w = plm_get_width(plm);
    int h = plm_get_height(plm);
    uint8_t* pixels = (uint8_t*)malloc(w * h * 3);

    int sampleRate = plm_get_samplerate(plm);

    // Initialize winmm for audio playback
    waveFormat.wFormatTag = WAVE_FORMAT_PCM;
    waveFormat.nChannels = 2;                  // Stereo
    waveFormat.nSamplesPerSec = sampleRate;    // Audio sample rate
    waveFormat.nAvgBytesPerSec = sampleRate * 4; // 2 channels * 16 bits
    waveFormat.nBlockAlign = 4;                // 2 channels * 16 bits
    waveFormat.wBitsPerSample = 16;            // 16-bit samples
    waveFormat.cbSize = 0;

    MMRESULT mmr = waveOutOpen(&hWaveOut, WAVE_MAPPER, &waveFormat, (DWORD_PTR)waveOpenCallback, (DWORD_PTR)NULL, CALLBACK_FUNCTION);
    if (mmr != MMSYSERR_NOERROR)
    {
        errLog << "Error: waveOutOpen failure!" << std::endl;
        ShowCursor(TRUE);
        return false;
    }

    plm_frame_t* frame = NULL;
    plm_samples_t* audioFrame;

    for (int i = 0; i < 20; i++)
        waveHDRPlayingMap[&waveHDR[i]].idx = i;

    // Add 18 more frames to audio buffer
    for (int i = 0; i < 18; i++)
    {
        FillAudioFrame(plm_decode_audio(plm), false);
    }

    LARGE_INTEGER frequency;
    LARGE_INTEGER lastDecodeTime;

    if (!QueryPerformanceFrequency(&frequency))
    {
        errLog << "Error: QueryPerformanceFrequency failed!\n";
        ShowCursor(TRUE);
        return false;
    }

    QueryPerformanceCounter(&lastDecodeTime);

    double timer = 29.97003;
    int frames = 0;

    bool renderThisTick = true;

    while (true)
    {
        LARGE_INTEGER currentDecodeTime;
        QueryPerformanceCounter(&currentDecodeTime);

        double elapsedSeconds = static_cast<double>(currentDecodeTime.QuadPart - lastDecodeTime.QuadPart) / frequency.QuadPart;

        timer += elapsedSeconds;
        frames++;

        if (timer >= 0.0333666666333)
        {
            timer = 0;
            frames = 0;
            renderThisTick = true;
        }
        else renderThisTick = false;

        lastDecodeTime = currentDecodeTime;

        if (renderThisTick)
        {
            frame = plm_decode_video(plm);

            if (!frame)
                break;

            MSG msg;
            while (PeekMessage(&msg, NULL, 0, 0, PM_REMOVE))
            {
                if (msg.message == WM_QUIT || msg.message == WM_CLOSE)
                {
                    ShowCursor(TRUE);
                    return false;
                }

                if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE)
                {
                    ShowCursor(TRUE);
                    return false;
                }
                
                if (msg.message == WM_SYSCOMMAND && msg.wParam == SC_CLOSE)
                {
                    ShowCursor(TRUE);
                    return false;
                }

                TranslateMessage(&msg);
                DispatchMessage(&msg);
            }

            plm_frame_to_bgr(frame, pixels, w * 3);

            DrawVideoFrame(hwnd, pixels, clientWidth, clientHeight, frame->width, frame->height);
            
            int fillCount = 0;
            while (FillAvailable() && fillCount < 3)
            {
                audioFrame = plm_decode_audio(plm);

                if (audioFrame)
                    FillAudioFrame(audioFrame, true);

                fillCount++;
            }
        }
    }

    errLog.close();
    ShowCursor(TRUE);
    return true;
}