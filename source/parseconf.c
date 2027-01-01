#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
#include <ctype.h>
#include <limits.h>
#include <string.h>
#include <strings.h>
// #include <math.h>

#include "ownfunctions.h"
#include "parseconf.h"
#include "typesdef.h"           /* type definitions and include of global configuration */


#define LINE_MAX_CHAR 80
#define SECT_MAX_CHAR 20
#define STRING_MAX_CHAR 29

/* Drive numbering in logs:
 *   0..99 -> 00..99
 *   100+  -> 000..999 (minimum width 3)
 * Configuration accepts numbers with or without leading zeros.
 */
#define DRIVE_NUMBER_WIDTH ((MAX_DRIVES > 100) ? 3 : 2)

char str1[40], str2[40];
char name[40], value[40];
// const int lineMaxChar=80;
// const int sectionMaxChar=20;
// char line[lineMaxChar];
// char confSection[sectionMaxChar];
char line[LINE_MAX_CHAR];
char confSectionName[SECT_MAX_CHAR];
int confSectionNumber=0;

FILE * fp;
char *ptr, *ptr2;
int tmp;
int lineCnt;


/* Web-only order. Reject negative, overflowing or malformed numbers. */
static int parseDisplayOrder(const char *text, unsigned int *destination) {
  char *end;
  unsigned long value;
  if (text == NULL || *text == '\0' || *text == '-') return 0;
  errno = 0;
  value = strtoul(text, &end, 10);
  if (errno == ERANGE || end == text || *end != '\0' || value > 65535UL)
    return 0;
  *destination = (unsigned int)value;
  return 1;
}

void initData(void) {
  int i, j, k;
  for (i = 0; i < MAX_WINDOW_STYLES; i++) {
    windowStyles[i].name[0] = '\0';
    windowStyles[i].width = WINDOW_WIDTH_NORMAL;
    windowStyles[i].isDoor = 0;
    windowStyles[i].wings = 1;
    strcpy(windowStyles[i].wallColor, "FFFFFF");
  }
  for (i = 0; i < MAX_DRIVES; i++) {
    drive[i].bus = -1;
    drive[i].id = -1;
    drive[i].displayOrder = 65536u + (unsigned int)i;
    drive[i].windowStyle = 1;
    strcpy(drive[i].name, "");
    strcpy(drive[i].openHABItem, ""); // http://1.2.3.4:8080/classicui/CMD?openHABItem=100
    drive[i].addr = 0;
    drive[i].switchAddr.Addr = 0;
  }
  for (i = 0; i < MAX_GROUPS; i++) {
    strcpy(group[i].name, "");
    group[i].displayOrder = 65536u + MAX_DRIVES + (unsigned int)i;
    strcpy(group[i].openHABItem, ""); // http://1.2.3.4:8080/classicui/CMD?openHABItem=100
    for (j = 0; j < MAX_SMI_PORTS; j++) {
      group[i].smiID[j] = 0;
    }
    for (k = 0; k < (MAX_DRIVES / 16); k++) {
      group[i].driveID[k] = 0;
    }
  }
  for (i = 0; i < MAX_BUTTONS; i++) {
    strcpy(button[i].name, "");
    button[i].addr = 0;
    button[i].automatic = FALSE;
  }
  for (i = 0; i < MAX_SWB_PORTS; i++) {
    syslog(LOG_DEBUG, "D Init Loop -> swb:%d = \'%s\'", i, serialSWB[i]);
    strcpy(serialSWB[i], "");
    serialSwbAck[i] = NO;
  }
  for (i = 0; i < MAX_SMI_PORTS; i++) {
    syslog(LOG_DEBUG, "D Init Loop -> smi:%d = \'%s\'", i, serialSMI[i]);
    strcpy(serialSMI[i], "");
  }
}

