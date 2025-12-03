#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <sys/resource.h>
// #define _GNU_SOURCE

pthread_barrier_t start_barrier;
#define TARGET_CPU 0

typedef struct {
    char policy[20];
    int priority;
} task_info;

int thread_num = 0;
double time_out = 0.0;
task_info tasks[10];

double time_diff(struct rusage *start, struct rusage *end){
    return (double)(end->ru_stime.tv_sec - start->ru_stime.tv_sec) + 
                (double)(end->ru_stime.tv_usec - start->ru_stime.tv_usec) / 1000000.0;
}

void parse_string(char* policy, char* priority){
    int i = 0;
    char* token;
    char temp[20];

    token = strtok(policy, ",");
    while (token != NULL && i < thread_num){
        strncpy(tasks[i].policy, token, sizeof(tasks[i].policy) - 1);
        tasks[i].policy[sizeof(tasks[i].policy) - 1] = '\0';
        token = strtok(NULL, ",");
        i++;
    }

    i = 0;
    token = strtok(priority, ",");
    while (token != NULL && i <thread_num){
        
        tasks[i].priority = atoi(token);
        token = strtok(NULL, ",");
        i++;
    }
}

void set_cpu_affinity(pthread_t tid){
    cpu_set_t cpuset;

    CPU_ZERO(&cpuset);
    CPU_SET(TARGET_CPU, &cpuset);

    pthread_setaffinity_np(tid, sizeof(cpu_set_t), &cpuset);
}

void busy_wait(){
    struct rusage start_rusage, current_rusage;
    getrusage(RUSAGE_THREAD, &start_rusage); 
    double time_interval = 0;

    while (1) {
        getrusage(RUSAGE_THREAD, &current_rusage);
        time_interval = time_diff(&start_rusage, &current_rusage);
        if (time_interval >= time_out){
            break;
        }
    }
}
void *thread_func(void *t){
    /* 1. Wait until all threads are ready */
    pthread_barrier_wait(&start_barrier);
    long tid;
    tid = (long)t;

    /* 2. Do the task */ 
    for (int i = 0; i < 3; i++) {
        printf("Thread %ld is running\n", tid);
        /* Busy for <time_wait> seconds */
        busy_wait();
    }
    /* 3. Exit the function  */
    pthread_exit(NULL);
}

int main(int argc, char *argv[]) {
    int opt;
    char* policy;
    char* priority;

    while ((opt = getopt(argc, argv, "n:t:s:p:")) != -1){
        switch (opt) {
            case 'n':
                thread_num = atoi(optarg);
                break;
            case 't':
                time_out = atof(optarg);
                break;
            case 's':
                policy = strdup(optarg);
                break;
            case 'p':
                priority = strdup(optarg);
                break;
        }
    }

    parse_string(policy, priority);
    
    /* 2. Create <num_threads> worker threads */
    pthread_t threads[thread_num];   
    
    pthread_barrier_init(&start_barrier, NULL, thread_num + 1);

    for (int i = 0; i < thread_num; i++){        
        pthread_attr_t attr;
        pthread_attr_init(&attr);

        struct sched_param param;

        pthread_attr_setinheritsched(&attr, PTHREAD_EXPLICIT_SCHED);

        if (strcmp(tasks[i].policy, "FIFO") == 0) {
            pthread_attr_setschedpolicy(&attr, SCHED_FIFO);
            param.sched_priority = tasks[i].priority;
            pthread_attr_setschedparam(&attr, &param);
        }
        else if (strcmp(tasks[i].policy, "NORMAL") == 0) {
            pthread_attr_setschedpolicy(&attr, SCHED_OTHER);
            param.sched_priority = 0;
            pthread_attr_setschedparam(&attr, &param);
        }

        pthread_create(&threads[i], &attr, thread_func, (void*)(long)i);
        set_cpu_affinity(threads[i]);
    }
    
    set_cpu_affinity(pthread_self());
    
    pthread_barrier_wait(&start_barrier);
    
    for (int i = 0; i < thread_num; i++){
        pthread_join(threads[i], NULL);
    }

    pthread_barrier_destroy(&start_barrier);
    free(policy);
    free(priority);
    return 0;
}
