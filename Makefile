CFLAGS   = -O3 -ffast-math -flto -fno-common -fno-math-errno -fomit-frame-pointer -funroll-loops \
           -Wall -Wconversion -Wextra -Wno-deprecated-declarations -Wpedantic -Wshadow -Wundef \
           -MMD -MP

LDLIBS   = -lm

TARGETS  = benchmark music-spectrum
SRCS     = $(wildcard *.c)
DEPS     = $(SRCS:.c=.d)

music-spectrum: LDLIBS += -lasound -lws2811

.PHONY: all clean pretty test

all: $(TARGETS)

benchmark:      benchmark.o 12tet.o vqsdft.o
music-spectrum: music-spectrum.o 12tet.o input-alsa.o vqsdft.o

TESTS = test-double test-float
TEST_CFLAGS = $(filter-out -MMD -MP,$(CFLAGS))

test: $(TESTS)
	./test-double && ./test-float

test-double: test.c vqsdft.c 12tet.c vqsdft.h 12tet.h spectrum-config.h
	$(CC) $(TEST_CFLAGS) -o $@ $(filter %.c,$^) $(LDLIBS)

test-float: test.c vqsdft.c 12tet.c vqsdft.h 12tet.h spectrum-config.h
	$(CC) $(TEST_CFLAGS) -DVQSDFT_FLOAT -o $@ $(filter %.c,$^) $(LDLIBS)

pretty:
	clang-format -i --sort-includes *.[ch]

clean:
	rm -f *.d *.o $(TARGETS) $(TESTS)

-include $(DEPS)
