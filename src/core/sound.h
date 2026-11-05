#pragma once

#include <stdint.h>

// Alarm sound: a small software synth playing a song from a note list
// (assets/songs.h, generated from MIDI files; no sample data). Control functions are
// called from the UI; the platform audio backend (core/audio.h) pulls samples on its
// own thread.

#define SOUND_RATE 16000  // samples per second, mono, int16

void sound_init(void);

// Starts song `song` (index into songs[]) from the beginning and plays it `passes`
// times with a short pause in between; 0 repeats it until sound_stop().
void sound_play(int song, int passes);

// Stops the song; ringing notes fade out quickly.
void sound_stop(void);

// Output level, 0-100 %, applied immediately (also to a song already playing).
void sound_set_volume(int pct);

// True from sound_play() until sound_stop() or the end of the last pass.
bool sound_playing(void);

// How long sound_play(song, passes) takes, pauses included (passes > 0).
int64_t sound_length_ms(int song, int passes);

// Audio thread: fills `buf` with `n` samples. Returns false when the output is silent
// and nothing is pending, so the backend can sleep until audio_wake().
bool sound_render(int16_t *buf, int n);
