# Mindset graphics library and demo, only built with CONFIG_HW_MINDSET
BASEDIR=..

include $(BASEDIR)/Makefile-rules

###############################################################################

PRGS = mgdemo
MGLIB = mglib.o mgint.o

all: $(PRGS)

mgdemo: mgdemo.o $(MGLIB)
	$(LD) $(LDFLAGS) -o $@ $^ $(LDLIBS)

mgdemo.o mglib.o: mglib.h

install: $(PRGS)
	$(INSTALL) $(PRGS) $(DESTDIR)/bin

clean:
	$(RM) $(PRGS) *.o
