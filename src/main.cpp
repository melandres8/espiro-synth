#include <M5Cardputer.h>
#include <Preferences.h>
#include <SPI.h>
#include <SD.h>
#include <math.h>
#include <string.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/queue.h>

// ---------------------------------------------------------------- Sounds
enum EngineType : uint8_t {
  ENG_ACID, ENG_SAWS, ENG_RESO, ENG_BASS, ENG_FM, ENG_CHIP, ENG_RING, ENG_PWM,
  ENG_ORGAN, ENG_WIND, ENG_SAMPLE, ENG_COUNT
};

struct SoundDef {
  const char* name;
  const char* tag;
  EngineType engine;
  float shift;               // frequency multiplier
  float atk, dec, sus, rel;  // seconds (sus: level)
  float cutoff;              // Hz
  float envOct;              // octaves the filter opens
  float fdec;                // decay of the timbre envelope
  float damp;                // lower = more resonance
  float p1;                  // FM or ring ratio / detune / pulse width / formant / breath / loop
  float p2;                  // FM index / formant sweep / WAV start
  float vib;                 // vibrato depth
  float penv;                // octaves the pitch falls at the start
  float lfoHz;               // timbre LFO speed
  float lfoAmt;              // octaves of filter, or formant / pulse sweep
  float echo;
  float gain;
  float drive;               // saturation after the filter (0 = clean)
  float chorus;              // 0-1
  float room;                // reverb
  uint8_t r, g, b;
};

// Three factory banks and one of your own, eight sounds each
static const int BANK_SIZE = 8;
static const int FACTORY_COUNT = 24;
static const int USER_COUNT = 8;
static const int SOUND_COUNT = FACTORY_COUNT + USER_COUNT;
static const int BANK_COUNT = SOUND_COUNT / BANK_SIZE;

// Soft timbres: little saturation, little detune, and partials in tune with the note
static const SoundDef FACTORY[FACTORY_COUNT] = {
  // Bank 1
  {"Acid",       "ACI", ENG_ACID, 0.5f, 0.005f, 0.60f, 0.60f, 0.16f,  460.0f, 2.9f, 0.22f, 0.34f, 0.0f,    0.0f, 0.0f,    0.0f, 1.0f, 0.0f,  0.24f, 1.05f, 1.6f, 0.20f, 0.24f, 170, 240, 60},
  {"Supersaw", "SUP", ENG_SAWS, 1.0f, 0.014f, 0.60f, 0.80f, 0.40f, 3300.0f, 1.0f, 0.50f, 1.10f, 0.006f,  0.0f, 0.0f,    0.0f, 1.0f, 0.0f,  0.28f, 0.88f, 0.0f, 0.6f,  0.38f, 255, 92, 176},
  {"Robot",       "ROB", ENG_RESO, 1.0f, 0.010f, 0.50f, 0.85f, 0.18f, 5200.0f, 0.0f, 0.24f, 1.4f,  3.0f,    1.0f, 0.0f,    0.0f, 2.2f, 1.1f,  0.18f, 1.05f, 0.9f, 0.40f, 0.26f, 255, 150, 60},
  {"Growl bass",  "GRO", ENG_BASS, 0.5f, 0.006f, 0.50f, 0.90f, 0.16f,  620.0f, 0.8f, 0.22f, 0.60f, 0.5f,    0.0f, 0.0f,    0.0f, 3.0f, 1.1f,  0.00f, 1.05f, 1.6f, 0.15f, 0.16f, 80, 230, 130},
  {"Laser",       "LAS", ENG_FM,   1.0f, 0.004f, 0.60f, 0.45f, 0.35f, 6500.0f, 0.0f, 0.06f, 1.4f,  2.0f,    1.7f, 0.0f,    1.0f, 1.0f, 0.0f,  0.34f, 0.92f, 0.0f, 0.45f, 0.34f, 255, 84, 84},
  {"Chip arp","CHI", ENG_CHIP, 1.0f, 0.004f, 0.30f, 0.70f, 0.14f, 5200.0f, 0.0f, 0.20f, 1.4f,  0.25f,   0.0f, 0.0f,    0.0f, 1.0f, 0.0f,  0.20f, 0.66f, 0.0f, 0.35f, 0.22f, 240, 226, 80},
  {"Metal",       "MET", ENG_RING, 1.0f, 0.003f, 1.50f, 0.00f, 0.90f, 5800.0f, 0.6f, 0.45f, 1.3f,  3.0f,    0.0f, 0.0f,    0.0f, 1.0f, 0.0f,  0.26f, 1.05f, 0.0f, 0.40f, 0.46f, 84, 220, 240},
  {"Galaxy",     "GAL", ENG_PWM,  1.0f, 0.220f, 1.00f, 0.85f, 1.00f, 1600.0f, 1.0f, 1.60f, 0.9f,  0.0035f, 0.0f, 0.0015f, 0.0f, 0.40f, 0.30f, 0.34f, 0.92f, 0.0f, 0.8f,  0.52f, 170, 130, 255},
  // Bank 2
  {"Organ",      "ORG", ENG_ORGAN,1.0f, 0.008f, 0.40f, 0.95f, 0.12f, 6000.0f, 0.0f, 0.20f, 1.4f,  0.7f,    0.0f, 0.002f,  0.0f, 1.0f, 0.0f,  0.12f, 0.90f, 0.0f, 0.70f, 0.30f, 255, 176, 84},
  {"Flute",      "FLU", ENG_WIND, 1.0f, 0.060f, 0.40f, 0.85f, 0.20f, 4200.0f, 0.3f, 0.30f, 1.4f,  0.15f,   0.0f, 0.004f,  0.0f, 1.0f, 0.0f,  0.20f, 1.05f, 0.0f, 0.15f, 0.42f, 130, 230, 200},
  {"E-piano",  "EPI", ENG_FM,   1.0f, 0.003f, 1.40f, 0.15f, 0.35f, 5200.0f, 0.0f, 0.35f, 1.4f,  1.0f,    1.2f, 0.0f,    0.0f, 1.0f, 0.0f,  0.16f, 1.00f, 0.0f, 0.50f, 0.28f, 120, 180, 255},
  {"Bell",     "BEL", ENG_FM,   1.0f, 0.002f, 1.80f, 0.00f, 1.20f, 8000.0f, 0.0f, 0.60f, 1.4f,  4.0f,    1.6f, 0.0f,    0.0f, 1.0f, 0.0f,  0.30f, 0.90f, 0.0f, 0.35f, 0.50f, 250, 220, 130},
  {"Strings",     "STR", ENG_SAWS, 1.0f, 0.180f, 0.80f, 0.90f, 0.60f, 2400.0f, 0.4f, 0.90f, 1.2f,  0.008f,  0.0f, 0.002f,  0.0f, 1.0f, 0.0f,  0.20f, 0.88f, 0.0f, 0.80f, 0.50f, 255, 120, 100},
  {"Trumpet",    "TRU", ENG_SAWS, 1.0f, 0.030f, 0.50f, 0.80f, 0.16f,  950.0f, 1.8f, 0.35f, 0.90f, 0.002f,  0.0f, 0.003f,  0.0f, 1.0f, 0.0f,  0.16f, 1.00f, 1.2f, 0.20f, 0.34f, 255, 200, 50},
  {"Clavinet",   "CLA", ENG_BASS, 1.0f, 0.002f, 0.50f, 0.00f, 0.10f, 1800.0f, 2.2f, 0.12f, 0.50f, 0.2f,    0.0f, 0.0f,    0.0f, 1.0f, 0.0f,  0.14f, 1.05f, 1.3f, 0.25f, 0.20f, 220, 140, 230},
  {"Harp",        "HRP", ENG_PWM,  1.0f, 0.003f, 0.90f, 0.00f, 0.50f, 1400.0f, 2.4f, 0.25f, 1.0f,  0.001f,  0.0f, 0.0f,    0.0f, 0.40f, 0.10f, 0.35f, 1.05f, 0.0f, 0.40f, 0.45f, 150, 240, 150},
  // Bank 3
  {"Sub bass",    "SUB", ENG_ORGAN,0.5f, 0.006f, 0.50f, 0.90f, 0.14f,  700.0f, 0.8f, 0.15f, 1.0f,  0.1f,    0.0f, 0.0f,    0.0f, 1.0f, 0.0f,  0.00f, 1.05f, 2.2f, 0.00f, 0.08f, 90, 150, 255},
  {"FM bass",     "FMB", ENG_FM,   0.5f, 0.003f, 0.50f, 0.50f, 0.12f, 4200.0f, 0.0f, 0.15f, 1.4f,  1.0f,    2.4f, 0.0f,    0.0f, 1.0f, 0.0f,  0.06f, 1.05f, 1.2f, 0.20f, 0.14f, 60, 220, 180},
  {"Voices",  "VOI", ENG_RESO, 1.0f, 0.150f, 0.60f, 0.90f, 0.50f, 2600.0f, 0.0f, 0.50f, 1.4f,  2.0f,    0.25f,0.004f,  0.0f, 0.30f, 0.30f, 0.24f, 1.00f, 0.0f, 0.90f, 0.50f, 240, 170, 210},
  {"Wind",      "WIN", ENG_WIND, 1.0f, 0.300f, 1.00f, 0.90f, 0.90f, 1100.0f, 0.6f, 1.20f, 0.25f, 0.95f,   0.0f, 0.0f,    0.0f, 0.25f, 1.0f,  0.30f, 0.90f, 0.0f, 0.60f, 0.60f, 170, 210, 230},
  {"Siren",      "SIR", ENG_PWM,  1.0f, 0.040f, 0.50f, 0.90f, 0.30f, 3200.0f, 0.0f, 0.50f, 1.0f,  0.002f,  0.0f, 0.050f,  0.0f, 1.0f, 0.20f, 0.34f, 0.92f, 0.0f, 0.40f, 0.36f, 255, 70, 120},
  {"Droplet",        "DRO", ENG_FM,   1.0f, 0.002f, 0.22f, 0.00f, 0.20f, 6000.0f, 0.0f, 0.05f, 1.4f,  1.0f,    0.4f, 0.0f,   -1.0f, 1.0f, 0.0f,  0.45f, 1.10f, 0.0f, 0.20f, 0.50f, 70, 190, 255},
  {"Music box", "MBX", ENG_RING, 2.0f, 0.002f, 0.70f, 0.00f, 0.50f, 6500.0f, 0.3f, 0.20f, 1.4f,  2.0f,    0.0f, 0.0f,    0.0f, 1.0f, 0.0f,  0.28f, 1.05f, 0.0f, 0.30f, 0.46f, 255, 190, 220},
  {"Nebula",    "NEB", ENG_SAWS, 1.0f, 0.500f, 1.00f, 0.90f, 1.60f,  900.0f, 0.8f, 2.00f, 0.70f, 0.010f,  0.0f, 0.0015f, 0.0f, 0.15f, 0.90f, 0.40f, 0.95f, 0.0f, 1.0f,  0.60f, 130, 110, 255},
};

// Your own bank: the screen edits it and the audio reads it live
static SoundDef userDefs[USER_COUNT];
static char userName[USER_COUNT][16];
static char userTag[USER_COUNT][4];
static char userFile[USER_COUNT][64];
static bool userUsed[USER_COUNT];

static inline const SoundDef& soundAt(int s) {
  return s < FACTORY_COUNT ? FACTORY[s] : userDefs[s - FACTORY_COUNT];
}

// WAV loaded in memory. The buffer is allocated once and never freed.
static int16_t* sampleBuf = nullptr;
static int sampleCap = 0;
static volatile int sampleLen = 0;
static volatile float sampleRate = 22050.0f;
static volatile bool sampleReady = false;

// ---------------------------------------------------------------- Audio
static const int RATE_HZ = 32000;
static const int BLOCK_LEN = 320;     // 10 ms
static const int CTRL_LEN = 32;       // 1 ms
static const int BUF_COUNT = 4;
static const int VOICE_COUNT = 8;
static const int ECHO_LEN = 8300;
static const int FFT_LEN = 1024;
static const uint32_t MIN_NOTE_MS = 20;   // a very short tap still sounds
static const int SEQ_KEY = 16;            // melody voices: 16 and 17, after the 16 keys
static const float LOG2_A4 = 8.7813597f;  // log2 of 440 Hz

// Glide: how long the pitch takes to travel from one note to the next
static const int GLIDE_COUNT = 4;
static const int GLIDE_DEFAULT = 2;
static const float GLIDE_SECONDS[GLIDE_COUNT] = {0.0f, 0.035f, 0.090f, 0.220f};
static const char* const GLIDE_NAMES[GLIDE_COUNT] = {"OFF", "SHORT", "MEDIUM", "LONG"};

// Harmony: each note carries one or two soft voices that make a major or minor
// chord of C major. They use pure ratios, so they do not beat.
static const int HARM_COUNT = 3;
static const int HARM_DEFAULT = 2;
static const char* const HARM_NAMES[HARM_COUNT] = {"OFF", "DUO", "TRIO"};
static const uint8_t HARM_SEMI_A[12] = {4, 3, 3, 4, 3, 4, 3, 4, 3, 3, 4, 3};
static const uint8_t HARM_SEMI_B[12] = {7, 8, 7, 7, 7, 7, 8, 7, 8, 7, 7, 8};
static const float HARM_GAIN = 0.26f;

enum EventType : uint8_t { EV_ON, EV_SOUND, EV_BRIGHT, EV_PLAY, EV_STOP, EV_TEMPO, EV_GLIDE, EV_HARM, EV_REFRESH };
struct SynthEvent {
  EventType type;
  int key;
  float value;
};

struct Voice {
  uint8_t stage;   // 0 free, 1 attack, 2 decay/sustain, 3 release
  int key;
  uint32_t age;
  uint32_t tick;   // ms since the note started
  float freq;
  float pitch;     // current pitch, log2 of Hz
  float target;    // pitch it slides to
  float slide;     // share of the way covered each ms
  float env;
  float fenv;
  float ph[5];
  float samp;      // position in the WAV, negative = start
  float ic1, ic2;
  float harmPh[2];    // phases of the harmony voices
  float harmOct[2];   // current interval over the note, in octaves
  float harmGoal[2];  // interval it slides to
  float harmLev[2];   // current volume
};

static QueueHandle_t eventQueue = nullptr;
static TaskHandle_t synthTask = nullptr;
static int16_t pcm[BUF_COUNT][BLOCK_LEN];
static Voice voices[VOICE_COUNT];
static int16_t echoBuf[ECHO_LEN];
static float sineTable[2049];
static float softTable[2049];   // warm wave for the harmony
static int16_t scopeRing[FFT_LEN];
static volatile uint32_t scopePos = 0;

// Note keys held right now, one bit per key. The audio task releases every
// voice whose key is not here: it does not depend on any event.
static volatile uint32_t heldMask = 0;

// Tilt effects: the screen writes them and the audio reads them
static volatile float tiltVib = 0.0f;      // 0-1
static volatile float tiltWah = 0.0f;      // 0-1
static volatile float tiltBright = 0.0f;   // -1 to 1

// Pitch that really sounds, to draw the slide
static volatile float livePitch = 0.0f;    // log2 of Hz, 0 = nothing has sounded yet
static volatile bool liveSounding = false;

// State touched only by the audio task
static int curSound = 0;
static int nextSound = 0;
static float duck = 1.0f;
static float brightTarget = 0.0f;
static float brightNow = 0.0f;
static float echoNow = 0.0f;
static float chorusNow = 0.0f;
static float roomNow = 0.0f;
static float lfoPhase = 0.0f;
static float timbrePhase = 0.0f;
static uint32_t ageCounter = 0;
static int echoPos = 0;
static float coefDec = 0.0f, coefRel = 0.0f, coefFilt = 0.0f;
static float rumble = 0.0f;
static float peakNow = 0.0f;
static float tiltVibNow = 0.0f;
static float tiltWahNow = 0.0f;
static float wahPhase = 0.0f;
static float wahFreq = 1000.0f;
static int glideLevel = GLIDE_DEFAULT;
static float glideCoef = 1.0f;
static float glideSeqCoef = 1.0f;
static int harmLevel = HARM_DEFAULT;
static float keyPitch[SEQ_KEY];
static uint32_t keyOrder[SEQ_KEY];     // order of the key presses, 0 = released
static uint32_t orderCounter = 0;
static float lastKeyPitch = 0.0f;
static float lastSeqPitch = 0.0f;
static uint32_t noiseSeed = 22222;

static inline float noiseNext() {
  noiseSeed = noiseSeed * 1664525UL + 1013904223UL;
  return (float)(int32_t)noiseSeed * 4.6566e-10f;
}

static inline float sineAt(float p) {
  int32_t q = (int32_t)(p * 65536.0f);
  int32_t i = (q >> 5) & 2047;
  float f = (float)(q & 31) * 0.03125f;
  return sineTable[i] + (sineTable[i + 1] - sineTable[i]) * f;
}

static inline float softAt(float p) {
  int32_t q = (int32_t)(p * 65536.0f);
  int32_t i = (q >> 5) & 2047;
  float f = (float)(q & 31) * 0.03125f;
  return softTable[i] + (softTable[i + 1] - softTable[i]) * f;
}

static inline float blep(float t, float dt) {
  if (t < dt) {
    t /= dt;
    return t + t - t * t - 1.0f;
  }
  if (t > 1.0f - dt) {
    t = (t - 1.0f) / dt;
    return t * t + t + t + 1.0f;
  }
  return 0.0f;
}

static inline float sawAt(float p, float dt) {
  return 2.0f * p - 1.0f - blep(p, dt);
}

static inline float pulseAt(float p, float dt, float w) {
  float q = p - w;
  if (q < 0.0f) q += 1.0f;
  float s = (p < w) ? 1.0f : -1.0f;
  s += blep(p, dt) - blep(q, dt);
  return s - (2.0f * w - 1.0f);   // no DC offset
}

