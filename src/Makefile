# build autoAP executable when user executes "make"
#
CFLAGS += -D_RUN_IN_PC_
autoAP: autoAP.o
#	$(CC) -luci autoAP.o -o autoAP
	$(CC) $(LDFLAGS) -luci autoAP.o -o autoAP

autoAP.o: autoAP.c
#	$(CC) -Wall -c autoAP.c
	$(CC) $(CFLAGS) -Wall -c autoAP.c

# remove object files and executable when user executes "make clean"
clean:
	rm *.o autoAP
