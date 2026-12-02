
#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <time.h>
#include <sys/types.h>
#include <syslog.h>

#define RFID_DEVICE "/dev/rc522"
#define RFID_UID_FILE "/etc/rc522/authorized_uids"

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
    size_t length;

    buffer[strcspn(buffer, "\r\n")] = '\0';

    if (strncmp(buffer, "UID:", 4) != 0)
        return -1;

    start = buffer + 4;

    if (*start == '\0' || isspace((unsigned char)*start))
        return -1;

    length = strlen(start);

    if (length > RFID_UID_MAX_LEN)
        return -1;

    memcpy(uid, start, length + 1);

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
        syslog(LOG_ERR,
               "Cannot open authorized UID file %s: %s",
               RFID_UID_FILE, strerror(errno));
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
        syslog(LOG_ERR,
               "Error reading authorized UID file: %s",
               strerror(errno));
        result = -1;
    }

    free(line);
    fclose(file);

    return result;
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
     * Route application messages through syslog.
     * LOG_AUTHPRIV is the authentication-related facility.
     */
    openlog("rc522-poll", LOG_PID, LOG_AUTHPRIV);

    syslog(LOG_NOTICE, "RFID authentication helper started");

    /*
     * PAM supplies PAM_USER to pam_exec-launched applications.
     */
    username = getenv("PAM_USER");

    if (username == NULL || username[0] == '\0') {
        syslog(LOG_ERR, "PAM username unavailable; authentication denied");
        closelog();
        return EXIT_FAILURE;
    }

    syslog(LOG_INFO,
           "RFID authentication required for user '%s'",
           username);

    syslog(LOG_INFO, "Waiting for RFID card");

    fd = open(RFID_DEVICE, O_RDONLY | O_CLOEXEC);

    if (fd < 0) {
#if RFID_DEVICE_FALLBACK
        syslog(LOG_NOTICE,
               "RFID reader unavailable; using default automatic entry for user '%s'",
               username);

        syslog(LOG_NOTICE,
               "Authentication granted through automatic-entry fallback");

        closelog();
        return EXIT_SUCCESS;
#else
        syslog(LOG_ERR,
               "Cannot open RC522 device %s: %s",
               RFID_DEVICE, strerror(errno));

        closelog();
        return EXIT_FAILURE;
#endif
    }

    syslog(LOG_INFO, "RC522 device opened successfully");

    if (clock_gettime(CLOCK_MONOTONIC, &start_time) == -1) {
        syslog(LOG_ERR,
               "clock_gettime failed: %s",
               strerror(errno));

        close(fd);
        closelog();
        return EXIT_FAILURE;
    }

    while (elapsed_seconds(&start_time) < AUTH_TIMEOUT_SEC) {

        memset(buffer, 0, sizeof(buffer));

        bytes_read = read(fd, buffer, sizeof(buffer) - 1);

        if (bytes_read < 0) {

            if (errno == EINTR)
                continue;

            syslog(LOG_ERR,
                   "RC522 read error: %s",
                   strerror(errno));

            close(fd);
            closelog();
            return EXIT_FAILURE;
        }

        if (bytes_read == 0) {
            syslog(LOG_ERR, "RC522 returned no data");

            close(fd);
            closelog();
            return EXIT_FAILURE;
        }

        buffer[bytes_read] = '\0';

        if (strncmp(buffer, "ID NOT FOUND", 12) == 0) {
            sleep_ms(POLL_INTERVAL_MS);
            continue;
        }

        if (parse_uid(buffer, uid) != 0) {
            syslog(LOG_WARNING, "Invalid RC522 response received");

            close(fd);
            closelog();
            return EXIT_FAILURE;
        }

        syslog(LOG_INFO,
               "RFID card detected: user='%s', UID=%s",
               username, uid);

        authorization = is_authorized(username, uid);

        if (authorization < 0) {
            syslog(LOG_ERR,
                   "Authorization configuration unavailable; access denied");

            close(fd);
            closelog();
            return EXIT_FAILURE;
        }

        close(fd);

        if (authorization) {
            syslog(LOG_NOTICE,
                   "Access granted: user='%s', UID=%s",
                   username, uid);

            closelog();
            return EXIT_SUCCESS;
        }

        syslog(LOG_WARNING,
               "Access denied: user='%s', UID=%s is not authorized",
               username, uid);

        closelog();
        return EXIT_FAILURE;
    }

    close(fd);

    syslog(LOG_WARNING,
           "RFID authentication timed out for user '%s'",
           username);

    closelog();
    return EXIT_FAILURE;
}

