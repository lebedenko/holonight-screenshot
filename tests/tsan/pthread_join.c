#define _GNU_SOURCE
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

static void* worker(void* arg) { return arg; }

int main(int argc, char** argv) {
  if (argc > 2 || (argc == 2 && strcmp(argv[1], "--plain") != 0)) {
    fprintf(stderr, "Usage: %s [--plain]\n", argv[0]);
    return 2;
  }

  // A second create can reuse an ID the sanitizer still considers live.
  for (int i = 0; i < 2; ++i) {
    pthread_t thread;
    int status = pthread_create(&thread, NULL, worker, NULL);
    if (status != 0) {
      fprintf(stderr, "pthread_create failed: %d\n", status);
      return 1;
    }
    status = argc == 2 ? pthread_join(thread, NULL) : pthread_clockjoin_np(thread, NULL, CLOCK_MONOTONIC, NULL);
    fprintf(stderr, "join %d returned %d\n", i + 1, status);
    if (status != 0) {
      return 1;
    }
  }
  return 0;
}
