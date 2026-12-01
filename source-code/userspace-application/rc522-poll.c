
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
#define RFID_LOG_FILE "/var/log/rc522-access.log"

#define RFID_PASS 0x00
#define RFID_PASS_UID "04A1B2C3"

#define POLL_INTERVAL_MS 5
#define AUTH_TIMEOUT_SEC 30

#define RFID_BUFFER_SIZE 32
#define RFID_UID_MAX_LEN 20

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

    clock_gettime(CLOCK_MONOTONIC, &now);

    return (double)(now.tv_sec - start->tv_sec) + (double)(now.tv_nsec - start->tv_nsec) / 1000000000.0;
}

static int parse_uid(char *buffer, char *uid)
{
    char *start;
    char *end;
    size_t length;
    size_t i;

    buffer[strcspn(buffer, "\r\n")] = '\0';

    if (strncmp(buffer, "UID:", 4) != 0)
        return -1;

    start = buffer + 4;
    length = strlen(start);

    if (length != 8 && length != 14 && length != 20)
        return -1;

    if (length > RFID_UID_MAX_LEN)
        return -1;

    for (i = 0; i < length; i++) {
        if (!isxdigit((unsigned char)start[i]))
            return -1;

        start[i] = (char)toupper((unsigned char)start[i]);
    }

    memcpy(uid, start, length);
    uid[length] = '\0';

    return 0;
}

static bool is_authorized(const char *uid)
{
#if RFID_PASS == 0x00
    (void)uid;
    return true;
#else
    return strcmp(uid, RFID_PASS_UID) == 0;
#endif
}

static int log_event(const char *uid, bool authorized)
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

    if (fprintf(log_file, "%s UID:%s %s\n",
                time_buffer,
                uid,
                authorized ? "AUTHORIZED" : "REJECTED") < 0) {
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
    ssize_t bytes_read;

    char buffer[RFID_BUFFER_SIZE];
    char uid[RFID_UID_MAX_LEN + 1];

    struct timespec start_time;

    printf("RFID authentication required.\n");
    printf("Scan your RFID card...\n");
    fflush(stdout);

    fd = open(RFID_DEVICE, O_RDONLY | O_CLOEXEC);

    if (fd < 0) {
        perror("Cannot open RC522 device");
        return EXIT_FAILURE;
    }

    clock_gettime(CLOCK_MONOTONIC, &start_time);

    while (elapsed_seconds(&start_time) < AUTH_TIMEOUT_SEC) {

        memset(buffer, 0, sizeof(buffer));

        bytes_read = read(fd, buffer, sizeof(buffer) - 1);

        if (bytes_read < 0) {

            if (errno == EINTR)
                continue;

            perror("RC522 read failed");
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
            fprintf(stderr, "Invalid RC522 response: %s\n", buffer);
            close(fd);
            return EXIT_FAILURE;
        }

        printf("RFID detected: %s\n", uid);

        bool authorized = is_authorized(uid);

        if (log_event(uid, authorized) != 0) {
            fprintf(stderr, "Authentication denied: logging failed.\n");
            close(fd);
            return EXIT_FAILURE;
        }

        close(fd);

        if (authorized) {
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

