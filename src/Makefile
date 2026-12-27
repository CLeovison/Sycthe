CC = gcc
CFLAGS = -std=c99 -Wall -Wextra -pedantic-errors
SOURCES = main.c frontend/lexer.c frontend/ast.c frontend/parser.c frontend/semantic.c backend/c.c core/memory/arena.c core/string/strings.c core/utf8/utf8.c
HEADERS = frontend/lexer.h frontend/ast.h frontend/parser.h frontend/semantic.h frontend/token.h backend/c.h runtime/native.h core/datatype.h core/memory/arena.h core/string/strings.h core/utf8/utf8.h

ifeq ($(OS),Windows_NT)
EXE = .exe
endif

sycthe$(EXE): $(SOURCES) $(HEADERS) Makefile
	$(CC) $(CFLAGS) $(SOURCES) -o $@