int parseConfFile(void) {
  const char *configFile =
      "/var/packages/smi-server/target/share/smi-server.conf";

  int ch;
  int errors = 0;
  int inComment = 0;
  int tooLong = 0;
  size_t len = 0;

  lineCnt = 0;

  fp = fopen(configFile, "r");

  if (fp == NULL) {
    syslog(LOG_ERR,
           "E Could not open configuration file %s",
           configFile);
    return EXIT_FAILURE;
  }

  syslog(LOG_DEBUG, "D parsing config file: %s", configFile);

  /*
   * Configuration rules:
   *
   * '#' starts a comment at any position in a line.
   * Everything after '#' is ignored.
   *
   * Comments have no length restriction.
   * Only active configuration text is length-limited.
   *
   * This also works with non-ASCII characters in comments,
   * because only the ASCII character '#' is examined.
   */
  while (1) {
    ch = fgetc(fp);

    if (ch == '\n' || ch == EOF) {
      if (ch == '\n' || len > 0 || inComment || tooLong) {
        line[len] = '\0';
        lineCnt++;

        if (tooLong) {
          syslog(LOG_WARNING,
                 "W %3d: configuration entry too long",
                 lineCnt);
          errors++;
        }
        else if (parseConfLine(line) != EXIT_SUCCESS) {
          syslog(LOG_WARNING,
                 "W %3d: invalid configuration entry",
                 lineCnt);
          errors++;
        }
      }

      len = 0;
      inComment = 0;
      tooLong = 0;

      if (ch == EOF)
        break;

      continue;
    }

    /* Ignore bytes following a comment marker. */
    if (inComment)
      continue;

    if (ch == '#') {
      inComment = 1;
      continue;
    }

    /* Ignore CR in CRLF line endings. */
    if (ch == '\r')
      continue;

    if (len < sizeof(line) - 1) {
      line[len++] = (char)ch;
    }
    else {
      tooLong = 1;
    }
  }

  if (ferror(fp)) {
    syslog(LOG_ERR, "E Error reading configuration file");
    errors++;
  }

  if (fclose(fp) != 0) {
    syslog(LOG_ERR, "E Error closing configuration file");
    errors++;
  }

  fp = NULL;

  if (errors != 0) {
    syslog(LOG_ERR,
           "E Configuration contains %d error(s)",
           errors);
    return EXIT_FAILURE;
  }

  return createGroupMask();
}

int parseConfLine(char* input) {
  char section[SECT_MAX_CHAR];
  char *comment;
  char *openBracket;
  char *closeBracket;
  char *equals;
  char *value;
  size_t len;
  int result;

  if (input == NULL)
    return EXIT_FAILURE;

  /* Remove comments, preserving the existing '#' syntax. */
  comment = strchr(input, '#');
  if (comment != NULL)
    *comment = '\0';

  /* Ignore empty lines and comment-only lines. */
  if (strspn(input, " \t\r\n") == strlen(input))
    return EXIT_SUCCESS;

  /* Parse a section, e.g. [drive:00] or [interface]. */
  openBracket = strchr(input, '[');
  closeBracket = strchr(input, ']');

  if (openBracket != NULL || closeBracket != NULL) {
    if (openBracket == NULL || closeBracket == NULL ||
        closeBracket <= openBracket + 1) {
      syslog(LOG_WARNING,
             "W %3d: invalid configuration section", lineCnt);
      confSectionName[0] = '\0';
      confSectionNumber = -1;
      return EXIT_FAILURE;
    }

    len = (size_t)(closeBracket - openBracket - 1);

    if (len >= sizeof(section)) {
      syslog(LOG_WARNING,
             "W %3d: configuration section too long", lineCnt);
      confSectionName[0] = '\0';
      confSectionNumber = -1;
      return EXIT_FAILURE;
    }

    memcpy(section, openBracket + 1, len);
    section[len] = '\0';

    result = setSection(section);

    if (result != EXIT_SUCCESS) {
      confSectionName[0] = '\0';
      confSectionNumber = -1;
    }

    return result;
  }

  /* Parse a key=value entry. */
  equals = strchr(input, '=');

  if (equals == NULL)
    return EXIT_SUCCESS;

  *equals = '\0';
  value = equals + 1;

  /*
   * Remove trailing whitespace before a comment or line ending.
   * Everything after '#' has already been discarded.
   */
  len = strlen(value);

  while (len > 0 &&
         (value[len - 1] == '\n' ||
          value[len - 1] == '\r' ||
          value[len - 1] == ' ' ||
          value[len - 1] == '\t')) {
    value[--len] = '\0';
  }

  if (*input == '\0' || *value == '\0') {
    syslog(LOG_WARNING,
           "W %3d: missing configuration key or value", lineCnt);
    return EXIT_FAILURE;
  }

  return setValue(input, value);
}

void displayCreatedGroupMask(void) {
  int i;
  for (i = 0; i < MAX_GROUPS; i++) {
    if (strcmp(group[i].name, "") != 0) {
      syslog(LOG_DEBUG, "D Group%02d SMI0:%04X SMI1:%04X Name:\"%s\" openHAB2:\"%s\" ", i, group[i].smiID[0], group[i].smiID[1], group[i].name, group[i].openHABItem);
    }
  }
}

