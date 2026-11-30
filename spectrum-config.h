#ifndef SPECTRUM_CONFIG
#define SPECTRUM_CONFIG

// music-spectrum analysis settings, shared with test.c so tests cover the
// configuration that actually drives the LEDs
#define SAMPLE_RATE 24000
#define BLOCK_SIZE 240
#define START_MIDI_NOTE 35 // B1
#define BAND_WIDTH 1.0f    // semitones per band
#define TIME_RES 0.1f      // adds 1/TIME_RES Hz to every band's width
#define THRESHOLD 0.015f   // LED off at or below this level (2*spectrum_data)

#endif