static inline void advancePhase(float& p, float inc) {
  p += inc;
  if (p >= 1.0f) p -= (float)(int)p;
}

static float smoothCoef(float seconds) {
  return expf(-(float)CTRL_LEN / (seconds * (float)RATE_HZ));
}

static float midiFreq(int midi) {
  return 440.0f * powf(2.0f, (float)(midi - 69) / 12.0f);
}

// ---- Chorus: two copies that move in opposite directions
static const int CHORUS_LEN = 1024;
static float chorusBuf[CHORUS_LEN];
static int chorusPos = 0;
static float chorusPhase = 0.0f;
static float chorusDelay = 420.0f;

static inline float chorusTap(float delaySamples) {
  float r = (float)chorusPos - delaySamples;
  if (r < 0.0f) r += (float)CHORUS_LEN;
  int i = (int)r;
  float f = r - (float)i;
  float a = chorusBuf[i & (CHORUS_LEN - 1)];
  float b = chorusBuf[(i + 1) & (CHORUS_LEN - 1)];
  return a + (b - a) * f;
}

// ---- Room: four damped combs and two all-passes
static float combA[1031];
static float combB[1187];
static float combC[1321];
static float combD[1453];
static float passA[367];
static float passB[127];
static float* const COMB_BUF[4] = {combA, combB, combC, combD};
static const int COMB_LEN[4] = {1031, 1187, 1321, 1453};
static int combPos[4] = {0, 0, 0, 0};
static float combLow[4] = {0.0f, 0.0f, 0.0f, 0.0f};
static int passPosA = 0;
static int passPosB = 0;

static inline float allPass(float* buf, int len, int& pos, float x) {
  float y = buf[pos];
  float v = x + 0.5f * y;
  buf[pos] = v;
  if (++pos >= len) pos = 0;
  return y - 0.5f * v;
}

static inline float roomTick(float in) {
  float sum = 0.0f;
  for (int i = 0; i < 4; i++) {
    float* buf = COMB_BUF[i];
    float y = buf[combPos[i]];
    combLow[i] += (y - combLow[i]) * 0.55f;
    buf[combPos[i]] = in + combLow[i] * 0.83f;
    if (++combPos[i] >= COMB_LEN[i]) combPos[i] = 0;
    sum += y;
  }
  sum *= 0.4f;
  sum = allPass(passA, 367, passPosA, sum);
  return allPass(passB, 127, passPosB, sum);
}

static void applySound(int s) {
  curSound = s;
  const SoundDef& d = soundAt(s);
  coefDec = 1.0f - smoothCoef(d.dec);
  coefRel = smoothCoef(d.rel);
  coefFilt = smoothCoef(d.fdec);
}

// ---- Harmony
// Pure interval in octaves: 6/5, 5/4, 3/2 and 8/5
static float pureInterval(int semitones) {
  switch (semitones) {
    case 3:  return 0.263034f;
    case 4:  return 0.321928f;
    case 7:  return 0.584963f;
    default: return 0.678072f;
  }
}

// Picks the chord of a note; with snap it starts in tune, without sliding
static void setHarmony(Voice& v, float pitch, bool snap) {
  int midi = (int)(69.0f + 12.0f * (pitch - LOG2_A4) + 0.5f);
  if (midi < 0) midi = 0;
  int pc = midi % 12;
  v.harmGoal[0] = pureInterval(HARM_SEMI_A[pc]);
  v.harmGoal[1] = pureInterval(HARM_SEMI_B[pc]);
  if (snap) {
    v.harmOct[0] = v.harmGoal[0];
    v.harmOct[1] = v.harmGoal[1];
  }
}

// The harmony steps aside when the fingers already make their own chord
static bool harmonyFits(const Voice& v) {
  if (harmLevel == 0) return false;
  uint32_t held = heldMask;
  if (v.key >= SEQ_KEY) return held == 0;
  return glideLevel > 0 || (held & (held - 1)) == 0;
}

// ---- Glide
// Newest voice from the keys (not the melody), -1 if none
static int newestKeyVoice(bool heldOnly) {
  int best = -1;
  for (int i = 0; i < VOICE_COUNT; i++) {
    const Voice& v = voices[i];
    if (v.stage == 0 || v.key >= SEQ_KEY) continue;
    if (heldOnly && v.stage == 3) continue;
    if (best < 0 || v.age > voices[best].age) best = i;
  }
  return best;
}

static void applyGlide(int level) {
  bool wasOff = glideLevel == 0;
  glideLevel = level;
  float sec = GLIDE_SECONDS[level];
  glideCoef = (level > 0) ? 1.0f - smoothCoef(sec) : 1.0f;
  // The melody slides for 45 ms at most, so fast notes stay in tune
  glideSeqCoef = (level > 0) ? 1.0f - smoothCoef(sec > 0.045f ? 0.045f : sec) : 1.0f;
  if (wasOff && level > 0) {
    // With glide only one note sounds: the last one of a chord stays
    int keep = newestKeyVoice(true);
    for (int i = 0; i < VOICE_COUNT; i++) {
      Voice& v = voices[i];
      if (i != keep && v.key < SEQ_KEY && (v.stage == 1 || v.stage == 2)) v.stage = 3;
    }
  }
}

// Takes a voice that already sounds to another note without cutting the wave
static void slideVoice(Voice& v, int key, float pitch, bool fresh) {
  v.key = key;
  v.target = pitch;
  v.slide = glideCoef;
  v.tick = 0;
  v.age = ++ageCounter;
  v.stage = 1;
  if (fresh) {
    v.fenv = 1.0f;
    v.samp = -1.0f;
  }
  setHarmony(v, pitch, false);
  lastKeyPitch = pitch;
}

static void voiceOn(int key, float freq) {
  float pitch = log2f(freq);
  bool isKey = key < SEQ_KEY;
  if (isKey) {
    keyPitch[key] = pitch;
    keyOrder[key] = ++orderCounter;
    if (glideLevel > 0) {
      int held = newestKeyVoice(true);
      if (held >= 0) {
        slideVoice(voices[held], key, pitch, false);
        return;
      }
      int tail = newestKeyVoice(false);
      if (tail >= 0) {
        slideVoice(voices[tail], key, pitch, true);
        return;
      }
    }
  }

  int pick = -1;
  for (int i = 0; i < VOICE_COUNT; i++) {
    if (voices[i].stage != 0 && voices[i].key == key) { pick = i; break; }
  }
  if (pick < 0) {
    for (int i = 0; i < VOICE_COUNT; i++) {
      if (voices[i].stage == 0) { pick = i; break; }
    }
  }
  if (pick < 0) {
    float low = 10.0f;
    for (int i = 0; i < VOICE_COUNT; i++) {
      if (voices[i].stage == 3 && voices[i].env < low) { low = voices[i].env; pick = i; }
    }
  }
  if (pick < 0) {
    pick = 0;
    for (int i = 1; i < VOICE_COUNT; i++) {
      if (voices[i].age < voices[pick].age) pick = i;
    }
  }
  Voice& v = voices[pick];
  if (v.stage == 0) {
    // Wide sounds start with random phases so each note breathes
    EngineType eng = soundAt(curSound).engine;
    bool loose = eng == ENG_SAWS || eng == ENG_PWM;
    v.env = 0.0f;
    for (int i = 0; i < 5; i++) v.ph[i] = loose ? (float)(esp_random() & 1023) / 1024.0f : 0.0f;
    v.ic1 = 0.0f;
    v.ic2 = 0.0f;
    for (int i = 0; i < 2; i++) {
      v.harmPh[i] = 0.0f;
      v.harmLev[i] = 0.0f;
    }
  }
  // With glide the note starts at the pitch of the previous one and travels to its own
  float from = isKey ? lastKeyPitch : lastSeqPitch;
  v.pitch = (glideLevel > 0 && from > 0.0f) ? from : pitch;
  v.target = pitch;
  v.slide = isKey ? glideCoef : glideSeqCoef;
  v.freq = exp2f(v.pitch);
  setHarmony(v, pitch, true);
  if (isKey) lastKeyPitch = pitch;
  else lastSeqPitch = pitch;
  v.key = key;
  v.fenv = 1.0f;
  v.samp = -1.0f;
  v.tick = 0;
  v.age = ++ageCounter;
  v.stage = 1;
}

// ---- Melody player: runs inside the audio, 1 ms per step
static const int MEL_MAX = 128;
static const uint8_t MEL_REST = 0;      // midi 0 = rest

struct MelNote {
  uint8_t midi;
  uint8_t dur;    // index into DURATIONS
};

static const int DUR_COUNT = 8;
static const uint8_t DURATIONS[DUR_COUNT] = {1, 2, 3, 4, 6, 8, 12, 16};   // in sixteenth notes

static MelNote playBuf[MEL_MAX];        // copy read by the audio; written only while stopped
static int playCount = 0;
static volatile bool seqActive = false; // the screen turns it on and the audio turns it off
static volatile int seqMidi = -1;       // note that sounds now, -1 none
static volatile int seqLastMidi = 60;
static volatile int seqPos = 0;
static volatile uint32_t seqSerial = 0;

// Audio task only
static bool seqRunning = false;
static uint32_t seqMask = 0;
static int seqNext = 0;
static int seqSlot = 0;
static float seqLeft = 0.0f;            // sixteenths left in the note
static float seqGate = 0.0f;
static float seqBpm = 120.0f;

static void seqHalt() {
  seqRunning = false;
  seqMask = 0;
  seqMidi = -1;
  seqActive = false;
}

static void seqTick() {
  if (!seqRunning) return;
  if (seqLeft <= 0.0f) {
    if (seqNext >= playCount) {
      seqHalt();
      return;
    }
    const MelNote& m = playBuf[seqNext];
    float len = (float)DURATIONS[m.dur];
    seqLeft += len;
    seqGate = len * 0.15f;              // a breath between equal notes
    if (seqGate > 0.4f) seqGate = 0.4f;
    seqMask = 0;
    seqPos = seqNext;
    if (m.midi != MEL_REST) {
      seqSlot ^= 1;
      seqMask = 1UL << (SEQ_KEY + seqSlot);
      voiceOn(SEQ_KEY + seqSlot, midiFreq(m.midi));
      seqMidi = m.midi;
      seqLastMidi = m.midi;
      seqSerial = seqSerial + 1;
    } else {
      seqMidi = -1;
    }
    seqNext++;
  } else if (seqLeft <= seqGate) {
    seqMask = 0;
    seqMidi = -1;
  }
  seqLeft -= seqBpm * 4.0f / 60000.0f;
}

// Harmony voices: a warm, clean wave that follows the volume of the note
static void renderHarmony(Voice& v, float* out, float bend, float env, float envStep, bool fits) {
  for (int h = 0; h < 2; h++) {
    v.harmOct[h] += (v.harmGoal[h] - v.harmOct[h]) * v.slide;
    float goal = (fits && h < harmLevel) ? HARM_GAIN : 0.0f;
    float lev = v.harmLev[h];
    float levEnd = lev + (goal - lev) * 0.04f;
    if (goal == 0.0f && levEnd < 0.0005f) levEnd = 0.0f;
    v.harmLev[h] = levEnd;
    if (lev == 0.0f && levEnd == 0.0f) continue;
    float levStep = (levEnd - lev) / (float)CTRL_LEN;
    float inc = v.freq * bend * exp2f(v.harmOct[h]) / (float)RATE_HZ;
    if (inc > 0.42f) inc = 0.42f;
    float p = v.harmPh[h];
    float e = env;
    for (int n = 0; n < CTRL_LEN; n++) {
      out[n] += softAt(p) * lev * e;
      advancePhase(p, inc);
      lev += levStep;
      e += envStep;
    }
    v.harmPh[h] = p;
  }
}

static void renderVoice(Voice& v, float* out, float vibrato, float timbre) {
  const SoundDef& d = soundAt(curSound);
  // Local copies: the editor can change the sound while it plays
  const EngineType engine = d.engine;
  const float p1 = d.p1;
  const float p2 = d.p2;
  const float drive = d.drive;
  const float gain = d.gain;

  // Pitch travels on a musical scale: equally smooth for low and high notes
  if (v.pitch != v.target) {
    v.pitch += (v.target - v.pitch) * v.slide;
    if (fabsf(v.target - v.pitch) < 0.0005f) v.pitch = v.target;
    v.freq = exp2f(v.pitch);
  }

  float env = v.env;
  float envEnd = env;
  bool finished = false;
  if (v.stage == 1) {
    envEnd = env + (float)CTRL_LEN / (d.atk * (float)RATE_HZ);
    if (envEnd >= 1.0f) { envEnd = 1.0f; v.stage = 2; }
  } else if (v.stage == 2) {
    envEnd = env + (d.sus - env) * coefDec;
  } else {
    envEnd = env * coefRel;
    if (envEnd < 0.0005f) { envEnd = 0.0f; finished = true; }
  }
  float envStep = (envEnd - env) / (float)CTRL_LEN;
  float fe = v.fenv;
  float feEnd = fe * coefFilt;
  float feStep = (feEnd - fe) / (float)CTRL_LEN;

  float bend = 1.0f + vibrato * (d.vib + 0.028f * tiltVibNow);
  bool fits = harmonyFits(v);
  renderHarmony(v, out, bend, env, envStep, fits);

  float freq = v.freq * d.shift * bend;
  if (d.penv != 0.0f) freq *= exp2f(d.penv * fe);
  if (engine == ENG_CHIP) {
    // The arpeggio walks the same chord as the harmony
    float arp[4] = {0.0f, 0.584963f, 1.0f, 0.584963f};
    if (fits) {
      arp[1] = v.harmOct[0];
      arp[2] = (harmLevel > 1) ? v.harmOct[1] : 1.0f;
      arp[3] = (harmLevel > 1) ? 1.0f : v.harmOct[0];
    }
    freq *= exp2f(arp[(v.tick / 60) & 3]);
  }
  v.tick++;
  float inc = freq / (float)RATE_HZ;
  if (inc > 0.42f) inc = 0.42f;

  // The timbre LFO moves the filter, the formant or the pulse width
  bool lfoFilter = engine != ENG_RESO && engine != ENG_PWM;
  float track = sqrtf(v.freq / 261.6f);
  float fc = d.cutoff * track * exp2f(d.envOct * fe + brightNow + (lfoFilter ? timbre * d.lfoAmt : 0.0f));
  float damp = d.damp;
  if (tiltWahNow > 0.0f) {
    // Tilt wah: takes the filter to a resonant sweep
    fc *= powf(wahFreq / fc, tiltWahNow);
    if (damp > 0.3f) damp += (0.3f - damp) * tiltWahNow;
  }
  if (fc < 80.0f) fc = 80.0f;
  if (fc > 12500.0f) fc = 12500.0f;
  float g = tanf(3.14159265f * fc / (float)RATE_HZ);
  float a1 = 1.0f / (1.0f + g * (g + damp));
  float a2 = g * a1;
  float a3 = g * a2;

  float fmIndex = p2 * 0.159155f * exp2f(brightNow * 0.6f);
  float incUp = inc * (1.0f + p1);
  float incDown = inc * (1.0f - p1);
  float incUpIn = inc * (1.0f + p1 * 0.45f);
  float incDownIn = inc * (1.0f - p1 * 0.45f);
  float width = 0.5f + d.lfoAmt * timbre;
  if (width < 0.06f) width = 0.06f;
  if (width > 0.94f) width = 0.94f;
  float formant = p1 + d.lfoAmt * timbre;
  // Bell partials; the ones that do not fit in the band stay silent
  float part2 = (inc * p1 < 0.45f) ? 0.30f : 0.0f;
  float part3 = (inc * 6.0f < 0.45f) ? 0.22f : 0.0f;
  float part4 = (inc * 8.0f < 0.45f) ? 0.18f : 0.0f;
  // Organ pipes
  float pipe2 = (inc * 2.0f < 0.45f) ? 0.24f : 0.0f;
  float pipe3 = (inc * 3.0f < 0.45f) ? 0.24f * p1 : 0.0f;
  float pipe4 = (inc * 4.0f < 0.45f) ? 0.17f * p1 : 0.0f;

  // WAV: at its original pitch on C4
  const int16_t* smp = sampleBuf;
  int smpLen = (engine == ENG_SAMPLE && smp && sampleReady) ? sampleLen : 0;
  float smpEnd = (float)(smpLen - 1);
  float smpStart = p2 * smpEnd;
  float smpInc = freq / 261.6256f * sampleRate / (float)RATE_HZ;
  bool smpLoop = p1 > 0.5f;
  float sp = v.samp;
  if (smpLen > 0 && sp < 0.0f) sp = smpStart;

  for (int n = 0; n < CTRL_LEN; n++) {
    float s = 0.0f;
    switch (engine) {
      case ENG_ACID: {
        // Saw with a square one octave below
        s = 0.62f * sawAt(v.ph[0], inc) + 0.22f * pulseAt(v.ph[1], inc * 0.5f, 0.5f);
        advancePhase(v.ph[0], inc);
        advancePhase(v.ph[1], inc * 0.5f);
        break;
      }
      case ENG_SAWS: {
        // Five detuned saws
        s = 0.30f * (sawAt(v.ph[0], inc) + sawAt(v.ph[1], incUp) + sawAt(v.ph[2], incDown) +
                     sawAt(v.ph[3], incUpIn) + sawAt(v.ph[4], incDownIn));
        advancePhase(v.ph[0], inc);
        advancePhase(v.ph[1], incUp);
        advancePhase(v.ph[2], incDown);
        advancePhase(v.ph[3], incUpIn);
        advancePhase(v.ph[4], incDownIn);
        break;
      }
      case ENG_RESO: {
        // Two formants restarted every cycle: sounds like a machine voice
        float p = v.ph[0];
        float f1 = formant + p2 * fe;
        s = (0.55f * sineAt(p * f1) + 0.26f * sineAt(p * f1 * 2.0f)) * (1.0f - p) + 0.45f * sineAt(p);
        advancePhase(v.ph[0], inc);
        break;
      }
      case ENG_BASS: {
        // Two saws that beat slowly against each other, plus a square
        s = 0.38f * (sawAt(v.ph[0], inc) + sawAt(v.ph[1], inc * 1.004f)) + 0.34f * pulseAt(v.ph[0], inc, p1);
        advancePhase(v.ph[0], inc);
        advancePhase(v.ph[1], inc * 1.004f);
        break;
      }
      case ENG_FM: {
        float m = sineAt(v.ph[1]) * fmIndex * (0.25f + 0.75f * fe);
        s = 0.58f * sineAt(v.ph[0] + m) + 0.42f * sineAt(v.ph[2] - m);
        advancePhase(v.ph[0], inc);
        advancePhase(v.ph[1], inc * p1);
        advancePhase(v.ph[2], inc * 1.003f);
        break;
      }
      case ENG_CHIP: {
        // The pulse narrows as it sounds and carries a low octave
        s = 0.58f * pulseAt(v.ph[0], inc, p1 + 0.22f * fe) + 0.24f * pulseAt(v.ph[1], inc * 0.5f, 0.5f);
        advancePhase(v.ph[0], inc);
        advancePhase(v.ph[1], inc * 0.5f);
        break;
      }
      case ENG_RING: {
        // Tuned bell: all its partials are harmonics of the note and fade sooner
        // the higher they are, with a ring strike at the start
        float car = sineAt(v.ph[1]);
        s = 0.56f * sineAt(v.ph[0]) + part2 * (0.35f + 0.65f * fe) * car +
            part3 * (0.10f + 0.90f * fe) * sineAt(v.ph[2]) +
            part4 * fe * fe * sineAt(v.ph[3]) +
            0.14f * fe * pulseAt(v.ph[0], inc, 0.5f) * car;
        advancePhase(v.ph[0], inc);
        advancePhase(v.ph[1], inc * p1);
        advancePhase(v.ph[2], inc * 6.0f);
        advancePhase(v.ph[3], inc * 8.0f);
        break;
      }
      case ENG_PWM: {
        // Two moving pulses, a saw and a shimmer one octave up
        s = 0.34f * (pulseAt(v.ph[0], incUp, width) + pulseAt(v.ph[1], incDown, 1.0f - width)) +
            0.26f * sawAt(v.ph[2], inc) + 0.20f * sineAt(v.ph[3]);
        advancePhase(v.ph[0], incUp);
        advancePhase(v.ph[1], incDown);
        advancePhase(v.ph[2], inc);
        advancePhase(v.ph[3], inc * 2.002f);
        break;
      }
      case ENG_ORGAN: {
        // Five pipes: fundamental, low octave and three harmonics
        s = 0.40f * sineAt(v.ph[0]) + pipe2 * sineAt(v.ph[1]) + pipe3 * sineAt(v.ph[2]) +
            pipe4 * sineAt(v.ph[3]) + 0.20f * sineAt(v.ph[4]);
        advancePhase(v.ph[0], inc);
        advancePhase(v.ph[1], inc * 2.0f);
        advancePhase(v.ph[2], inc * 3.0f);
        advancePhase(v.ph[3], inc * 4.0f);
        advancePhase(v.ph[4], inc * 0.5f);
        break;
      }
      case ENG_WIND: {
        // Round tone mixed with air
        s = (1.0f - p1) * 0.85f * softAt(v.ph[0]) + p1 * 0.95f * noiseNext();
        advancePhase(v.ph[0], inc);
        break;
      }
      case ENG_SAMPLE: {
        if (smpLen > 0 && sp < smpEnd) {
          int i = (int)sp;
          float f = sp - (float)i;
          float a = (float)smp[i];
          float b = (float)smp[i + 1];
          s = (a + (b - a) * f) * (0.95f / 32768.0f);
          sp += smpInc;
          if (smpLoop && sp >= smpEnd) {
            sp -= smpEnd - smpStart;
            if (sp >= smpEnd) sp = smpStart;
          }
        }
        break;
      }
      default:
        break;
    }
    float v3 = s - v.ic2;
    float v1 = a1 * v.ic1 + a2 * v3;
    float v2 = v.ic2 + a2 * v.ic1 + a3 * v3;
    v.ic1 = 2.0f * v1 - v.ic1;
    v.ic2 = 2.0f * v2 - v.ic2;
    float y = v2 * env;
    if (drive > 0.0f) {
      y *= drive;
      y = y / (1.0f + fabsf(y));
    }
    out[n] += y * gain;
    env += envStep;
    fe += feStep;
  }
  v.env = envEnd;
  v.fenv = feEnd;
  v.samp = sp;
  // A WAV without loop that reaches its end releases the note by itself
  if (smpLen > 0 && !smpLoop && sp >= smpEnd && (v.stage == 1 || v.stage == 2)) v.stage = 3;
  if (finished) v.stage = 0;
}

