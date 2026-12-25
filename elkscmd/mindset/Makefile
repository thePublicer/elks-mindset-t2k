# Mindset graphics library, sound and demos, only built with CONFIG_HW_MINDSET
BASEDIR=..

include $(BASEDIR)/Makefile-rules

###############################################################################

PRGS = mgdemo meteors msound
MGLIB = mglib.o mgint.o

all: $(PRGS)

mgdemo: mgdemo.o $(MGLIB)
	$(LD) $(LDFLAGS) -o $@ $^ $(LDLIBS)

meteors: meteors.o mgsprite.o mgjoy.o $(MGLIB)
	$(LD) $(LDFLAGS) -o $@ $^ $(LDLIBS)

msound: msound.o
	$(LD) $(LDFLAGS) -o $@ $^ $(LDLIBS)

mgdemo.o meteors.o mglib.o mgsprite.o mgjoy.o: mglib.h
mglib.o mgsprite.o: mgcp.h

install: $(PRGS)
	$(INSTALL) $(PRGS) $(DESTDIR)/bin

clean:
	$(RM) $(PRGS) *.o
