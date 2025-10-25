#include "include/print_server.h"
#ifdef _WIN32
#include <windows.h>
#endif

int should_preempt(PrintJob* currentJob, PrintJob* newJob) {
    if (currentJob == NULL || newJob == NULL) return 0;
    int remainingPages = currentJob->totalPages - currentJob->pagesPrinted;
    if (newJob->totalPages < (remainingPages / 2)) {
        return 1;
    }
    return 0;
}

void create_backup_directory() {
    #ifdef _WIN32
        CreateDirectory(BACKUP_DIR, NULL);
    #else
        system("mkdir -p " BACKUP_DIR);
    #endif
}

int backup_file(const char* sourcePath, char* newPath) {
    FILE *source, *destination;
    char buffer[1024];
    size_t bytes;
    const char* filename = strrchr(sourcePath, '/');
    if (filename == NULL) filename = strrchr(sourcePath, '\\');
    if (filename == NULL) filename = sourcePath;
    else filename++;
    sprintf(newPath, "%s/%s", BACKUP_DIR, filename);
    source = fopen(sourcePath, "rb");
    if (source == NULL) {
        printf("Error backing up file %s\n", sourcePath);
        return 1;
    }
    destination = fopen(newPath, "wb");
    if (destination == NULL) { fclose(source); return 1; }
    while ((bytes = fread(buffer, 1, sizeof(buffer), source)) > 0) {
        fwrite(buffer, 1, bytes, destination);
    }
    fclose(source);
    fclose(destination);
    return 0;
}

void print_file_os(const char* filepath) {
    char command[1024];
    const char* extension = strrchr(filepath, '.');
    #ifdef _WIN32
        if (extension != NULL && strcmp(extension, ".pdf") == 0) {
            sprintf(command, "powershell -Command \"Start-Process -FilePath '%s' -Verb Print\"", filepath);
        } else {
            sprintf(command, "powershell -Command \"Get-Content '%s' | Out-Printer\"", filepath);
        }
    #else
        sprintf(command, "lp \"%s\"", filepath);
    #endif
    system(command);
}

void display_queue() {
    pthread_mutex_lock(&queueMutex);
    printf("\n--- CURRENT PRINT QUEUE ---\n");
    if (jobQueue == NULL) {
        printf("Queue is empty.\n");
    } else {
        PrintJob* current = jobQueue;
        int i = 1;
        while (current != NULL) {
            printf("%d. JobID: %d, File: %s, Pages: %d, Priority: %d\n",
                   i++, current->jobId, current->filename, current->totalPages, current->priority);
            current = current->next;
        }
    }
    printf("---------------------------\n");
    pthread_mutex_unlock(&queueMutex);
}

void display_stats() {
    pthread_mutex_lock(&queueMutex);
    printf("\n--- PRINT SERVER STATS ---\n");
    printf("Total Jobs Submitted: %d\n", stats.totalJobsSubmitted);
    printf("Total Jobs Printed:   %d\n", stats.totalJobsPrinted);
    printf("Number of Preemptions:%d\n", stats.preemptionCount);
    printf("---------------------------\n");
    pthread_mutex_unlock(&queueMutex);
}

void display_logs() {
    FILE* logfile = fopen(LOG_FILE, "r");
    if (logfile == NULL) {
        printf("No logs available.\n");
        return;
    }
    printf("\n--- EVENT LOGS ---\n");
    char line[512];
    while (fgets(line, sizeof(line), logfile)) {
        printf("%s", line);
    }
    printf("--------------------\n");
    fclose(logfile);
}

