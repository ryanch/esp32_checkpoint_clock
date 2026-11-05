#pragma once

// Hardware hooks for sound output, implemented per platform (platform/audio_esp32.cpp,
// platform/audio_sdl.cpp). The backend pulls samples from sound_render() (core/sound.h).

// Opens the audio output. Called once at startup, after sound_init().
void audio_start(void);

// Tells the backend there may be sound to play (it can sleep while sound_render()
// reports silence).
void audio_wake(void);
