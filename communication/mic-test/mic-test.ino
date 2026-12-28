// inmp441 i2s mic -> serial, seeed xiao rp2040 (arduino-pico core by earle philhower)
//
// wiring (xiao label -> gpio -> inmp441 pin):
//   d4 -> gpio6  -> sck
//   d5 -> gpio7  -> ws   (must be sck + 1, the pio i2s program requires it)
//   d3 -> gpio29 -> sd
//   3v3 -> vdd, gnd -> gnd, gnd -> l/r (left channel)
//
// board: "seeed xiao rp2040" under raspberry pi pico/rp2040 (earle philhower).

#include <I2S.h>
#include <math.h>

// set to 1 for the serial plotter (just the db level + peak), 0 for readable text
#define PLOTTER 1

const int PIN_BCLK = 6;   // ws is automatically gpio7
const int PIN_DATA = 29;
const int SAMPLE_RATE = 16000;

const int N = 512;                    // block size, power of 2 (32 ms at 16 khz)
const int PRINT_EVERY = 4;            // print every n blocks (~128 ms)
const float FULL_SCALE = 8388608.0f;  // 2^23, inmp441 is 24-bit
const float SPL_OFFSET = 120.0f;      // inmp441: -26 dbfs = 94 db spl -> spl ~ dbfs + 120

I2S i2s(INPUT);

int32_t samples[N];
float re[N], im[N];

// in-place radix-2 fft
void fft(float *r, float *i) {
  for (int a = 1, b = 0; a < N; a++) {
    int bit = N >> 1;
    for (; b & bit; bit >>= 1) b ^= bit;
    b ^= bit;
    if (a < b) {
      float t = r[a]; r[a] = r[b]; r[b] = t;
      t = i[a]; i[a] = i[b]; i[b] = t;
    }
  }
  for (int len = 2; len <= N; len <<= 1) {
    float ang = -2.0f * PI / len;
    float wr = cosf(ang), wi = sinf(ang);
    for (int s = 0; s < N; s += len) {
      float cr = 1, ci = 0;
      for (int k = 0; k < len / 2; k++) {
        int u = s + k, v = s + k + len / 2;
        float xr = r[v] * cr - i[v] * ci;
        float xi = r[v] * ci + i[v] * cr;
        r[v] = r[u] - xr; i[v] = i[u] - xi;
        r[u] += xr;       i[u] += xi;
        float nr = cr * wr - ci * wi;
        ci = cr * wi + ci * wr;
        cr = nr;
      }
    }
  }
}

float toDb(float x) {
  return 20.0f * log10f(x < 1e-9f ? 1e-9f : x);
}

void setup() {
  Serial.begin(115200);
  while (!Serial && millis() < 3000) {}

  i2s.setBCLK(PIN_BCLK);
  i2s.setDATA(PIN_DATA);
  i2s.setBitsPerSample(32);
  if (!i2s.begin(SAMPLE_RATE)) {
    Serial.println("i2s failed to start");
    while (1) delay(1000);
  }
  Serial.println("inmp441 ready");
}

void loop() {
  static int block = 0;

  // grab a block (left channel; right is discarded)
  for (int n = 0; n < N; n++) {
    int32_t l, r;
    i2s.read(&l, &r);
    samples[n] = l >> 8;  // 24-bit signed value sits in the top of the 32-bit word
  }

  if (++block < PRINT_EVERY) return;
  block = 0;

  // time-domain stats
  double sum = 0;
  int32_t mn = INT32_MAX, mx = INT32_MIN;
  for (int n = 0; n < N; n++) {
    sum += samples[n];
    if (samples[n] < mn) mn = samples[n];
    if (samples[n] > mx) mx = samples[n];
  }
  float dc = sum / N;

  double sq = 0;
  for (int n = 0; n < N; n++) {
    float d = samples[n] - dc;
    sq += d * d;
  }
  float rms = sqrtf(sq / N);
  float peak = max(fabsf(mx - dc), fabsf(mn - dc));
  float rmsDb = toDb(rms / FULL_SCALE);
  float peakDb = toDb(peak / FULL_SCALE);
  bool clipping = (mx >= 8388607 - 1000) || (mn <= -8388608 + 1000);

  // frequency domain (hann window, dc removed)
  for (int n = 0; n < N; n++) {
    float w = 0.5f - 0.5f * cosf(2.0f * PI * n / (N - 1));
    re[n] = (samples[n] - dc) * w;
    im[n] = 0;
  }
  fft(re, im);

  float binHz = (float)SAMPLE_RATE / N;
  float maxMag = 0, magSum = 0, wSum = 0;
  int maxBin = 0;
  float band[4] = {0, 0, 0, 0};  // 0-250, 250-1000, 1000-4000, 4000-8000 hz
  for (int k = 1; k < N / 2; k++) {
    float m = sqrtf(re[k] * re[k] + im[k] * im[k]);
    if (m > maxMag) { maxMag = m; maxBin = k; }
    magSum += m;
    wSum += m * k * binHz;
    float hz = k * binHz;
    int b = hz < 250 ? 0 : hz < 1000 ? 1 : hz < 4000 ? 2 : 3;
    band[b] += m * m;
  }
  float peakHz = maxBin * binHz;
  float centroid = magSum > 0 ? wSum / magSum : 0;
  float bandDb[4];
  for (int b = 0; b < 4; b++) bandDb[b] = toDb(sqrtf(band[b]) / (N * 0.25f * FULL_SCALE));

#if PLOTTER
  Serial.print("rms_dbfs:");  Serial.print(rmsDb);
  Serial.print(",peak_dbfs:"); Serial.println(peakDb);
#else
  Serial.print("raw[0]="); Serial.print(samples[0]);
  Serial.print(" dc="); Serial.print(dc, 0);
  Serial.print(" min="); Serial.print(mn);
  Serial.print(" max="); Serial.print(mx);
  Serial.print(" | rms="); Serial.print(rms, 0);
  Serial.print(" rms_dbfs="); Serial.print(rmsDb, 1);
  Serial.print(" peak_dbfs="); Serial.print(peakDb, 1);
  Serial.print(" est_spl="); Serial.print(rmsDb + SPL_OFFSET, 1);
  Serial.print(" | peak_hz="); Serial.print(peakHz, 0);
  Serial.print(" centroid_hz="); Serial.print(centroid, 0);
  Serial.print(" | bands_db[<250 <1k <4k <8k]=");
  for (int b = 0; b < 4; b++) { Serial.print(bandDb[b], 1); Serial.print(b < 3 ? " " : ""); }
  if (clipping) Serial.print(" CLIP");
  Serial.println();
#endif
}
