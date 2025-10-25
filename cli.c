#include "include/print_server.h"

void* cli_handler(void* arg) {
    char command[256];
    char filename[MAX_FILENAME_LEN];
    int priority, pages;
    while (1) {
        printf("\n> ");
        fgets(command, sizeof(command), stdin);
        command[strcspn(command, "\n")] = 0;
        char* token = strtok(command, " ");
        if (token == NULL) continue;
        if (strcmp(token, "submit") == 0) {
            char* file_token = strtok(NULL, " ");
            char* priority_token = strtok(NULL, " ");
            char* pages_token = strtok(NULL, " ");
            if (file_token && priority_token && pages_token) {
                FILE* f = fopen(file_token, "r");
                if (f == NULL) {
                    printf("Error: File '%s' not found.\n", file_token);
                } else {
                    fclose(f);
                    strcpy(filename, file_token);
                    priority = atoi(priority_token);
                    pages = atoi(pages_token);
                    submit_job(filename, priority, pages);
                }
            } else {
                printf("Usage: submit <filename> <priority> <pages>\n");
            }
        } else if (strcmp(token, "status") == 0) {
            display_queue();
        } else if (strcmp(token, "stats") == 0) {
            display_stats();
        } else if (strcmp(token, "logs") == 0) {
            display_logs();
        } else if (strcmp(token, "exit") == 0) {
            printf("Exiting...\n");
            exit(0);
        } else if (strcmp(token, "help") == 0) {
            printf("Available Commands:\n");
            printf("  submit <filename> <priority> <pages> - Submits a new print job.\n");
            printf("  status                             - Shows the current print queue.\n");
            printf("  stats                              - Shows printing statistics.\n");
            printf("  logs                               - Shows the event log.\n");
            printf("  exit                               - Terminates the program.\n");
        } else {
            printf("Unknown command. Type 'help' for a list of commands.\n");
        }
    }
    return NULL;
}