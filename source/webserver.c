#include <stdio.h>			/* Standard input/output definitions */
#include <string.h>			/* String function definitions */
#include <unistd.h>			/* UNIX standard function definitions */
#include <fcntl.h>			/* File control definitions */
#include <errno.h>			/* Error number definitions */
#include <termios.h>		/* POSIX terminal control definitions */
#include <stdlib.h>			/* converting functions */
#include <sys/ioctl.h>		/* ioctl() */
#include <sys/types.h>		/* ?? */
#include <sys/stat.h>		/* ?? */
#include <sys/time.h>		/* ?? */
#include <linux/serial.h>	/* custom divisor */

#include "typesdef.h"       /* type definitions and include of global configuration */
#include "webserver.h"
#include "smi-server.h"	    /* own funcions */
#include "ownfunctions.h"

/* web server */
#include <netinet/in.h>

/* web client */
#include <sys/socket.h>
#include <netdb.h>

// socklen_t clientAddrLen;
//char* remoteIp="";
char remoteIP[INET6_ADDRSTRLEN];
int remotePort;

// TODO use syslog for logs

int setNonblocking(int fd) {
    int flags;
        /* If they have O_NONBLOCK, use the Posix way to do it */
    #if defined(O_NONBLOCK)
        /* Fixme: O_NONBLOCK is defined but broken on SunOS 4.1.x and AIX 3.2.5. */
        if (-1 == (flags = fcntl(fd, F_GETFL, 0)))
            flags = 0;
        return fcntl(fd, F_SETFL, flags | O_NONBLOCK);
    #else
        /* Otherwise, use the old way of doing it */
        flags = 1;
        return ioctl(fd, FIOBIO, &flags);
    #endif
}


/* for webserver */
// int new_socket;
// socklen_t clientaddrlen;
// int bufsize = 1024;
// unsigned char *bufferHTTP = malloc(bufsize);
// struct sockaddr_in clientaddress;
// int tmpListen;


int closeWebserver(int socket) {
    return close(socket);
}

int initWebserver(int port) {
    /*
     * A DSM package update may start the new daemon before the previous
     * instance has released the listening port. Retry EADDRINUSE for up to
     * 45 seconds; do not silently continue with a socket that failed bind().
     */
    enum { BIND_RETRY_SECONDS = 3, BIND_MAX_WAIT_SECONDS = 45 };
    int webSocket;
    int optval = 1;
    int waited = 0;
    struct sockaddr_in address;

    webSocket = socket(AF_INET, SOCK_STREAM, 0);
    if (webSocket < 0) {
        syslog(LOG_ERR, "E Webserver socket creation failed: %s", strerror(errno));
        return -1;
    }

    /* Must be set before bind(), not after listen(). */
    if (setsockopt(webSocket, SOL_SOCKET, SO_REUSEADDR,
                   &optval, sizeof(optval)) < 0) {
        syslog(LOG_ERR, "E Webserver SO_REUSEADDR failed: %s", strerror(errno));
        close(webSocket);
        return -1;
    }

    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = INADDR_ANY;
    address.sin_port = htons(port);

    for (;;) {
        if (bind(webSocket, (struct sockaddr *)&address,
                 sizeof(address)) == 0) {
            break;
        }

        int saved_errno = errno;
        if (saved_errno != EADDRINUSE || waited >= BIND_MAX_WAIT_SECONDS) {
            syslog(LOG_ERR, "E Webserver cannot bind port %d after %d seconds: %s",
                   port, waited, strerror(saved_errno));
            close(webSocket);
            return -1;
        }

        syslog(LOG_WARNING,
               "W Webserver port %d occupied; retrying in %d seconds (%d/%d s)",
               port, BIND_RETRY_SECONDS, waited, BIND_MAX_WAIT_SECONDS);
        sleep(BIND_RETRY_SECONDS);
        waited += BIND_RETRY_SECONDS;
    }

    if (listen(webSocket, 10) < 0) {
        syslog(LOG_ERR, "E Webserver listen on port %d failed: %s",
               port, strerror(errno));
        close(webSocket);
        return -1;
    }

    if (setNonblocking(webSocket) < 0) {
        syslog(LOG_ERR, "E Webserver nonblocking setup failed: %s",
               strerror(errno));
        close(webSocket);
        return -1;
    }

    syslog(LOG_INFO, "I Webserver listening on port %d (waited %d seconds)",
           port, waited);
    return webSocket;
}

