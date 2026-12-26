/* The compiled synthesizer on a score, called from a thread of its own as an audio callback would: host <score> <file for the samples, or ->. */
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* What library.json exports. */
void synth_init(void);
void synth_sink(void (*sink)(const uint8_t *, size_t, void *), void *context);
void synth_make(double rate, double seed);
void synth_inbox(const uint8_t **bytes, size_t *length);
void synth_block(const uint8_t **bytes, size_t *length);
void synth_command(double count);
void synth_render(void);

enum { BLOCK = 128, STRIDE = 6 };
static float *score;
static size_t many;
static const char *to;

static void message(const uint8_t *text, size_t length, void *context) { (void)context; fwrite(text, 1, length, stderr); }
static double cpu_ms(void) { struct timespec t; clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }

/* Returns the most milliseconds of processor that one block took. */
static double play(FILE *keep) {
  const uint8_t *in, *out;
  size_t room, length, at = 1;
  int blocks = (int)score[0];
  double most = 0;
  synth_make(48000, 7);
  synth_inbox(&in, &room);
  synth_block(&out, &length);
  for (int b = 0; b < blocks; b++) {
    double from = cpu_ms();
    while (at < many && score[at] <= b) {
      size_t count = (size_t)score[at + 1], size = count * STRIDE * sizeof(float);
      if (size > room) abort();
      memcpy((void *)in, score + at + 2, size);
      synth_command((double)count);
      at += 2 + count * STRIDE;
    }
    synth_render();
    double took = cpu_ms() - from;
    if (took > most) most = took;
    if (keep) fwrite(out, 1, length, keep);
  }
  return most;
}

static void *audio_thread(void *unused) {
  (void)unused;
  synth_sink(message, NULL);
  synth_init(); /* on the thread that makes every other call */
  play(NULL);
  double from = cpu_ms(), most = play(NULL), used = cpu_ms() - from;
  printf("{\"blocks\":%d,\"cpuMsPerSecond\":%.6f,\"longestBlockMs\":%.4f}\n", (int)score[0], used / ((int)score[0] * (double)BLOCK / 48000), most);
  if (strcmp(to, "-")) {
    FILE *keep = fopen(to, "wb");
    if (!keep) abort();
    play(keep);
    fclose(keep);
  }
  return NULL;
}

int main(int count, char **words) {
  if (count < 3) { fprintf(stderr, "host <score> <samples or ->\n"); return 2; }
  FILE *file = fopen(words[1], "rb");
  if (!file) { perror(words[1]); return 1; }
  fseek(file, 0, SEEK_END);
  many = (size_t)ftell(file) / sizeof(float);
  rewind(file);
  score = malloc(many * sizeof(float));
  if (!score || fread(score, sizeof(float), many, file) != many) return 1;
  fclose(file);
  to = words[2];
  pthread_t thread;
  if (pthread_create(&thread, NULL, audio_thread, NULL)) return 1;
  pthread_join(thread, NULL);
  return 0;
}
