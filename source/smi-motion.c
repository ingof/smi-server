/*
 * Conservative, non-blocking movement completion monitoring.
 * Polls only drives commanded through the SMI-server.
 * Sends no STOP commands; a confirmed stop schedules a position query.
 */
#include <sys/time.h>
#include <syslog.h>
#include <unistd.h>
#include <stdio.h>
#include <string.h>
#include "typesdef.h"
#include "smi-serial.h"
#include "smi-motion.h"

#define MOTION_DIAG_INTERVAL_MS 1500ULL
#define MOTION_RESPONSE_TIMEOUT_MS 750ULL
#define MOTION_COMMAND_GUARD_MS 900ULL
#define MOTION_BETWEEN_REQUESTS_MS 250ULL
#define MOTION_MAX_RETRIES 2

enum MotionRequest { MOTION_NONE, MOTION_DIAG, MOTION_POS };
static unsigned char moving[MAX_DRIVES];
static unsigned char needsPosition[MAX_DRIVES];
static unsigned char positionRetries[MAX_DRIVES];
static enum MotionRequest pending[MAX_SMI_PORTS];
static int pendingDrive[MAX_SMI_PORTS];
static unsigned long long sentAt[MAX_SMI_PORTS];
static unsigned long long nextAt[MAX_SMI_PORTS];
/* In multi-drive operation alternate group and individual diagnostics. */
static unsigned char individualsSinceGroup[MAX_SMI_PORTS];
static int nextIndividual[MAX_SMI_PORTS];

static unsigned long long motionNow(void)
{
    struct timeval t;
    gettimeofday(&t, NULL);
    return (unsigned long long)t.tv_sec * 1000ULL +
           (unsigned long long)t.tv_usec / 1000ULL;
}

static int motionConfigured(int id, int port)
{
    return id >= 0 && id < MAX_DRIVES &&
           drive[id].bus == port &&
           drive[id].id >= 0 && drive[id].id < DRIVES_PER_SMI_PORT;
}

void smiMotionBeforeCommand(int port)
{
    unsigned long long deadline;
    if (port < 0 || port >= MAX_SMI_PORTS || fdSMI[port] < 0)
        return;

    /* Allow the current diagnostic or position response to finish before
     * the synchronous legacy command reader uses the same serial port. */
    deadline = motionNow() + MOTION_COMMAND_GUARD_MS;
    while (pending[port] != MOTION_NONE && motionNow() < deadline) {
        handleSMI(fdSMI[port], port);
        checkSMI(port);
        if (pending[port] == MOTION_NONE)
            break;
        usleep(3000);
    }
    if (pending[port] != MOTION_NONE) {
        syslog(LOG_WARNING,
               "W SMI monitor timeout before command bus=%d type=%d",
               port, pending[port]);
        pending[port] = MOTION_NONE;
    }
    nextAt[port] = motionNow() + MOTION_DIAG_INTERVAL_MS;
}

void smiMotionAfterCommand(int port)
{
    if (port >= 0 && port < MAX_SMI_PORTS)
        nextAt[port] = motionNow() + MOTION_DIAG_INTERVAL_MS;
}

void smiMotionTrackDrive(int globalId, int commandCode)
{
    int port;
    if (globalId < 0 || globalId >= MAX_DRIVES)
        return;
    port = drive[globalId].bus;
    if (port < 0 || port >= MAX_SMI_PORTS ||
        !motionConfigured(globalId, port))
        return;

    if (commandCode == 1 || commandCode == 2 ||
        commandCode == 3 || commandCode == 4 || commandCode == 5) {
        moving[globalId] = 1;
        needsPosition[globalId] = 0;
        positionRetries[globalId] = 0;
        smiMotionAfterCommand(port);
    } else if (commandCode == 0) {
        moving[globalId] = 0;
        /* Query the actual position immediately after STOP. Do not invent
         * a target position; /SmiStatus and MQTT use the confirmed reply.
         */
        needsPosition[globalId] = 1;
        positionRetries[globalId] = 0;
        nextAt[port] = motionNow();
    }
}