void handleWebserver(int socket) {
    int newSocket;
    socklen_t clientAddrLen;
	  int bufSize = 1024;
	  struct sockaddr_in clientAddress;
    int loop;

    struct sockaddr_storage tmpAddr;
    socklen_t tmpLen;
    tmpLen = sizeof(tmpAddr);


    clientAddrLen = sizeof( (struct sockaddr_in *) &clientAddress);

//    if ((newSocket = accept(socket, (struct sockaddr_in *) &clientAddress, &clientAddrLen)) < 0) {
    if ((newSocket = accept(socket, (struct sockaddr *) &tmpAddr, &tmpLen)) < 0) {
        if (errno == EAGAIN) { // no data available
        } else {
            syslog(LOG_NOTICE, "N webserver accept %d / (%s)", newSocket, inet_ntoa(clientAddress.sin_addr));
            exit(1);
        }
    } else { // data available

        // get remote IP and Port
        if (tmpAddr.ss_family == AF_INET) {
            struct sockaddr_in *s = (struct sockaddr_in *)&tmpAddr;
            remotePort = ntohs(s->sin_port);
            inet_ntop(AF_INET, &s->sin_addr, remoteIP, sizeof remoteIP);
        } else { // AF_INET6
            struct sockaddr_in6 *s = (struct sockaddr_in6 *)&tmpAddr;
            remotePort = ntohs(s->sin6_port);
            inet_ntop(AF_INET6, &s->sin6_addr, remoteIP, sizeof remoteIP);
        }


        if (newSocket <= 0){
            syslog(LOG_DEBUG, "D webserver connected (%s:%d)", remoteIP, remotePort);
        }
        /* receive header */
        unsigned char *bufferHTTP = calloc(bufSize,sizeof(char));
        if (bufferHTTP == NULL) {
            syslog(LOG_ERR, "E webserver: memory allocation failed");
            close(newSocket);
            return;
        }
        // memset(bufferHTTP, 0, bufsize);
        // fill_n(bufferHTTP, 0, bufsize);
        // for (loop=0;loop<bufSize;loop++) {
        //     bufferHTTP[loop]=0;
        // }

        ssize_t receivedBytes = recv(newSocket, bufferHTTP, bufSize - 1, 0);

        if (receivedBytes <= 0) {
            if (receivedBytes < 0) {
                syslog(LOG_WARNING, "W webserver recv failed (errno=%d)", errno);
            }
            free(bufferHTTP);
            close(newSocket);
            return;
        }

        bufferHTTP[receivedBytes] = '\0';

        /* Read-only JSON for the compact browser UI; no motor commands. */
        if (strncmp((char *)bufferHTTP, "GET /SmiStatus ", 15) == 0) {
            char json[1024];
            char header[256];
            size_t used = 0;
            int k, n;
            n = snprintf(json, sizeof(json), "{\"positions\":[");
            if (n > 0) used = (size_t)n;
            for (k = 0; k < MAX_DRIVES && used < sizeof(json); ++k) {
                if (drive[k].id >= 0 && drive[k].name[0]) {
                    n = snprintf(json + used, sizeof(json) - used,
                                 "%s%d", k ? "," : "",
                                 (int)((drive[k].actualPos / 655.35) + 0.5));
                } else {
                    n = snprintf(json + used, sizeof(json) - used,
                                 "%snull", k ? "," : "");
                }
                if (n < 0 || (size_t)n >= sizeof(json) - used) break;
                used += (size_t)n;
            }
            if (used + 3 < sizeof(json)) {
                strcpy(json + used, "]}");
                n = snprintf(header, sizeof(header),
                    "HTTP/1.1 200 OK\r\n"
                    "Content-Type: application/json; charset=utf-8\r\n"
                    "Cache-Control: no-store\r\n"
                    "Connection: close\r\n"
                    "Content-Length: %u\r\n\r\n", (unsigned)strlen(json));
                if (n > 0 && (size_t)n < sizeof(header)) {
                    write(newSocket, header, (size_t)n);
                    write(newSocket, json, strlen(json));
                }
            }
            free(bufferHTTP);
            close(newSocket);
            return;
        }
        // logBufferAscii(bufferHTTP,bufSize);
        if (getPostData(bufferHTTP, (int)receivedBytes, 0)!=0) {
            syslog(LOG_DEBUG, "D does not contain control data (%s:%d)", remoteIP, remotePort);
        }
        free(bufferHTTP);

        // TODO: move string generation to smi-server.c or smi-serial.c ???!!!

        /* Keep form buffers on the heap: MAX_GROUPS may be sparsely populated. */
        char (*ctrlBuff)[2048] = calloc(MAX_DRIVES + MAX_GROUPS, sizeof(*ctrlBuff));
        if (ctrlBuff == NULL) {
          syslog(LOG_ERR, "E webserver: form allocation failed");
          close(newSocket);
          return;
        }
        char ctrlTmpStr[256];
        int ctrlCount = 0;
        /* Mixed web display order: indices 0..MAX_DRIVES-1 refer to drives,
         * remaining indices to groups. Control IDs are never modified.
         * Unconfigured displayOrder values follow explicitly ordered entries;
         * they retain the historical drive-then-group order.
         */
        int webOrder[MAX_DRIVES + MAX_GROUPS];
        int i, j, current;
        unsigned int currentOrder, previousOrder;
        for (i = 0; i < MAX_DRIVES + MAX_GROUPS; ++i)
          webOrder[i] = i;
        for (i = 1; i < MAX_DRIVES + MAX_GROUPS; ++i) {
          current = webOrder[i];
          currentOrder = (current < MAX_DRIVES)
            ? drive[current].displayOrder
            : group[current - MAX_DRIVES].displayOrder;
          j = i;
          while (j > 0) {
            int previous = webOrder[j-1];
            previousOrder = (previous < MAX_DRIVES)
              ? drive[previous].displayOrder
              : group[previous - MAX_DRIVES].displayOrder;
            if (previousOrder <= currentOrder) break;
            webOrder[j] = previous;
            --j;
          }
          webOrder[j] = current;
        }
        for (i = 0; i < MAX_DRIVES + MAX_GROUPS; ++i) {
          if (webOrder[i] < MAX_DRIVES) {
            loop = webOrder[i];
          if ((drive[loop].id != -1) && (drive[loop].name[0] != 0)) {
            strcpy(ctrlBuff[ctrlCount], "<form action=\"/SmiControl\" method=\"post\">\r\n");
            /* 20 illustrated 5% positions from 5..100, plus fully open at 0.
             * The blind covers the window from 0..90%; at 95% ventilation
             * slits are half closed, and at 100% they disappear.
             */
            int shutterStep = (int)((drive[loop].actualPos / 655.35 + 2.5) / 5.0) * 5;
            if (shutterStep < 0) shutterStep = 0;
            if (shutterStep > 100) shutterStep = 100;
            double curtainHeight = 24.0 * ((shutterStep < 90) ? shutterStep : 90) / 90.0;
            double slitWidth = (shutterStep <= 90) ? 1.3 : ((shutterStep == 95) ? 0.65 : 0.0);
            snprintf(ctrlTmpStr, sizeof(ctrlTmpStr),
                     "<svg class=\\"shutter\\" viewBox=\\"0 0 24 28\\" width=\\"24\\" height=\\"28\\" aria-label=\\"Rollladen\\">"
                     "<rect x=\\"1\\" y=\\"1\\" width=\\"22\\" height=\\"26\\" fill=\\"#cde9f5\\"/>"
                     "<clipPath id=\\"clip-%d\\"><rect id=\\"shade-%d\\" x=\\"2\\" y=\\"2\\" width=\\"20\\" height=\\"%.2f\\"/></clipPath>"
                     "<g clip-path=\\"url(#clip-%d)\\"><rect x=\\"2\\" y=\\"2\\" width=\\"20\\" height=\\"24\\" fill=\\"#87919d\\"/>"
                     "<path id=\\"vents-%d\\" d=\\"M2 5H22 M2 9H22 M2 13H22 M2 17H22 M2 21H22 M2 25H22\\" stroke=\\"#d7f0f8\\" stroke-width=\\"%.2f\\"/></g>"
                     "<rect x=\\"1\\" y=\\"1\\" width=\\"22\\" height=\\"26\\" fill=\\"none\\" stroke=\\"#667\\"/></svg> ",
                     loop, loop, curtainHeight, loop, loop, slitWidth);
            strcat(ctrlBuff[ctrlCount], ctrlTmpStr);
            sprintf(ctrlTmpStr, "<input type=\"hidden\" name=\"id\" value=\"%d\">\r\n", loop);
            strcat(ctrlBuff[ctrlCount], ctrlTmpStr);
            // strcat(ctrlBuff[ctrlCount], "<input type=\"hidden\" name=\"grp\" value=\"-1\">\r\n");
            strcat(ctrlBuff[ctrlCount], "<button type=\"submit\" name=\"cmd\" value=\"1\">&uArr;</button>\r\n");
            strcat(ctrlBuff[ctrlCount], "<button type=\"submit\" name=\"cmd\" value=\"0\">&#9632;</button>\r\n");
            strcat(ctrlBuff[ctrlCount], "<button type=\"submit\" name=\"cmd\" value=\"2\">&dArr;</button>\r\n");
            strcat(ctrlBuff[ctrlCount], "<button type=\"submit\" name=\"cmd\" value=\"3\">&#x1F31E;</button>\r\n");
            strcat(ctrlBuff[ctrlCount], "<button type=\"submit\" name=\"cmd\" value=\"4\">&#x1F453;</button>\r\n");
            snprintf(ctrlTmpStr, sizeof(ctrlTmpStr), "&nbsp;<span class=\"position\"><span id=\"pos-%d\">%d</span>%%</span>&nbsp; %s\r\n", loop, (int)(( drive[loop].actualPos / 655.35)+0.5), drive[loop].name);
            strcat(ctrlBuff[ctrlCount], ctrlTmpStr);
            strcat(ctrlBuff[ctrlCount], "</form>\r\n");
            ctrlCount ++;
          }
          } else {
            loop = webOrder[i] - MAX_DRIVES;
          if (group[loop].name[0] == '\0') continue;
          // if ((group[loop].smiID[0] > 0) & (group[loop].smiID[1] > 0)) {
          // if (true) {
            strcpy(ctrlBuff[ctrlCount], "<form action=\"/SmiControl\" method=\"post\">\r\n");
            strcat(ctrlBuff[ctrlCount], "<svg class=\"shutter shutter-group\" viewBox=\"0 0 24 28\" width=\"24\" height=\"28\" aria-label=\"Gruppe, keine Einzelposition\"><rect x=\"1\" y=\"1\" width=\"22\" height=\"26\" fill=\"#e8e8e8\" stroke=\"#999\" stroke-dasharray=\"2 2\"/><path d=\"M5 8H19 M5 14H19 M5 20H19\" stroke=\"#b0b0b0\" stroke-width=\"2\"/></svg> ");
            sprintf(ctrlTmpStr, "<input type=\"hidden\" name=\"grp\" value=\"%d\">\r\n", loop);
            strcat(ctrlBuff[ctrlCount], ctrlTmpStr);
            // strcat(ctrlBuff[ctrlCount], "<input type=\"hidden\" name=\"grp\" value=\"-1\">\r\n");
            strcat(ctrlBuff[ctrlCount], "<button type=\"submit\" name=\"cmd\" value=\"1\">&uArr;</button>\r\n");
            strcat(ctrlBuff[ctrlCount], "<button type=\"submit\" name=\"cmd\" value=\"0\">&#9632;</button>\r\n");
            strcat(ctrlBuff[ctrlCount], "<button type=\"submit\" name=\"cmd\" value=\"2\">&dArr;</button>\r\n");
            strcat(ctrlBuff[ctrlCount], "<button type=\"submit\" name=\"cmd\" value=\"3\">&#x1F31E;</button>\r\n");
            strcat(ctrlBuff[ctrlCount], "<button type=\"submit\" name=\"cmd\" value=\"4\">&#x1F453;</button>\r\n");
            snprintf(ctrlTmpStr, sizeof(ctrlTmpStr), "&nbsp;<span class=\"position\">...%%</span>&nbsp; %s\r\n", group[loop].name);
            strcat(ctrlBuff[ctrlCount], ctrlTmpStr);
            strcat(ctrlBuff[ctrlCount], "</form>\r\n");
            ctrlCount ++;
          // }
          }
        }
        int writtenBytes=0;
        /* send response */
        writtenBytes += (write(newSocket, "HTTP/1.1 200 OK\r\n", 17));
        writtenBytes += (write(newSocket, "Content-Type: text/html; charset=utf-8\r\nConnection: close\r\nCache-Control: no-store\r\n\r\n", strlen("Content-Type: text/html; charset=utf-8\r\nConnection: close\r\nCache-Control: no-store\r\n\r\n")));
        /* end of Header, start of html data */
        writtenBytes += (write(newSocket, "<!DOCTYPE html>\r\n",17));
        writtenBytes += (write(newSocket, "<html lang=\"de\">\r\n", 18));
        writtenBytes += (write(newSocket, "<head><meta charset=\"utf-8\"/>", 29));
        writtenBytes += (write(newSocket, "<title>SMI-Server</title><meta name=\"viewport\" content=\"width=device-width,initial-scale=1\"><style>form{margin:0 0 3px 0;white-space:nowrap}button{height:28px;vertical-align:middle}.shutter{vertical-align:middle;margin-right:4px}.position{display:inline-block;width:4ch;text-align:right;font-variant-numeric:tabular-nums}@media(max-width:600px){html{-webkit-text-size-adjust:100%;text-size-adjust:100%}body{zoom:0.640}}</style></head>\r\n", strlen("<title>SMI-Server</title><meta name=\"viewport\" content=\"width=device-width,initial-scale=1\"><style>form{margin:0 0 3px 0;white-space:nowrap}button{height:28px;vertical-align:middle}.shutter{vertical-align:middle;margin-right:4px}.position{display:inline-block;width:4ch;text-align:right;font-variant-numeric:tabular-nums}@media(max-width:600px){html{-webkit-text-size-adjust:100%;text-size-adjust:100%}body{zoom:0.640}}</style></head>\r\n")));

        writtenBytes += (write(newSocket, " <body>\r\n",9));
        /* One SVG pattern is shared by every shutter symbol. */
        const char *slatDefs = "<svg width=\"0\" height=\"0\" aria-hidden=\"true\" style=\"position:absolute\"><defs><pattern id=\"slats\" width=\"20\" height=\"3\" patternUnits=\"userSpaceOnUse\"><rect width=\"20\" height=\"3\" fill=\"#87919d\"/><path d=\"M0 2.5H20\" stroke=\"#5b6673\" stroke-width=\".6\"/></pattern></defs></svg>\r\n";
        writtenBytes += write(newSocket, slatDefs, strlen(slatDefs));
        writtenBytes += (write(newSocket, "  <h1>SMI Control</h1>\r\n",22));
        for (loop = 0; loop < ctrlCount; loop ++) {
          writtenBytes += (write(newSocket, ctrlBuff[loop], (strlen(ctrlBuff[loop]))));
        }

        const char *statusScript = "<script>(function(){function draw(i,v){const step=Math.round(Math.max(0,Math.min(100,v))/5)*5;const shade=document.getElementById('shade-'+i);if(shade)shade.setAttribute('height',(24*Math.min(step,90)/90).toFixed(2));const vents=document.getElementById('vents-'+i);if(vents)vents.setAttribute('stroke-width',step<=90?1.3:step===95?0.65:0);}async function poll(){try{const r=await fetch('/SmiStatus',{cache:'no-store'});if(!r.ok)return;const d=await r.json();d.positions.forEach((v,i)=>{if(v===null)return;const p=document.getElementById('pos-'+i);if(p)p.textContent=v;draw(i,v);});}catch(e){}}setInterval(poll,1500);poll();})();</script>\\r\\n";
        writtenBytes += write(newSocket, statusScript, strlen(statusScript));
        writtenBytes += (write(newSocket, " </body>\r\n",10));
        writtenBytes += (write(newSocket, "</html>\r\n",9));
        free(ctrlBuff);

        // syslog(LOG_DEBUG, "WEBSERVER: Bytes: %d - written: %d = header: %d", ctrlLength, writtenBytes, (ctrlLength - writtenBytes) );



/* TODO: in PHP post-data will be send only after
        receiving the 200-OK-Header. Add or use the second buffer only!
        */
        // /* receive posted data */
        // memset(bufferHTTP, 0, bufsize);
        // recv(new_socket, bufferHTTP, bufsize, 0);
        // printf("%s*ENDE*\n", bufferHTTP);
        // printBuffer(bufferHTTP,bufsize);
        // fflush(stdout);
        /* close this socket */
        close(newSocket);
    }
}

int getPostData(unsigned char *buffer, int size, int count) {
  int smiCmd;
  int smiId;
  int smiGrp;
  struct timeval tmpTime;
  char *token;
	char *tokenName;
	char *tokenValue;
	// char *word="\r\n\r\n";
  char *word0="SmiControl?";
  char *word1="GET /SmiControl?";
  char *word="GET";
  char *word2="POST";
  char *word4="POST /SmiControl";
  char *word3="\r\n\r\n";
	char *postStart = NULL;

  // TODO: check header
  /* clear old values */
  command[0].id = -1;
  command[0].group = -1;
  command[0].command = -1;
  command[0].degree = -1;
  command[0].position = -1;

    // // display header
    // syslog(LOG_DEBUG,"D Header:--------------------------------------------\n%s\n-------------------------------------------------------------------------------------------------------------", buffer);

    // GET request
    if (strstr((char*) buffer,word)) {
      if (strstr((char*) buffer,word1) == NULL) {
        return EXIT_FAILURE;
      }
      /* find start of header */
      postStart = strstr((char*) buffer,word)+6;
      token=strsep(&postStart,"?");
      /* extract first posted data pair */
      tokenName=strsep(&token,"=");
      tokenValue=strsep(&token," =");
      if ((tokenName != NULL) && (tokenValue != NULL)) {
        // syslog(LOG_DEBUG," DEBUG: .GET-Request Name=\"%s\" Value=\"%s\"", tokenName, tokenValue);
        extractData(tokenName, tokenValue);
      }
    }

    // POST request
    if (strstr((char*) buffer,word2)) {
      if (strstr((char*) buffer,word4) == NULL) {
        return EXIT_FAILURE;
      }
      /* find start of Data */
      // syslog(LOG_DEBUG, "Token= %s\r\nName=%s\r\nValue=%s", token, tokenName, tokenValue);
      postStart = strstr((char*) buffer,word3);
       if (postStart == NULL) {
         return EXIT_FAILURE;
       }
       postStart += 2;
      token=strsep(&postStart,"\n");
      // syslog(LOG_DEBUG, "Token= %s\r\nName=%s\r\nValue=%s", token, tokenName, tokenValue);
      /* extract first posted data pair */
      tokenName=strsep(&token,"=");
      tokenValue=strsep(&token," =");
      // syslog(LOG_DEBUG, "Token= %s", &token);
      if ((tokenName != NULL) && (tokenValue != NULL)) {
        // syslog(LOG_DEBUG, " extract P  ID:%02d GR:%02d CM:%02d", command[0].id, command[0].group, command[0].command);
        // syslog(LOG_DEBUG," DEBUG: POST-Request Name=\"%s\" Value=\"%s\"", tokenName, tokenValue);
        extractData(tokenName, tokenValue);
      }
    }

    if (postStart == NULL) {
      return EXIT_FAILURE;
    }

    /* extract each posted data pair */
    while ((token=strsep(&postStart,"&")) != NULL) {
      tokenName=strsep(&token,"=");
      tokenValue=strsep(&token," =");
      if ((tokenName != NULL) && (tokenValue != NULL)) {
        // syslog(LOG_DEBUG," DEBUG: ....-Request Name=\"%s\" Value=\"%s\"", tokenName, tokenValue);
        extractData(tokenName, tokenValue);
      }
    }
  gettimeofday( &tmpTime, (struct timezone *) 0 );
  syslog(LOG_INFO, "I  %03d WEB:  <- \e[36m%s:%d ID:%02d GR:%02d CM:%02d DG:%d PO:%d\e[1m\e[0m", (tmpTime.tv_usec/1000), remoteIP, remotePort, command[0].id, command[0].group, command[0].command, command[0].degree, command[0].position);
	return EXIT_SUCCESS;
}

void extractData(char *name, char *value) {
  if (strncmp(name, "cmd", 3) == 0) {
    command[0].command=atoi(value);
    // stop drive
    if (strncmp(value, "stop", 4) == 0) {
      command[0].command = 0;
    }
    // direction up
    if (strncmp(value, "auf", 3) == 0) {
      command[0].command = 1;
    }
    if (strncmp(value, "hoch", 4) == 0) {
      command[0].command = 1;
    }
    if (strncmp(value, "up", 2) == 0) {
      command[0].command = 1;
    }
    // direction down
    if (strncmp(value, "ab", 2) == 0) {
      command[0].command = 2;
    }
    if (strncmp(value, "runter", 6) == 0) {
      command[0].command = 2;
    }
    if (strncmp(value, "down", 4) == 0) {
      command[0].command = 2;
    }
    // position commands
    if (strncmp(value, "pos1", 4) == 0) {
      command[0].command = 3;
    }
    if (strncmp(value, "sun", 3) == 0) {
      command[0].command = 3;
    }
    if (strncmp(value, "sonne", 5) == 0) {
      command[0].command = 3;
    }
    if (strncmp(value, "pos2", 4) == 0) {
      command[0].command = 4;
    }
    if (strncmp(value, "eye", 3) == 0) {
      command[0].command = 4;
    }
    if (strncmp(value, "auge", 4) == 0) {
      command[0].command = 4;
    }
    if (strncmp(value, "getpos", 6) == 0) {
      command[0].command = 5;
    }

    // check and correct data
    if (command[0].command > 5) command[0].command = 0;
    if (command[0].command < 0) command[0].command = 0;
    // return;
  }
  if (strcmp(name,"id") == 0) {
    command[0].id=atoi(value);
    // check and correct data
    if (command[0].id > 31) command[0].id = -1;
    if (command[0].id < 0) command[0].id = -1;
    // return;
  }
  if (strcmp(name,"grp")==0) {
    command[0].group=atoi(value);
    // check and correct data
    command[0].group &=0x7fff;
    if (command[0].group < 0) command[0].group=-1;
    // return;
  }
  if (strcmp(name,"deg")==0) {
    command[0].degree=atoi(value);
    // check and correct data
    //command[0].degree &=0x01ff;
    if (command[0].degree > 511) command[0].degree=-1;
    if (command[0].degree < 1) command[0].degree=-1;
    // return;
  }
  if (strcmp(name,"pos")==0) {
    command[0].position=atoi(value);
    // check and correct data
    //command[0].position &=0xffff;
    if (command[0].position > 65535) command[0].position=-1;
    if (command[0].position < 0) command[0].position=-1;
    // return;
  }
   //syslog(LOG_DEBUG, " status: ID=%02d GR=%02d CM=%02d DG=%d PS=%d", command[0].id, command[0].group, command[0].command, command[0].degree, command[0].position);
}

int sendGetRequest(char * host, int port, char * url) {
  // TODO freeze after DEBUG: Error Connecting
  int responseCode = 0;
  char request[1000];
  struct timeval tmpTime;
  struct hostent *server;
  struct sockaddr_in serveraddr;
  int tcpSocket = socket(AF_INET, SOCK_STREAM, 0);

  if (tcpSocket < 0) {
    int saved_errno = errno;
    gettimeofday(&tmpTime, NULL);
    syslog(LOG_ERR, "E %03d TCP socket failed: %s",
           (tmpTime.tv_usec / 1000), strerror(saved_errno));
    return EXIT_FAILURE;
  }

  server = gethostbyname(host);
  if (server == NULL) {
    gettimeofday(&tmpTime, NULL);
    syslog(LOG_ERR, "E %03d DNS lookup failed: host=%s",
           (tmpTime.tv_usec / 1000), host);
    close(tcpSocket);
    return EXIT_FAILURE;
  }

  bzero((char *) &serveraddr, sizeof(serveraddr));

  serveraddr.sin_family = AF_INET;
  bcopy((char *)server->h_addr,
        (char *)&serveraddr.sin_addr.s_addr, server->h_length);
  serveraddr.sin_port = htons(port);
    if (connect(tcpSocket, (struct sockaddr *) &serveraddr,
              sizeof(serveraddr)) < 0) {
    int saved_errno = errno;
    gettimeofday(&tmpTime, NULL);
    syslog(LOG_ERR, "E %03d TCP connect failed: %s:%d (%s)",
           (tmpTime.tv_usec / 1000),
           host, port, strerror(saved_errno));
    close(tcpSocket);
    return EXIT_FAILURE;
  }

  int requestLen = snprintf(request, sizeof(request),
                          "GET %s HTTP/1.1\r\nHost: %s\r\n\r\n",
                          url, host);

  if (requestLen < 0 || (size_t)requestLen >= sizeof(request)) {
    syslog(LOG_ERR, "E HTTP request too long: host=%s", host);
    close(tcpSocket);
    return EXIT_FAILURE;
  }

  if (send(tcpSocket, request, strlen(request), 0) < 0) {
    int saved_errno = errno;
    gettimeofday(&tmpTime, NULL);
    syslog(LOG_ERR, "E %03d TCP send failed: %s:%d (%s)",
           (tmpTime.tv_usec / 1000),
           host, port, strerror(saved_errno));
    close(tcpSocket);
    return EXIT_FAILURE;
  }

  ssize_t received;
  unsigned int httpMajor, httpMinor;

  received = recv(tcpSocket, request, sizeof(request) - 1, 0);

  if (received <= 0) {
    int saved_errno = errno;
    if (received < 0) {
      syslog(LOG_ERR, "E HTTP receive failed: %s:%d (%s)",
             host, port, strerror(saved_errno));
    } else {
      syslog(LOG_ERR, "E HTTP connection closed without response: %s:%d",
             host, port);
    }
    close(tcpSocket);
    return EXIT_FAILURE;
  }

  request[received] = '\0';

  if (sscanf(request, "HTTP/%u.%u %d",
             &httpMajor, &httpMinor, &responseCode) != 3 ||
      responseCode < 100 || responseCode > 599) {
    syslog(LOG_ERR, "E Invalid HTTP response: %s:%d",
           host, port);
    close(tcpSocket);
    return EXIT_FAILURE;
  }

  gettimeofday(&tmpTime, NULL);
  syslog(LOG_DEBUG, "D %03d Status='%d'",
         (tmpTime.tv_usec / 1000), responseCode);

  close(tcpSocket);
  return responseCode;
}

// next function...