static void handleEvents() {
  SynthEvent e;
  while (xQueueReceive(eventQueue, &e, 0) == pdTRUE) {
    switch (e.type) {
      case EV_ON:
        voiceOn(e.key, e.value);
        break;
      case EV_SOUND:
        nextSound = e.key;
        break;
      case EV_BRIGHT:
        brightTarget = e.value;
        break;
      case EV_PLAY:
        seqNext = e.key;
        seqBpm = e.value;
        seqLeft = 0.0f;
        seqMask = 0;
        lastSeqPitch = 0.0f;   // the first note starts in tune
        seqRunning = true;
        break;
      case EV_STOP:
        seqHalt();
        break;
      case EV_TEMPO:
        seqBpm = e.value;
        break;
      case EV_GLIDE:
        applyGlide(e.key);
        break;
      case EV_HARM:
        harmLevel = e.key;
        break;
      case EV_REFRESH:
        applySound(curSound);   // the editor changed the times
        break;
    }
  }
}

// Releases every voice whose key is no longer held. With glide, if another key
// is still held, the voice slides back to it.
static void releaseVoices() {
  uint32_t held = heldMask | seqMask;
  int back = -1;
  for (int k = 0; k < SEQ_KEY; k++) {
    if (!(held & (1UL << k))) keyOrder[k] = 0;
    else if (keyOrder[k] != 0 && (back < 0 || keyOrder[k] > keyOrder[back])) back = k;
  }
  for (int i = 0; i < VOICE_COUNT; i++) {
    Voice& v = voices[i];
    if (v.stage != 1 && v.stage != 2) continue;
    if (held & (1UL << v.key)) continue;
    if (v.tick < MIN_NOTE_MS) continue;
    if (glideLevel > 0 && v.key < SEQ_KEY && back >= 0) slideVoice(v, back, keyPitch[back], false);
    else v.stage = 3;
  }
}

// Moves an effect towards its value without jumps; released, it reaches exact zero
static void glideEffect(float& now, float target) {
  now += (target - now) * 0.03f;
  if (target == 0.0f && now < 0.0005f) now = 0.0f;
}

// Tells the screen the pitch of the newest voice
static void publishPitch() {
  int best = -1;
  for (int i = 0; i < VOICE_COUNT; i++) {
    if (voices[i].stage != 1 && voices[i].stage != 2) continue;
    if (best < 0 || voices[i].age > voices[best].age) best = i;
  }
  if (best >= 0) livePitch = voices[best].pitch;
  liveSounding = best >= 0;
}

static void renderBlock(int16_t* dst) {
  float mix[CTRL_LEN];
  uint32_t sp = scopePos;
  for (int off = 0; off < BLOCK_LEN; off += CTRL_LEN) {
    seqTick();
    releaseVoices();
    // Sound change with a 4 ms fade; held notes go on with the new one
    if (nextSound != curSound && duck <= 0.0f) {
      applySound(nextSound);
      for (int i = 0; i < VOICE_COUNT; i++) {
        if (voices[i].stage == 1 || voices[i].stage == 2) {
          voices[i].stage = 1;
          voices[i].env = 0.0f;
          voices[i].fenv = 1.0f;
          voices[i].samp = -1.0f;
          voices[i].tick = 0;
        } else {
          voices[i].stage = 0;
        }
      }
    }
    float duckStep = (nextSound != curSound) ? -1.0f / 128.0f : 1.0f / 128.0f;
    const SoundDef& snd = soundAt(curSound);

    // The brightness from the keys and from the tilt add up
    float brightSum = brightTarget + 2.0f * tiltBright;
    if (brightSum > 2.9f) brightSum = 2.9f;
    if (brightSum < -2.9f) brightSum = -2.9f;
    brightNow += (brightSum - brightNow) * 0.03f;
    glideEffect(tiltVibNow, tiltVib);
    glideEffect(tiltWahNow, tiltWah);
    wahPhase += 2.4f * (float)CTRL_LEN / (float)RATE_HZ;
    if (wahPhase >= 1.0f) wahPhase -= 1.0f;
    if (tiltWahNow > 0.0f) wahFreq = 1000.0f * exp2f(1.6f * sineAt(wahPhase));

    echoNow += (snd.echo - echoNow) * 0.02f;
    chorusNow += (snd.chorus - chorusNow) * 0.02f;
    roomNow += (snd.room - roomNow) * 0.02f;
    lfoPhase += 5.3f * (float)CTRL_LEN / (float)RATE_HZ;
    if (lfoPhase >= 1.0f) lfoPhase -= 1.0f;
    float vibrato = sineAt(lfoPhase);
    timbrePhase += snd.lfoHz * (float)CTRL_LEN / (float)RATE_HZ;
    if (timbrePhase >= 1.0f) timbrePhase -= 1.0f;
    float timbre = sineAt(timbrePhase);
    chorusPhase += 0.55f * (float)CTRL_LEN / (float)RATE_HZ;
    if (chorusPhase >= 1.0f) chorusPhase -= 1.0f;
    float chorusStep = (420.0f + 130.0f * sineAt(chorusPhase) - chorusDelay) / (float)CTRL_LEN;

    for (int n = 0; n < CTRL_LEN; n++) mix[n] = 0.0f;
    for (int i = 0; i < VOICE_COUNT; i++) {
      if (voices[i].stage != 0) renderVoice(voices[i], mix, vibrato, timbre);
    }
    for (int n = 0; n < CTRL_LEN; n++) {
      duck += duckStep;
      if (duck > 1.0f) duck = 1.0f;
      if (duck < 0.0f) duck = 0.0f;
      float dry = mix[n] * 0.34f * duck;

      // Chorus
      chorusBuf[chorusPos] = dry;
      chorusDelay += chorusStep;
      float copies = chorusTap(chorusDelay) + chorusTap(840.0f - chorusDelay);
      chorusPos = (chorusPos + 1) & (CHORUS_LEN - 1);
      dry = dry * (1.0f - 0.25f * chorusNow) + copies * 0.5f * chorusNow;

      // Echo
      float wet = (float)echoBuf[echoPos] / 32768.0f;
      float fb = dry + wet * 0.36f;
      if (fb > 0.99f) fb = 0.99f;
      if (fb < -0.99f) fb = -0.99f;
      echoBuf[echoPos] = (int16_t)(fb * 32767.0f);
      if (++echoPos >= ECHO_LEN) echoPos = 0;

      // Room
      float x = dry + wet * echoNow;
      x += roomTick(x) * roomNow;

      // Removes the rumble the speaker cannot play
      rumble += (x - rumble) * 0.014f;
      x -= rumble;

      // Limiter: big chords do not break or get dirty
      float mag = fabsf(x);
      peakNow *= 0.9998f;
      if (mag > peakNow) peakNow = mag;
      if (peakNow > 1.0f) x /= peakNow;

      if (x > 1.5f) x = 1.5f;
      if (x < -1.5f) x = -1.5f;
      x = x - x * x * x * 0.148148f;
      int16_t sample = (int16_t)(x * 29000.0f);
      dst[off + n] = sample;
      scopeRing[sp & (FFT_LEN - 1)] = sample;
      sp++;
    }
  }
  scopePos = sp;
  publishPitch();
}

static void synthTaskMain(void*) {
  int idx = 0;
  for (;;) {
    if (M5Cardputer.Speaker.isPlaying((uint8_t)0) >= 2) {
      vTaskDelay(1);
      continue;
    }
    handleEvents();
    renderBlock(pcm[idx]);
    const int16_t* data = pcm[idx];
    if (!M5Cardputer.Speaker.playRaw(data, (size_t)BLOCK_LEN, (uint32_t)RATE_HZ, false, 1, 0, false)) {
      vTaskDelay(10);
    }
    idx = (idx + 1) % BUF_COUNT;
  }
}

static void sendEvent(EventType type, int key, float value) {
  if (!eventQueue) return;
  SynthEvent e;
  e.type = type;
  e.key = key;
  e.value = value;
  xQueueSend(eventQueue, &e, pdMS_TO_TICKS(20));
}

// ---------------------------------------------------------------- Sound analysis
static const int BAR_COUNT = 38;
static float fftRe[FFT_LEN];
static float fftIm[FFT_LEN];
static float fftWin[FFT_LEN];
static float twCos[FFT_LEN / 2];
static float twSin[FFT_LEN / 2];
static float barEdge[BAR_COUNT + 1];
static float barLevel[BAR_COUNT];

static void prepareTables() {
  const float twoPi = 6.2831853f;
  for (int i = 0; i <= 2048; i++) {
    float a = twoPi * (float)i / 2048.0f;
    sineTable[i] = sinf(a);
    softTable[i] = (sinf(a) + 0.28f * sinf(2.0f * a) + 0.14f * sinf(3.0f * a) + 0.05f * sinf(4.0f * a)) * 0.8f;
  }
  for (int i = 0; i < FFT_LEN; i++) fftWin[i] = 0.5f - 0.5f * cosf(twoPi * (float)i / (float)FFT_LEN);
  for (int i = 0; i < FFT_LEN / 2; i++) {
    twCos[i] = cosf(twoPi * (float)i / (float)FFT_LEN);
    twSin[i] = -sinf(twoPi * (float)i / (float)FFT_LEN);
  }
  for (int i = 0; i <= BAR_COUNT; i++) {
    float f = 90.0f * powf(11000.0f / 90.0f, (float)i / (float)BAR_COUNT);
    barEdge[i] = f * (float)FFT_LEN / (float)RATE_HZ;
  }
}

static void runFft() {
  int j = 0;
  for (int i = 1; i < FFT_LEN; i++) {
    int bit = FFT_LEN >> 1;
    while (j & bit) {
      j ^= bit;
      bit >>= 1;
    }
    j |= bit;
    if (i < j) {
      float t = fftRe[i];
      fftRe[i] = fftRe[j];
      fftRe[j] = t;
    }
  }
  for (int len = 2; len <= FFT_LEN; len <<= 1) {
    int half = len >> 1;
    int step = FFT_LEN / len;
    for (int i = 0; i < FFT_LEN; i += len) {
      for (int k = 0; k < half; k++) {
        float wr = twCos[k * step];
        float wi = twSin[k * step];
        int a = i + k;
        int b = a + half;
        float tr = fftRe[b] * wr - fftIm[b] * wi;
        float ti = fftRe[b] * wi + fftIm[b] * wr;
        fftRe[b] = fftRe[a] - tr;
        fftIm[b] = fftIm[a] - ti;
        fftRe[a] += tr;
        fftIm[a] += ti;
      }
    }
  }
}

static void updateSpectrum() {
  uint32_t start = scopePos;
  for (int i = 0; i < FFT_LEN; i++) {
    fftRe[i] = (float)scopeRing[(start + (uint32_t)i) & (FFT_LEN - 1)] / 32768.0f * fftWin[i];
    fftIm[i] = 0.0f;
  }
  runFft();
  for (int i = 0; i < FFT_LEN / 2; i++) {
    fftRe[i] = sqrtf(fftRe[i] * fftRe[i] + fftIm[i] * fftIm[i]) / 256.0f;
  }
  for (int b = 0; b < BAR_COUNT; b++) {
    float lo = barEdge[b];
    float hi = barEdge[b + 1];
    float m = 0.0f;
    if (hi - lo < 1.5f) {
      float c = (lo + hi) * 0.5f;
      int k = (int)c;
      m = fftRe[k] + (fftRe[k + 1] - fftRe[k]) * (c - (float)k);
    } else {
      for (int k = (int)lo; k <= (int)hi && k < FFT_LEN / 2; k++) {
        if (fftRe[k] > m) m = fftRe[k];
      }
    }
    float db = 20.0f * log10f(m + 0.000001f) + 10.0f * (float)b / (float)BAR_COUNT;
    float target = (db + 62.0f) / 52.0f;
    if (target < 0.0f) target = 0.0f;
    if (target > 1.0f) target = 1.0f;

    if (target > barLevel[b]) {
      barLevel[b] += (target - barLevel[b]) * 0.75f;
    } else {
      barLevel[b] -= 0.05f;
      if (barLevel[b] < target) barLevel[b] = target;
    }
  }
}

// ---------------------------------------------------------------- Keyboard
static const int NOTE_KEYS = 16;
static const char NOTE_CHARS[NOTE_KEYS + 1] = "awsedftgyhujkolp";

enum ControlId { CT_PREV = 8, CT_NEXT, CT_BR_UP, CT_BR_DOWN, CT_OCT_DOWN, CT_OCT_UP, CT_VOL_DOWN, CT_VOL_UP, CT_COUNT };
static const char CTRL_MAIN[CT_COUNT + 1] = "12345678,/;.zx-=";
static const char CTRL_ALT[CT_COUNT + 1]  = "!@#$%^&*<?:>ZX_+";

enum ExtraId {
  EX_ENTER, EX_PLAY, EX_DEL, EX_REST, EX_CLEAR, EX_SLOWER, EX_FASTER, EX_TILT, EX_GLIDE, EX_HARM,
  EX_BANK, EX_EDIT, EX_COUNT
};

