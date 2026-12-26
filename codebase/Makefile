CC = gcc
CFLAGS ?= -std=c11 -O2

program := dma-sim
objects := main.o config.o queue.o memory.o metrics.o bus.o dma.o cpu.o output.o
tests := tests/queue_test tests/memory_test tests/bus_test tests/cpu_test tests/metrics_test
timing_tests := tests/memory_test_4 tests/memory_test_16
test_objects := $(addsuffix .o,$(tests) tests/sleep_probe)
dependencies := $(objects:.o=.d) $(test_objects:.o=.d)

.PHONY: all test clean

all: $(program)

$(program): $(objects)
	$(CC) $(LDFLAGS) -pthread -o $@ $(objects) $(LDLIBS)

%.o: %.c
	$(CC) $(CPPFLAGS) $(CFLAGS) -Wall -Wextra -pthread -MMD -MP -c -o $@ $<

tests/queue_test: tests/queue_test.o queue.o
	$(CC) $(LDFLAGS) -o $@ $^ $(LDLIBS)

tests/memory_test: tests/memory_test.o memory.o
	$(CC) $(LDFLAGS) -o $@ $^ $(LDLIBS)

tests/metrics_test: tests/metrics_test.o metrics.o memory.o
	$(CC) $(LDFLAGS) -o $@ $^ $(LDLIBS)

# Optional clock diagnostics, kept out of the simulator and make test.
tests/sleep_probe: tests/sleep_probe.o $(objects)
	$(CC) $(LDFLAGS) -pthread -Wl,--wrap=clock_nanosleep,--wrap=metrics_complete \
	    -Wl,--wrap=bus_delay,--wrap=metrics_summarize -o $@ $^ $(LDLIBS)

tests/cpu_test: tests/cpu_test.o cpu.o memory.o metrics.o queue.o
	$(CC) $(LDFLAGS) -o $@ $^ $(LDLIBS)

tests/bus_test: tests/bus_test.o bus.o dma.o cpu.o memory.o metrics.o queue.o
	$(CC) $(LDFLAGS) -pthread -Wl,--wrap=pthread_cond_wait,--wrap=pthread_cond_timedwait \
	    -Wl,--wrap=clock_nanosleep,--wrap=realloc \
	    -o $@ $^ $(LDLIBS)

# Exercise other bus widths with unequal waits, without replacing memory.o.
$(timing_tests): tests/memory_test_%: tests/memory_test.c memory.c memory.h params.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -Wall -Wextra -UBUS_WIDTH_BYTES -DBUS_WIDTH_BYTES=$* \
	    -USEGMENT_0_WAIT_STATES -DSEGMENT_0_WAIT_STATES=0 \
	    -USEGMENT_1_WAIT_STATES -DSEGMENT_1_WAIT_STATES=12 \
	    $(LDFLAGS) -o $@ tests/memory_test.c memory.c $(LDLIBS)

test: $(program) $(tests) $(timing_tests)
	$(SHELL) tests/cli.sh ./$(program)
	./tests/queue_test
	./tests/memory_test
	./tests/memory_test_4
	./tests/memory_test_16
	./tests/cpu_test
	./tests/metrics_test
	timeout 10 ./tests/bus_test
	timeout 5 ./$(program) -n 8 -D 2 -q 1 -t 1 -S 0

clean:
	$(RM) $(program) $(tests) $(timing_tests) tests/sleep_probe $(objects) $(test_objects) $(dependencies)

-include $(dependencies)
