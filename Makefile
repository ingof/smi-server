# Makefile

## You can use CC CFLAGS LD LDFLAGS CXX CXXFLAGS AR RANLIB READELF STRIP after include env.mak
include /env.mak
CFLAGS += -Isource/mqtt

#EXEC= monitor/smi-monitor monitor/smi-serial.o monitor/swb-serial.o
#OBJS= monitor/smi-monitor.o monitor/smi-serial.o monitor/swb-serial.o


EXEC= source/smi-server
OBJS= source/smi-server.o \
      source/smi-mqtt.o \
      source/mqtt/mqtt.o \
      source/mqtt/mqtt_pal.o

all: $(EXEC)

$(EXEC): $(OBJS)
	$(CC) $(CFLAGS) $(OBJS) -o $@ $(LDFLAGS)

install: $(EXEC)
	mkdir -p $(DESTDIR)/usr/bin/
	install $< $(DESTDIR)/usr/bin/

clean:
	rm -rf *.o $(EXEC)
