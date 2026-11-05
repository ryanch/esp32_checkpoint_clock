#include "sound.h"

#include <math.h>
#include <atomic>
#include "assets/songs.h"
#include "core/audio.h"

// Sine voices with a piano-like envelope: fast attack, exponential decay while held, a
// quick damper-style release at the note's end. A new note takes the quietest voice.
#define VOICES 8
#define TABLE_BITS 8
#define ATTACK_SAMPLES (SOUND_RATE / 200)  // 5 ms
#define DECAY_S 0.6f                       // held melody notes, time to fall to 1/e
#define BASS_DECAY_S 1.0f                  // notes below middle C ring longer
#define RELEASE_S 0.06f                    // after the note's length
#define STOP_RELEASE_S 0.02f               // fade on sound_stop()
#define SILENT 0.0001f
#define VOICE_GAIN 0.4f    // full-velocity voice; the limiter catches dense chords
#define PASS_GAP_MS 1500   // pause between passes
#define TICK_SAMPLES (SOUND_RATE * SONG_TICK_MS / 1000)
#define MIDDLE_C 60

// Commands from the UI to the audio thread: a sequence number in the high bits with the
// song and pass count below, so the audio thread sees the latest command exactly once.
// Song 0xff means stop.
#define CMD_SEQ (1u << 16)
#define CMD_STOP 0xffu
static std::atomic<uint32_t> command{0};
static std::atomic<int> volume{60};
static std::atomic<bool> playing{false};

// Audio-thread state.
struct voice {
  uint32_t phase, inc;
  uint32_t age;   // samples since the note started
  uint32_t hold;  // samples until the release; UINT32_MAX = rings out
  uint8_t note;
  float amp, decay, release;
};
static voice voices[VOICES];
static float sine[1 << TABLE_BITS];
static uint32_t seen_command;
static const song_info *seq_song;  // NULL when no song is running
static uint32_t seq_pos;
static int seq_passes_left;  // 0 = forever
static int32_t seq_wait;     // samples until the event at seq_pos

static float per_sample(float seconds) {
  return expf(-1.0f / (seconds * SOUND_RATE));
}

// The same pitch again restarts its voice; otherwise the quietest voice is taken.
static voice &pick_voice(uint8_t note) {
  voice *best = &voices[0];
  for (voice &v : voices) {
    if (v.amp > 0 && v.note == note) return v;
    if (v.amp < best->amp) best = &v;
  }
  return *best;
}

static void note_on(const song_note &e) {
  voice &v = pick_voice(e.note);
  const float freq = 440.0f * powf(2.0f, (e.note - 69) / 12.0f);
  v.inc = (uint32_t)(freq / SOUND_RATE * 4294967296.0f);
  v.phase = 0;
  v.age = 0;
  v.hold = e.len == 255 ? UINT32_MAX : (uint32_t)e.len * TICK_SAMPLES;
  v.note = e.note;
  v.amp = e.vel / 127.0f;
  v.decay = per_sample(e.note < MIDDLE_C ? BASS_DECAY_S : DECAY_S);
  v.release = per_sample(RELEASE_S);
}

static void release_all(void) {
  const float r = per_sample(STOP_RELEASE_S);
  for (voice &v : voices) v.decay = r, v.hold = UINT32_MAX;
}

static void take_command(void) {
  const uint32_t c = command.load();
  if (c == seen_command) return;
  seen_command = c;
  const uint32_t song = c & 0xff;
  if (song == CMD_STOP || song >= SONG_COUNT) {
    seq_song = NULL;
    release_all();
    return;
  }
  seq_song = &songs[song];
  seq_passes_left = (c >> 8) & 0xff;
  seq_pos = 0;
  seq_wait = 0;
}

// Starts every event that is due and advances the wait to the next one.
static void step_sequencer(void) {
  while (seq_song && seq_wait <= 0) {
    const song_note &e = seq_song->notes[seq_pos++];
    if (e.note) note_on(e);
    seq_wait += e.wait * TICK_SAMPLES;
    if (seq_pos < seq_song->count) continue;
    seq_pos = 0;
    seq_wait += SOUND_RATE * PASS_GAP_MS / 1000;
    if (seq_passes_left > 0 && --seq_passes_left == 0) {
      seq_song = NULL;  // the last notes ring out
      playing = false;
    }
  }
}

// One sample of a voice: the fundamental plus a little 2nd and 3rd harmonic, so the
// low notes are still audible on a small speaker.
static float voice_sample(voice &v) {
  const uint32_t p = v.phase;
  const int shift = 32 - TABLE_BITS;
  const float s = sine[p >> shift] + 0.35f * sine[(p * 2) >> shift] + 0.15f * sine[(p * 3) >> shift];
  const float attack = v.age < ATTACK_SAMPLES ? (float)v.age / ATTACK_SAMPLES : 1.0f;
  const float out = s * v.amp * attack * (1.0f / 1.5f);
  v.phase += v.inc;
  v.age++;
  if (v.hold != UINT32_MAX && v.hold-- == 0) v.decay = v.release;
  v.amp *= v.decay;
  if (v.amp < SILENT) v.amp = 0;
  return out;
}

// Soft limiter: linear up to the knee, then compressed smoothly towards full scale.
static float limit(float x) {
  const float knee = 0.6f;
  const float a = fabsf(x);
  if (a <= knee) return x;
  const float y = knee + (1.0f - knee) * tanhf((a - knee) / (1.0f - knee));
  return x < 0 ? -y : y;
}

void sound_init(void) {
  for (int i = 0; i < (1 << TABLE_BITS); i++) sine[i] = sinf(2.0f * (float)M_PI * i / (1 << TABLE_BITS));
}

// Only the UI thread writes `command`, so the sequence number can live here.
static void send(uint32_t song, uint32_t passes) {
  static uint32_t seq;
  seq += CMD_SEQ;
  command = seq | (passes & 0xff) << 8 | (song & 0xff);
  audio_wake();
}

void sound_play(int song, int passes) {
  if (song < 0 || song >= SONG_COUNT) return;
  playing = true;
  send((uint32_t)song, (uint32_t)passes);
}

void sound_stop(void) {
  playing = false;
  send(CMD_STOP, 0);
}

void sound_set_volume(int pct) {
  volume = pct < 0 ? 0 : pct > 100 ? 100 : pct;
}

bool sound_playing(void) {
  return playing;
}

int64_t sound_length_ms(int song, int passes) {
  if (song < 0 || song >= SONG_COUNT) return 0;
  return (int64_t)passes * songs[song].length_ms + (int64_t)(passes - 1) * PASS_GAP_MS;
}

bool sound_render(int16_t *buf, int n) {
  take_command();
  const float level = volume.load() / 100.0f;
  const float gain = level * level * VOICE_GAIN;  // perceptual curve
  bool active = seq_song != NULL;
  for (int i = 0; i < n; i++) {
    step_sequencer();
    float mix = 0;
    for (voice &v : voices) {
      if (v.amp > 0) mix += voice_sample(v);
    }
    buf[i] = (int16_t)(limit(mix * gain) * 32767.0f);
    seq_wait--;
  }
  for (const voice &v : voices) active |= v.amp > 0;
  return active;
}
