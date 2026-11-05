// Desktop audio backend: SDL pulls samples from the synth on its own audio thread.
#ifndef ARDUINO

#include <SDL.h>
#include "core/audio.h"
#include "core/log.h"
#include "core/sound.h"

static void callback(void *, Uint8 *stream, int len) {
  sound_render((int16_t *)stream, len / (int)sizeof(int16_t));
}

void audio_start(void) {
  if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
    APP_LOG("audio: %s", SDL_GetError());
    return;
  }
  SDL_AudioSpec want = {};
  want.freq = SOUND_RATE;
  want.format = AUDIO_S16SYS;
  want.channels = 1;
  want.samples = 512;
  want.callback = callback;
  const SDL_AudioDeviceID dev = SDL_OpenAudioDevice(NULL, 0, &want, NULL, 0);
  if (!dev) {
    APP_LOG("audio: %s", SDL_GetError());
    return;
  }
  SDL_PauseAudioDevice(dev, 0);
}

// SDL keeps calling back regardless; silence is just zeros.
void audio_wake(void) {}

#endif  // ARDUINO
