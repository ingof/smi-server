#include <stdio.h>
#include <stdlib.h>
#include <syslog.h>

#include "smi-mqtt.h"
#include "mqtt/mqtt.h"

#include <errno.h>
#include <string.h>
#include <strings.h>
#include "configuration.h"
#include "typesdef.h"
#include <unistd.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#include <sys/select.h>

#include <time.h>

/* MQTT configuration from smi-server.c */
extern int mqttEnabled;
extern char mqttHost[64];
extern int mqttPort;
extern char mqttUser[40];
extern char mqttPassword[64];

/* MQTT TCP connection state */
static int mqttSocket = -1;
static int mqttConnecting = 0;
static time_t mqttConnectStarted = 0;

#define MQTT_CONNECT_TIMEOUT 5
#define MQTT_RECONNECT_INTERVAL 5

static time_t mqttNextAttempt = 0;

/* MQTT-C client and communication buffers */
#define MQTT_BUFFER_SIZE 2048

static struct mqtt_client mqttClient;
static unsigned char mqttSendBuffer[MQTT_BUFFER_SIZE];
static unsigned char mqttReceiveBuffer[MQTT_BUFFER_SIZE];

static int mqttInitialized = 0;
static int mqttSessionStarted = 0;

/* Bounded FIFO: no blocking SMI I/O inside MQTT callbacks. */
#define MQTT_COMMAND_QUEUE_SIZE 16
static COMMAND mqttCommandQueue[MQTT_COMMAND_QUEUE_SIZE];
static unsigned int mqttQueueHead = 0;
static unsigned int mqttQueueTail = 0;
static unsigned int mqttQueueCount = 0;

void mqttPublishDrivePosition(int globalId, unsigned int rawPosition)
{
    char topic[48];
    char payload[8];
    int percent;
    enum MQTTErrors result;

    if (!mqttEnabled || !mqttInitialized || !mqttSessionStarted ||
        mqttSocket < 0 || mqttClient.error != MQTT_OK ||
        globalId < 0 || globalId >= MAX_DRIVES ||
        rawPosition > 65535)
        return;

    percent = (int)((rawPosition * 100UL + 32767UL) / 65535UL);
    snprintf(topic, sizeof(topic), "smi/drive/%d/state", globalId);
    snprintf(payload, sizeof(payload), "%d", percent);
    result = mqtt_publish(&mqttClient, topic, payload, strlen(payload),
                          MQTT_PUBLISH_QOS_0 | MQTT_PUBLISH_RETAIN);
    if (result != MQTT_OK)
        syslog(LOG_WARNING, "W MQTT position publish failed drive=%d code=%d",
               globalId, result);
    else
        syslog(LOG_DEBUG, "D MQTT position queued drive=%d percent=%d",
               globalId, percent);
}

int mqttPopCommand(COMMAND *out)
{
    if (out == NULL || mqttQueueCount == 0)
        return 0;
    *out = mqttCommandQueue[mqttQueueHead];
    mqttQueueHead = (mqttQueueHead + 1) % MQTT_COMMAND_QUEUE_SIZE;
    mqttQueueCount--;
    return 1;
}


/*
 * Start a non-blocking TCP connection.
 *
 * Return:
 *  0 = connected immediately
 *  1 = connection in progress
 * -1 = error
 */
static int mqttStartConnection(const char *host, int port)
{
    struct sockaddr_in address;
    int flags;
    int result;

    if (mqttSocket >= 0)
        return -1;

    mqttSocket = socket(AF_INET, SOCK_STREAM, 0);
    if (mqttSocket < 0) {
        syslog(LOG_ERR, "E MQTT socket: %s", strerror(errno));
        return -1;
    }

    flags = fcntl(mqttSocket, F_GETFL, 0);
    if (flags < 0 ||
        fcntl(mqttSocket, F_SETFL, flags | O_NONBLOCK) < 0) {
        syslog(LOG_ERR, "E MQTT nonblocking: %s", strerror(errno));
        close(mqttSocket);
        mqttSocket = -1;
        return -1;
    }

    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_port = htons((unsigned short)port);

    /* Numeric IPv4 address, no blocking DNS lookup. */
    if (inet_pton(AF_INET, host, &address.sin_addr) != 1) {
        syslog(LOG_ERR, "E MQTT invalid IPv4 address");
        close(mqttSocket);
        mqttSocket = -1;
        return -1;
    }

    result = connect(mqttSocket,
                     (struct sockaddr *)&address,
                     sizeof(address));

    if (result == 0) {
        mqttConnecting = 0;
        return 0;
    }

    if (errno == EINPROGRESS) {
        mqttConnecting = 1;
        mqttConnectStarted = time(NULL);
        return 1;
    }

    syslog(LOG_WARNING,
           "W MQTT TCP connect: %s", strerror(errno));

    close(mqttSocket);
    mqttSocket = -1;
    mqttConnecting = 0;

    return -1;
}

