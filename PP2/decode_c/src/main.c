

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/types.h>
#include <unistd.h>

#define WEIGHT 100
#define HEIGHT 100
#define THREAD_COUNT 4
#define TOTAL_PIXELS (WEIGHT * HEIGHT)
#define OUTPUT_DIR "outputs"
#define PIXEL_DELAY_USEC 200

static const int kKeys[THREAD_COUNT] = {88, 222, 5, 934};

static pthread_t threads[THREAD_COUNT];
static volatile sig_atomic_t progress[THREAD_COUNT];
static volatile sig_atomic_t finished[THREAD_COUNT];
static volatile sig_atomic_t timer_ticks = 0;

struct ThreadArgs {
  int index;
};

static struct ThreadArgs thread_args[THREAD_COUNT];
static char input_path[PATH_MAX];

static const char* kInputCandidates[] = {
    "/Users/hiramraul11gmail.com/Decrypting-an-image-file/PP2/test/encrypt.bin",
    "encrypt.bin",
    "build/encrypt.bin",
    "../test/encrypt.bin",
    "../decode_py/encrypt.bin",
    "../decode_c/build/encrypt.bin",
    "PP2/decode_py/encrypt.bin"};

static int WriteAll(int fd, const void* buffer, size_t size) {
  const unsigned char* cursor = (const unsigned char*)buffer;
  size_t remaining = size;
  while (remaining > 0) {
    ssize_t written = write(fd, cursor, remaining);
    if (written < 0) {
      if (errno == EINTR) {
        continue;
      }
      return -1;
    }
    cursor += written;
    remaining -= (size_t)written;
  }
  return 0;
}

static int EnsureOutputDirectory(void) {
  if (mkdir(OUTPUT_DIR, 0777) != 0) {
    if (errno != EEXIST) {
      perror("mkdir");
      return -1;
    }
  }
  return 0;
}

static int LocateInputFile(void) {
  size_t candidate_count =
      sizeof(kInputCandidates) / sizeof(kInputCandidates[0]);
  for (size_t i = 0; i < candidate_count; ++i) {
    if (access(kInputCandidates[i], R_OK) == 0) {
      strncpy(input_path, kInputCandidates[i], sizeof(input_path) - 1);
      input_path[sizeof(input_path) - 1] = '\0';
      return 0;
    }
  }
  fprintf(stderr, "Unable to locate encrypt.bin\n");
  return -1;
}

void* Decode(void* arg) {
  struct ThreadArgs* params = (struct ThreadArgs*)arg;
  int idx = params->index;
  int key_value = kKeys[idx];
  unsigned char key = (unsigned char)(key_value & 0xFF);

  FILE* input = fopen(input_path, "rb");
  if (input == NULL) {
    perror("fopen");
    finished[idx] = 1;
    return NULL;
  }

  char ppm_path[PATH_MAX];
  char txt_path[PATH_MAX];
  snprintf(ppm_path, sizeof(ppm_path), "%s/output_%d.ppm", OUTPUT_DIR,
           key_value);
  snprintf(txt_path, sizeof(txt_path), "%s/output_%d.txt", OUTPUT_DIR,
           key_value);

  int ppm_fd = open(ppm_path, O_CREAT | O_WRONLY | O_TRUNC, 0644);
  if (ppm_fd < 0) {
    perror("open ppm");
    fclose(input);
    finished[idx] = 1;
    return NULL;
  }

  FILE* txt = fopen(txt_path, "w");
  if (txt == NULL) {
    perror("fopen txt");
    close(ppm_fd);
    fclose(input);
    finished[idx] = 1;
    return NULL;
  }

  char header[64];
  int header_len =
      snprintf(header, sizeof(header), "P6\n%d %d\n255\n", WEIGHT, HEIGHT);
  if (header_len < 0 || WriteAll(ppm_fd, header, (size_t)header_len) != 0) {
    perror("write header");
    fclose(txt);
    close(ppm_fd);
    fclose(input);
    finished[idx] = 1;
    return NULL;
  }

  unsigned char encoded[3];
  unsigned char decoded[3];
  for (int pixel_index = 0; pixel_index < TOTAL_PIXELS; ++pixel_index) {
    size_t read = fread(encoded, 1, sizeof(encoded), input);
    if (read < sizeof(encoded)) {
      break;
    }
    decoded[0] = encoded[0] ^ key;
    decoded[1] = encoded[1] ^ key;
    decoded[2] = encoded[2] ^ key;

    if (WriteAll(ppm_fd, decoded, sizeof(decoded)) != 0) {
      perror("write pixel");
      break;
    }

    fprintf(txt, "%u %u %u\n", decoded[0], decoded[1], decoded[2]);
    progress[idx] = pixel_index + 1;
    usleep(PIXEL_DELAY_USEC);
  }

  fclose(txt);
  close(ppm_fd);
  fclose(input);

  finished[idx] = 1;
  return NULL;
}

void TryTest(int signum) {
  (void)signum;
  sig_atomic_t tick = ++timer_ticks;
  sig_atomic_t elapsed_ms = (tick == 1) ? 100 : (100 + (tick - 1) * 200);

  printf("\n[Timer %d ms]\n", (int)elapsed_ms);
  for (int i = 0; i < THREAD_COUNT; ++i) {
    sig_atomic_t pixels = progress[i];
    double percent = (double)pixels * 100.0 / TOTAL_PIXELS;
    printf("Thread %d (key %d): %d/%d pixels (%.2f%%)%s\n", i, kKeys[i],
           (int)pixels, TOTAL_PIXELS, percent, finished[i] ? " [DONE]" : "");
  }
  fflush(stdout);
}

int main(void) {
  if (LocateInputFile() != 0) {
    return EXIT_FAILURE;
  }

  if (EnsureOutputDirectory() != 0) {
    return EXIT_FAILURE;
  }

  struct sigaction sa;
  memset(&sa, 0, sizeof(sa));
  sa.sa_handler = TryTest;
  sigemptyset(&sa.sa_mask);
  sa.sa_flags = SA_RESTART;
  if (sigaction(SIGALRM, &sa, NULL) != 0) {
    perror("sigaction");
    return EXIT_FAILURE;
  }

  for (int i = 0; i < THREAD_COUNT; ++i) {
    thread_args[i].index = i;
    progress[i] = 0;
    finished[i] = 0;
  }

  for (int i = 0; i < THREAD_COUNT; ++i) {
    if (pthread_create(&threads[i], NULL, Decode, &thread_args[i]) != 0) {
      fprintf(stderr, "Failed to create thread %d\n", i);
      return EXIT_FAILURE;
    }
  }

  struct itimerval timer;
  timer.it_value.tv_sec = 0;
  timer.it_value.tv_usec = 100000;
  timer.it_interval.tv_sec = 0;
  timer.it_interval.tv_usec = 200000;
  if (setitimer(ITIMER_REAL, &timer, NULL) != 0) {
    perror("setitimer");
    return EXIT_FAILURE;
  }

  for (int i = 0; i < THREAD_COUNT; ++i) {
    pthread_join(threads[i], NULL);
  }

  struct itimerval stop = {0};
  setitimer(ITIMER_REAL, &stop, NULL);

  printf("Decoding attempts finished.\n");
  return EXIT_SUCCESS;
}
