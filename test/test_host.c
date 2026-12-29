/* A headless stand-in for MiaUI's minarch, to try a core on the PC (qemu-arm): version 1 options, no PD_ENV calls, and
 * only the buttons the core declares, as minarch does.
 *   test_host CORE ROM SAVEDIR FRAMES [press:FRAME:RETRO_ID:HOLD | shot:FRAME:FILE.ppm]... */
#define _GNU_SOURCE
#include "libretro.h"
#include <dlfcn.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <pthread.h>
#include <unistd.h>
#include <time.h>
#include <ucontext.h>
#include <sys/time.h>

static int frame, declared, bpp = 2, W, H, samples;
static const char *dir;
static struct { int f, id, hold; } press[512];
static struct { int f; const char *file; } shot[64];
static int npress, nshot;

/* TH_TIME=SECONDS - the clock the core sees starts there and goes on by the frame, so that two runs match (DAY AND NIGHT
 * follows the clock, and Emerald has one). Needs -rdynamic: these stand in for the C library's. */
static time_t fakeStart;
time_t time(time_t *t) {
  struct timespec now;
  time_t r = fakeStart ? fakeStart + frame / 60 : (clock_gettime(CLOCK_REALTIME, &now), now.tv_sec);
  if (t) *t = r;
  return r;
}
int gettimeofday(struct timeval *restrict tv, void *restrict tz) {
  (void)tz;
  struct timespec now = {fakeStart + frame / 60, frame % 60 * 16666667L};
  if (!fakeStart) clock_gettime(CLOCK_REALTIME, &now);
  tv->tv_sec = now.tv_sec, tv->tv_usec = now.tv_nsec / 1000;
  return 0;
}

/* TH_PROF=FROM:TO:FILE - where the core spends those frames: the main thread's program counter about twice a ms, as offsets into
 * the core ("lib"), or "other" (compiled game code, the C library). Read it with test/prof.py.
 * TH_SLOW=MS keeps only the samples of frames that took longer. */
static uintptr_t libBase;
static uint32_t pcs[60000];
static volatile int npcs;
static void on_prof(int sig, siginfo_t *si, void *u) {
  (void)sig, (void)si;
#ifdef __arm__
  if (npcs < 60000) pcs[npcs++] = ((ucontext_t *)u)->uc_mcontext.arm_pc;
#endif
}
static pthread_t mainThread;
static volatile bool profOn;
static void *prof_main(void *u) {
  // the console's profiling timer only ticks every 10 ms; sleeping is finer
  for (; profOn; usleep(400)) pthread_kill(mainThread, SIGPROF);
  return u;
}
static void prof(bool on) {
  static pthread_t t;
  struct sigaction sa = {.sa_sigaction = on_prof, .sa_flags = SA_SIGINFO | SA_RESTART};
  sigaction(SIGPROF, &sa, NULL);
  mainThread = pthread_self();
  profOn = on;
  if (on) pthread_create(&t, NULL, prof_main, NULL);
  else pthread_join(t, NULL);
}