static bool noteDown[NOTE_KEYS];
static int noteMidi[NOTE_KEYS];        // real note each key was pressed with
static uint32_t noteOrder[NOTE_KEYS];  // order they were pressed in
static int shownMidi = 60;             // note shown large
static bool ctrlDown[CT_COUNT];
static uint32_t ctrlRepeat[CT_COUNT];
static bool extraDown[EX_COUNT];
static uint32_t extraRepeat[EX_COUNT];

static int uiSound = 0;
static int uiBright = 5;   // 0-10
static int uiOctave = 4;   // 2-6
static int uiVolume = 6;   // 0-9
static int uiGlide = GLIDE_DEFAULT;
static int uiHarm = HARM_DEFAULT;
static uint32_t lastNoteMs = 0;
static int lastNoteKey = 0;
static uint32_t noteSerial = 0;   // counts the notes played
static bool ready = false;
static uint32_t lastFrameMs = 0;

// ---------------------------------------------------------------- Melody
static const char* const NOTE_NAMES[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
static const int BPM_MIN = 40;
static const int BPM_MAX = 240;
static const uint8_t SAVE_VERSION = 1;
static const char* const SAVE_SPACE = "espiro_mel";

static bool melodyMode = false;
static MelNote melody[MEL_MAX];
static int melCount = 0;
static int melCursor = 0;   // writing happens before this note
static int melView = 0;     // first visible note
static int melDur = 3;      // quarter note
static int melBpm = 120;
static bool melDirty = false;
static uint32_t melDirtyMs = 0;
static uint32_t clearAskMs = 0;
static const char* sayText = nullptr;
static uint32_t sayMs = 0;
static int litKey = -1;            // key lit by the melody as it plays
static uint32_t seenSeqSerial = 0;

static void say(const char* text) {
  sayText = text;
  sayMs = millis();
}

// ---------------------------------------------------------------- Tilt
// The pose when the app opens is the centre. One side gives vibrato, the other
// gives wah, and forwards or backwards changes the brightness.
static const int TILT_CAL_FRAMES = 10;
static bool tiltOn = true;
static bool tiltSeen = false;     // a valid reading has arrived
static float accX = 0.0f, accY = 0.0f, accZ = 0.0f;
static int tiltCal = 0;
static float tiltZeroA = 0.0f;
static float tiltZeroB = 0.0f;

static void clearTilt() {
  tiltVib = 0.0f;
  tiltWah = 0.0f;
  tiltBright = 0.0f;
}

static void centerTilt() {
  tiltCal = 0;
  tiltZeroA = 0.0f;
  tiltZeroB = 0.0f;
  clearTilt();
}

static float wrapDegrees(float a) {
  while (a > 180.0f) a -= 360.0f;
  while (a < -180.0f) a += 360.0f;
  return a;
}

// Degrees to -1..1, with a quiet zone in the centre
static float tiltAmount(float deg) {
  float m = (fabsf(deg) - 9.0f) / 25.0f;
  if (m <= 0.0f) return 0.0f;
  if (m > 1.0f) m = 1.0f;
  return deg < 0.0f ? -m : m;
}

static void updateTilt() {
  if (!tiltOn || !M5.Imu.isEnabled()) return;
  float x = 0.0f, y = 0.0f, z = 0.0f;
  M5.Imu.getAccel(&x, &y, &z);
  float mag = sqrtf(x * x + y * y + z * z);
  if (!(mag > 0.3f)) return;
  if (!tiltSeen) {
    tiltSeen = true;
    accX = x;
    accY = y;
    accZ = z;
  }
  // Smooths the taps of the fingers on the keys
  accX += (x - accX) * 0.22f;
  accY += (y - accY) * 0.22f;
  accZ += (z - accZ) * 0.22f;
  const float toDeg = 57.29578f;
  float a = atan2f(accX, sqrtf(accY * accY + accZ * accZ)) * toDeg;
  float b = atan2f(accY, accZ) * toDeg;
  if (tiltCal < TILT_CAL_FRAMES) {
    if (tiltCal == 0) {
      tiltZeroA = a;
      tiltZeroB = b;
    }
    tiltCal++;
    tiltZeroA += (a - tiltZeroA) / (float)tiltCal;
    tiltZeroB = wrapDegrees(tiltZeroB + wrapDegrees(b - tiltZeroB) / (float)tiltCal);
    return;
  }
  float side = tiltAmount(a - tiltZeroA);
  tiltVib = side > 0.0f ? side : 0.0f;
  tiltWah = side < 0.0f ? -side : 0.0f;
  tiltBright = tiltAmount(wrapDegrees(b - tiltZeroB));
}

static void toggleTilt() {
  if (!M5.Imu.isEnabled()) {
    say("No tilt sensor");
    return;
  }
  tiltOn = !tiltOn;
  tiltSeen = false;
  centerTilt();
  say(tiltOn ? "Tilt on and centred" : "Tilt off");
}

static void cycleGlide() {
  static const char* const texts[GLIDE_COUNT] = {
    "Glide off: you can play chords", "Short glide", "Medium glide", "Long glide"};
  uiGlide = (uiGlide + 1) % GLIDE_COUNT;
  sendEvent(EV_GLIDE, uiGlide, 0.0f);
  say(texts[uiGlide]);
}

static void cycleHarmony() {
  static const char* const texts[HARM_COUNT] = {
    "Harmony off: just your note", "Duo harmony: adds a third", "Trio harmony: a full chord"};
  uiHarm = (uiHarm + 1) % HARM_COUNT;
  sendEvent(EV_HARM, uiHarm, 0.0f);
  say(texts[uiHarm]);
}

static void touchMelody() {
  melDirty = true;
  melDirtyMs = millis();
}

static void saveMelody() {
  static uint8_t blob[4 + MEL_MAX * 2];
  melDirty = false;
  blob[0] = SAVE_VERSION;
  blob[1] = (uint8_t)melCount;
  blob[2] = (uint8_t)melBpm;
  blob[3] = (uint8_t)melDur;
  for (int i = 0; i < melCount; i++) {
    blob[4 + i * 2] = melody[i].midi;
    blob[5 + i * 2] = melody[i].dur;
  }
  size_t len = (size_t)(4 + melCount * 2);
  Preferences prefs;
  bool ok = prefs.begin(SAVE_SPACE, false);
  if (ok) {
    ok = prefs.putBytes("mel", blob, len) == len;
    prefs.end();
  }
  if (!ok) say("Could not save the melody");
}

static void loadMelody() {
  static uint8_t blob[4 + MEL_MAX * 2];
  Preferences prefs;
  if (!prefs.begin(SAVE_SPACE, true)) return;
  size_t len = prefs.isKey("mel") ? prefs.getBytesLength("mel") : 0;
  if (len >= 4 && len <= sizeof(blob)) len = prefs.getBytes("mel", blob, sizeof(blob));
  else len = 0;
  prefs.end();
  if (len < 4 || blob[0] != SAVE_VERSION) return;
  int count = blob[1];
  if (count > MEL_MAX || len != (size_t)(4 + count * 2)) return;
  if (blob[2] >= BPM_MIN && blob[2] <= BPM_MAX) melBpm = blob[2];
  if (blob[3] < DUR_COUNT) melDur = blob[3];
  for (int i = 0; i < count; i++) {
    uint8_t midi = blob[4 + i * 2];
    uint8_t dur = blob[5 + i * 2];
    if (dur >= DUR_COUNT) continue;
    if (midi != MEL_REST && (midi < 24 || midi > 108)) continue;
    melody[melCount].midi = midi;
    melody[melCount].dur = dur;
    melCount++;
  }
  melCursor = melCount;
}

static void insertNote(uint8_t midi) {
  if (melCount >= MEL_MAX) {
    say("Melody full: 128 notes");
    return;
  }
  memmove(&melody[melCursor + 1], &melody[melCursor], sizeof(MelNote) * (size_t)(melCount - melCursor));
  melody[melCursor].midi = midi;
  melody[melCursor].dur = (uint8_t)melDur;
  melCount++;
  melCursor++;
  touchMelody();
}

static void deleteNote() {
  if (melCursor <= 0) return;
  memmove(&melody[melCursor - 1], &melody[melCursor], sizeof(MelNote) * (size_t)(melCount - melCursor));
  melCount--;
  melCursor--;
  touchMelody();
}

static void togglePlay() {
  if (seqActive) {
    sendEvent(EV_STOP, 0, 0.0f);
    return;
  }
  if (melCount == 0) {
    say(melodyMode ? "Write some notes first" : "No melody yet: ENTER to write one");
    return;
  }
  if (melDirty) saveMelody();
  memcpy(playBuf, melody, sizeof(MelNote) * (size_t)melCount);
  playCount = melCount;
  // In the editor it plays from the cursor; if that is at the end, from the start
  int from = (melodyMode && melCursor < melCount) ? melCursor : 0;
  seqPos = from;
  seqActive = true;
  sendEvent(EV_PLAY, from, (float)melBpm);
}

static void changeTempo(int step) {
  melBpm = constrain(melBpm + step, BPM_MIN, BPM_MAX);
  sendEvent(EV_TEMPO, 0, (float)melBpm);
  touchMelody();
}

static bool editBlocked() {
  if (!seqActive) return false;
  say("Space: stop it to edit");
  return true;
}

// ---------------------------------------------------------------- Your own sounds
static void drawFrame();

enum ParamKind : uint8_t { K_SEC, K_HZ, K_RATE, K_PCT, K_SEMI, K_OCT, K_NUM, K_YES };

struct ParamDef {
  const char* label;          // nullptr = this type does not use it
  float SoundDef::*field;
  float lo, hi;               // lo can be larger than hi: the bar runs backwards
  int steps;
  bool logScale;
  ParamKind kind;
};

struct EngineInfo {
  const char* name;
  ParamDef p[2];
  float def1, def2;
};

static const EngineInfo ENGINES[ENG_COUNT] = {
  {"Acid",   {{nullptr,        &SoundDef::p1, 0.0f, 1.0f,  1,  false, K_PCT}, {nullptr,         &SoundDef::p2, 0.0f, 8.0f, 1,  false, K_NUM}}, 0.0f, 0.0f},
  {"Saws", {{"Detune",   &SoundDef::p1, 0.0f, 0.03f, 30, false, K_PCT}, {nullptr,         &SoundDef::p2, 0.0f, 8.0f, 1,  false, K_NUM}}, 0.006f, 0.0f},
  {"Robot",   {{"Formant",     &SoundDef::p1, 1.0f, 8.0f,  28, false, K_NUM}, {"Voice punch",  &SoundDef::p2, 0.0f, 4.0f, 16, false, K_NUM}}, 3.0f, 1.0f},
  {"Bass",    {{"Pulse width",  &SoundDef::p1, 0.1f, 0.9f,  16, false, K_PCT}, {nullptr,         &SoundDef::p2, 0.0f, 8.0f, 1,  false, K_NUM}}, 0.5f, 0.0f},
  {"FM",      {{"FM ratio",&SoundDef::p1, 0.5f, 12.0f, 23, false, K_NUM}, {"FM amount",     &SoundDef::p2, 0.0f, 8.0f, 40, false, K_NUM}}, 2.0f, 1.6f},
  {"Chip",    {{"Pulse width",  &SoundDef::p1, 0.1f, 0.7f,  12, false, K_PCT}, {nullptr,         &SoundDef::p2, 0.0f, 8.0f, 1,  false, K_NUM}}, 0.25f, 0.0f},
  {"Metal",   {{"Harmonic",     &SoundDef::p1, 1.0f, 12.0f, 11, false, K_NUM}, {nullptr,         &SoundDef::p2, 0.0f, 8.0f, 1,  false, K_NUM}}, 3.0f, 0.0f},
  {"Pulse",   {{"Detune",   &SoundDef::p1, 0.0f, 0.02f, 40, false, K_PCT}, {nullptr,         &SoundDef::p2, 0.0f, 8.0f, 1,  false, K_NUM}}, 0.0035f, 0.0f},
  {"Organ",  {{"High pipes", &SoundDef::p1, 0.0f, 1.0f,  20, false, K_PCT}, {nullptr,         &SoundDef::p2, 0.0f, 8.0f, 1,  false, K_NUM}}, 0.6f, 0.0f},
  {"Wind",  {{"Breath",        &SoundDef::p1, 0.0f, 1.0f,  20, false, K_PCT}, {nullptr,         &SoundDef::p2, 0.0f, 8.0f, 1,  false, K_NUM}}, 0.5f, 0.0f},
  {"WAV",     {{"Loop",        &SoundDef::p1, 0.0f, 1.0f,  1,  false, K_YES}, {"Start",        &SoundDef::p2, 0.0f, 0.9f, 18, false, K_PCT}}, 0.0f, 0.0f},
};

// This order is stored in memory: do not change it without raising SOUND_VERSION
static const int PARAM_COUNT = 18;
static const ParamDef PARAMS[PARAM_COUNT] = {
  {"Tuning",      &SoundDef::shift,  0.25f,  4.0f,     48, true,  K_SEMI},
  {"Attack",         &SoundDef::atk,    0.002f, 3.0f,     40, true,  K_SEC},
  {"Decay",          &SoundDef::dec,    0.03f,  5.0f,     40, true,  K_SEC},
  {"Sustain",         &SoundDef::sus,    0.0f,   1.0f,     20, false, K_PCT},
  {"Release",          &SoundDef::rel,    0.02f,  4.0f,     40, true,  K_SEC},
  {"Filter",         &SoundDef::cutoff, 100.0f, 12000.0f, 40, true,  K_HZ},
  {"Filter sweep", &SoundDef::envOct, 0.0f,   5.0f,     25, false, K_OCT},
  {"Sweep decay",  &SoundDef::fdec,   0.02f,  4.0f,     40, true,  K_SEC},
  {"Resonance",     &SoundDef::damp,   1.6f,   0.1f,     30, false, K_PCT},
  {"Vibrato",        &SoundDef::vib,    0.0f,   0.06f,    30, false, K_PCT},
  {"Pitch jump",  &SoundDef::penv,   -3.0f,  3.0f,     24, false, K_OCT},
  {"LFO speed",  &SoundDef::lfoHz,  0.1f,   12.0f,    40, true,  K_RATE},
  {"LFO amount",     &SoundDef::lfoAmt, 0.0f,   3.0f,     30, false, K_PCT},
  {"Echo",            &SoundDef::echo,   0.0f,   0.6f,     20, false, K_PCT},
  {"Chorus",           &SoundDef::chorus, 0.0f,   1.0f,     20, false, K_PCT},
  {"Room",           &SoundDef::room,   0.0f,   0.8f,     20, false, K_PCT},
  {"Drive",     &SoundDef::drive,  0.0f,   4.0f,     20, false, K_PCT},
  {"Volume",        &SoundDef::gain,   0.1f,   1.4f,     26, false, K_PCT},
};

static const int COLOR_COUNT = 10;
static const uint8_t PALETTE[COLOR_COUNT][3] = {
  {84, 220, 240}, {80, 230, 130}, {170, 240, 60}, {240, 226, 80}, {255, 150, 60},
  {255, 84, 84}, {255, 92, 176}, {170, 130, 255}, {90, 150, 255}, {170, 180, 200},
};

// Editor rows: type, two of that type, the common ones and the colour
static const int ROW_TYPE = 0;
static const int ROW_P1 = 1;
static const int ROW_P2 = 2;
static const int ROW_PARAM = 3;
static const int ROW_COLOR = ROW_PARAM + PARAM_COUNT;
static const int ROW_MAX = ROW_COLOR + 1;

static bool editMode = false;
static bool fileMode = false;
static int editRow = 0;
static int editTop = 0;
static uint8_t userDirty = 0;        // one bit per unsaved sound
static uint32_t userDirtyMs = 0;
static uint32_t wipeAskMs = 0;

static const uint8_t SOUND_VERSION = 1;
static const char* const SOUND_SPACE = "espiro_snd";

struct SavedSound {
  uint8_t version;
  uint8_t engine;
  uint8_t r, g, b;
  uint8_t spare[3];
  float v[PARAM_COUNT + 2];
  char name[16];
  char file[64];
};

static int buildRows(EngineType engine, int* rows) {
  int n = 0;
  rows[n++] = ROW_TYPE;
  if (ENGINES[engine].p[0].label) rows[n++] = ROW_P1;
  if (ENGINES[engine].p[1].label) rows[n++] = ROW_P2;
  for (int i = 0; i < PARAM_COUNT; i++) rows[n++] = ROW_PARAM + i;
  rows[n++] = ROW_COLOR;
  return n;
}

static const ParamDef& rowParam(EngineType engine, int row) {
  if (row == ROW_P1) return ENGINES[engine].p[0];
  if (row == ROW_P2) return ENGINES[engine].p[1];
  return PARAMS[row - ROW_PARAM];
}

static float paramFrac(const ParamDef& p, float v) {
  float f = p.logScale ? logf(v / p.lo) / logf(p.hi / p.lo) : (v - p.lo) / (p.hi - p.lo);
  if (!(f > 0.0f)) f = 0.0f;
  if (f > 1.0f) f = 1.0f;
  return f;
}

static float paramAt(const ParamDef& p, int pos) {
  float f = (float)pos / (float)p.steps;
  return p.logScale ? p.lo * powf(p.hi / p.lo, f) : p.lo + (p.hi - p.lo) * f;
}

static void clampParam(SoundDef& d, const ParamDef& p) {
  float low = p.lo < p.hi ? p.lo : p.hi;
  float high = p.lo < p.hi ? p.hi : p.lo;
  float v = d.*(p.field);
  if (!(v >= low)) v = low;
  if (v > high) v = high;
  d.*(p.field) = v;
}

// Keeps only visible ASCII, which is what the fonts can draw
static void cleanText(char* dst, size_t cap, const char* src) {
  size_t n = 0;
  for (; *src && n + 1 < cap; src++) {
    uint8_t c = (uint8_t)*src;
    if ((c & 0xC0) == 0x80) continue;
    dst[n++] = (c >= 32 && c < 127) ? (char)c : '_';
  }
  dst[n] = 0;
}

static void setUserName(int slot, const char* text) {
  cleanText(userName[slot], 14, text);
  int n = 0;
  for (const char* p = userName[slot]; *p && n < 3; p++) {
    if (isalnum((unsigned char)*p)) userTag[slot][n++] = (char)toupper((unsigned char)*p);
  }
  if (n == 0) userTag[slot][n++] = '?';
  userTag[slot][n] = 0;
}

// Copies a sound to a slot without losing the pointers to its names
static void copyToSlot(int slot, const SoundDef& src) {
  SoundDef d = src;
  d.name = userName[slot];
  d.tag = userTag[slot];
  userDefs[slot] = d;
}

static void resetSlot(int slot) {
  copyToSlot(slot, FACTORY[8]);
  userDefs[slot].r = 170;
  userDefs[slot].g = 180;
  userDefs[slot].b = 200;
  userUsed[slot] = false;
  userFile[slot][0] = 0;
  snprintf(userName[slot], sizeof(userName[slot]), "Free %d", slot + 1);
  strlcpy(userTag[slot], "---", sizeof(userTag[slot]));
}

static void nameNewSlot(int slot) {
  userUsed[slot] = true;
  snprintf(userName[slot], sizeof(userName[slot]), "Mine %d", slot + 1);
  snprintf(userTag[slot], sizeof(userTag[slot]), "M%d", (slot + 1) % 10);
}

static void touchUser(int slot) {
  userDirty |= (uint8_t)(1 << slot);
  userDirtyMs = millis();
}

static void saveUserSounds() {
  uint8_t mask = userDirty;
  userDirty = 0;
  Preferences prefs;
  bool ok = prefs.begin(SOUND_SPACE, false);
  if (ok) {
    for (int s = 0; s < USER_COUNT; s++) {
      if (!(mask & (1 << s))) continue;
      char key[4];
      snprintf(key, sizeof(key), "s%d", s % 10);
      if (!userUsed[s]) {
        if (prefs.isKey(key)) prefs.remove(key);
        continue;
      }
      SavedSound out;
      memset(&out, 0, sizeof(out));
      const SoundDef& d = userDefs[s];
      out.version = SOUND_VERSION;
      out.engine = (uint8_t)d.engine;
      out.r = d.r;
      out.g = d.g;
      out.b = d.b;
      for (int i = 0; i < PARAM_COUNT; i++) out.v[i] = d.*(PARAMS[i].field);
      out.v[PARAM_COUNT] = d.p1;
      out.v[PARAM_COUNT + 1] = d.p2;
      strlcpy(out.name, userName[s], sizeof(out.name));
      strlcpy(out.file, userFile[s], sizeof(out.file));
      if (prefs.putBytes(key, &out, sizeof(out)) != sizeof(out)) ok = false;
    }
    prefs.end();
  }
  if (!ok) say("Could not save the sound");
}

static void loadUserSounds() {
  for (int s = 0; s < USER_COUNT; s++) resetSlot(s);
  Preferences prefs;
  if (!prefs.begin(SOUND_SPACE, true)) return;
  for (int s = 0; s < USER_COUNT; s++) {
    char key[4];
    snprintf(key, sizeof(key), "s%d", s % 10);
    SavedSound in;
    if (!prefs.isKey(key) || prefs.getBytesLength(key) != sizeof(in)) continue;
    if (prefs.getBytes(key, &in, sizeof(in)) != sizeof(in)) continue;
    if (in.version != SOUND_VERSION || in.engine >= ENG_COUNT) continue;
    in.name[sizeof(in.name) - 1] = 0;
    in.file[sizeof(in.file) - 1] = 0;
    SoundDef& d = userDefs[s];
    d.engine = (EngineType)in.engine;
    d.r = in.r;
    d.g = in.g;
    d.b = in.b;
    for (int i = 0; i < PARAM_COUNT; i++) {
      d.*(PARAMS[i].field) = in.v[i];
      clampParam(d, PARAMS[i]);
    }
    d.p1 = in.v[PARAM_COUNT];
    d.p2 = in.v[PARAM_COUNT + 1];
    clampParam(d, ENGINES[d.engine].p[0]);
    clampParam(d, ENGINES[d.engine].p[1]);
    nameNewSlot(s);
    strlcpy(userFile[s], in.file, sizeof(userFile[s]));
    if (userFile[s][0]) setUserName(s, in.name);
  }
  prefs.end();
}

// ---- microSD card
static const int FILE_MAX = 32;
static char wavFiles[FILE_MAX][64];
static int wavCount = 0;
static int fileRow = 0;
static int fileTop = 0;
static bool cardOk = false;
static char loadedPath[64] = "";
static bool pendingLoad = false;     // the WAV of the chosen sound has to be loaded

static bool openCard() {
  if (cardOk) return true;
  pinMode(5, OUTPUT);                // the LoRa Cap shares the bus: keep it quiet
  digitalWrite(5, HIGH);
  SPI.begin(40, 39, 14, 12);
  cardOk = SD.begin(12, SPI, 20000000);
  if (!cardOk) SD.end();
  return cardOk;
}

static void closeCard() {
  SD.end();
  cardOk = false;
}

static bool isWav(const char* name) {
  size_t n = strlen(name);
  return n > 4 && name[0] != '.' && strcasecmp(name + n - 4, ".wav") == 0;
}

static void scanFolder(const char* folder) {
  fs::File dir = SD.open(folder);
  if (!dir) return;
  if (!dir.isDirectory()) {
    dir.close();
    return;
  }
  uint32_t start = millis();
  while (wavCount < FILE_MAX && millis() - start < 1500) {
    fs::File f = dir.openNextFile();
    if (!f) break;
    const char* path = f.path();
    const char* name = f.name();
    if (!f.isDirectory() && path && name && isWav(name) && strlen(path) < sizeof(wavFiles[0])) {
      strlcpy(wavFiles[wavCount], path, sizeof(wavFiles[0]));
      wavCount++;
    }
    f.close();
  }
  dir.close();
}

static void scanCard() {
  say("Reading the card...");
  drawFrame();
  wavCount = 0;
  fileRow = 0;
  fileTop = 0;
  closeCard();                       // in case the card was swapped
  if (openCard()) {
    if (SD.exists("/sounds")) scanFolder("/sounds");
    if (SD.exists("/sonidos")) scanFolder("/sonidos");   // its name in v0.1.0
    scanFolder("/");
  }
  sayText = nullptr;
}

static bool ensureSampleBuf() {
  if (sampleBuf) return true;
  static const int sizes[4] = {32000, 24000, 16000, 8000};
  for (int i = 0; i < 4; i++) {
    size_t bytes = (size_t)sizes[i] * sizeof(int16_t);
    if (ESP.getFreeHeap() < bytes + 36000) continue;
    int16_t* p = (int16_t*)malloc(bytes);
    if (p) {
      sampleCap = sizes[i];
      sampleBuf = p;
      return true;
    }
  }
  return false;
}

static uint32_t le32(const uint8_t* p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint32_t le16(const uint8_t* p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8);
}

// Reads the data of an open WAV. Returns an error message or nullptr.
static const char* decodeWav(fs::File& f) {
  uint8_t head[16];
  uint32_t total = (uint32_t)f.size();
  if (f.read(head, 12) != 12 || memcmp(head, "RIFF", 4) != 0 || memcmp(head + 8, "WAVE", 4) != 0) {
    return "That file is not a WAV";
  }
  uint32_t pos = 12;
  uint32_t dataPos = 0;
  uint32_t dataLen = 0;
  uint32_t tag = 0, channels = 0, rate = 0, bits = 0;
  for (int i = 0; i < 24 && pos + 8 <= total; i++) {
    if (!f.seek(pos) || f.read(head, 8) != 8) break;
    uint32_t size = le32(head + 4);
    if (memcmp(head, "data", 4) == 0) {
      dataPos = pos + 8;
      dataLen = size;
      break;
    }
    if (size > total) break;
    if (memcmp(head, "fmt ", 4) == 0 && size >= 16) {
      if (f.read(head, 16) != 16) break;
      tag = le16(head);
      channels = le16(head + 2);
      rate = le32(head + 4);
      bits = le16(head + 14);
    }
    pos += 8 + size + (size & 1);
  }
  if (dataPos == 0 || dataPos >= total) return "The WAV has no sound";
  if (dataLen > total - dataPos) dataLen = total - dataPos;
  bool good = (tag == 1 || tag == 0xFFFE) && channels >= 1 && channels <= 2 &&
              (bits == 8 || bits == 16 || bits == 24) && rate >= 4000 && rate <= 96000;
  if (!good) return "Use PCM WAV: 8, 16 or 24 bit";

  int width = (int)bits / 8;
  int frame = width * (int)channels;
  uint32_t frames = dataLen / (uint32_t)frame;
  // Lowers the sample rate to save memory, and a bit more if that makes it fit whole
  uint32_t decim = 1;
  while (rate / decim > 24000) decim++;
  uint32_t fit = (frames + (uint32_t)sampleCap - 1) / (uint32_t)sampleCap;
  if (fit > decim && rate / fit >= 11000) decim = fit;

  static uint8_t chunk[1152];        // multiple of every frame size
  if (!f.seek(dataPos)) return "Could not read the WAV";
  int out = 0;
  int32_t acc = 0;
  uint32_t accCount = 0;
  int32_t peak = 1;
  uint32_t left = frames * (uint32_t)frame;
  uint32_t start = millis();
  while (left > 0 && out < sampleCap && millis() - start < 3000) {
    size_t want = left < sizeof(chunk) ? (size_t)left : sizeof(chunk);
    int got = (int)f.read(chunk, want);
    if (got < frame) break;
    left -= (uint32_t)got;
    for (int at = 0; at + frame <= got && out < sampleCap; at += frame) {
      int32_t sum = 0;
      for (int c = 0; c < (int)channels; c++) {
        const uint8_t* p = chunk + at + c * width;
        if (width == 1) sum += ((int32_t)p[0] - 128) * 256;
        else sum += (int16_t)le16(p + width - 2);
      }
      acc += sum / (int32_t)channels;
      if (++accCount >= decim) {
        int32_t v = acc / (int32_t)decim;
        sampleBuf[out++] = (int16_t)v;
        int32_t mag = v < 0 ? -v : v;
        if (mag > peak) peak = mag;
        acc = 0;
        accCount = 0;
      }
    }
  }
  if (out < 64) return "The WAV is too short";
  // Even volume, and a soft ending if it had to be cut
  float scale = 30000.0f / (float)peak;
  if (scale > 12.0f) scale = 12.0f;
  int fade = (left > 0 && out > 1000) ? 400 : 0;
  for (int i = 0; i < out; i++) {
    float v = (float)sampleBuf[i] * scale;
    if (fade > 0 && i >= out - fade) v *= (float)(out - 1 - i) / (float)fade;
    sampleBuf[i] = (int16_t)v;
  }
  sampleRate = (float)rate / (float)decim;
  sampleLen = out;
  return nullptr;
}

static const char* readWav(const char* path) {
  sampleReady = false;
  loadedPath[0] = 0;
  delay(25);                         // the audio finishes the block that used the previous one
  if (!openCard()) return "No microSD card";
  fs::File f = SD.open(path);
  if (!f) {
    closeCard();
    if (!openCard()) return "No microSD card";
    f = SD.open(path);
    if (!f) return "The WAV is not on the card";
  }
  const char* error = ensureSampleBuf() ? decodeWav(f) : "No memory for the WAV";
  f.close();
  if (error) return error;
  strlcpy(loadedPath, path, sizeof(loadedPath));
  sampleReady = true;
  return nullptr;
}

// If the chosen sound uses a WAV that is not in memory, asks for it
static void prepareSample() {
  pendingLoad = false;
  if (uiSound < FACTORY_COUNT) return;
  int slot = uiSound - FACTORY_COUNT;
  if (userDefs[slot].engine != ENG_SAMPLE) return;
  if (userFile[slot][0] == 0) {
    sampleReady = false;
    loadedPath[0] = 0;
    say("R then ENTER: pick a WAV");
    return;
  }
  if (strcmp(userFile[slot], loadedPath) == 0) return;
  sampleReady = false;
  loadedPath[0] = 0;
  pendingLoad = true;
}

static void runPendingLoad() {
  pendingLoad = false;
  if (uiSound < FACTORY_COUNT) return;
  say("Loading WAV...");
  drawFrame();
  const char* error = readWav(userFile[uiSound - FACTORY_COUNT]);
  if (error) say(error);
  else sayText = nullptr;
}

static void selectSound(int s) {
  uiSound = (s + SOUND_COUNT) % SOUND_COUNT;
  if (uiSound >= FACTORY_COUNT && !userUsed[uiSound - FACTORY_COUNT]) say("Free slot: R makes your sound");
  prepareSample();
  sendEvent(EV_SOUND, uiSound, 0.0f);
}

static void nextBank() {
  static const char* const texts[BANK_COUNT] = {
    "Bank 1: classics", "Bank 2: instruments", "Bank 3: basses and textures", "Bank 4: your sounds"};
  selectSound(uiSound + BANK_SIZE);
  say(texts[uiSound / BANK_SIZE]);
}

// R: edits one of your sounds, or copies a factory one to a slot and edits the copy
static void toggleEditor() {
  if (editMode) {
    editMode = false;
    fileMode = false;
    if (userDirty) {
      saveUserSounds();
      if (!userDirty && sayText == nullptr) say("Saved in bank 4");
    }
    return;
  }
  if (uiSound < FACTORY_COUNT) {
    int slot = -1;
    for (int i = 0; i < USER_COUNT && slot < 0; i++) {
      if (!userUsed[i]) slot = i;
    }
    if (slot < 0) {
      say("Bank 4 is full: delete a sound");
      return;
    }
    copyToSlot(slot, FACTORY[uiSound]);
    userFile[slot][0] = 0;
    nameNewSlot(slot);
    touchUser(slot);
    selectSound(FACTORY_COUNT + slot);
    say("Copy ready: make it yours");
  } else {
    int slot = uiSound - FACTORY_COUNT;
    if (!userUsed[slot]) {
      nameNewSlot(slot);
      touchUser(slot);
    }
    sayText = nullptr;
  }
  wipeAskMs = 0;
  editRow = 0;
  editTop = 0;
  editMode = true;
}

static void changeParam(int step) {
  int slot = uiSound - FACTORY_COUNT;
  if (slot < 0) return;
  SoundDef& d = userDefs[slot];
  int rows[ROW_MAX];
  int count = buildRows(d.engine, rows);
  if (editRow >= count) editRow = count - 1;
  int row = rows[editRow];
  if (row == ROW_TYPE) {
    int e = ((int)d.engine + step + ENG_COUNT) % ENG_COUNT;
    d.p1 = ENGINES[e].def1;
    d.p2 = ENGINES[e].def2;
    d.engine = (EngineType)e;
    if (e == ENG_SAMPLE && userFile[slot][0] == 0) {
      sampleReady = false;
      loadedPath[0] = 0;
      say("ENTER: pick a WAV");
    } else {
      prepareSample();
    }
  } else if (row == ROW_COLOR) {
    int now = 0;
    for (int i = 0; i < COLOR_COUNT; i++) {
      if (PALETTE[i][0] == d.r && PALETTE[i][1] == d.g && PALETTE[i][2] == d.b) now = i;
    }
    now = (now + step + COLOR_COUNT) % COLOR_COUNT;
    d.r = PALETTE[now][0];
    d.g = PALETTE[now][1];
    d.b = PALETTE[now][2];
  } else {
    const ParamDef& p = rowParam(d.engine, row);
    int pos = (int)(paramFrac(p, d.*(p.field)) * (float)p.steps + 0.5f) + step;
    pos = constrain(pos, 0, p.steps);
    d.*(p.field) = paramAt(p, pos);
  }
  touchUser(slot);
  sendEvent(EV_REFRESH, 0, 0.0f);
}

static void openFiles() {
  fileMode = true;
  scanCard();
}

static void loadChosenFile() {
  int slot = uiSound - FACTORY_COUNT;
  if (slot < 0) return;
  if (!cardOk || wavCount == 0) {
    scanCard();
    return;
  }
  say("Loading WAV...");
  drawFrame();
  const char* path = wavFiles[fileRow];
  const char* error = readWav(path);
  if (error) {
    // The failed attempt emptied the memory: bring back the WAV the sound already had
    if (userDefs[slot].engine == ENG_SAMPLE && userFile[slot][0]) readWav(userFile[slot]);
    say(error);
    return;
  }
  SoundDef& d = userDefs[slot];
  if (d.engine != ENG_SAMPLE) {
    // Neutral settings: the WAV sounds as it is and can be shaped from there
    d.shift = 1.0f;
    d.atk = 0.002f;
    d.dec = 1.0f;
    d.sus = 1.0f;
    d.rel = 0.15f;
    d.cutoff = 11000.0f;
    d.envOct = 0.0f;
    d.fdec = 0.3f;
    d.damp = 1.4f;
    d.p1 = 0.0f;
    d.p2 = 0.0f;
    d.vib = 0.0f;
    d.penv = 0.0f;
    d.lfoHz = 1.0f;
    d.lfoAmt = 0.0f;
    d.echo = 0.09f;
    d.gain = 1.0f;
    d.drive = 0.0f;
    d.chorus = 0.0f;
    d.room = 0.16f;
    d.engine = ENG_SAMPLE;
  }
  strlcpy(userFile[slot], path, sizeof(userFile[slot]));
  const char* base = strrchr(path, '/');
  char name[64];
  strlcpy(name, base ? base + 1 : path, sizeof(name));
  size_t n = strlen(name);
  if (n > 4) name[n - 4] = 0;
  setUserName(slot, name);
  touchUser(slot);
  sendEvent(EV_REFRESH, 0, 0.0f);
  fileMode = false;
  editRow = 0;
  say("WAV loaded: play the keys");
}

static void askWipe() {
  int slot = uiSound - FACTORY_COUNT;
  if (slot < 0) return;
  uint32_t now = millis();
  if (wipeAskMs != 0 && now - wipeAskMs < 2500) {
    wipeAskMs = 0;
    resetSlot(slot);
    touchUser(slot);
    sendEvent(EV_REFRESH, 0, 0.0f);
    editMode = false;
    saveUserSounds();
    say("Sound deleted");
  } else {
    wipeAskMs = now;
    say("Press C again: delete sound");
  }
}

static void doExtra(int id) {
  if (id == EX_EDIT) {
    toggleEditor();
    return;
  }
  if (editMode) {
    switch (id) {
      case EX_ENTER:
        if (fileMode) loadChosenFile();
        else openFiles();
        return;
      case EX_DEL:
        fileMode = false;
        return;
      case EX_CLEAR:
        if (!fileMode) askWipe();
        return;
      case EX_PLAY:
      case EX_TILT:
      case EX_GLIDE:
      case EX_HARM:
        break;      // the same on every screen
      default:
        return;
    }
  }
  if (id == EX_BANK) {
    nextBank();
    return;
  }
  if (id == EX_ENTER) {
    melodyMode = !melodyMode;
    sayText = nullptr;
    return;
  }
  if (id == EX_PLAY) {
    togglePlay();
    return;
  }
  if (id == EX_TILT) {
    toggleTilt();
    return;
  }
  if (id == EX_GLIDE) {
    cycleGlide();
    return;
  }
  if (id == EX_HARM) {
    cycleHarmony();
    return;
  }
  if (!melodyMode) return;
  if (id == EX_SLOWER) { changeTempo(-5); return; }
  if (id == EX_FASTER) { changeTempo(5); return; }
  if (editBlocked()) return;
  if (id == EX_DEL) {
    deleteNote();
  } else if (id == EX_REST) {
    insertNote(MEL_REST);
  } else if (id == EX_CLEAR) {
    uint32_t now = millis();
    if (melCount == 0) {
      say("The melody is already empty");
    } else if (clearAskMs != 0 && now - clearAskMs < 2500) {
      melCount = 0;
      melCursor = 0;
      clearAskMs = 0;
      touchMelody();
      say("Melody deleted");
    } else {
      clearAskMs = now;
      say("Press C again: delete it all");
    }
  }
}

// Folds any note into the 16 keys available
static int foldKey(int midi) {
  int i = midi - 12 * (uiOctave + 1);
  while (i < 0) i += 12;
  while (i >= NOTE_KEYS) i -= 12;
  return i;
}

static bool keyLit(int i) {
  return noteDown[i] || i == litKey;
}

static bool anyKeyLit() {
  for (int i = 0; i < NOTE_KEYS; i++) {
    if (keyLit(i)) return true;
  }
  return false;
}

// Last pressed key still held, leaving one out; -1 if none
static int newestHeldNote(int except) {
  int best = -1;
  for (int i = 0; i < NOTE_KEYS; i++) {
    if (i == except || !noteDown[i]) continue;
    if (best < 0 || noteOrder[i] > noteOrder[best]) best = i;
  }
  return best;
}

// The melody moves the piano and the figures just like fingers do
static void syncPlayback() {
  int midi = seqMidi;
  litKey = (midi > 0) ? foldKey(midi) : -1;
  uint32_t serial = seqSerial;
  if (serial != seenSeqSerial) {
    seenSeqSerial = serial;
    shownMidi = seqLastMidi;
    lastNoteKey = foldKey(seqLastMidi);
    lastNoteMs = millis();
    noteSerial++;
  }
}

static void applyVolume() {
  M5Cardputer.Speaker.setVolume((uint8_t)(uiVolume * 25));
}

static void doControl(int id) {
  if (editMode && id <= CT_BR_DOWN) {
    // In the sound editor the arrows pick and change the settings
    if (id < 8) return;
    int step = (id == CT_BR_DOWN || id == CT_NEXT) ? 1 : -1;
    bool vertical = id == CT_BR_UP || id == CT_BR_DOWN;
    if (fileMode) {
      if (vertical && wavCount > 0) fileRow = constrain(fileRow + step, 0, wavCount - 1);
    } else if (vertical) {
      int rows[ROW_MAX];
      int count = buildRows(soundAt(uiSound).engine, rows);
      editRow = constrain(editRow + step, 0, count - 1);
    } else {
      changeParam(step);
    }
    return;
  }
  if (id < 8) {
    selectSound(uiSound / BANK_SIZE * BANK_SIZE + id);
    return;
  }
  if (melodyMode && id <= CT_BR_DOWN) {
    // In the melody editor the arrows move the cursor and pick the note length
    if (id == CT_BR_UP || id == CT_BR_DOWN) {
      melDur = constrain(melDur + (id == CT_BR_UP ? 1 : -1), 0, DUR_COUNT - 1);
    } else if (!editBlocked()) {
      melCursor = constrain(melCursor + (id == CT_NEXT ? 1 : -1), 0, melCount);
    }
    return;
  }
  switch (id) {
    case CT_PREV: selectSound(uiSound - 1); break;
    case CT_NEXT: selectSound(uiSound + 1); break;
    case CT_BR_UP:
    case CT_BR_DOWN:
      uiBright += (id == CT_BR_UP) ? 1 : -1;
      uiBright = constrain(uiBright, 0, 10);
      sendEvent(EV_BRIGHT, 0, (float)(uiBright - 5) * 0.45f);
      break;
    case CT_OCT_DOWN: if (uiOctave > 2) uiOctave--; break;
    case CT_OCT_UP:   if (uiOctave < 6) uiOctave++; break;
    case CT_VOL_DOWN: if (uiVolume > 0) uiVolume--; applyVolume(); break;
    case CT_VOL_UP:   if (uiVolume < 9) uiVolume++; applyVolume(); break;
    default: break;
  }
}

// Returns true on press and, if it repeats, every 90 ms while held
static bool keyFires(bool now, bool& down, uint32_t& nextAt, bool repeats) {
  uint32_t t = millis();
  bool fire = false;
  if (now && !down) {
    fire = true;
    nextAt = t + 400;
  } else if (now && repeats && (int32_t)(t - nextAt) >= 0) {
    fire = true;
    nextAt = t + 90;
  }
  down = now;
  return fire;
}

static void scanKeys() {
  auto& kb = M5Cardputer.Keyboard;
  bool any = kb.isPressed();
  bool enterKey = any && kb.keysState().enter;
  bool delKey = any && kb.keysState().del;
  bool tabKey = any && kb.keysState().tab;

  for (int i = 0; i < CT_COUNT; i++) {
    // The library uses '*' for Del and '+' for Tab: they do not count here
    char alt = CTRL_ALT[i];
    bool altOk = !(alt == '*' && delKey) && !(alt == '+' && tabKey);
    bool now = any && (kb.isKeyPressed(CTRL_MAIN[i]) || (altOk && kb.isKeyPressed(alt)));
    bool repeats = (melodyMode && (i == CT_PREV || i == CT_NEXT)) ||
                   (editMode && i >= CT_PREV && i <= CT_BR_DOWN);
    if (keyFires(now, ctrlDown[i], ctrlRepeat[i], repeats)) doControl(i);
  }

  bool extra[EX_COUNT];
  extra[EX_ENTER] = enterKey;
  extra[EX_PLAY] = any && kb.isKeyPressed(' ');
  extra[EX_DEL] = delKey;
  extra[EX_REST] = any && (kb.isKeyPressed('n') || kb.isKeyPressed('N'));
  extra[EX_CLEAR] = any && (kb.isKeyPressed('c') || kb.isKeyPressed('C'));
  extra[EX_SLOWER] = any && kb.isKeyPressed('9');
  extra[EX_FASTER] = any && kb.isKeyPressed('0');
  extra[EX_TILT] = any && (kb.isKeyPressed('v') || kb.isKeyPressed('V'));
  extra[EX_GLIDE] = any && (kb.isKeyPressed('q') || kb.isKeyPressed('Q'));
  extra[EX_HARM] = any && (kb.isKeyPressed('m') || kb.isKeyPressed('M'));
  extra[EX_BANK] = any && (kb.isKeyPressed('b') || kb.isKeyPressed('B'));
  extra[EX_EDIT] = any && (kb.isKeyPressed('r') || kb.isKeyPressed('R'));
  for (int i = 0; i < EX_COUNT; i++) {
    bool repeats = i == EX_DEL || i == EX_SLOWER || i == EX_FASTER;
    if (keyFires(extra[i], extraDown[i], extraRepeat[i], repeats)) doExtra(i);
  }

  for (int i = 0; i < NOTE_KEYS; i++) {
    char c = NOTE_CHARS[i];
    char up = (char)(c - 32);
    bool now = any && (kb.isKeyPressed(c) || kb.isKeyPressed(up));
    if (now && !noteDown[i]) {
      int midi = 12 * (uiOctave + 1) + i;
      heldMask = heldMask | (1UL << i);   // before the event, so the voice is not born released
      sendEvent(EV_ON, i, midiFreq(midi));
      noteMidi[i] = midi;
      shownMidi = midi;
      lastNoteKey = i;
      noteSerial++;
      noteOrder[i] = noteSerial;
      // While the melody plays you can play on top without writing
      if (melodyMode && !editMode && !seqActive) insertNote((uint8_t)midi);
    } else if (!now && noteDown[i]) {
      heldMask = heldMask & ~(1UL << i);
      // If the large note is released, the previous one still held shows again
      if (noteMidi[i] == shownMidi) {
        int j = newestHeldNote(i);
        if (j >= 0) shownMidi = noteMidi[j];
      }
    }
    if (now) lastNoteMs = millis();
    noteDown[i] = now;
  }
}

// The keyboard chip stores only 10 events and the library takes one per loop.
// With the drawing in between they piled up, and when a release got lost the
// note hung. Here the whole queue is emptied on every pass.
static const int KEY_INT_PIN = 11;         // low: events left to read
static const uint8_t KEY_CHIP_ADDR = 0x34;
static const uint32_t KEY_CHIP_FREQ = 400000;
static uint32_t lastRearmMs = 0;

// If the library misses the interrupt, the line stays low and it never reads
// again. Turning the interrupt off and on makes a new edge without losing anything.
static void rearmKeyboard() {
  uint32_t now = millis();
  if (now - lastRearmMs < 20) return;
  lastRearmMs = now;
  uint8_t cfg = M5.In_I2C.readRegister8(KEY_CHIP_ADDR, 0x01, KEY_CHIP_FREQ);
  if (cfg == 0) return;
  M5.In_I2C.writeRegister8(KEY_CHIP_ADDR, 0x01, (uint8_t)(cfg & 0xFE), KEY_CHIP_FREQ);
  delayMicroseconds(60);
  M5.In_I2C.writeRegister8(KEY_CHIP_ADDR, 0x01, (uint8_t)(cfg | 0x01), KEY_CHIP_FREQ);
}

static void pumpKeys() {
  scanKeys();
  if (M5.getBoard() != m5::board_t::board_M5CardputerADV) return;   // only the Adv has that chip
  for (int n = 0; n < 12; n++) {
    if (digitalRead(KEY_INT_PIN) == HIGH) return;
    M5Cardputer.Keyboard.updateKeyList();
    M5Cardputer.Keyboard.updateKeysState();
    scanKeys();
  }
  if (digitalRead(KEY_INT_PIN) == LOW) rearmKeyboard();
}

// ---------------------------------------------------------------- Spirograph
// Each key has its own closed figure. Sliding from one note to another turns one
// figure into the other; without glide, a chord blends the figures of its keys.
// The sound moves the size, the spin and the ripples of the line.
enum FigureKind : uint8_t { FG_WHEELS, FG_ROSE, FG_LISSA, FG_STAR, FG_HEART, FG_SPIRAL, FG_BUTTERFLY, FG_GEAR };
enum FigureMove : uint8_t { MV_STILL, MV_SPIN, MV_SWAY };

struct FigureDef {
  FigureKind kind;
  FigureMove move;
  float a, b;    // gears, petals, points or frequencies
  float h;       // size of the second wheel
  float rx;      // half width in pixels, for a half height of 31
};

static const FigureDef FIGURES[NOTE_KEYS] = {
  {FG_WHEELS,    MV_SPIN,  1.0f, -2.0f, 0.42f, 44.0f},  // A: triangle with loops
  {FG_LISSA,     MV_STILL, 1.0f,  2.0f, 0.0f,  80.0f},  // W: infinity
  {FG_STAR,      MV_SPIN,  5.0f,  2.0f, 0.0f,  40.0f},  // S: 5-point star
  {FG_LISSA,     MV_STILL, 3.0f,  2.0f, 0.0f,  76.0f},  // E: knot
  {FG_HEART,     MV_SWAY,  0.0f,  0.0f, 0.0f,  40.0f},  // D: heart
  {FG_ROSE,      MV_SPIN,  3.0f,  0.0f, 0.0f,  44.0f},  // F: clover
  {FG_GEAR,      MV_SPIN, 10.0f,  0.0f, 0.0f,  40.0f},  // T: gear
  {FG_SPIRAL,    MV_SPIN,  3.0f,  0.0f, 0.0f,  46.0f},  // G: double spiral
  {FG_LISSA,     MV_STILL, 5.0f,  4.0f, 0.0f,  84.0f},  // Y: net
  {FG_BUTTERFLY, MV_SWAY,  0.0f,  0.0f, 0.0f,  66.0f},  // H: butterfly
  {FG_WHEELS,    MV_SPIN,  3.0f, -4.0f, 0.45f, 48.0f},  // U: crown of 7 loops
  {FG_ROSE,      MV_SPIN,  4.0f,  0.0f, 0.0f,  46.0f},  // J: flower of 8 petals
  {FG_STAR,      MV_SPIN,  8.0f,  3.0f, 0.0f,  44.0f},  // K: 8-point star
  {FG_WHEELS,    MV_SPIN,  1.0f,  7.0f, 0.38f, 48.0f},  // O: ring of 6 loops
  {FG_WHEELS,    MV_SPIN,  5.0f, -7.0f, 0.47f, 52.0f},  // L: rosette of 12 points
  {FG_WHEELS,    MV_SPIN,  2.0f, -7.0f, 0.35f, 50.0f},  // P: sun of 9 rays
};

static const int TRAIL_LEN = 900;    // points in a complete figure
static const float SPIRO_CX = 120.0f;
static const float SPIRO_CY = 60.0f;
static const float SPIRO_RY = 37.0f;
static const float SPIRO_GROW = SPIRO_RY / 31.0f;
static const float SPIRO_MAX_X = 82.0f;   // leaves the side columns free
static int16_t trailX[TRAIL_LEN];
static int16_t trailY[TRAIL_LEN];
static int trailHead = 0;    // next position of the line
static int trailCount = 0;   // visible points

static float figWeight[NOTE_KEYS];   // how much each figure weighs in the drawing
static int mainFigure = 0;
static uint32_t seenSerial = 0;
static float spiroKick = 0.0f;       // kick from each new note
static float spiroSize = 0.5f;
static float spiroMid = 0.0f;
static float spiroHigh = 0.0f;
static float spinPhase = 0.0f;
static float swayPhase = 0.0f;
static float ripplePhase = 0.0f;
static float flapPhase = 0.0f;

static float bandLevel(int from, int to) {
  float m = 0.0f;
  for (int b = from; b < to; b++) {
    if (barLevel[b] > m) m = barLevel[b];
  }
  return m;
}

static inline float cosineAt(float p) {
  return sineAt(p + 0.25f);
}

// Point t (0-1) of a figure, inside the unit circle except for the Lissajous ones
static void figurePoint(const FigureDef& f, float t, float sway, float flap, float& x, float& y) {
  switch (f.kind) {
    case FG_WHEELS: {
      float h = f.h * (0.85f + 0.40f * spiroMid);
      x = (1.0f - h) * cosineAt(f.a * t) + h * cosineAt(f.b * t);
      y = (1.0f - h) * sineAt(f.a * t) + h * sineAt(f.b * t);
      break;
    }
    case FG_ROSE: {
      float r = cosineAt(f.a * t);
      x = r * cosineAt(t);
      y = r * sineAt(t);
      break;
    }
    case FG_LISSA: {
      x = sineAt(f.a * t + 0.04f * sway);
      y = sineAt(f.b * t);
      break;
    }
    case FG_STAR: {
      float pos = t * f.a;
      int side = (int)pos;
      float k = pos - (float)side;
      float p0 = (float)side * f.b / f.a - 0.25f;
      float p1 = (float)(side + 1) * f.b / f.a - 0.25f;
      x = cosineAt(p0) * (1.0f - k) + cosineAt(p1) * k;
      y = sineAt(p0) * (1.0f - k) + sineAt(p1) * k;
      break;
    }
    case FG_HEART: {
      float s = sineAt(t);
      x = 16.0f * s * s * s / 17.0f;
      y = -(13.0f * cosineAt(t) - 5.0f * cosineAt(2.0f * t) - 2.0f * cosineAt(3.0f * t) - cosineAt(4.0f * t)) / 17.0f - 0.14f;
      break;
    }
    case FG_SPIRAL: {
      // Goes in along one arm, out along the other, and closes with half a circle
      float r = 1.0f;
      float ang;
      if (t < 0.4f) {
        r = 1.0f - t / 0.4f;
        ang = f.a * r;
      } else if (t < 0.8f) {
        r = (t - 0.4f) / 0.4f;
        ang = f.a * r + 0.5f;
      } else {
        ang = 0.5f + (t - 0.8f) * 2.5f;
      }
      x = r * cosineAt(ang);
      y = r * sineAt(ang);
      break;
    }
    case FG_BUTTERFLY: {
      float s = sineAt(t);
      float r = (expf(s) - 2.0f * cosineAt(4.0f * t)) / 4.1f;
      x = r * cosineAt(t) * (0.78f + 0.22f * flap);
      y = 0.12f - r * s;
      break;
    }
    case FG_GEAR: {
      float tooth = 3.0f * sineAt(f.a * t);
      if (tooth > 1.0f) tooth = 1.0f;
      if (tooth < -1.0f) tooth = -1.0f;
      float r = 0.80f + 0.20f * tooth;
      x = r * cosineAt(t);
      y = r * sineAt(t);
      break;
    }
  }
}

// With glide only one key sounds at a time, so the others do not blend
static bool blendsIn(int i) {
  if (i == mainFigure) return false;
  return i == litKey || (uiGlide == 0 && noteDown[i]);
}

static void updateFigureWeights() {
  // The last key played leads; if released, the previous one still held
  if (noteSerial != seenSerial) {
    seenSerial = noteSerial;
    mainFigure = lastNoteKey;
    spiroKick = 1.0f;
  } else if (!keyLit(mainFigure)) {
    int held = newestHeldNote(-1);
    if (held >= 0) mainFigure = held;
    else if (litKey >= 0) mainFigure = litKey;
  }
  int others = 0;
  for (int i = 0; i < NOTE_KEYS; i++) {
    if (blendsIn(i)) others++;
  }
  for (int i = 0; i < NOTE_KEYS; i++) {
    float target = 0.0f;
    if (i == mainFigure) target = (others > 0) ? 0.58f : 1.0f;
    else if (blendsIn(i)) target = 0.42f / (float)others;
    if (trailCount == 0) figWeight[i] = target;
    else figWeight[i] += (target - figWeight[i]) * 0.28f;
    if (target == 0.0f && figWeight[i] < 0.01f) figWeight[i] = 0.0f;
  }
}

static void buildFigure() {
  float sway = sineAt(swayPhase);
  float flap = sineAt(flapPhase);
  int active[NOTE_KEYS];
  float weight[NOTE_KEYS];
  float rotC[NOTE_KEYS];
  float rotS[NOTE_KEYS];
  int count = 0;
  float total = 0.0f;
  for (int i = 0; i < NOTE_KEYS; i++) total += figWeight[i];
  if (total < 0.001f) return;

  float rx = 0.0f;
  for (int i = 0; i < NOTE_KEYS; i++) {
    if (figWeight[i] <= 0.0f) continue;
    const FigureDef& f = FIGURES[i];
    float ang = 0.0f;
    if (f.move == MV_SPIN) ang = (i & 1) ? 1.0f - spinPhase : spinPhase;
    else if (f.move == MV_SWAY) ang = 0.035f * sway;
    active[count] = i;
    weight[count] = figWeight[i] / total;
    rotC[count] = cosineAt(ang);
    rotS[count] = sineAt(ang);
    float wide = f.rx * SPIRO_GROW;
    if (wide > SPIRO_MAX_X) wide = SPIRO_MAX_X;
    rx += weight[count] * wide;
    count++;
  }

  float ripple = 0.13f * spiroHigh;
  for (int n = 0; n < TRAIL_LEN; n++) {
    float t = (float)n / (float)TRAIL_LEN;
    float sx = 0.0f;
    float sy = 0.0f;
    for (int k = 0; k < count; k++) {
      float x = 0.0f;
      float y = 0.0f;
      figurePoint(FIGURES[active[k]], t, sway, flap, x, y);
      sx += weight[k] * (x * rotC[k] - y * rotS[k]);
      sy += weight[k] * (x * rotS[k] + y * rotC[k]);
    }
    float size = spiroSize * (1.0f + ripple * sineAt(18.0f * t + ripplePhase));
    float ox = sx * size * rx;
    float oy = sy * size * SPIRO_RY;
    if (ox > SPIRO_MAX_X) ox = SPIRO_MAX_X;
    if (ox < -SPIRO_MAX_X) ox = -SPIRO_MAX_X;
    if (oy > SPIRO_RY) oy = SPIRO_RY;
    if (oy < -SPIRO_RY) oy = -SPIRO_RY;
    trailX[n] = (int16_t)(SPIRO_CX + ox + 0.5f);
    trailY[n] = (int16_t)(SPIRO_CY + oy + 0.5f);
  }
}

static void updateSpiro() {
  float low = bandLevel(0, 14);
  float mid = bandLevel(14, 26);
  float high = bandLevel(26, BAR_COUNT);
  float energy = max(low, max(mid, high));

  updateFigureWeights();

  advancePhase(spinPhase, 0.002f + 0.005f * energy + 0.015f * spiroKick);
  advancePhase(swayPhase, 0.012f + 0.014f * energy);
  advancePhase(ripplePhase, 0.030f + 0.040f * high);
  advancePhase(flapPhase, 0.030f + 0.050f * energy);
  spiroKick *= 0.86f;

  if (energy < 0.04f) {
    // Silence: the drawing is erased from the oldest part of the line
    trailCount -= 30;
    if (trailCount < 0) trailCount = 0;
  } else {
    float size = 0.52f + 0.33f * energy + 0.15f * low + 0.15f * spiroKick;
    if (size > 1.0f) size = 1.0f;
    spiroSize += (size - spiroSize) * 0.35f;
    spiroMid += (mid - spiroMid) * 0.25f;
    spiroHigh += (high - spiroHigh) * 0.25f;

    // The line runs faster while the figure is not complete
    int points = 18 + (int)(energy * 14.0f);
    if (trailCount < TRAIL_LEN) points *= 2;
    trailHead = (trailHead + points) % TRAIL_LEN;
    trailCount += points;
    if (trailCount > TRAIL_LEN) trailCount = TRAIL_LEN;
  }
  if (trailCount > 0) buildFigure();
}

// ---------------------------------------------------------------- Screen
static M5Canvas canvas(&M5.Display);

static uint16_t rgb(int r, int g, int b) {
  return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

// k: 0 = background, 1 = accent, up to 1.5 = towards white
static uint16_t accentTone(float k) {
  const SoundDef& d = soundAt(uiSound);
  float r, g, b;
  if (k <= 1.0f) {
    r = 10.0f + ((float)d.r - 10.0f) * k;
    g = 11.0f + ((float)d.g - 11.0f) * k;
    b = 18.0f + ((float)d.b - 18.0f) * k;
  } else {
    float w = k - 1.0f;
    r = (float)d.r + (255.0f - (float)d.r) * w;
    g = (float)d.g + (255.0f - (float)d.g) * w;
    b = (float)d.b + (255.0f - (float)d.b) * w;
  }
  return rgb((int)r, (int)g, (int)b);
}

static void drawHeader(uint16_t bg, uint16_t white, uint16_t grey) {
  char txt[24];
  uint16_t acc = accentTone(1.0f);
  canvas.fillRoundRect(4, 2, 18, 17, 4, acc);
  canvas.setFont(&fonts::Font2);
  canvas.setTextDatum(middle_center);
  canvas.setTextColor(bg);
  snprintf(txt, sizeof(txt), "%d", uiSound + 1);
  canvas.drawString(txt, 13, 11);

  canvas.setFont(&fonts::FreeSansBold9pt7b);
  canvas.setTextDatum(middle_left);
  canvas.setTextColor(white);
  // A WAV name can be wide: it is cut until it fits
  strlcpy(txt, soundAt(uiSound).name, sizeof(txt));
  size_t len = strlen(txt);
  while (len > 1 && canvas.textWidth(txt) > 130) txt[--len] = 0;
  canvas.drawString(txt, 28, 10);

  canvas.setFont(&fonts::Font0);
  canvas.setTextDatum(top_left);
  canvas.setTextColor(grey);
  if (editMode) {
    int pos = 0;
    int total = 0;
    if (fileMode) {
      total = wavCount;
      pos = total > 0 ? fileRow + 1 : 0;
    } else {
      int rows[ROW_MAX];
      total = buildRows(soundAt(uiSound).engine, rows);
      pos = editRow + 1;
    }
    canvas.drawString(fileMode ? "WAV" : "PARAM", 162, 2);
    canvas.setTextColor(white);
    snprintf(txt, sizeof(txt), "%d/%d", pos, total);
    canvas.drawString(txt, 162, 11);
    canvas.setTextColor(grey);
  } else if (melodyMode) {
    canvas.drawString("TEMPO", 162, 2);
    canvas.setTextColor(white);
    snprintf(txt, sizeof(txt), "%d", melBpm);
    canvas.drawString(txt, 162, 11);
    if (seqActive) canvas.fillTriangle(186, 11, 186, 17, 191, 14, acc);
    canvas.setTextColor(grey);
  } else {
    canvas.drawString("BRIGHT", 162, 2);
    canvas.fillRect(162, 13, 35, 4, accentTone(0.2f));
    int w = uiBright * 35 / 10;
    if (w > 0) canvas.fillRect(162, 13, w, 4, acc);
  }
  canvas.drawString("OCT", 206, 2);
  canvas.drawString("VOL", 206, 11);
  canvas.setTextColor(white);
  snprintf(txt, sizeof(txt), "%d", uiOctave);
  canvas.drawString(txt, 230, 2);
  snprintf(txt, sizeof(txt), "%d", uiVolume);
  canvas.drawString(txt, 230, 11);
}

static void drawSpiro(uint16_t white, uint16_t grey) {
  const int toneCount = 16;
  uint16_t tones[toneCount];
  for (int i = 0; i < toneCount; i++) tones[i] = accentTone(0.26f + 0.94f * (float)i / (float)(toneCount - 1));

  if (trailCount > 1) {
    int idx = (trailHead - trailCount + TRAIL_LEN) % TRAIL_LEN;
    int px = trailX[idx];
    int py = trailY[idx];
    for (int n = 1; n < trailCount; n++) {
      idx++;
      if (idx >= TRAIL_LEN) idx = 0;
      int x = trailX[idx];
      int y = trailY[idx];
      if (x == px && y == py) continue;
      canvas.drawLine(px, py, x, y, tones[n * toneCount / trailCount]);
      px = x;
      py = y;
    }
    canvas.fillCircle(px, py, 2, white);
  } else if (!anyKeyLit() && (lastNoteMs == 0 || millis() - lastNoteMs > 1500)) {
    canvas.setTextDatum(middle_center);
    canvas.setFont(&fonts::Font2);
    canvas.setTextColor(white);
    canvas.drawString(uiGlide > 0 ? "Overlap keys to glide" : "Play notes or chords", 120, 42);
    canvas.setTextColor(accentTone(1.0f));
    canvas.drawString("A S D F G H J K L", 120, 62);
    canvas.setFont(&fonts::Font0);
    canvas.setTextColor(grey);
    canvas.drawString("Sharps: W E T Y U O P", 120, 80);
  }
}

// Left column: the last note large and the rest of the chord below
static void drawNotePanel(uint16_t white, uint16_t grey) {
  bool lit = anyKeyLit();
  if (!lit && (lastNoteMs == 0 || millis() - lastNoteMs > 1500)) return;
  char txt[12];
  const char* name = NOTE_NAMES[shownMidi % 12];
  bool sharp = strchr(name, '#') != nullptr;
  snprintf(txt, sizeof(txt), "%s", name);
  if (sharp) txt[strlen(txt) - 1] = 0;   // the sharp goes on the second line

  canvas.fillRoundRect(1, 22, 33, 36, 4, lit ? accentTone(0.25f) : rgb(20, 22, 32));
  canvas.setTextDatum(middle_center);
  canvas.setFont(&fonts::FreeSansBold9pt7b);
  canvas.setTextColor(lit ? white : grey);
  canvas.drawString(txt, 17, 32);
  canvas.setFont(&fonts::Font2);
  canvas.setTextColor(lit ? accentTone(1.2f) : grey);
  snprintf(txt, sizeof(txt), "%s%d", sharp ? "#" : "", shownMidi / 12 - 1);
  canvas.drawString(txt, 17, 49);

  canvas.setFont(&fonts::Font0);
  canvas.setTextDatum(top_center);
  canvas.setTextColor(accentTone(1.0f));
  int row = 0;
  if (uiGlide == 0) {
    for (int i = 0; i < NOTE_KEYS && row < 3; i++) {
      if (!noteDown[i] || noteMidi[i] == shownMidi) continue;
      snprintf(txt, sizeof(txt), "%s%d", NOTE_NAMES[noteMidi[i] % 12], noteMidi[i] / 12 - 1);
      canvas.drawString(txt, 17, 62 + row * 10);
      row++;
    }
  }
  if (row > 0) return;
  // Notes added by the harmony
  canvas.setTextColor(lit ? accentTone(0.8f) : grey);
  for (int h = 0; h < uiHarm; h++) {
    int pc = shownMidi % 12;
    int midi = shownMidi + (h == 0 ? HARM_SEMI_A[pc] : HARM_SEMI_B[pc]);
    snprintf(txt, sizeof(txt), "%s%d", NOTE_NAMES[midi % 12], midi / 12 - 1);
    canvas.drawString(txt, 17, 62 + h * 10);
  }
}

// Right column: how much the tilt adds to each effect
static void drawTilt(uint16_t grey) {
  if (!tiltOn || !tiltSeen) return;
  static const char* const names[3] = {"VIB", "WAH", "BRI"};
  const float values[3] = {tiltVib, tiltWah, tiltBright};
  const int left = 214;
  const int wide = 22;
  uint16_t acc = accentTone(1.0f);
  uint16_t dim = accentTone(0.2f);
  canvas.setFont(&fonts::Font0);
  canvas.setTextDatum(top_left);
  for (int i = 0; i < 3; i++) {
    int y = 28 + i * 22;
    float v = values[i];
    canvas.setTextColor(v != 0.0f ? acc : grey);
    canvas.drawString(names[i], left + 2, y);
    canvas.fillRect(left, y + 10, wide, 4, dim);
    if (i < 2) {
      int w = (int)(v * (float)wide + 0.5f);
      if (w > 0) canvas.fillRect(left, y + 10, w, 4, acc);
    } else {
      // Brightness goes up or down from the centre
      int mid = left + wide / 2;
      int w = (int)(fabsf(v) * (float)(wide / 2) + 0.5f);
      if (w > 0) canvas.fillRect(v > 0.0f ? mid : mid - w, y + 10, w, 4, acc);
      canvas.drawFastVLine(mid, y + 9, 6, grey);
    }
  }
}

// Place of a note on the strip; outside the current octave it stays at the edge
static int stripX(float midi) {
  float i = midi - (float)(12 * (uiOctave + 1));
  if (i < 0.0f) i = 0.0f;
  if (i > (float)(NOTE_KEYS - 1)) i = (float)(NOTE_KEYS - 1);
  return 94 + (int)(i * 9.0f + 0.5f);
}

// Pitch strip: the cursor travels from note to note together with the sound
static void drawGlideStrip(uint16_t white, uint16_t grey) {
  static const bool sharp[12] = {false, true, false, true, false, false, true, false, true, false, true, false};
  uint16_t acc = accentTone(1.0f);
  canvas.setFont(&fonts::Font0);
  canvas.setTextDatum(top_left);
  // Harmony, in the left column
  canvas.setTextColor(acc);
  canvas.drawString("m", 4, 91);
  canvas.setTextColor(uiHarm > 0 ? white : grey);
  canvas.drawString(HARM_NAMES[uiHarm], 14, 91);

  canvas.setTextColor(acc);
  canvas.drawString("q", 4, 101);
  canvas.setTextColor(grey);
  canvas.drawString("GLIDE", 14, 101);
  canvas.setTextColor(uiGlide > 0 ? white : grey);
  canvas.drawString(GLIDE_NAMES[uiGlide], 50, 101);

  canvas.fillRect(94, 104, 136, 2, accentTone(0.25f));
  for (int i = 0; i < NOTE_KEYS; i++) {
    int x = 94 + i * 9;
    if (sharp[i % 12]) canvas.drawFastVLine(x, 103, 4, accentTone(0.4f));
    else canvas.drawFastVLine(x, 101, 8, accentTone(0.6f));
  }
  float lp = livePitch;
  if (lp <= 0.0f) return;
  int x = stripX(69.0f + 12.0f * (lp - LOG2_A4));
  bool sounding = liveSounding;
  if (sounding) {
    int goal = stripX((float)shownMidi);
    int from = min(x, goal);
    int wide = abs(goal - x);
    if (wide > 0) canvas.fillRect(from, 103, wide, 4, acc);
  }
  canvas.fillRoundRect(x - 3, 101, 7, 8, 2, sounding ? white : grey);
}

static void drawSoundRow(uint16_t bg, uint16_t grey, uint16_t panel) {
  const int top = 111;
  int first = uiSound / BANK_SIZE * BANK_SIZE;
  canvas.setFont(&fonts::Font0);
  canvas.setTextDatum(top_left);
  char txt[8];
  for (int i = 0; i < BANK_SIZE; i++) {
    int x = i * 30 + 1;
    bool on = first + i == uiSound;
    canvas.fillRoundRect(x, top, 28, 12, 2, on ? accentTone(1.0f) : panel);
    snprintf(txt, sizeof(txt), "%d", i + 1);
    canvas.setTextColor(on ? bg : accentTone(0.85f));
    canvas.drawString(txt, x + 2, top + 2);
    canvas.setTextColor(on ? bg : grey);
    canvas.drawString(soundAt(first + i).tag, x + 9, top + 2);
  }
}

// ---- Sound editor
static void formatParam(const ParamDef& p, float v, char* txt, size_t cap) {
  float f = paramFrac(p, v);
  switch (p.kind) {
    case K_SEC:
      if (v < 1.0f) snprintf(txt, cap, "%d ms", (int)(v * 1000.0f + 0.5f));
      else snprintf(txt, cap, "%.1f s", (double)v);
      break;
    case K_HZ:
      snprintf(txt, cap, "%d Hz", (int)(v + 0.5f));
      break;
    case K_RATE:
      snprintf(txt, cap, "%.1f Hz", (double)v);
      break;
    case K_SEMI:
      snprintf(txt, cap, "%+d st", (int)(f * (float)p.steps + 0.5f) - p.steps / 2);
      break;
    case K_OCT:
      snprintf(txt, cap, "%+.1f oct", (double)v);
      break;
    case K_NUM:
      snprintf(txt, cap, "%.1f", (double)v);
      break;
    case K_YES:
      snprintf(txt, cap, "%s", v > 0.5f ? "YES" : "NO");
      break;
    default:
      snprintf(txt, cap, "%d%%", (int)(f * 100.0f + 0.5f));
      break;
  }
}

static void drawScrollBar(int top, int visible, int count) {
  if (count <= visible) return;
  const int high = 96;
  int h = high * visible / count;
  int y = 24 + (high - h) * top / (count - visible);
  canvas.fillRect(236, 24, 2, high, accentTone(0.15f));
  canvas.fillRect(236, y, 2, h, accentTone(0.8f));
}

static void drawEditor(uint16_t white, uint16_t grey, uint16_t panel) {
  const int visible = 8;
  const SoundDef& d = soundAt(uiSound);
  int rows[ROW_MAX];
  int count = buildRows(d.engine, rows);
  if (editRow >= count) editRow = count - 1;
  if (editRow < editTop) editTop = editRow;
  if (editRow >= editTop + visible) editTop = editRow - visible + 1;
  if (editTop > count - visible) editTop = count - visible;
  if (editTop < 0) editTop = 0;

  uint16_t acc = accentTone(1.0f);
  canvas.setFont(&fonts::Font0);
  char txt[20];
  for (int k = 0; k < visible && editTop + k < count; k++) {
    int row = rows[editTop + k];
    int y = 24 + k * 12;
    bool on = editTop + k == editRow;
    if (on) {
      canvas.fillRoundRect(3, y, 230, 12, 2, panel);
      canvas.fillRect(3, y + 1, 2, 10, acc);
    }
    canvas.setTextDatum(top_left);
    canvas.setTextColor(on ? white : grey);
    if (row == ROW_TYPE || row == ROW_COLOR) {
      canvas.drawString(row == ROW_TYPE ? "Type" : "Colour", 9, y + 2);
      if (row == ROW_COLOR) {
        canvas.fillRoundRect(102, y + 2, 74, 8, 2, acc);
      } else {
        canvas.setTextColor(acc);
        canvas.drawString(ENGINES[d.engine].name, 102, y + 2);
      }
      if (on) {
        canvas.setTextDatum(top_right);
        canvas.setTextColor(white);
        canvas.drawString("< >", 230, y + 2);
      }
      continue;
    }
    const ParamDef& p = rowParam(d.engine, row);
    float v = d.*(p.field);
    canvas.drawString(p.label, 9, y + 2);
    canvas.fillRect(102, y + 4, 74, 4, accentTone(0.2f));
    int w = (int)(paramFrac(p, v) * 74.0f + 0.5f);
    if (w > 0) canvas.fillRect(102, y + 4, w, 4, on ? acc : accentTone(0.65f));
    formatParam(p, v, txt, sizeof(txt));
    canvas.setTextDatum(top_right);
    canvas.setTextColor(on ? white : grey);
    canvas.drawString(txt, 230, y + 2);
  }
  drawScrollBar(editTop, visible, count);
}

static void drawFiles(uint16_t white, uint16_t grey, uint16_t panel) {
  if (!cardOk || wavCount == 0) {
    canvas.setTextDatum(middle_center);
    canvas.setFont(&fonts::Font2);
    canvas.setTextColor(white);
    canvas.drawString(cardOk ? "No WAV files" : "No microSD card", 120, 48);
    canvas.setFont(&fonts::Font0);
    canvas.setTextColor(grey);
    canvas.drawString(cardOk ? "Copy them to the /sounds folder" : "Insert one with your WAVs in /sounds", 120, 70);
    canvas.setTextColor(accentTone(1.0f));
    canvas.drawString("ENTER: retry   DEL: back", 120, 90);
    return;
  }
  const int visible = 8;
  if (fileRow < fileTop) fileTop = fileRow;
  if (fileRow >= fileTop + visible) fileTop = fileRow - visible + 1;
  canvas.setFont(&fonts::Font0);
  canvas.setTextDatum(top_left);
  char txt[37];
  for (int k = 0; k < visible && fileTop + k < wavCount; k++) {
    int i = fileTop + k;
    int y = 24 + k * 12;
    bool on = i == fileRow;
    if (on) {
      canvas.fillRoundRect(3, y, 230, 12, 2, panel);
      canvas.fillRect(3, y + 1, 2, 10, accentTone(1.0f));
    }
    const char* base = strrchr(wavFiles[i], '/');
    cleanText(txt, sizeof(txt), base ? base + 1 : wavFiles[i]);
    canvas.setTextColor(on ? white : grey);
    canvas.drawString(txt, 10, y + 2);
  }
  drawScrollBar(fileTop, visible, wavCount);
}

// Musical note with its head centred on (x, y)
static void drawNoteShape(int x, int y, int dur, uint16_t ink, uint16_t back, bool big) {
  int rx = big ? 4 : 3;
  int ry = big ? 3 : 2;
  int stem = big ? 13 : 7;
  int flag = big ? 4 : 3;
  canvas.fillEllipse(x, y, rx, ry, ink);
  if (dur >= 5) canvas.fillEllipse(x, y, rx - 2, ry - 1, back);   // half and whole notes, hollow
  if (dur < 7) canvas.drawFastVLine(x + rx, y - stem, stem, ink);
  if (dur <= 2) canvas.drawLine(x + rx, y - stem, x + rx + flag, y - stem + flag, ink);
  if (dur == 0) canvas.drawLine(x + rx, y - stem + flag, x + rx + flag, y - stem + 2 * flag, ink);
  if (dur == 2 || dur == 4 || dur == 6) canvas.fillRect(x + rx + 3, y, 2, 2, ink);
}

static void drawMelody(uint16_t white, uint16_t grey) {
  const int cells = 7;
  const int cellW = 32;
  const int left = 8;
  uint16_t back = rgb(20, 22, 32);
  uint16_t acc = accentTone(1.0f);
  canvas.fillRoundRect(4, 22, 232, 57, 4, back);

  if (melCount == 0) {
    canvas.setTextDatum(middle_center);
    canvas.setFont(&fonts::Font2);
    canvas.setTextColor(white);
    canvas.drawString("Play the piano to write", 120, 42);
    canvas.setFont(&fonts::Font0);
    canvas.setTextColor(grey);
    canvas.drawString("; . set how long each note lasts", 120, 62);
    return;
  }

  bool playing = seqActive;
  int pos = seqPos;
  if (playing) {
    if (pos < melView || pos >= melView + cells) melView = pos;
  } else {
    if (melCursor <= melView) melView = melCursor - 1;
    if (melCursor > melView + cells) melView = melCursor - cells;
  }
  if (melView > melCount - cells) melView = melCount - cells;
  if (melView < 0) melView = 0;

  // The height of each note follows its pitch within the range of the melody
  int lo = 127;
  int hi = 0;
  for (int i = 0; i < melCount; i++) {
    if (melody[i].midi == MEL_REST) continue;
    if (melody[i].midi < lo) lo = melody[i].midi;
    if (melody[i].midi > hi) hi = melody[i].midi;
  }
  if (hi < lo) { lo = 60; hi = 60; }
  int span = hi - lo;
  if (span < 12) span = 12;
  float base = (float)(lo + hi - span) * 0.5f;

  canvas.setFont(&fonts::Font0);
  canvas.setTextDatum(top_center);
  char txt[12];
  for (int k = 0; k < cells; k++) {
    int i = melView + k;
    if (i >= melCount) break;
    int x = left + k * cellW;
    bool now = playing && i == pos;
    uint16_t cellBack = back;
    if (now) {
      cellBack = accentTone(0.32f);
      canvas.fillRoundRect(x + 1, 24, cellW - 2, 51, 3, cellBack);
    }
    const MelNote& m = melody[i];
    if (m.midi == MEL_REST) {
      drawNoteShape(x + 14, 50, m.dur, rgb(74, 78, 98), cellBack, true);
      canvas.setTextColor(grey);
      canvas.drawString("Rest", x + 16, 66);
    } else {
      int y = 60 - (int)(((float)m.midi - base) * 20.0f / (float)span + 0.5f);
      drawNoteShape(x + 14, y, m.dur, now ? white : acc, cellBack, true);
      snprintf(txt, sizeof(txt), "%s%d", NOTE_NAMES[m.midi % 12], (int)m.midi / 12 - 1);
      canvas.setTextColor(white);
      canvas.drawString(txt, x + 16, 66);
    }
  }
  if (!playing) {
    int x = left + (melCursor - melView) * cellW - 1;
    canvas.fillRect(x, 26, 2, 48, white);
  }
  // Position bar for when it does not fit whole
  if (melCount > cells) {
    int w = 224 * cells / melCount;
    int x = left + (224 - w) * melView / (melCount - cells);
    canvas.fillRect(x, 76, w, 2, accentTone(0.6f));
  }
}

static void drawDurationRow(uint16_t bg, uint16_t panel) {
  for (int i = 0; i < DUR_COUNT; i++) {
    int x = i * 30 + 1;
    bool on = i == melDur;
    uint16_t back = on ? accentTone(1.0f) : panel;
    canvas.fillRoundRect(x, 81, 28, 12, 2, back);
    drawNoteShape(x + 12, 89, i, on ? bg : accentTone(0.85f), back, false);
  }
}

// Only in the melody editor, where you need to know which note each key is
static void drawPiano(uint16_t bg, uint16_t white) {
  // Place of each semitone: white keys 0-8, black keys between two white ones
  static const int8_t slot[NOTE_KEYS]  = {0, 1, 1, 2, 2, 3, 4, 4, 5, 5, 6, 6, 7, 8, 8, 9};
  static const bool black[NOTE_KEYS] = {false, true, false, true, false, false, true, false,
                                        true, false, true, false, false, true, false, true};
  char txt[2] = {0, 0};
  uint16_t acc = accentTone(1.0f);
  uint16_t ivory = rgb(196, 200, 212);
  uint16_t ink = rgb(30, 32, 44);
  const int top = 96;
  const int whiteH = 28;
  const int blackH = 15;
  canvas.setFont(&fonts::Font0);
  for (int i = 0; i < NOTE_KEYS; i++) {
    if (black[i]) continue;
    int x = 8 + slot[i] * 24;
    canvas.fillRoundRect(x, top, 23, whiteH, 2, keyLit(i) ? acc : ivory);
    txt[0] = (char)(NOTE_CHARS[i] - 32);
    canvas.setTextColor(ink);
    canvas.setTextDatum(top_left);
    canvas.drawString(txt, x + 9, top + 6);
    canvas.setTextDatum(top_center);
    canvas.drawString(NOTE_NAMES[i % 12], x + 12, top + 18);
  }
  canvas.setTextDatum(top_left);
  for (int i = 0; i < NOTE_KEYS; i++) {
    if (!black[i]) continue;
    int x = 8 + slot[i] * 24 - 8;
    canvas.fillRect(x, top, 15, blackH + 1, bg);
    canvas.fillRect(x + 1, top, 13, blackH, keyLit(i) ? acc : rgb(44, 47, 62));
    txt[0] = (char)(NOTE_CHARS[i] - 32);
    canvas.setTextColor(keyLit(i) ? bg : white);
    canvas.drawString(txt, x + 5, top + 4);
  }
}

typedef const char* HintPage[8];

static void drawHints(uint16_t grey) {
  static const HintPage spiroPages[5] = {
    {"q", " glide ", "1-8 ,/", " sound ", "zx", " oct ", "-=", " vol"},
    {"b", " bank ", "r", " make a sound", "", "", "", ""},
    {"m", " harmony: adds a chord", "", "", "", "", "", ""},
    {"enter", " melody ", "space", " play it", "", "", "", ""},
    {";.", " bright ", "tilt", " effects ", "v", " on/off", "", ""},
  };
  static const HintPage melodyPages[5] = {
    {"n", " rest ", ",/", " move ", ";.", " length ", "90", " tempo"},
    {"space", " play ", "del", " delete ", "c", " clear ", "enter", " back"},
    {"1-8", " sound ", "zx", " oct ", "-=", " vol", "", ""},
    {"b", " bank ", "r", " make a sound", "", "", "", ""},
    {"tilt", " effects ", "v", " on/off ", "q", " glide ", "m", " harm"},
  };
  static const HintPage editPages[3] = {
    {";.", " pick ", ",/", " change ", "r", " done", "", ""},
    {"a-p", " play ", "enter", " load WAV", "", "", "", ""},
    {"c", " delete sound ", "space", " play melody", "", "", "", ""},
  };
  static const HintPage filePages[2] = {
    {";.", " pick ", "enter", " load ", "del", " back", "", ""},
    {"r", " close the editor", "", "", "", "", "", ""},
  };
  canvas.setFont(&fonts::Font0);
  if (sayText) {
    if (millis() - sayMs < 2200) {
      canvas.setTextDatum(top_center);
      canvas.setTextColor(accentTone(1.3f));
      canvas.drawString(sayText, 120, 126);
      return;
    }
    sayText = nullptr;
  }
  const HintPage* pages = spiroPages;
  uint32_t pageCount = 5;
  if (editMode) {
    pages = fileMode ? filePages : editPages;
    pageCount = fileMode ? 2 : 3;
  } else if (melodyMode) {
    pages = melodyPages;
  }
  const HintPage& parts = pages[(millis() / 4000) % pageCount];
  int total = 0;
  for (int i = 0; i < 8; i++) total += (int)strlen(parts[i]) * 6;
  canvas.setTextDatum(top_left);
  int x = (240 - total) / 2;
  for (int i = 0; i < 8; i++) {
    canvas.setTextColor((i % 2 == 0) ? accentTone(1.0f) : grey);
    canvas.drawString(parts[i], x, 126);
    x += (int)strlen(parts[i]) * 6;
  }
}

static void drawFrame() {
  uint16_t bg = rgb(10, 11, 18);
  uint16_t white = rgb(240, 242, 250);
  uint16_t grey = rgb(140, 146, 166);
  uint16_t panel = rgb(28, 30, 42);
  canvas.fillScreen(bg);
  if (editMode) {
    if (fileMode) drawFiles(white, grey, panel);
    else drawEditor(white, grey, panel);
    drawHeader(bg, white, grey);
  } else if (melodyMode) {
    drawMelody(white, grey);
    drawHeader(bg, white, grey);
    drawDurationRow(bg, panel);
    drawPiano(bg, white);
  } else {
    drawSpiro(white, grey);
    drawNotePanel(white, grey);
    drawTilt(grey);
    drawHeader(bg, white, grey);
    drawGlideStrip(white, grey);
    drawSoundRow(bg, grey, panel);
  }
  drawHints(grey);
  canvas.pushSprite(0, 0);
}

// ---------------------------------------------------------------- Startup
static void showStartError() {
  auto& d = M5Cardputer.Display;
  d.fillScreen(rgb(10, 11, 18));
  d.setTextDatum(middle_center);
  d.setFont(&fonts::Font2);
  d.setTextColor(rgb(240, 242, 250));
  d.drawString("Not enough memory", 120, 56);
  d.setTextColor(rgb(255, 176, 64));
  d.drawString("ENTER: retry", 120, 82);
}

static bool startSynth() {
  if (canvas.width() < 240) {
    canvas.setColorDepth(16);
    if (canvas.createSprite(240, 135) == nullptr) {
      canvas.setColorDepth(8);
      if (canvas.createSprite(240, 135) == nullptr) return false;
    }
  }
  if (!eventQueue) eventQueue = xQueueCreate(48, sizeof(SynthEvent));
  if (!eventQueue) return false;
  if (!synthTask) {
    if (xTaskCreatePinnedToCore(synthTaskMain, "synth", 6144, nullptr, 2, &synthTask, 0) != pdPASS) {
      synthTask = nullptr;
      return false;
    }
  }
  return true;
}

void setup() {
  M5Cardputer.begin(M5.config(), true);
  M5Cardputer.Display.setBrightness(128);
  prepareTables();
  loadUserSounds();
  applySound(0);
  applyGlide(GLIDE_DEFAULT);
  loadMelody();
  // A key that was already held does not count until released
  for (int i = 0; i < EX_COUNT; i++) extraDown[i] = true;
  M5Cardputer.Speaker.begin();
  applyVolume();
  canvas.setTextWrap(false);
  ready = startSynth();
  if (ready) drawFrame();
  else showStartError();
}

void loop() {
  M5Cardputer.update();
  if (!ready) {
    if (M5Cardputer.Keyboard.isChange() && M5Cardputer.Keyboard.isPressed()) {
      auto ks = M5Cardputer.Keyboard.keysState();
      if (ks.enter) {
        ready = startSynth();
        if (!ready) showStartError();
      }
    }
    delay(10);
    return;
  }
  pumpKeys();
  if (pendingLoad) runPendingLoad();
  uint32_t now = millis();
  // Saves itself as soon as there is a quiet moment
  if (melDirty && !seqActive && heldMask == 0 && now - melDirtyMs >= 700) saveMelody();
  if (userDirty && !seqActive && heldMask == 0 && now - userDirtyMs >= 700) saveUserSounds();
  if (now - lastFrameMs >= 33) {
    lastFrameMs = now;
    syncPlayback();
    updateTilt();
    if (!melodyMode && !editMode) {
      updateSpectrum();
      updateSpiro();
      pumpKeys();   // halfway through the frame, so the notes respond sooner
    }
    drawFrame();
  } else {
    delay(1);
  }
}