int createGroupMask(void) {
  unsigned int i, j, k;
  // displayGroup();
  syslog(LOG_DEBUG, "D create smi id mask for Groups");
  for (i = 0; i < MAX_GROUPS; i++) {
    // only for configured groups
    if (strcmp(group[i].name, "") != 0) {
      // check if drive IDs are set
      for (j = 0; j < MAX_DRIVES / 16; j++) {
        for (k = 0; k < 16; k++) {
          // check for aktivated driveID
          // TODO: check if drive id exists
          // x = (group[i].driveID[j]);
          // myPow(2, k, v);
          // v= 1 << k;
          if (((1u << k) & group[i].driveID[j]) != 0 &&
              drive[j * 16 + k].bus >= 0 &&
              drive[j * 16 + k].bus < MAX_SMI_PORTS &&
              drive[j * 16 + k].id >= 0 &&
              drive[j * 16 + k].id < 16) {
            // TODO: check if smi bus exists
            // myPow(2, drive[j * 16 + k].id, v );
            // v = 1 << (drive[j * 16 + k].id);
            group[i].smiID[drive[j * 16 + k].bus] |= 1u << drive[j * 16 + k].id;
          }
        }
      }
    }
  }
  displayCreatedGroupMask();
  return(EXIT_SUCCESS);
}

int setSection(char* section) {
  char* sectionName;
  char* sectionNumber;
  sectionName = strtok(section, ":");
  sectionNumber = strtok(NULL, ":");
  // TODO handle section without number
  if (sectionName == NULL ||
      strlen(sectionName) >= sizeof(confSectionName)) {
    confSectionNumber = -1;
    return EXIT_FAILURE;
  }

  strcpy(confSectionName, sectionName);

  if (sectionNumber == NULL) {
    confSectionNumber =
        strcasecmp(sectionName, "interface") == 0 ? 0 : -1;
    return confSectionNumber == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
  }

  char *endptr;
  errno = 0;
  long number = strtol(sectionNumber, &endptr, 10);

  if (errno != 0 || endptr == sectionNumber ||
      *endptr != '\0' || number < 0 || number > INT_MAX) {
    confSectionNumber = -1;
    return EXIT_FAILURE;
  }

  /* At present only interface:0 exists. Keep the unnumbered legacy
   * [interface] alias above for existing installations.
   * interface:1 and interface:2 are reserved for future Web/MQTT separation.
   */
  if (strcasecmp(sectionName, "interface") == 0 && number != 0) {
    syslog(LOG_WARNING, "W Unsupported interface:%ld (only interface:0 is defined)", number);
    confSectionNumber = -1;
    return EXIT_FAILURE;
  }

  confSectionNumber = (int)number;
  return EXIT_SUCCESS;
}

int setValue(char* name, char* value) {
  // syslog(LOG_DEBUG, "D setValue: name=%s value=%s section=%d", name, value, confSectionNumber);
  if (strcasecmp(confSectionName,"interface")==0) {
    return setInterface(name, value);
  } else if (strcasecmp(confSectionName,"switch")==0) {
    return setSwitch(name, value);
  } else if (strcasecmp(confSectionName,"drive")==0) {
    return setDrive(name, value);
  } else if (strcasecmp(confSectionName,"group")==0) {
    return setGroup(name, value);
  } else if (strcasecmp(confSectionName,"windowStyle")==0) {
    return setWindowStyle(name, value);
  } else {
    syslog(LOG_NOTICE, "N %3d: unknown section: \'%s#%d\' , value: \'%s#%s\'", lineCnt, confSectionName, confSectionNumber, name, value);
    return(EXIT_FAILURE);
  }
  return(EXIT_SUCCESS);
}