void smiMotionTrackGroup(int port, unsigned int motorMask, int commandCode)
{
    int id;
    for (id = 0; id < MAX_DRIVES; ++id) {
        if (motionConfigured(id, port) &&
            (motorMask & (1U << drive[id].id))) {
            smiMotionTrackDrive(id, commandCode);
            if (commandCode == 0) {
                needsPosition[id] = 1;
                positionRetries[id] = 0;
            }
        }
    }
}

static int motionHasActivity(int port, int *first, int *count)
{
    int i;
    *first = -1;
    *count = 0;
    for (i = 0; i < MAX_DRIVES; ++i) {
        if (moving[i] && motionConfigured(i, port)) {
            if (*first == -1) *first = i;
            ++*count;
        }
    }
    return *count > 0;
}

/* Called only for a complete five-byte diagnostic reply in parseSMI(). */
void smiMotionOnDiagnostic(int port, unsigned char ack,
                           unsigned char up, unsigned char down,
                           unsigned char stopped, unsigned char finalAck)
{
    int first, count, i;
    unsigned long long now = motionNow();
    int upActive = (up == 0xE0 || up == 0xC0 || up == 0xF0 || up == 0x80);
    int downActive = (down == 0xE0 || down == 0xC0 || down == 0xF0 || down == 0x80);
    int stoppedActive = (stopped == 0xE0 || stopped == 0xC0 ||
                         stopped == 0xF0 || stopped == 0x80);
    int known = ((ack == 0xFF || ack == 0xFE) &&
                 (finalAck == 0xFF || finalAck == 0xFE ||
                  finalAck == 0xE0 || finalAck == 0xF0 ||
                  finalAck == 0xC0 || finalAck == 0x80));
    unsigned char statuses[5] = { ack, up, down, stopped, finalAck };

    if (port < 0 || port >= MAX_SMI_PORTS || pending[port] != MOTION_DIAG)
        return;

    for (i = 0; i < 5; ++i)
        if (statuses[i] == 0x80)
            syslog(LOG_WARNING, "W SMI diagnostic unusual 0x80 bus=%d slot=%d",
                   port, i + 1);

    syslog(LOG_INFO,
           "I SMI motion diagnostic bus=%d globalDrive=%d rx=%02X %02X %02X %02X %02X",
           port, pendingDrive[port], ack, up, down, stopped, finalAck);
    pending[port] = MOTION_NONE;
    motionHasActivity(port, &first, &count);
    nextAt[port] = now + (count > 1 ? MOTION_BETWEEN_REQUESTS_MS : MOTION_DIAG_INTERVAL_MS);

    /* Unknown status or a NACK in the final acknowledgement is not proof
     * of stillness. Preserve movement state and try later. */
    if (!known || (finalAck != 0xFF && finalAck != 0xFE))
        return;

    for (i = 1; i < 4; ++i)
        if (statuses[i] != 0xFF && statuses[i] != 0xFE &&
            statuses[i] != 0xE0 && statuses[i] != 0xF0 &&
            statuses[i] != 0xC0 && statuses[i] != 0x80)
            return;

    if (upActive || downActive || !stoppedActive)
        return;

    if (pendingDrive[port] >= 0 && pendingDrive[port] < MAX_DRIVES) {
        /* Individual poll, including when other drives still move. */
        i = pendingDrive[port];
        moving[i] = 0;
        needsPosition[i] = 1;
        positionRetries[i] = 0;
    } else {
        /* Group poll: no drive on this bus is moving. */
        for (i = 0; i < MAX_DRIVES; ++i) {
            if (moving[i] && motionConfigured(i, port)) {
                moving[i] = 0;
                needsPosition[i] = 1;
                positionRetries[i] = 0;
            }
        }
    }
    nextAt[port] = now + MOTION_BETWEEN_REQUESTS_MS;
}

