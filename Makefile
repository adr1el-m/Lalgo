CC = cc
CFLAGS = -std=c99 -Wall -Wextra -Wpedantic -Werror

SOURCE ?= syntax_proposal/switch_sample.lal

.PHONY: all lexer parser semantic syntax test papers guide
all: lexer parser semantic test

lexer: build/lalgo

parser: build/lalgo_parser

semantic: build/lalgo_semantic

build/lalgo: lexical_analyzer/lalgo_unified.c
	mkdir -p build
	$(CC) $(CFLAGS) $< -o $@

build/lalgo_parser: syntax_analyzer/lalgo_parser.c
	mkdir -p build
	$(CC) $(CFLAGS) $< -o $@

build/lalgo_semantic: semantic_analyzer/lalgo_semantic.c
	mkdir -p build
	$(CC) $(CFLAGS) $< -lm -o $@

syntax: lexer
	python3 syntax_proposal/check_syntax.py "$(SOURCE)"

test: lexer parser semantic
	python3 tests/test_lexer.py --binary build/lalgo
	python3 tests/test_syntax.py
	python3 tests/test_semantic.py

papers:
	./publish.sh --build-only

guide:
	./publish.sh --meeting-guide-only --build-only