int setInterface(char* name, char* value) {
  // syslog(LOG_DEBUG, "D setInterface: name=%s value=%s section=%d", name, value, confSectionNumber);
  // syslog(LOG_DEBUG," DEBUG: swbdiff: %d",strncmp( name, "swb:0", SECT_MAX_CHAR ));
  // TODO combine smi- and swb-interface
  if (strncmp(name, "smi:0", SECT_MAX_CHAR) == 0) {
    snprintf(serialSMI[0], sizeof(serialSMI[0]), "%.*s", STRING_MAX_CHAR, value);
    syslog(LOG_DEBUG, "D %3d: interface.%s = \'%s\'", lineCnt, name, value );
  } else if (strncmp(name, "smi:1", SECT_MAX_CHAR) == 0) {
    snprintf(serialSMI[1], sizeof(serialSMI[1]), "%.*s", STRING_MAX_CHAR, value);
    syslog(LOG_DEBUG, "D %3d: interface.%s = \'%s\'", lineCnt, name, value );
  } else if (strncmp(name, "smi:2", SECT_MAX_CHAR) == 0) {
    if (MAX_SMI_PORTS <= 2) {
      syslog(LOG_WARNING,
             "W SMI port 2 is not configured in this build");
      return EXIT_FAILURE;
    }
    snprintf(serialSMI[2], sizeof(serialSMI[2]), "%.*s", STRING_MAX_CHAR, value);
    syslog(LOG_DEBUG, "D %3d: interface.%s = \'%s\'", lineCnt, name, value );
  } else if (strncmp(name, "swb:0", SECT_MAX_CHAR) == 0) {
    snprintf(serialSWB[0], sizeof(serialSWB[0]), "%.*s", STRING_MAX_CHAR, value);
    syslog(LOG_DEBUG, "D %3d: interface.%s = \'%s\'", lineCnt, name, value );
  } else if (strncmp(name, "replySWB:0", SECT_MAX_CHAR) == 0) {
    if ((strcmp(value,"yes") == 0) || (strcmp(value,"YES") == 0) || (strcmp(value,"no") == 0) || (strcmp(value,"NO") == 0) ) {
      if ((strcmp(value, "yes") == 0) || (strcmp(value, "YES") == 0)) {
          serialSwbAck[0] = YES;
      } else {
          serialSwbAck[0] = NO;
      }
      syslog(LOG_DEBUG, "D %3d: replySWB[0] = %d", lineCnt, serialSwbAck[0]);
    } else {
      syslog(LOG_DEBUG, "D %3d: unknown value \'%s\'", lineCnt, value);
    }
  } else if (strncmp(name, "tcpControlPort", SECT_MAX_CHAR) == 0) {
    tcpControlPort = atoi(value);
    syslog(LOG_DEBUG, "D %3d: interface.%s = %u", lineCnt, name, tcpControlPort );
  } else if (strncmp(name, "timeoutSMI", SECT_MAX_CHAR) == 0) {
    timeoutSMI = atol(value);
    syslog(LOG_DEBUG, "D %3d: interface.%s = %u", lineCnt, name, timeoutSMI );
  } else if (strncmp(name, "timeoutSWB", SECT_MAX_CHAR) == 0) {
    timeoutSWB = atol(value);
    syslog(LOG_DEBUG, "D %3d: interface.%s = %u (not used)", lineCnt, name, timeoutSWB );
  } else if (strcmp(name, "latitude") == 0 || strcmp(name, "longitude") == 0) {
    char *end = NULL;
    double coordinate;
    const int isLat = strcmp(name, "latitude") == 0;
    errno = 0;
    coordinate = strtod(value, &end);
    if (errno != 0 || end == value || *end != '\0' ||
        coordinate != coordinate ||
        coordinate < (isLat ? -90.0 : -180.0) ||
        coordinate > (isLat ? 90.0 : 180.0)) {
      syslog(LOG_WARNING, "W Invalid %s coordinate: %s", name, value);
      return EXIT_FAILURE;
    }
    if (isLat) siteLatitude = coordinate;
    else siteLongitude = coordinate;
  } else if (strcmp(name, "webEnabled") == 0) {
    if (strcasecmp(value, "yes") == 0) {
      webEnabled = 1;
    } else if (strcasecmp(value, "no") == 0) {
      webEnabled = 0;
    } else {
      syslog(LOG_WARNING, "W Invalid webEnabled value");
      return EXIT_FAILURE;
    }
    syslog(LOG_DEBUG, "D Webserver enabled: %d", webEnabled);
  } else if (strcmp(name, "mqttEnabled") == 0) {
    if (strcasecmp(value, "yes") == 0) {
      mqttEnabled = 1;
    } else if (strcasecmp(value, "no") == 0) {
      mqttEnabled = 0;
    } else {
      syslog(LOG_WARNING, "W Invalid mqttEnabled value");
      return EXIT_FAILURE;
    }
    syslog(LOG_DEBUG, "D MQTT enabled: %d", mqttEnabled);

  } else if (strcmp(name, "mqttHost") == 0) {
    if (strlen(value) >= sizeof(mqttHost)) {
      syslog(LOG_WARNING, "W MQTT host too long");
      return EXIT_FAILURE;
    }
    strcpy(mqttHost, value);

  } else if (strcmp(name, "mqttPort") == 0) {
    char *endptr;
    long port;

    errno = 0;
    port = strtol(value, &endptr, 10);

    if (errno != 0 || endptr == value ||
        *endptr != '\0' || port < 1 || port > 65535) {
      syslog(LOG_WARNING, "W Invalid MQTT port");
      return EXIT_FAILURE;
    }

    mqttPort = (int)port;

  } else if (strcmp(name, "mqttUser") == 0) {
    if (strlen(value) >= sizeof(mqttUser)) {
      syslog(LOG_WARNING, "W MQTT username too long");
      return EXIT_FAILURE;
    }
    strcpy(mqttUser, value);

  } else if (strcmp(name, "mqttPassword") == 0) {
    if (strlen(value) >= sizeof(mqttPassword)) {
      syslog(LOG_WARNING, "W MQTT password too long");
      return EXIT_FAILURE;
    }
    strcpy(mqttPassword, value);
  } else if (strncmp(name, "openHABHost", SECT_MAX_CHAR) == 0) {
    snprintf(openHABHost, sizeof(openHABHost), "%.*s", STRING_MAX_CHAR, value);
    syslog(LOG_DEBUG, "D %3d: interface.%s = \'%s\'", lineCnt, name, value );
  } else if (strncmp(name, "openHABPort", SECT_MAX_CHAR) == 0) {
    openHABPort=atoi(value);
    syslog(LOG_DEBUG, "D %3d: interface.%s = %d", lineCnt, name, openHABPort);
  } else if (strncmp(name, "openHABGet", SECT_MAX_CHAR) == 0) {
    snprintf(openHABGet, sizeof(openHABGet), "%.*s", STRING_MAX_CHAR, value);
    syslog(LOG_DEBUG, "D %3d: interface.%s = \'%s\'", lineCnt, name, value );
  } else {
    syslog(LOG_NOTICE, "N %3d: unknown interface type: \'%s\'", lineCnt, name );
    return(EXIT_FAILURE);
  }
  return(EXIT_SUCCESS);
};


