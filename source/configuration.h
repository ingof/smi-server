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
#define BUILD_COUNT "81"
#define BUILD_DATE "Wed 23. Dec 2026 06:24:58"


#endif /* configuration.h */
