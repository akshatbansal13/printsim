#include "include/print_server.h"


void* print_manager(void* arg) {
    PrintJob* currentJob = NULL;
    char log_msg[256];

    while (1) {
        // Lock the queue to get a job
        pthread_mutex_lock(&queueMutex);
        if (jobQueue == NULL) {
            pthread_mutex_unlock(&queueMutex);
            sleep(1);
            continue;
        }
        currentJob = jobQueue;
        jobQueue = jobQueue->next;
        pthread_mutex_unlock(&queueMutex);

        // Process files if it's the first time printing this job
        if (currentJob->pagesPrinted == 0) {
            if (process_job_files(currentJob) == 0) {
                printf("\nError processing files for Job %d. Aborting job.\n", currentJob->jobId);
                free(currentJob);
                currentJob = NULL;
                continue;
            }
        }

        // Start the printing simulation
        sprintf(log_msg, "Job %d (%s) started printing.", currentJob->jobId, currentJob->filename);
        log_event(log_msg);
        printf("\n--- Printing Job %d: %s (%d pages remaining) ---\n", currentJob->jobId, currentJob->filename, currentJob->totalPages - currentJob->pagesPrinted);

        int wasPreempted = 0;
        int chunk_to_print = (currentJob->pagesPrinted / 4) + 1;
        const int PAGES_PER_CHUNK = 4;
        const char* extension = strrchr(currentJob->filename, '.');

        // Loop through and simulate printing each page
        for (int i = currentJob->pagesPrinted; i < currentJob->totalPages; i++) {
            sleep(1);
            currentJob->pagesPrinted++;
            printf("  Job %d: Printed page %d/%d\n", currentJob->jobId, currentJob->pagesPrinted, currentJob->totalPages);

            // Print a 4-page chunk if ready
            if ((currentJob->pagesPrinted % PAGES_PER_CHUNK == 0) || (currentJob->pagesPrinted == currentJob->totalPages)) {
                char chunk_filename[256];
                char job_id_str[10];
                sprintf(job_id_str, "%d", currentJob->jobId);
                sprintf(chunk_filename, "%s/%s_chunk_%d%s", BACKUP_DIR, job_id_str, chunk_to_print, extension ? extension : ".txt");
                printf("  --> Job %d: Sending pages %d-%d to printer...\n", currentJob->jobId, (chunk_to_print - 1) * PAGES_PER_CHUNK + 1, currentJob->pagesPrinted);
                print_file_os(chunk_filename); 
                chunk_to_print++;
            }

            // Check for preemption
            pthread_mutex_lock(&queueMutex);
            // We check the job at the front of the WAITING queue (jobQueue)
            if (jobQueue != NULL && should_preempt(currentJob, jobQueue)) {
                
                // This is the new, short job that will preempt the current one.
                PrintJob* preemptingJob = jobQueue;
                // Remove it from the waiting queue for a moment.
                jobQueue = jobQueue->next;

                sprintf(log_msg, "Job %d preempted by Job %d.", currentJob->jobId, preemptingJob->jobId);
                log_event(log_msg);
                printf("\n!!! Job %d PREEMPTED by Job %d !!!\n", currentJob->jobId, preemptingJob->jobId);

                // Put the current (interrupted) job back into the queue.
                // It will be sorted correctly based on its high priority.
                insert_job_into_queue(currentJob);

                // Place the short, preempting job at the VERY FRONT of the queue,
                // overriding its lower priority for this one instance.
                preemptingJob->next = jobQueue;
                jobQueue = preemptingJob;

                stats.preemptionCount++;
                wasPreempted = 1;
                
                pthread_mutex_unlock(&queueMutex);
                break; // Exit the for-loop to force a scheduler to re check the queue.
            }
            pthread_mutex_unlock(&queueMutex);
        }

        // If the job finished without being preempted, clean it up.
        if (!wasPreempted) {
            printf("--- Finished Job %d ---\n", currentJob->jobId);
            sprintf(log_msg, "Job %d finished printing.", currentJob->jobId);
            log_event(log_msg);
            
            if (extension != NULL && strcmp(extension, ".pdf") == 0) {
                 // The temp files are already cleaned up in process_job_files
            }
            
            pthread_mutex_lock(&queueMutex);
            stats.totalJobsPrinted++;
            pthread_mutex_unlock(&queueMutex);
            free(currentJob);
        }
        
        currentJob = NULL;
    }
    return NULL;
}