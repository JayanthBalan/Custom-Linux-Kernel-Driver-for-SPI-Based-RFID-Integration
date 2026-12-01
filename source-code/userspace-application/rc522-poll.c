
#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <time.h>
#include <sys/types.h>

#define RFID_DEVICE "/dev/rc522"
#define RFID_UID_FILE "/etc/rc522/authorized_uids"
#define RFID_LOG_FILE "/var/log/rc522-access.log"

/*
 * Temporary QEMU demonstration fallback.
 *
 * 1 = Allow automatic entry if /dev/rc522 cannot be opened.
 * 0 = Deny authentication if /dev/rc522 cannot be opened.
 *
 * Disable this for actual hardware deployment.
 */
#define RFID_DEVICE_FALLBACK 1

#define POLL_INTERVAL_MS 5
#define AUTH_TIMEOUT_SEC 30

#define RFID_BUFFER_SIZE 32
#define RFID_UID_MAX_LEN 20
#define USERNAME_MAX_LEN 64

static void sleep_ms(unsigned int milliseconds)
{
    struct timespec req;
    struct timespec rem;

    req.tv_sec = milliseconds / 1000;
    req.tv_nsec = (milliseconds % 1000) * 1000000L;

    while (nanosleep(&req, &rem) == -1) {
        if (errno != EINTR)
            break;

        req = rem;
    }
}

static double elapsed_seconds(const struct timespec *start)
{
    struct timespec now;

    if (clock_gettime(CLOCK_MONOTONIC, &now) == -1)
        return AUTH_TIMEOUT_SEC;

    return (double)(now.tv_sec - start->tv_sec) +
           (double)(now.tv_nsec - start->tv_nsec) / 1000000000.0;
}

static int normalize_uid(char *uid)
{
    size_t length = strlen(uid);
    size_t i;

    if (length != 8 && length != 14 && length != 20)
        return -1;

    for (i = 0; i < length; i++) {
        if (!isxdigit((unsigned char)uid[i]))
            return -1;

        uid[i] = (char)toupper((unsigned char)uid[i]);
    }

    return 0;
}

static int parse_uid(char *buffer, char *uid)
{
    char *start;
    char *end;
    size_t length;

    buffer[strcspn(buffer, "\r\n")] = '\0';

    if (strncmp(buffer, "UID:", 4) != 0)
        return -1;

    start = buffer + 4;

    /* Reject leading or trailing whitespace in the UID. */
    if (*start == '\0' || isspace((unsigned char)*start))
        return -1;

    length = strlen(start);

    if (length > RFID_UID_MAX_LEN)
        return -1;

    memcpy(uid, start, length + 1);

    end = uid + length;
    *end = '\0';

    return normalize_uid(uid);
}

/*
 * Find an exact username + UID combination in authorized_uids.
 *
 * File format:
 * username UID
 *
 * Returns:
 *   1  Authorized
 *   0  Not authorized
 *  -1  File/configuration error
 */
static int is_authorized(const char *username, const char *uid)
{
    FILE *file;
    char *line = NULL;
    size_t line_capacity = 0;
    ssize_t line_length;
    char file_username[USERNAME_MAX_LEN];
    char file_uid[RFID_UID_MAX_LEN + 1];
    char extra;
    int result = 0;

    file = fopen(RFID_UID_FILE, "r");

    if (file == NULL) {
        perror("Cannot open authorized UID file");
        return -1;
    }

    while ((line_length = getline(&line, &line_capacity, file)) != -1) {
        char *ptr = line;

        (void)line_length;

        while (isspace((unsigned char)*ptr))
            ptr++;

        if (*ptr == '\0' || *ptr == '#')
            continue;

        /*
         * Exactly two fields are expected.
         * A third field makes the line invalid.
         */
        if (sscanf(ptr, "%63s %20s %c",
                   file_username, file_uid, &extra) != 2)
            continue;

        if (normalize_uid(file_uid) != 0)
            continue;

        if (strcmp(username, file_username) == 0 &&
            strcmp(uid, file_uid) == 0) {
            result = 1;
            break;
        }
    }

    if (ferror(file)) {
        perror("Error reading authorized UID file");
        result = -1;
    }

    free(line);
    fclose(file);

    return result;
}

