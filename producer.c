#include "include/print_server.h"

void insert_job_into_queue(PrintJob* newJob) {
    if (jobQueue == NULL || newJob->priority < jobQueue->priority) {
        newJob->next = jobQueue;
        jobQueue = newJob;
    } else {
        PrintJob* current = jobQueue;
        while (current->next != NULL && current->next->priority <= newJob->priority) {
            current = current->next;
        }
        newJob->next = current->next;
        current->next = newJob;
    }
}

void submit_job(const char* filename, int priority, int totalPages) {
    char log_msg[256];
    char backup_path[256];
    if (backup_file(filename, backup_path) != 0) {
        printf("Error: Could not backup file %s. Job not submitted.\n", filename);
        return;
    }
    PrintJob* newJob = (PrintJob*)malloc(sizeof(PrintJob));
    if (!newJob) {
        perror("Failed to allocate memory for new job");
        return;
    }
    newJob->jobId = nextJobId++;
    newJob->priority = priority;
    newJob->totalPages = totalPages;
    newJob->pagesPrinted = 0;
    newJob->totalChunks = 0;
    strcpy(newJob->filename, backup_path);
    newJob->next = NULL;
    printf("Job submitted! ID: %d, File: %s, Pages: %d (estimated), Priority: %d\n", newJob->jobId, filename, newJob->totalPages, priority);
    sprintf(log_msg, "Job %d submitted: %s (Priority %d, Pages %d)", newJob->jobId, filename, newJob->totalPages, priority);
    log_event(log_msg);
    pthread_mutex_lock(&queueMutex);
    insert_job_into_queue(newJob);
    stats.totalJobsSubmitted++;
    pthread_mutex_unlock(&queueMutex);
}