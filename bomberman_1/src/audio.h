#pragma once
#include <windows.h>
#include <thread>
#include <vector>
#include <cmath>
#include <cstring>
#include <cstdint>

// WAV synthesizer + waveOut-based SFX manager (no BGM)
class AudioManager {
    std::vector<std::vector<uint8_t>> sfx_wav;  // 9 sound effects

    static constexpr int SAMPLE_RATE = 22050;

    struct Note {
        int freq;   // Hz, 0 = silence
        int dur_ms;
    };

    // Generate square-wave PCM + WAV header
    static std::vector<uint8_t> MakeWAV(const std::vector<Note>& notes) {
        int total_samples = 0;
        for (auto& n : notes) {
            int samples = (n.dur_ms * SAMPLE_RATE) / 1000;
            total_samples += samples;
        }

        int data_size = total_samples * 2;  // 16-bit mono
        int file_size = 44 + data_size;

        std::vector<uint8_t> wav(file_size);
        uint8_t* p = wav.data();

        // RIFF header
        std::memcpy(p, "RIFF", 4); p += 4;
        uint32_t chunk_size = file_size - 8;
        std::memcpy(p, &chunk_size, 4); p += 4;
        std::memcpy(p, "WAVE", 4); p += 4;

        // fmt subchunk
        std::memcpy(p, "fmt ", 4); p += 4;
        uint32_t fmt_size = 16;
        std::memcpy(p, &fmt_size, 4); p += 4;
        uint16_t audio_fmt = 1;  // PCM
        std::memcpy(p, &audio_fmt, 2); p += 2;
        uint16_t channels = 1;
        std::memcpy(p, &channels, 2); p += 2;
        uint32_t sr = SAMPLE_RATE;
        std::memcpy(p, &sr, 4); p += 4;
        uint32_t byte_rate = SAMPLE_RATE * 2;
        std::memcpy(p, &byte_rate, 4); p += 4;
        uint16_t block_align = 2;
        std::memcpy(p, &block_align, 2); p += 2;
        uint16_t bps = 16;
        std::memcpy(p, &bps, 2); p += 2;

        // data subchunk
        std::memcpy(p, "data", 4); p += 4;
        std::memcpy(p, &data_size, 4); p += 4;

        // PCM samples: square wave
        int16_t* samples = reinterpret_cast<int16_t*>(p);
        int idx = 0;
        for (auto& n : notes) {
            int num_samples = (n.dur_ms * SAMPLE_RATE) / 1000;
            if (n.freq <= 0) {
                for (int i = 0; i < num_samples; i++)
                    samples[idx++] = 0;
            } else {
                float period = (float)SAMPLE_RATE / n.freq;
                for (int i = 0; i < num_samples; i++) {
                    float phase = std::fmod((float)i, period) / period;
                    float duty = 0.5f;
                    float raw = (phase < duty) ? 1.0f : -1.0f;
                    float env = 1.0f;
                    int fade_samples = (5 * SAMPLE_RATE) / 1000;
                    if (i < fade_samples)
                        env = (float)i / fade_samples;
                    else if (i > num_samples - fade_samples)
                        env = (float)(num_samples - i) / fade_samples;
                    int16_t val = (int16_t)(raw * env * 2000);
                    samples[idx++] = val;
                }
            }
        }
        return wav;
    }

    void PlayWAVOnce(const std::vector<uint8_t>& wav) {
        if (wav.empty()) return;
        std::thread([wav]() {
            WAVEFORMATEX fmt = {};
            fmt.wFormatTag = WAVE_FORMAT_PCM;
            fmt.nChannels = 1;
            fmt.nSamplesPerSec = SAMPLE_RATE;
            fmt.wBitsPerSample = 16;
            fmt.nBlockAlign = 2;
            fmt.nAvgBytesPerSec = SAMPLE_RATE * 2;

            HWAVEOUT hwo = NULL;
            if (waveOutOpen(&hwo, WAVE_MAPPER, &fmt, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR)
                return;

            WAVEHDR hdr = {};
            hdr.lpData = (LPSTR)(wav.data() + 44);
            hdr.dwBufferLength = (DWORD)(wav.size() - 44);
            waveOutPrepareHeader(hwo, &hdr, sizeof(hdr));
            waveOutWrite(hwo, &hdr, sizeof(hdr));

            DWORD bytes_per_ms = SAMPLE_RATE * 2 / 1000;
            DWORD total_ms = (hdr.dwBufferLength / bytes_per_ms) + 100;
            for (DWORD i = 0; i < total_ms; i += 20) {
                std::this_thread::sleep_for(std::chrono::milliseconds(20));
                if (hdr.dwFlags & WHDR_DONE) break;
            }

            waveOutUnprepareHeader(hwo, &hdr, sizeof(hdr));
            waveOutClose(hwo);
        }).detach();
    }

public:
    AudioManager() {
        sfx_wav.resize(9);

        // 0: Bomb placed
        sfx_wav[0] = MakeWAV({{150, 80}});

        // 1: Explosion
        sfx_wav[1] = MakeWAV({{400, 50}, {300, 50}, {200, 60}});

        // 2: Enemy killed
        sfx_wav[2] = MakeWAV({{600, 60}, {800, 80}});

        // 3: Boss hit
        sfx_wav[3] = MakeWAV({{120, 100}, {80, 140}});

        // 4: Power-up pickup
        sfx_wav[4] = MakeWAV({{500, 50}, {700, 50}, {900, 60}});

        // 5: Player hit
        sfx_wav[5] = MakeWAV({{300, 80}, {200, 80}, {100, 100}});

        // 6: Level clear
        sfx_wav[6] = MakeWAV({{523, 100}, {659, 100}, {784, 100}, {1047, 200}});

        // 7: Game over
        sfx_wav[7] = MakeWAV({{400, 140}, {350, 140}, {300, 140}, {200, 280}});

        // 8: Freeze pickup
        sfx_wav[8] = MakeWAV({{1000, 30}, {1200, 30}, {1400, 40}});
    }

    void Start() {}   // kept for compatibility
    void Stop()  {}   // kept for compatibility

    void PlaySFX(int id) {
        if (id < 0 || id >= (int)sfx_wav.size()) return;
        PlayWAVOnce(sfx_wav[id]);
    }

    void SetBGM(int) {}  // no-op
};
