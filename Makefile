CC = clang
CFLAGS = -Wall -Wextra -Werror -std=c11 -pedantic

SRCS = src/main.c src/automaton.c src/display.c src/cyclic_tag.c src/stack_lang.c src/compiler.c src/gliders.c src/r110_compile.c
OBJS = $(SRCS:.c=.o)

TEST_SRCS = $(wildcard test/test_*.c)
TEST_BINS = $(TEST_SRCS:.c=)

all: rule110

rule110: $(OBJS)
	$(CC) $(CFLAGS) -o $@ $^

src/%.o: src/%.c
	$(CC) $(CFLAGS) -c -o $@ $<

test/test_rule: test/test_rule.c src/automaton.c
	$(CC) $(CFLAGS) -o $@ $^

test/test_step: test/test_step.c src/automaton.c
	$(CC) $(CFLAGS) -o $@ $^

test/test_display: test/test_display.c src/display.c src/automaton.c
	$(CC) $(CFLAGS) -o $@ $^

test/test_cyclic_tag: test/test_cyclic_tag.c src/cyclic_tag.c
	$(CC) $(CFLAGS) -o $@ $^

test/test_stack_lang: test/test_stack_lang.c src/stack_lang.c
	$(CC) $(CFLAGS) -o $@ $^

test/test_compiler: test/test_compiler.c src/compiler.c src/cyclic_tag.c src/stack_lang.c
	$(CC) $(CFLAGS) -o $@ $^

test/test_gliders: test/test_gliders.c src/gliders.c src/automaton.c src/compiler.c src/cyclic_tag.c src/stack_lang.c
	$(CC) $(CFLAGS) -o $@ $^

test/test_collisions: test/test_collisions.c src/automaton.c
	$(CC) $(CFLAGS) -o $@ $^

test/test_ebar_c2_crossing: test/test_ebar_c2_crossing.c src/automaton.c
	$(CC) $(CFLAGS) -O2 -o $@ $^

test/test_leader: test/test_leader.c src/automaton.c
	$(CC) $(CFLAGS) -o $@ $^

test/test_ossifier: test/test_ossifier.c src/automaton.c
	$(CC) $(CFLAGS) -O2 -o $@ $^

test/test_cts_step: test/test_cts_step.c src/automaton.c
	$(CC) $(CFLAGS) -O2 -o $@ $^

test/test_tracker: test/test_tracker.c src/automaton.c

test/test_multi_ossifier: test/test_multi_ossifier.c src/automaton.c
	$(CC) $(CFLAGS) -O2 -o $@ $^

test/test_r110_compute: test/test_r110_compute.c src/automaton.c
	$(CC) $(CFLAGS) -O2 -o $@ $^

test/test_periodic: test/test_periodic.c src/automaton.c
	$(CC) $(CFLAGS) -o $@ $^

test/test_leader_full: test/test_leader_full.c src/automaton.c
	$(CC) $(CFLAGS) -O2 -o $@ $^

test/test_martinez: test/test_martinez.c src/automaton.c
	$(CC) $(CFLAGS) -O2 -o $@ $^

test/test_cook_pipeline: test/test_cook_pipeline.c src/automaton.c
	$(CC) $(CFLAGS) -O2 -o $@ $^

test/test_martinez_compute: test/test_martinez_compute.c src/automaton.c
	$(CC) $(CFLAGS) -O2 -o $@ $^

test/test_programmable_r110: test/test_programmable_r110.c src/automaton.c
	$(CC) $(CFLAGS) -O2 -o $@ $^

test/test_cts_encode: test/test_cts_encode.c src/automaton.c
	$(CC) $(CFLAGS) -O2 -o $@ $^

test/test_compiled_r110: test/test_compiled_r110.c src/automaton.c
	$(CC) $(CFLAGS) -O2 -o $@ $^


test: $(TEST_BINS)
	@failed=0; \
	for t in $(TEST_BINS); do \
		echo "=== $$t ==="; \
		./$$t || failed=1; \
	done; \
	if [ $$failed -eq 1 ]; then exit 1; fi

format:
	clang-format -i src/*.c src/*.h test/*.c test/*.h

clean:
	rm -f rule110 $(OBJS) $(TEST_BINS)

.PHONY: all test format clean
