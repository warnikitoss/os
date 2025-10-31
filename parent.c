#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <sys/wait.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <semaphore.h>
#include <stdio.h>

struct shared_data {
    char line[1024];
    char result[1024];
    int ready;
    int done;
    int stop;
};

int main() {
    char file_name[256];
    ssize_t reading = read(STDIN_FILENO, file_name, sizeof(file_name) - 1);
    if (reading <= 0) {
        const char* error = "error reading file name\n";
        write(STDERR_FILENO, error, strlen(error));
        exit(1);
    }
    if (file_name[reading - 1] == '\n') {
        file_name[reading - 1] = '\0';
    } else {
        file_name[reading] = '\0';
    }
    char shm_name[32], sem_name[32];
    snprintf(shm_name, sizeof(shm_name), "/shm_%d", getpid());
    snprintf(sem_name, sizeof(sem_name), "/sem_%d", getpid());
    int shm_fd = shm_open(shm_name, O_CREAT | O_RDWR, 0666);
    if (shm_fd == -1) {
        const char* error = "shm_open failed\n";
        write(STDERR_FILENO, error, strlen(error));
        exit(1);
    }
    
    if (ftruncate(shm_fd, sizeof(struct shared_data)) == -1) {
        const char* error = "ftruncate failed\n";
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
    memset(shared, 0, sizeof(struct shared_data));
    sem_t *sem = sem_open(sem_name, O_CREAT, 0666, 1);
    if (sem == SEM_FAILED) {
        const char* error = "sem_open failed\n";
        write(STDERR_FILENO, error, strlen(error));
        exit(1);
    }

    pid_t pid = fork();
    if (pid == -1) {
        const char* error = "fork failed\n";
        write(STDERR_FILENO, error, strlen(error));
        exit(1);
    }
    
    if (pid == 0) {
        execl("./child", "child", shm_name, sem_name, NULL);
        const char* error = "exec failed\n";
        write(STDERR_FILENO, error, strlen(error));
        _exit(1);
    } else {
        int file = open(file_name, O_RDONLY);
        if (file == -1) {
            const char* error = "file open failed\n";
            write(STDERR_FILENO, error, strlen(error));
            exit(1);
        }
        
        char buffer[1024];
        ssize_t n;
        int pos = 0;
        int division_by_zero = 0;
        
        while ((n = read(file, buffer, sizeof(buffer))) > 0 && !division_by_zero) {
            for (ssize_t i = 0; i < n && !division_by_zero; i++) {
                if (buffer[i] == '\n' || pos == sizeof(shared->line) - 1) {
                    shared->line[pos] = '\0';
                    pos = 0;
                    
                    if (strlen(shared->line) > 0) {
                        sem_wait(sem);
                        shared->ready = 1;
                        shared->done = 0;
                        sem_post(sem);
                        while (1) {
                            sem_wait(sem);
                            if (shared->done) break;
                            sem_post(sem);
                            usleep(1000);
                        }
                        
                        write(STDOUT_FILENO, shared->result, strlen(shared->result));

                        if (strstr(shared->result, "division by zero") != NULL) {
                            division_by_zero = 1;
                            shared->stop = 1;
                        }
                        
                        sem_post(sem);
                    }
                } else {
                    shared->line[pos++] = buffer[i];
                }
            }
        }

        if (pos > 0 && !division_by_zero) {
            shared->line[pos] = '\0';
            
            sem_wait(sem);
            shared->ready = 1;
            shared->done = 0;
            sem_post(sem);
            
            while (1) {
                sem_wait(sem);
                if (shared->done) break;
                sem_post(sem);
                usleep(1000);
            }
            
            write(STDOUT_FILENO, shared->result, strlen(shared->result));
            
            if (strstr(shared->result, "division by zero") != NULL) {
                division_by_zero = 1;
                shared->stop = 1;
            }
            
            sem_post(sem);
        }
        
        close(file);
        
        sem_wait(sem);
        shared->stop = 1;
        sem_post(sem);
        
        wait(NULL);
        
        munmap(shared, sizeof(struct shared_data));
        shm_unlink(shm_name);
        sem_close(sem);
        sem_unlink(sem_name);
    }
    
    return 0;
}