int setSwitch(char* name, char* value) {
  // syslog(LOG_DEBUG, "D setSwitch: name=%s value=%s section=%d", name, value, confSectionNumber);
  char* tmpName;
  tmpName = strtok(name, ":");
  if (confSectionNumber < 0 || confSectionNumber >= MAX_BUTTONS) {
    syslog(LOG_NOTICE, "N SektionNumber \'%d\' of \'%s\' is out of range (0..31)", confSectionNumber, tmpName);
    return (EXIT_FAILURE);
  }
  if (strncmp(tmpName, "name", SECT_MAX_CHAR) == 0) {
    snprintf(button[confSectionNumber].name, sizeof(button[confSectionNumber].name), "%.*s", STRING_MAX_CHAR, value);
    syslog(LOG_DEBUG, "D %3d: switch%02d.%s = \'%s\'", lineCnt, confSectionNumber, tmpName, value);
  }
  else if (strncmp(tmpName, "address", SECT_MAX_CHAR) == 0) {
    button[confSectionNumber].addr = htoi(value);
    syslog(LOG_DEBUG, "D %3d: switch%02d.%s = \'%s\'", lineCnt, confSectionNumber, tmpName, value);
  }
  else {
    syslog(LOG_NOTICE, "N %3d: unknown switch item \'%s\'", lineCnt, tmpName);
    return(EXIT_FAILURE);
  }
  return(EXIT_SUCCESS);
};

/* Reusable geometry presets: [windowStyle:1] through [windowStyle:16]. */
int setWindowStyle(char *name, char *value) {
  WINDOW_STYLE *style;
  unsigned int number;
  if (confSectionNumber < 1 || confSectionNumber > MAX_WINDOW_STYLES)
    return EXIT_FAILURE;
  style = &windowStyles[confSectionNumber - 1];
  if (strcmp(name, "name") == 0) {
    snprintf(style->name, sizeof(style->name), "%s", value);
  } else if (strcmp(name, "width") == 0) {
    if (strcasecmp(value, "narrow") == 0) style->width = WINDOW_WIDTH_NARROW;
    else if (strcasecmp(value, "normal") == 0) style->width = WINDOW_WIDTH_NORMAL;
    else if (strcasecmp(value, "wide") == 0) style->width = WINDOW_WIDTH_WIDE;
    else return EXIT_FAILURE;
  } else if (strcmp(name, "type") == 0) {
    if (strcasecmp(value, "window") == 0) style->isDoor = 0;
    else if (strcasecmp(value, "door") == 0) style->isDoor = 1;
    else return EXIT_FAILURE;
  } else if (strcmp(name, "wings") == 0) {
    if (!parseDisplayOrder(value, &number) || (number != 1 && number != 2))
      return EXIT_FAILURE;
    style->wings = (int)number;
  } else if (strcmp(name, "wallColor") == 0) {
    size_t i;
    /* The config parser uses '#' for comments, so require bare RRGGBB. */
    if (strlen(value) != 6) return EXIT_FAILURE;
    for (i = 0; i < 6; i++)
      if (!isxdigit((unsigned char)value[i])) return EXIT_FAILURE;
    for (i = 0; i < 6; i++)
      style->wallColor[i] = (char)toupper((unsigned char)value[i]);
    style->wallColor[6] = '\0';
  } else {
    return EXIT_FAILURE;
  }
  return EXIT_SUCCESS;
}

