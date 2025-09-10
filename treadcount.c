#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <ctype.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>

#define NUM_THREADS 4
#define MAX_WORDS 10000
#define WORD_LEN 100

typedef struct {
    char word[WORD_LEN];
    int count;
} WordCount;

typedef struct {
    int id;
    char *filename;
    off_t start;
    off_t end;
} thread_arg_t;

pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
WordCount global_words[MAX_WORDS];
int global_nwords = 0;

// Utility to check if a character is a word delimiter
int is_delim(char c) {
    return !isalnum((unsigned char)c);
}

// Find word in global list
int find_word(const char *w) {
    for (int i = 0; i < global_nwords; i++) {
        if (strcmp(global_words[i].word, w) == 0) return i;
    }
    return -1;
}

// Thread function
void *count_words(void *arg) {
    thread_arg_t *targ = (thread_arg_t *)arg;
    int fd = open(targ->filename, O_RDONLY);
    if (fd < 0) { perror("open"); return NULL; }

    size_t size = targ->end - targ->start;
    char *buffer = malloc(size + 1);
    if (!buffer) { perror("malloc"); return NULL; }

    lseek(fd, targ->start, SEEK_SET);
    read(fd, buffer, size);
    buffer[size] = '\0';
    close(fd);

    // Adjust start to next word boundary if not first chunk
    char *ptr = buffer;
    if (targ->start != 0) {
        while (*ptr && !is_delim(*ptr)) ptr++;
    }

    char word[WORD_LEN];
    int wlen = 0;

    for (char *p = ptr; p < buffer + size; p++) {
        if (is_delim(*p)) {
            if (wlen > 0) {
                word[wlen] = '\0';
                for (int i = 0; word[i]; i++) word[i] = tolower((unsigned char)word[i]);

                pthread_mutex_lock(&lock);
                int idx = find_word(word);
                if (idx >= 0) {
                    global_words[idx].count++;
                } else if (global_nwords < MAX_WORDS) {
                    strcpy(global_words[global_nwords].word, word);
                    global_words[global_nwords].count = 1;
                    global_nwords++;
                }
                pthread_mutex_unlock(&lock);

                wlen = 0;
            }
        } else {
            if (wlen < WORD_LEN - 1) word[wlen++] = *p;
        }
    }

    // Last word
    if (wlen > 0) {
        word[wlen] = '\0';
        for (int i = 0; word[i]; i++) word[i] = tolower((unsigned char)word[i]);
        pthread_mutex_lock(&lock);
        int idx = find_word(word);
        if (idx >= 0) {
            global_words[idx].count++;
        } else if (global_nwords < MAX_WORDS) {
            strcpy(global_words[global_nwords].word, word);
            global_words[global_nwords].count = 1;
            global_nwords++;
        }
        pthread_mutex_unlock(&lock);
    }

    free(buffer);
    return NULL;
}

int main(int argc, char *argv[]) {
    if (argc < 2) {
        printf("Usage: %s <file>\n", argv[0]);
        return 1;
    }

    char *filename = argv[1];
    int fd = open(filename, O_RDONLY);
    if (fd < 0) { perror("open"); return 1; }

    struct stat st;
    if (fstat(fd, &st) < 0) { perror("fstat"); return 1; }
    size_t file_size = st.st_size;
    close(fd);

    pthread_t threads[NUM_THREADS];
    thread_arg_t args[NUM_THREADS];
    size_t chunk_size = file_size / NUM_THREADS;

    for (int i = 0; i < NUM_THREADS; i++) {
        args[i].id = i;
        args[i].filename = filename;
        args[i].start = i * chunk_size;
        args[i].end = (i == NUM_THREADS - 1) ? file_size : (i + 1) * chunk_size;
        pthread_create(&threads[i], NULL, count_words, &args[i]);
    }

    for (int i = 0; i < NUM_THREADS; i++) {
        pthread_join(threads[i], NULL);
    }

    printf("Word counts:\n");
    for (int i = 0; i < global_nwords; i++) {
        printf("%s : %d\n", global_words[i].word, global_words[i].count);
    }

    pthread_mutex_destroy(&lock);
    return 0;
}

