#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <semaphore.h>
#include <stdio.h>

struct shared_data {
    char line[1024];
    char result[1024];
    int ready;
    int done;
    int stop;
};

int main(int argc, char *argv[]) {
    if (argc != 3) {
        const char* error = "usage: child <shm_name> <sem_name>\n";
        write(STDERR_FILENO, error, strlen(error));
        exit(1);
    }
    
    const char *shm_name = argv[1];
    const char *sem_name = argv[2];
    
    int shm_fd = shm_open(shm_name, O_RDWR, 0666);
    if (shm_fd == -1) {
        const char* error = "shm_open failed\n";
        write(STDERR_FILENO, error, strlen(error));
        exit(1);
    }
    
    struct shared_data *shared = mmap(NULL, sizeof(struct shared_data),
                                     PROT_READ | PROT_WRITE, MAP_SHARED, shm_fd, 0);
    if (shared == MAP_FAILED) {
        const char* error = "mmap failed\n";
        write(STDERR_FILENO, error, strlen(error));
        exit(1);
    }
    
    sem_t *sem = sem_open(sem_name, 0);
    if (sem == SEM_FAILED) {
        const char* error = "sem_open failed\n";
        write(STDERR_FILENO, error, strlen(error));
        exit(1);
    }
    
    while (1) {
        sem_wait(sem);
        
        if (shared->stop) {
            sem_post(sem);
            break;
        }
        
        if (shared->ready && !shared->done) {
            char* tokens[100];
            int count = 0;
            char* ptr = shared->line;
            while (*ptr && count < 100) {
                while (*ptr == ' ' || *ptr == '\t') ptr++;
                if (!*ptr) break;
                
                tokens[count++] = ptr;
                
                while (*ptr && *ptr != ' ' && *ptr != '\t') ptr++;
                if (*ptr) {
                    *ptr = '\0';
                    ptr++;
                }
            }
            
            if (count < 2) {
                strcpy(shared->result, "need at least 2 numbers\n");
            } else {
                float numbers[100];
                int valid_count = 0;
                
                for (int i = 0; i < count; i++) {
                    char* endptr;
                    float num = strtof(tokens[i], &endptr);
                    if (endptr != tokens[i]) {
                        numbers[valid_count++] = num;
                    }
                }
                
                if (valid_count < 2) {
                    strcpy(shared->result, "need at least 2 valid numbers\n");
                } else {
                    float result = numbers[0];
                    int division_by_zero = 0;
                    
                    for (int j = 1; j < valid_count; j++) {
                        if (numbers[j] == 0.0f) {
                            strcpy(shared->result, "division by zero\n");
                            division_by_zero = 1;
                            break;
                        }
                        result /= numbers[j];
                    }
                    
                    if (!division_by_zero) {
                        snprintf(shared->result, sizeof(shared->result), "%.6f\n", result);
                    }
                }
            }
            
            shared->done = 1;
            shared->ready = 0;
        }
        
        sem_post(sem);
        usleep(1000);
    }
    
    munmap(shared, sizeof(struct shared_data));
    sem_close(sem);
    return 0;
}