int setDrive(char* name, char* value) {
  // syslog(LOG_DEBUG, "D setDrive: name=%s value=%s section=%d", name, value, confSectionNumber);
  char* tmpName;
  char* tmpNumber;
  char nameCopy[40];
  snprintf(nameCopy, sizeof(nameCopy), "%.*s", STRING_MAX_CHAR, name);
  tmpName = strtok(nameCopy, ":");
  tmpNumber = strtok(NULL, ":");

  if (confSectionNumber < 0 || confSectionNumber >= MAX_DRIVES) {
    syslog(LOG_NOTICE, "N SektionNumber \'%d\' of \'%s\' is out of range (0..%d)", confSectionNumber, tmpName, MAX_DRIVES);
    return(EXIT_FAILURE);
  }

  if (strncmp(tmpName, "name", SECT_MAX_CHAR) == 0) {
    snprintf(drive[confSectionNumber].name, sizeof(drive[confSectionNumber].name), "%.*s", STRING_MAX_CHAR, value);
    syslog(LOG_DEBUG, "D %3d: drive%0*d.%s = \'%s\'", lineCnt, DRIVE_NUMBER_WIDTH, confSectionNumber, tmpName, drive[confSectionNumber].name);
  }
  else if (strcmp(tmpName, "windowStyle") == 0) {
    unsigned int style;
    if (parseDisplayOrder(value, &style) && style >= 1 && style <= MAX_WINDOW_STYLES)
      drive[confSectionNumber].windowStyle = (int)style;
    else
      syslog(LOG_WARNING, "W Invalid drive windowStyle %s (allowed 1..%d)", value, MAX_WINDOW_STYLES);
  }
  else if (strcmp(tmpName, "displayOrder") == 0) {
    if (!parseDisplayOrder(value, &drive[confSectionNumber].displayOrder))
      syslog(LOG_WARNING, "W Invalid drive displayOrder %s (allowed 0..65535)", value);
  }
  else if (strncmp(tmpName, "openHABItem", SECT_MAX_CHAR) == 0) {
    snprintf(drive[confSectionNumber].openHABItem, sizeof(drive[confSectionNumber].openHABItem), "%.*s", STRING_MAX_CHAR, value);
    syslog(LOG_DEBUG, "D %3d: drive%0*d.%s = \'%s\'", lineCnt, DRIVE_NUMBER_WIDTH, confSectionNumber, tmpName, drive[confSectionNumber].openHABItem);
  }
  else if (strncmp(tmpName, "bus", SECT_MAX_CHAR) == 0) {
    drive[confSectionNumber].bus = atoi(value);
    syslog(LOG_DEBUG, "D %3d: drive%0*d.%s = %d", lineCnt, DRIVE_NUMBER_WIDTH, confSectionNumber, tmpName, drive[confSectionNumber].bus);
  }
  else if (strncmp(tmpName, "id", SECT_MAX_CHAR) == 0) {
    drive[confSectionNumber].id = atoi(value);
    syslog(LOG_DEBUG, "D %3d: drive%0*d.%s = %s", lineCnt, DRIVE_NUMBER_WIDTH, confSectionNumber, tmpName, value);
  }
  else if (strncmp(tmpName, "address", SECT_MAX_CHAR) == 0) {
    drive[confSectionNumber].addr = htoi(value);
    syslog(LOG_DEBUG, "D %3d: drive%0*d.%s = \'%s\'", lineCnt, DRIVE_NUMBER_WIDTH, confSectionNumber, tmpName, value);
  }
  else if (strncmp(tmpName, "switchAddress", SECT_MAX_CHAR) == 0) {
    drive[confSectionNumber].switchAddr.Addr = htoi(value);
    syslog(LOG_DEBUG, "D %3d: drive%0*d.%s = %04x ", lineCnt, DRIVE_NUMBER_WIDTH, confSectionNumber, tmpName, drive[confSectionNumber].switchAddr.Addr);
  }
  else if (strncmp(tmpName, "switchAddress2", SECT_MAX_CHAR) == 0) {
    drive[confSectionNumber].switchAddr2.Addr = htoi(value);
    syslog(LOG_DEBUG, "D %3d: drive%0*d.%s = %04x ", lineCnt, DRIVE_NUMBER_WIDTH, confSectionNumber, tmpName, drive[confSectionNumber].switchAddr2.Addr);
  }
  else if (strncmp(tmpName, "direction", SECT_MAX_CHAR) == 0) {
    drive[confSectionNumber].direction = atoi(value);
    syslog(LOG_DEBUG, "D %3d: drive%0*d.%s = %s", lineCnt, DRIVE_NUMBER_WIDTH, confSectionNumber, tmpName, value);
  }
  else if (strncmp(tmpName, "controlSwb", SECT_MAX_CHAR) == 0) {
    // TODO: fix this
    if ((strcmp(value,"yes") == 0) || (strcmp(value,"YES") == 0) || (strcmp(value,"no") == 0) || (strcmp(value,"NO") == 0) ) {
      if ((strcmp(value, "yes") == 0) || (strcmp(value, "YES") == 0)) {
        drive[confSectionNumber].controlSwb = YES;
      } else {
        drive[confSectionNumber].controlSwb = NO;
      }
      syslog(LOG_DEBUG, "D %3d: drive%0*d.%s = %d", lineCnt, DRIVE_NUMBER_WIDTH, confSectionNumber, tmpName, drive[confSectionNumber].controlSwb);
    } else {
      syslog(LOG_DEBUG, "D %3d: unknown control type \'%s\'", lineCnt, value);
    }
  }
  // TODO: use 'tmpName' instead of 'name' and merge :1 and :2
  // else if (strncmp(name, "position:1", SECT_MAX_CHAR) == 0) {
  //   drive[confSectionNumber].storedPos[0] = htoi(value);
  //   syslog(LOG_DEBUG, "D %3d: drive%02d.%s = \'%s\'", lineCnt, confSectionNumber, name, value);
  // }
  // else if (strncmp(name, "position:2", SECT_MAX_CHAR) == 0) {
  //   drive[confSectionNumber].storedPos[1] = htoi(value);
  //   syslog(LOG_DEBUG, "D %3d: drive%02d.%s = \'%s\'", lineCnt, confSectionNumber, name, value);
  // }
  else if (strncmp(tmpName, "position", SECT_MAX_CHAR) == 0) {
    /*
     * Configuration: position:1 and position:2 (1-based).
     * Internal array: storedPos[0] and storedPos[1] (0-based).
     *
     * Mapping:
     *   position:1 -> storedPos[0]
     *   position:2 -> storedPos[1]
     *
     * No additional positions are supported.
     */
    if (tmpNumber == NULL ||
        (strcmp(tmpNumber, "1") != 0 &&
         strcmp(tmpNumber, "2") != 0)) {
      syslog(LOG_WARNING,
             "W %3d: invalid position index (allowed: 1 or 2)",
             lineCnt);
      return EXIT_FAILURE;
    }

    int positionIndex = tmpNumber[0] - '1';

    drive[confSectionNumber].storedPos[positionIndex] = htoi(value);
    syslog(LOG_DEBUG, "D %3d: drive%0*d.%s:%s = \'%s\'", lineCnt, DRIVE_NUMBER_WIDTH, confSectionNumber, tmpName, tmpNumber, value);
  }
  else {
    syslog(LOG_NOTICE, "N %3d: unknown drive item \'%s\'", lineCnt, tmpName);
    return(EXIT_FAILURE);
  }
  return(EXIT_SUCCESS);
};

