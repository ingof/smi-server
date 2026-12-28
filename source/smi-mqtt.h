#ifndef SMI_MQTT_H
#define SMI_MQTT_H

#include "typesdef.h"

/* Return one pending command to the main event loop. */
int mqttPopCommand(COMMAND *out);
int initMQTT(void);
void handleMQTT(void);
void closeMQTT(void);

#endif
