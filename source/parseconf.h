/* parseconf.h */
#ifndef PARSECONF_H
#define PARSECONF_H

extern DRIVE drive[MAX_DRIVES];
extern GROUP group[MAX_GROUPS];
extern WINDOW_STYLE windowStyles[MAX_WINDOW_STYLES];
extern BUTTON button[MAX_BUTTONS];
// extern int tcpWEB=8088;
extern char serialSMI[MAX_SMI_PORTS][40];
extern char serialSWB[MAX_SWB_PORTS][40];
extern int serialSwbAck[MAX_SWB_PORTS];
extern long timeoutSMI;
extern long timeoutSWB;
extern int tcpControlPort;
extern int webEnabled;
extern double siteLatitude;
extern double siteLongitude;
extern int openHABPort;
extern char openHABGet[30];
extern char openHABHost[30];
/* MQTT configuration */
extern int mqttEnabled;
extern char mqttHost[64];
extern int mqttPort;
extern char mqttUser[40];
extern char mqttPassword[64];


/* functions */
void initData(void);

int parseConfFile(void);
int parseConfLine(char* line);
int createGroupMask(void);
void displayCreatedGroupMask(void);

int setSection(char* section);
int setValue(char* name, char* value);
int setInterface(char* name, char* value);
int setSwitch(char* name, char* value);
int setDrive(char* name, char* value);
int setWindowStyle(char* name, char* value);
int setGeneral(char* name, char* value);

#endif /* parseconf.h */
