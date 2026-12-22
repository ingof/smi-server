/* configuration.h */
#ifndef CONFIGURATION_H
#define CONFIGURATION_H


//TODO fix problem if MAX_SMI_PORTS is bigger than configured Ports
#define MAX_SMI_PORTS 2
#define MAX_SWB_PORTS 1
/* Maximum 16 drives per SMI port. */
#define DRIVES_PER_SMI_PORT 16
#define MAX_DRIVES (MAX_SMI_PORTS * DRIVES_PER_SMI_PORT)
#define MAX_GROUPS 16
#define MAX_BUTTONS 24
#define BUILD_VERSION "0.1.0"
#define BUILD_COUNT "80"
#define BUILD_DATE "Mon 21. Dec 2026 14:13:53"


#endif /* configuration.h */
