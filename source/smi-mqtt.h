#ifndef SMI_MQTT_H
#define SMI_MQTT_H

#include "typesdef.h"

/* Return one pending command to the main event loop. */
int mqttPopCommand(COMMAND *out);
/* Publish confirmed SMI position (0..65535), 0..100 percent. */
void mqttPublishDrivePosition(int globalId, unsigned int rawPosition);
int initMQTT(void);
void handleMQTT(void);
void closeMQTT(void);

#endif