/*
 * Check completion of a non-blocking TCP connection.
 *
 * Return:
 *  0 = connected
 *  1 = still connecting
 * -1 = connection failed
 */
static int mqttCheckConnection(void)
{
    fd_set writeSet;
    fd_set errorSet;
    struct timeval timeout;
    int result;
    int socketError = 0;
    socklen_t errorLength = sizeof(socketError);

    if (mqttSocket < 0)
        return -1;

    if (!mqttConnecting)
        return 0;

if (time(NULL) - mqttConnectStarted >= MQTT_CONNECT_TIMEOUT) {
    syslog(LOG_WARNING, "W MQTT TCP connection timeout");
    close(mqttSocket);
    mqttSocket = -1;
    mqttConnecting = 0;
    return -1;
}

    FD_ZERO(&writeSet);
    FD_ZERO(&errorSet);
    FD_SET(mqttSocket, &writeSet);
    FD_SET(mqttSocket, &errorSet);

    timeout.tv_sec = 0;
    timeout.tv_usec = 0;

    result = select(mqttSocket + 1,
                NULL, &writeSet, &errorSet, &timeout);

    if (result == 0)
        return 1;

    if (result < 0) {
        if (errno == EINTR)
            return 1;

        syslog(LOG_WARNING,
               "W MQTT select: %s", strerror(errno));
    }
    else if (FD_ISSET(mqttSocket, &writeSet) ||
         FD_ISSET(mqttSocket, &errorSet)) {
        if (getsockopt(mqttSocket, SOL_SOCKET, SO_ERROR,
                       &socketError, &errorLength) == 0 &&
            socketError == 0) {

            mqttConnecting = 0;
            syslog(LOG_INFO, "I MQTT TCP connected");
            return 0;
        }

        syslog(LOG_WARNING,
               "W MQTT TCP connection failed: %s",
               strerror(socketError != 0 ? socketError : errno));
    }

    close(mqttSocket);
    mqttSocket = -1;
    mqttConnecting = 0;

    return -1;
}

/* Receive a command without treating broker buffers as C strings. */
static void mqttMessageReceived(
    void **state,
    struct mqtt_response_publish *publish)
{
    static const char prefix[] = "smi/drive/";
    static const char suffix[] = "/set";
    const char *topic;
    const char *payload;
    size_t topicLen, payloadLen, i, digitEnd;
    unsigned int id = 0;
    int action = -1;
    COMMAND incoming;

    (void)state;
    if (publish == NULL || publish->topic_name == NULL ||
        publish->application_message == NULL)
        return;

    /* Avoid unintended movement from stale retained broker messages. */
    if (publish->retain_flag) {
        syslog(LOG_WARNING, "W MQTT retained command ignored");
        return;
    }

    topic = (const char *)publish->topic_name;
    payload = (const char *)publish->application_message;
    topicLen = publish->topic_name_size;
    payloadLen = publish->application_message_size;

    if (topicLen <= sizeof(prefix) - 1 + sizeof(suffix) - 1 ||
        memcmp(topic, prefix, sizeof(prefix) - 1) != 0 ||
        memcmp(topic + topicLen - (sizeof(suffix) - 1),
               suffix, sizeof(suffix) - 1) != 0) {
        syslog(LOG_WARNING, "W MQTT command topic invalid");
        return;
    }

    digitEnd = topicLen - (sizeof(suffix) - 1);
    for (i = sizeof(prefix) - 1; i < digitEnd; ++i) {
        unsigned int digit;
        if (topic[i] < '0' || topic[i] > '9') {
            syslog(LOG_WARNING, "W MQTT drive ID invalid");
            return;
        }
        digit = (unsigned int)(topic[i] - '0');
        if (id > (MAX_DRIVES - 1) / 10 ||
            id * 10 + digit >= MAX_DRIVES) {
            syslog(LOG_WARNING, "W MQTT drive ID out of range");
            return;
        }
        id = id * 10 + digit;
    }

    if (payloadLen == 2 && strncasecmp(payload, "UP", 2) == 0)
        action = 1;
    else if (payloadLen == 4 && strncasecmp(payload, "DOWN", 4) == 0)
        action = 2;
    else if (payloadLen == 4 && strncasecmp(payload, "STOP", 4) == 0)
        action = 0;
    else {
        syslog(LOG_WARNING, "W MQTT command payload invalid");
        return;
    }

    if (mqttQueueCount >= MQTT_COMMAND_QUEUE_SIZE) {
        syslog(LOG_WARNING, "W MQTT command queue full; command discarded");
        return;
    }

    incoming.id = (int)id;
    incoming.group = -1;
    incoming.command = action;
    incoming.degree = -1;
    incoming.position = -1;
    mqttCommandQueue[mqttQueueTail] = incoming;
    mqttQueueTail = (mqttQueueTail + 1) % MQTT_COMMAND_QUEUE_SIZE;
    mqttQueueCount++;
    syslog(LOG_INFO, "I MQTT queued drive=%u command=%d", id, action);
}