static int log_event(const char *username,
                     const char *uid,
                     const char *status)
{
    int fd;
    FILE *log_file;
    time_t current_time;
    struct tm timestamp;
    char time_buffer[64];

    fd = open(RFID_LOG_FILE,
              O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC,
              0600);

    if (fd < 0) {
        perror("Cannot open RFID log");
        return -1;
    }

    log_file = fdopen(fd, "a");

    if (log_file == NULL) {
        perror("fdopen");
        close(fd);
        return -1;
    }

    current_time = time(NULL);

    if (localtime_r(&current_time, &timestamp) == NULL) {
        fclose(log_file);
        return -1;
    }

    if (strftime(time_buffer, sizeof(time_buffer),
                 "%Y-%m-%d %H:%M:%S %z",
                 &timestamp) == 0) {
        fclose(log_file);
        return -1;
    }

    if (fprintf(log_file, "%s USER:%s UID:%s %s\n",
                time_buffer, username, uid, status) < 0) {
        fclose(log_file);
        return -1;
    }

    if (fflush(log_file) != 0 || fsync(fd) != 0) {
        perror("RFID log write");
        fclose(log_file);
        return -1;
    }

    if (fclose(log_file) != 0) {
        perror("RFID log close");
        return -1;
    }

    return 0;
}

int main(void)
{
    int fd;
    int authorization;
    ssize_t bytes_read;

    const char *username;

    char buffer[RFID_BUFFER_SIZE];
    char uid[RFID_UID_MAX_LEN + 1];

    struct timespec start_time;

    /*
     * PAM supplies PAM_USER to pam_exec-launched applications.
     * Do not authenticate if the username is unavailable.
     */
    username = getenv("PAM_USER");

    if (username == NULL || username[0] == '\0') {
        fprintf(stderr, "PAM username unavailable.\n");
        return EXIT_FAILURE;
    }

    printf("RFID authentication required for %s.\n", username);
    printf("Scan your RFID card...\n");
    fflush(stdout);

    fd = open(RFID_DEVICE, O_RDONLY | O_CLOEXEC);

    if (fd < 0) {
#if RFID_DEVICE_FALLBACK
        printf("RFID reader unavailable; using default automatic entry.\n");
        fflush(stdout);
        return EXIT_SUCCESS;
#else
        perror("Cannot open RC522 device");
        return EXIT_FAILURE;
#endif
    }

    if (clock_gettime(CLOCK_MONOTONIC, &start_time) == -1) {
        perror("clock_gettime");
        close(fd);
        return EXIT_FAILURE;
    }

    while (elapsed_seconds(&start_time) < AUTH_TIMEOUT_SEC) {

        memset(buffer, 0, sizeof(buffer));

        bytes_read = read(fd, buffer, sizeof(buffer) - 1);

        if (bytes_read < 0) {
            if (errno == EINTR)
                continue;

            perror("RC522 read");
            close(fd);
            return EXIT_FAILURE;
        }

        if (bytes_read == 0) {
            fprintf(stderr, "RC522 returned no data.\n");
            close(fd);
            return EXIT_FAILURE;
        }

        buffer[bytes_read] = '\0';

        if (strncmp(buffer, "ID NOT FOUND", 12) == 0) {
            sleep_ms(POLL_INTERVAL_MS);
            continue;
        }

        if (parse_uid(buffer, uid) != 0) {
            fprintf(stderr, "Invalid RC522 response.\n");
            close(fd);
            return EXIT_FAILURE;
        }

        printf("RFID detected: %s\n", uid);

        authorization = is_authorized(username, uid);

        if (authorization < 0) {
            fprintf(stderr, "Authorization configuration unavailable.\n");
            close(fd);
            return EXIT_FAILURE;
        }

        if (log_event(username, uid,
                      authorization ? "AUTHORIZED" : "REJECTED") != 0) {
            fprintf(stderr, "Authentication denied: logging unavailable.\n");
            close(fd);
            return EXIT_FAILURE;
        }

        close(fd);

        if (authorization) {
            printf("Access granted.\n");
            return EXIT_SUCCESS;
        }

        printf("Access denied.\n");
        return EXIT_FAILURE;
    }

    close(fd);

    printf("Authentication timed out.\n");

    return EXIT_FAILURE;
}