int split_text_file(const char* sourcePath, const char* job_id_str, int* total_pages) {
    FILE* source = fopen(sourcePath, "r");
    if (source == NULL) return 0;
    char line[1024];
    int chunk_count = 1, line_count = 0, page_count = 0;
    const int LINES_PER_PAGE = 50, PAGES_PER_CHUNK = 4;
    const int LINES_PER_CHUNK = LINES_PER_PAGE * PAGES_PER_CHUNK;
    char chunk_filename[256];
    sprintf(chunk_filename, "%s/%s_chunk_%d.txt", BACKUP_DIR, job_id_str, chunk_count);
    FILE* chunk_file = fopen(chunk_filename, "w");
    if (chunk_file == NULL) { fclose(source); return 0; }
    while (fgets(line, sizeof(line), source) != NULL) {
        if (line_count > 0 && line_count % LINES_PER_PAGE == 0) page_count++;
        if (line_count > 0 && line_count % LINES_PER_CHUNK == 0) {
            fclose(chunk_file);
            chunk_count++;
            sprintf(chunk_filename, "%s/%s_chunk_%d.txt", BACKUP_DIR, job_id_str, chunk_count);
            chunk_file = fopen(chunk_filename, "w");
            if (chunk_file == NULL) { fclose(source); return 0; }
        }
        fputs(line, chunk_file);
        line_count++;
    }
    if (line_count > 0) page_count++;
    fclose(chunk_file);
    fclose(source);
    *total_pages = page_count;
    return chunk_count;
}

void cleanup_temp_pdf_files(PrintJob* job) {
    char command[512], job_id_str[10];
    sprintf(job_id_str, "%d", job->jobId);
    #ifdef _WIN32
        sprintf(command, "del \"%s\\%s_temp_page_*.pdf\"", BACKUP_DIR, job_id_str);
    #else
        sprintf(command, "rm %s/%s_temp_page_*.pdf", BACKUP_DIR, job_id_str);
    #endif
    system(command);
}

int process_job_files(PrintJob* job) {
    char job_id_str[10];
    sprintf(job_id_str, "%d", job->jobId);
    int num_pages = 0;
    const char* extension = strrchr(job->filename, '.');
    if (extension != NULL && strcmp(extension, ".pdf") == 0) {
        printf("Processing PDF Job %d into 4-page chunks with qpdf...\n", job->jobId);
        char command[2048], temp_pattern[256], chunk_pattern[256];
        char count_command[512];
        sprintf(count_command, "qpdf --show-npages \"%s\"", job->filename);
        FILE* pipe = _popen(count_command, "r");
        if (pipe) {
            char buffer[16];
            if (fgets(buffer, sizeof(buffer), pipe) != NULL) num_pages = atoi(buffer);
            _pclose(pipe);
        }
        if (num_pages == 0) num_pages = job->totalPages;
        sprintf(temp_pattern, "%s/%s_temp_page_%%d.pdf", BACKUP_DIR, job_id_str);
        sprintf(command, "qpdf \"%s\" --split-pages -- \"%s\"", job->filename, temp_pattern);
        system(command);
        int num_chunks = 0;
        for (int i = 1; i <= num_pages; i += 4) {
            num_chunks++;
            char file_list_path[256];
            sprintf(file_list_path, "%s/%s_file_list.txt", BACKUP_DIR, job_id_str);
            FILE* file_list = fopen(file_list_path, "w");
            if (!file_list) continue;
            for (int j = 0; j < 4 && (i + j) <= num_pages; j++) {
                fprintf(file_list, "%s/%s_temp_page_%d.pdf\n", BACKUP_DIR, job_id_str, i + j);
            }
            fclose(file_list);
            sprintf(chunk_pattern, "\"%s/%s_chunk_%d.pdf\"", BACKUP_DIR, job_id_str, num_chunks);
            sprintf(command, "qpdf --empty -- %s --pages @%s --", chunk_pattern, file_list_path);
            system(command);
            remove(file_list_path);
        }
        job->totalChunks = num_chunks;
        cleanup_temp_pdf_files(job);
    } else {
        job->totalChunks = split_text_file(job->filename, job_id_str, &num_pages);
    }
    job->totalPages = num_pages > 0 ? num_pages : job->totalPages;
    return job->totalPages;
}