/*
 * Called by MQTT-C when a connection error occurs.
 * Only clean up here. Reconnection is handled by handleMQTT().
 */
static void mqttReconnectCallback(
    struct mqtt_client *client,
    void **state)
{
    (void)client;
    (void)state;

    syslog(LOG_WARNING, "W MQTT connection lost");

    if (mqttSocket >= 0) {
        close(mqttSocket);
        mqttSocket = -1;
    }

    mqttConnecting = 0;
    mqttSessionStarted = 0;

    mqttNextAttempt = time(NULL) + MQTT_RECONNECT_INTERVAL;
}


/*
 * Initialize MQTT session after TCP connection.
 * TCP socket must already be connected.
 */
static int mqttStartSession(void)
{
    enum MQTTErrors result;

    if (!mqttInitialized || mqttSocket < 0 || mqttConnecting)
        return -1;

    mqtt_reinit(
        &mqttClient,
        mqttSocket,
        mqttSendBuffer,
        sizeof(mqttSendBuffer),
        mqttReceiveBuffer,
        sizeof(mqttReceiveBuffer));

    result = mqtt_connect(
        &mqttClient,
        "smi-server-ds212",
        NULL,
        NULL,
        0,
        mqttUser,
        mqttPassword,
        MQTT_CONNECT_CLEAN_SESSION,
        60);

    if (result != MQTT_OK) {
        syslog(LOG_ERR,
               "E MQTT connect initialization failed: %d",
               result);
        return -1;
    }

    result = mqtt_subscribe(
        &mqttClient,
        "smi/drive/+/set",
        0);

    if (result != MQTT_OK) {
        syslog(LOG_ERR,
               "E MQTT subscribe initialization failed: %d",
               result);
        return -1;
    }

    syslog(LOG_INFO,
           "I MQTT CONNECT and SUBSCRIBE queued");

    return 0;
}

int initMQTT(void)
{
    int result;

    if (!mqttEnabled) {
        syslog(LOG_INFO, "I MQTT disabled");
        return EXIT_SUCCESS;
    }

    mqtt_init_reconnect(
        &mqttClient,
        mqttReconnectCallback,
        NULL,
        mqttMessageReceived);

    mqttInitialized = 1;

    syslog(LOG_INFO,
           "I MQTT connecting to %s:%d",
           mqttHost, mqttPort);

    result = mqttStartConnection(mqttHost, mqttPort);

    if (result < 0) {
        syslog(LOG_WARNING,
               "W MQTT initial connection failed");
    }

    return EXIT_SUCCESS;
}



void handleMQTT(void)
{
    int result;
    time_t now;

    if (!mqttEnabled)
        return;

    now = time(NULL);

    /* Check ongoing TCP connection. */
    if (mqttConnecting) {
        result = mqttCheckConnection();

        if (result < 0) {
            mqttNextAttempt = now + MQTT_RECONNECT_INTERVAL;
        }

        return;
    }

    /* TCP connection already established. */
    if (mqttSocket >= 0) {
        if (!mqttSessionStarted) {
            if (mqttStartSession() == 0) {
                mqttSessionStarted = 1;
            } else {
                syslog(LOG_WARNING,
                       "W MQTT session initialization failed");

                close(mqttSocket);
                mqttSocket = -1;
                mqttSessionStarted = 0;
                mqttNextAttempt = now + MQTT_RECONNECT_INTERVAL;
                return;
            }
        }

        /* Process incoming and outgoing MQTT packets. */
        enum MQTTErrors mqttResult = mqtt_sync(&mqttClient);

/*
         * MQTT-C removes completed queue entries. Absence of CONNECT
         * or SUBSCRIBE in the queue is therefore not reliable proof
         * that CONNACK or SUBACK was received. In particular, never
         * log a confirmed subscription based on queue absence.
         * mqtt_sync() reports rejected CONNACK/SUBACK as errors.
         */

        if (mqttResult != MQTT_OK) {
            syslog(LOG_WARNING,
                   "W MQTT sync failed: %s (%d)",
                   mqtt_error_str(mqttResult), mqttResult);

            if (mqttSocket >= 0) {
                close(mqttSocket);
                mqttSocket = -1;
            }

            mqttConnecting = 0;
            mqttSessionStarted = 0;
                            mqttNextAttempt = time(NULL) + MQTT_RECONNECT_INTERVAL;
        }




        return;
    }

    /* Wait before reconnecting. */
    if (now < mqttNextAttempt)
        return;

    syslog(LOG_INFO, "I MQTT reconnecting");

    result = mqttStartConnection(mqttHost, mqttPort);

    if (result < 0) {
        mqttNextAttempt = now + MQTT_RECONNECT_INTERVAL;
    }
}

void closeMQTT(void)
{
    if (mqttSocket >= 0) {
        close(mqttSocket);
        mqttSocket = -1;
    }

    mqttConnecting = 0;
    mqttSessionStarted = 0;
    mqttNextAttempt = 0;

    syslog(LOG_INFO, "I MQTT connection closed");
}
