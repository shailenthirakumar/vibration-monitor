// SYNTHETIC vibration of a motor turning at 1200 rpm (20 Hz).
// The sizes were picked so the two states are easy to tell apart. They are not
// taken from a real machine.
#include "simulated_vibration.h"

// One sine cycle in 20 steps, scaled by 1000. A lookup table with integers
// avoids sin() and floating point, which are slow on a chip with no FPU.
static const int16_t SINE[20] = {0,    309,  588,  809,  951,
                                 1000, 951,  809,  588,  309,
                                 0,    -309, -588, -809, -951,
                                 -1000, -951, -809, -588, -309};

// A sine wave of "amplitude" mg. At 200 samples per second, a wave of
// (10 * k) Hz moves exactly k table steps per sample, so there is no rounding
// of the phase. This only works for multiples of 10 Hz.
// "shift" moves the start point: 5 steps is a quarter cycle (90 degrees).
static int32_t wave(uint32_t n, uint32_t k, uint32_t shift, int32_t amplitude) {
  uint32_t step = ((n % 20) * k + shift) % 20;
  return amplitude * SINE[step] / 1000;
}

// Small pseudo-random number from -10 to +10 mg (xorshift generator), because
// real sensor readings are never perfectly clean.
static int32_t noise() {
  static uint32_t state = 12345;  // any non-zero start value works
  state ^= state << 13;
  state ^= state >> 17;
  state ^= state << 5;
  return (int32_t)(state % 21) - 10;
}

// The total for one axis at sample n.
static int32_t vibration(uint32_t n, bool faulty, uint32_t shift) {
  if (!faulty) {
    return wave(n, 2, shift, 100);  // 20 Hz: normal rotation
  }
  return wave(n, 2, shift, 250)    // 20 Hz: larger, like a rotor out of balance
         + wave(n, 4, shift, 120)  // 40 Hz: twice the rotation speed
         + wave(n, 7, shift, 150); // 70 Hz: not a multiple of the speed
}

void addSimulatedVibration(uint32_t sampleIndex, bool faulty, AccelMg &accel) {
  // A spinning imbalance pushes in a circle, so X and Y are 90 degrees apart.
  // Z (along the shaft here) only gets noise.
  accel.x += vibration(sampleIndex, faulty, 0) + noise();
  accel.y += vibration(sampleIndex, faulty, 5) + noise();
  accel.z += noise();
}