void smiMotionOnPosition(int port, int motorId)
{
    int id;
    if (port < 0 || port >= MAX_SMI_PORTS ||
        pending[port] != MOTION_POS)
        return;
    id = pendingDrive[port];
    if (motionConfigured(id, port) && drive[id].id == motorId) {
        pending[port] = MOTION_NONE;
        needsPosition[id] = 0;
        positionRetries[id] = 0;
        nextAt[port] = motionNow() + MOTION_BETWEEN_REQUESTS_MS;
    }
}

void smiMotionPoll(void)
{
    unsigned long long now = motionNow();
    int port, id, first, count, target, requestGlobal;
    unsigned char telegram[3];

    for (port = 0; port < MAX_SMI_PORTS; ++port) {
        if (fdSMI[port] < 0)
            continue;
        if (pending[port] != MOTION_NONE) {
            if (now - sentAt[port] < MOTION_RESPONSE_TIMEOUT_MS)
                continue;
            if (pending[port] == MOTION_POS) {
                id = pendingDrive[port];
                if (id >= 0 && id < MAX_DRIVES &&
                    ++positionRetries[id] >= MOTION_MAX_RETRIES) {
                    needsPosition[id] = 0;
                    syslog(LOG_WARNING,
                           "W SMI position query timed out bus=%d drive=%d",
                           port, id);
                }
            } else {
                syslog(LOG_WARNING, "W SMI diagnostic timed out bus=%d", port);
            }
            pending[port] = MOTION_NONE;
            nextAt[port] = now + MOTION_DIAG_INTERVAL_MS;
            continue;
        }
        if (now < nextAt[port] || smiRxCount[port] != 0)
            continue;

        /* Never overlap position and diagnostic queries on one bus. */
        target = -1;
        for (id = 0; id < MAX_DRIVES; ++id) {
            if (needsPosition[id] && motionConfigured(id, port)) {
                target = id;
                break;
            }
        }
        if (target >= 0) {
            if (sendSmiGetPos(port, drive[target].id) == EXIT_SUCCESS) {
                pending[port] = MOTION_POS;
                pendingDrive[port] = target;
                sentAt[port] = now;
                nextAt[port] = now + MOTION_BETWEEN_REQUESTS_MS;
                syslog(LOG_INFO, "I SMI motion position query drive=%d bus=%d motor=%d",
                       target, port, drive[target].id);
            }
            continue;
        }
        if (!motionHasActivity(port, &first, &count))
            continue;

        /* At most four individual queries between bus-wide queries.
         * Round-robin covers all configured motor IDs, not just global 0..7. */
        requestGlobal = (count > 1 && individualsSinceGroup[port] >= 4);
        if (count > 1 && individualsSinceGroup[port] == 0)
            requestGlobal = 1;
        target = first;
        if (count > 1 && !requestGlobal) {
            for (id = 0; id < MAX_DRIVES; ++id) {
                int candidate = (nextIndividual[port] + id) % MAX_DRIVES;
                if (moving[candidate] && motionConfigured(candidate, port)) {
                    target = candidate;
                    break;
                }
            }
        }
        telegram[0] = requestGlobal ? 0x20 : (unsigned char)(0x30 + drive[target].id);
        telegram[1] = 0x00;
        addSmiCrc(telegram, 2);
        if (write(fdSMI[port], telegram, sizeof(telegram)) == sizeof(telegram)) {
            pending[port] = MOTION_DIAG;
            pendingDrive[port] = requestGlobal ? -1 : target;
            if (requestGlobal) {
                individualsSinceGroup[port] = 1;
            } else if (count > 1) {
                ++individualsSinceGroup[port];
                nextIndividual[port] = (target + 1) % MAX_DRIVES;
            } else {
                individualsSinceGroup[port] = 0;
            }
            sentAt[port] = now;
            nextAt[port] = now + (count > 1 ? MOTION_BETWEEN_REQUESTS_MS : MOTION_DIAG_INTERVAL_MS);
            syslog(LOG_DEBUG,
                   "D SMI motion diag TX bus=%d mode=%s drives=%d frame=%02X %02X %02X",
                   port, requestGlobal ? "all" : "single", count,
                   telegram[0], telegram[1], telegram[2]);
        }
    }
}