static void logf_(enum retro_log_level l, const char *fmt, ...) {
  if (l < RETRO_LOG_WARN) return;
  va_list a; va_start(a, fmt); vfprintf(stderr, fmt, a); va_end(a);
}
static bool env(unsigned cmd, void *data) {
  switch (cmd) {
  case RETRO_ENVIRONMENT_GET_CAN_DUPE: *(bool *)data = true; return true;
  case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT: bpp = 2; return *(enum retro_pixel_format *)data == RETRO_PIXEL_FORMAT_RGB565;
  case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:
  case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY: *(const char **)data = dir; return true;
  case RETRO_ENVIRONMENT_GET_CORE_OPTIONS_VERSION: *(unsigned *)data = 1; return true;
  case RETRO_ENVIRONMENT_SET_CORE_OPTIONS:
  case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_INTL: return true;
  case RETRO_ENVIRONMENT_GET_VARIABLE: ((struct retro_variable *)data)->value = NULL; return true;
  case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE: *(bool *)data = false; return true;
  case RETRO_ENVIRONMENT_GET_INPUT_BITMASKS: if (data) *(bool *)data = true; return true;
  case RETRO_ENVIRONMENT_GET_LOG_INTERFACE: ((struct retro_log_callback *)data)->log = logf_; return true;
  case RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS:
    for (const struct retro_input_descriptor *d = data; d->description; d++)
      if (!d->port && d->device == RETRO_DEVICE_JOYPAD && d->id < 16) declared |= 1 << d->id;
    return false;
  case RETRO_ENVIRONMENT_SET_GEOMETRY: {
    const struct retro_game_geometry *g = data;
    printf("frame %d: geometry %ux%u\n", frame, g->base_width, g->base_height);
    return true; }
  case RETRO_ENVIRONMENT_SET_MEMORY_MAPS: return true;
  case 0x20001: return getenv("TH_FF") != NULL; // PD_ENV_SET_FAST_FORWARD: a player that has PokeDaisy's button
  default: return false;
  }
}
/* TH_SUM=FILE - a checksum of every picture sent, a line each: two builds that should draw the same can be compared. */
static FILE *sums;
static void video(const void *p, unsigned w, unsigned h, size_t pitch) {
  if (sums && !p) fprintf(sums, "%d same\n", frame);
  if (!p) return;
  W = w, H = h;
  if (sums) {
    unsigned long long k = 1469598103934665603ull;
    for (unsigned y = 0; y < h; y++)
      for (unsigned x = 0; x < w; x++) k = (k ^ *(const uint16_t *)((const char *)p + y * pitch + x * 2)) * 1099511628211ull;
    fprintf(sums, "%d %ux%u %016llx\n", frame, w, h, k);
  }
  for (int i = 0; i < nshot; i++)
    if (shot[i].f == frame) {
      FILE *f = fopen(shot[i].file, "wb");
      fprintf(f, "P6 %u %u 255\n", w, h);
      for (unsigned y = 0; y < h; y++)
        for (unsigned x = 0; x < w; x++) {
          unsigned c = *(const uint16_t *)((const char *)p + y * pitch + x * 2);
          fputc((c >> 11) * 255 / 31, f), fputc((c >> 5 & 63) * 255 / 63, f), fputc((c & 31) * 255 / 31, f);
        }
      fclose(f);
    }
}
static size_t batch(const int16_t *d, size_t n) { (void)d; samples += n; return n; }
static void sample(int16_t l, int16_t r) { (void)l, (void)r; samples++; }
static void poll_(void) {}
static int16_t state(unsigned port, unsigned dev, unsigned idx, unsigned id) {
  (void)idx;
  if (port || dev != RETRO_DEVICE_JOYPAD) return 0;
  int m = 0;
  for (int i = 0; i < npress; i++)
    if (frame >= press[i].f && frame < press[i].f + press[i].hold) m |= 1 << press[i].id;
  m &= declared;
  return id == RETRO_DEVICE_ID_JOYPAD_MASK ? m : m >> id & 1;
}
#define SYM(n) __typeof__(n) *p_##n = (__typeof__(n) *)dlsym(so, #n); if (!p_##n) return puts("missing " #n), 1
int main(int c, char **v) {
  if (c < 5) return 2;
  dir = v[3];
  if (getenv("TH_TIME")) fakeStart = atoll(getenv("TH_TIME"));
  if (getenv("TH_SUM")) sums = fopen(getenv("TH_SUM"), "w");
  int frames = atoi(v[4]);
  const char *loadState = NULL, *saveState = NULL, *battery = NULL;
  for (int i = 5; i < c; i++) {
    static char files[64][256];
    if (sscanf(v[i], "press:%d:%d:%d", &press[npress].f, &press[npress].id, &press[npress].hold) == 3) npress++;
    else if (sscanf(v[i], "shot:%d:%255s", &shot[nshot].f, files[nshot]) == 2) shot[nshot].file = files[nshot], nshot++;
    else if (!strncmp(v[i], "load:", 5)) loadState = v[i] + 5; // a state from an earlier run, before frame 0
    else if (!strncmp(v[i], "sav:", 4)) battery = v[i] + 4; // a battery save, only read
    else if (!strncmp(v[i], "save:", 5)) saveState = v[i] + 5; // the state after the last frame
    else return 2;
  }
  void *so = dlopen(v[1], RTLD_LAZY);
  if (!so) return puts(dlerror()), 1;
  SYM(retro_set_environment); SYM(retro_set_video_refresh); SYM(retro_set_audio_sample); SYM(retro_set_audio_sample_batch);
  SYM(retro_set_input_poll); SYM(retro_set_input_state); SYM(retro_init); SYM(retro_load_game); SYM(retro_run);
  SYM(retro_get_system_av_info); SYM(retro_get_memory_size); SYM(retro_serialize_size); SYM(retro_serialize);
  SYM(retro_unserialize); SYM(retro_unload_game); SYM(retro_deinit);
  p_retro_set_environment(env); p_retro_set_video_refresh(video); p_retro_set_audio_sample(sample);
  p_retro_set_audio_sample_batch(batch); p_retro_set_input_poll(poll_); p_retro_set_input_state(state);
  p_retro_init();
  FILE *f = fopen(v[2], "rb");
  if (!f) return puts("no rom"), 1;
  fseek(f, 0, SEEK_END); size_t n = ftell(f); rewind(f);
  void *rom = malloc(n);
  if (fread(rom, 1, n, f) != n) return 1;
  struct retro_game_info g = {v[2], rom, n, NULL};
  if (!p_retro_load_game(&g)) return puts("load failed"), 1;
  struct retro_system_av_info av;
  p_retro_get_system_av_info(&av);
  printf("loaded: %ux%u max %ux%u %.3f fps, %.0f Hz, save %zu, buttons %04x\n", av.geometry.base_width, av.geometry.base_height,
         av.geometry.max_width, av.geometry.max_height, av.timing.fps, av.timing.sample_rate, p_retro_get_memory_size(0), declared);
  if (battery) {
    SYM(retro_get_memory_data);
    FILE *sf = fopen(battery, "rb");
    if (!sf) return puts("no battery save"), 1;
    printf("battery save: %zu bytes\n", fread(p_retro_get_memory_data(0), 1, p_retro_get_memory_size(0), sf));
    fclose(sf);
  }
  if (loadState) {
    FILE *sf = fopen(loadState, "rb");
    if (!sf) return puts("no state"), 1;
    p_retro_run();
    size_t z = p_retro_serialize_size();
    void *m = malloc(z);
    size_t got = fread(m, 1, z, sf);
    fclose(sf);
    printf("state loaded: %d\n", got == z && p_retro_unserialize(m, z));
    free(m);
  }
  struct timespec a, b;
  clock_gettime(CLOCK_MONOTONIC, &a);
  // every 600 frames (or TH_STEP): the average, the slowest and how many took longer than a 60 fps frame
  int pf = -1, pt = -1;
  char pfile[256];
  if (getenv("TH_PROF")) sscanf(getenv("TH_PROF"), "%d:%d:%255s", &pf, &pt, pfile);
  Dl_info di;
  if (dladdr((void *)p_retro_run, &di)) libBase = (uintptr_t)di.dli_fbase;
  FILE *times = getenv("TH_MS") ? fopen(getenv("TH_MS"), "w") : NULL; // every frame's own time
  double sum = 0, worst = 0;
  int slow = 0, step = getenv("TH_STEP") ? atoi(getenv("TH_STEP")) : 600;
  for (frame = 0; frame < frames; frame++) {
    struct timespec s, e;
    if (frame == pf) prof(true);
    if (frame == pt) {
      prof(false);
      FILE *o = fopen(pfile, "w");
      for (int i = 0; i < npcs; i++) fprintf(o, "%x\n", (unsigned)(pcs[i] - libBase));
      fclose(o);
    }
    int had = npcs;
    clock_gettime(CLOCK_MONOTONIC, &s);
    p_retro_run();
    clock_gettime(CLOCK_MONOTONIC, &e);
    double ms = (e.tv_sec - s.tv_sec) * 1e3 + (e.tv_nsec - s.tv_nsec) / 1e6;
    if (getenv("TH_SLOW") && ms < atof(getenv("TH_SLOW"))) npcs = had;
    if (times) fprintf(times, "%d %.1f\n", frame, ms);
    sum += ms, slow += ms > 16.7;
    if (ms > worst) worst = ms;
    if (frame % step == step - 1) {
      printf("frames %d-%d: average %.2f ms, slowest %.1f, over 16.7: %d, %dx%d\n", frame - step + 1, frame, sum / step, worst, slow, W, H);
      fflush(stdout);
      sum = worst = slow = 0;
    }
  }
  clock_gettime(CLOCK_MONOTONIC, &b);
  size_t sz = p_retro_serialize_size();
  void *st = malloc(sz);
  bool sv = p_retro_serialize(st, sz), ld = sv && p_retro_unserialize(st, sz);
  if (saveState && sv) {
    FILE *sf = fopen(saveState, "wb");
    if (sf) fwrite(st, 1, sz, sf), fclose(sf);
  }
  p_retro_run();
  printf("ran %d frames, last %dx%d, %d samples, %.2f ms/frame here, state %zu save=%d load=%d\n", frames, W, H, samples,
         ((b.tv_sec - a.tv_sec) * 1e3 + (b.tv_nsec - a.tv_nsec) / 1e6) / frames, sz, sv, ld);
  p_retro_unload_game();
  p_retro_deinit();
  return 0;
}