int setGroup(char* name, char* value) {
  // syslog(LOG_DEBUG, "D setDrive: name=%s value=%s section=%d", name, value, confSectionNumber);
  char* tmpName;
  char* tmpNumber;
  char nameCopy[40];
  snprintf(nameCopy, sizeof(nameCopy), "%.*s", STRING_MAX_CHAR, name);
  tmpName = strtok(nameCopy, ":");
  tmpNumber = strtok(NULL, ":");

  if (confSectionNumber < 0 || confSectionNumber >= MAX_GROUPS) {
    syslog(LOG_NOTICE, "N SektionNumber \'%d\' of \'%s\' is out of range (0..15)", confSectionNumber, tmpName);
    return(EXIT_FAILURE);
  }

  if (strncmp(tmpName, "name", SECT_MAX_CHAR) == 0) {
    snprintf(group[confSectionNumber].name, sizeof(group[confSectionNumber].name), "%.*s", STRING_MAX_CHAR, value);
    syslog(LOG_DEBUG, "D %3d: group%02d.%s = \'%s\'", lineCnt, confSectionNumber, tmpName, group[confSectionNumber].name);
  }
  else if (strcmp(tmpName, "displayOrder") == 0) {
    if (!parseDisplayOrder(value, &group[confSectionNumber].displayOrder))
      syslog(LOG_WARNING, "W Invalid group displayOrder %s (allowed 0..65535)", value);
  }
  else if (strncmp(tmpName, "openHABItem", SECT_MAX_CHAR) == 0) {
    snprintf(group[confSectionNumber].openHABItem, sizeof(group[confSectionNumber].openHABItem), "%.*s", STRING_MAX_CHAR, value);
    syslog(LOG_DEBUG, "D %3d: group%02d.%s = \'%s\'", lineCnt, confSectionNumber, tmpName, group[confSectionNumber].openHABItem);
  }

  else if (strncmp(tmpName, "switchAddress", SECT_MAX_CHAR) == 0) {
    group[confSectionNumber].switchAddr.Addr = htoi(value);
    syslog(LOG_DEBUG, "D %3d: group%02d.%s = %04x ", lineCnt, confSectionNumber, tmpName, group[confSectionNumber].switchAddr.Addr);
  }
  else if (strncmp(tmpName, "switchAddress2", SECT_MAX_CHAR) == 0) {
    group[confSectionNumber].switchAddr2.Addr = htoi(value);
    syslog(LOG_DEBUG, "D %3d: group%02d.%s = %04x ", lineCnt, confSectionNumber, tmpName, group[confSectionNumber].switchAddr2.Addr);
  }

  // else if (strncmp(tmpName, "smiID", SECT_MAX_CHAR) == 0) {
  //   if (atoi(tmpNumber) >= MAX_SMI_PORTS) {
  //     syslog(LOG_NOTICE, "N smiPort \'%d\' of \'%s\' is out of range (0..%d)", tmpNumber, tmpName, MAX_SMI_PORTS);
  //     return(EXIT_FAILURE);
  //   }
  //   group[confSectionNumber].smiID[atoi(tmpNumber)] = 0;
  //   for (i =strlen(value); i > 0; i--) {
  //     if (value[strlen(value) - i] == 49) {
  //       group[confSectionNumber].smiID[atoi(tmpNumber)] |= 1 << i - 1;
  //       syslog(LOG_DEBUG, "D Group[%d] SMI[%d] Count:%2d Value:%5d Result:%5d", confSectionNumber, atoi(tmpNumber), i, 1 << i - 1, group[confSectionNumber].smiID[atoi(tmpNumber)]);
  //     }
  //   }
  //   syslog(LOG_DEBUG, "D %3d: group%02d.%s:%s = %u", lineCnt, confSectionNumber, tmpName, tmpNumber, group[confSectionNumber].smiID[atoi(tmpNumber)]);
  // }
  else if (strncmp(tmpName, "driveID", SECT_MAX_CHAR) == 0) {
    /*
     * driveID numbering is 0-based in configuration and internally.
     *
     * Each driveID mask represents 16 global drive numbers:
     *   driveID:0 -> driveID[0] -> drives  0..15
     *   driveID:1 -> driveID[1] -> drives 16..31
     *
     * Number of masks:
     *   MAX_DRIVES / DRIVES_PER_SMI_PORT
     *
     * The actual SMI bus is configured separately via drive[].bus.
     *
     * Binary masks contain at most 16 digits (0 or 1).
     * The leftmost digit is the most significant bit.
     */
    if (tmpNumber == NULL) {
      syslog(LOG_WARNING,
             "W %3d: missing driveID index", lineCnt);
      return EXIT_FAILURE;
    }

    char *endptr;
    errno = 0;
    long maskIndex = strtol(tmpNumber, &endptr, 10);

    if (errno != 0 || endptr == tmpNumber ||
        *endptr != '\0' ||
        maskIndex < 0 ||
        maskIndex >= MAX_DRIVES / DRIVES_PER_SMI_PORT) {
      syslog(LOG_WARNING,
             "W %3d: invalid driveID index '%s'",
             lineCnt, tmpNumber);
      return EXIT_FAILURE;
    }

    const char *bits = value;

    while (*bits == ' ' || *bits == '\t')
      bits++;

    size_t bitLength = strspn(bits, "01");
    const char *tail = bits + bitLength;

    while (*tail == ' ' || *tail == '\t' || *tail == '\r')
      tail++;

    if (bitLength == 0 ||
        bitLength > DRIVES_PER_SMI_PORT ||
        *tail != '\0') {
      syslog(LOG_WARNING,
             "W %3d: invalid driveID mask", lineCnt);
      return EXIT_FAILURE;
    }

    unsigned int mask = 0;
    size_t bit;

    for (bit = 0; bit < bitLength; bit++) {
      mask = (mask << 1) | (unsigned int)(bits[bit] - '0');
    }

    group[confSectionNumber].driveID[maskIndex] = mask;

    syslog(LOG_DEBUG,
           "D %3d: group%02d.%s:%s = %u",
           lineCnt, confSectionNumber,
           tmpName, tmpNumber, mask);
  }
  else {
    syslog(LOG_NOTICE, "N %3d: unknown group item \'%s\'", lineCnt, tmpName);
    return(EXIT_FAILURE);
  }
  return(EXIT_SUCCESS);
};
