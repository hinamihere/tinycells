/*
 * main.c is the command prompt of tinycells.
 * It is the only file that uses standard input and standard output.
 * The spreadsheet itself is in cells.c.
 */

/*
 * MIT No Attribution
 *
 * Copyright 2026 hinamihere
 *
 * Permission is hereby granted, free of charge, to any person obtaining a
 * copy of this software and associated documentation files (the "Software"),
 * to deal in the Software without restriction, including without limitation
 * the rights to use, copy, modify, merge, publish, distribute, sublicense,
 * and/or sell copies of the Software, and to permit persons to whom the
 * Software is furnished to do so.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
 * FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER
 * DEALINGS IN THE SOFTWARE.
 */

#include <stdio.h>
#include <string.h>
#include <ctype.h>

#include "cells.h"

#define VIEW_ROWS 20
#define VIEW_COLS 8
#define CELL_W    10
#define LINE_LEN  (MAX_SRC + 64)

static int view_row;    /* top-left cell of the visible window */
static int view_col;

/* Compare two strings and ignore the case of letters. */
static int ci_equal(const char *a, const char *b)
{
    while (*a && *b) {
        if (toupper((unsigned char)*a) != toupper((unsigned char)*b))
            return 0;
        a++;
        b++;
    }
    return *a == *b;
}

static void print_grid(void)
{
    char text[CELL_W + 1];
    char name[3];
    const Cell *cell;
    int r, c, pad;

    printf("\n     ");
    for (c = view_col; c < view_col + VIEW_COLS && c < MAX_COLS; c++) {
        sheet_col_name(c, name);
        pad = (CELL_W - (int)strlen(name)) / 2;
        printf("|%*s%-*s", pad, "", CELL_W - pad, name);
    }
    printf("|\n");

    for (r = view_row; r < view_row + VIEW_ROWS && r < MAX_ROWS; r++) {
        printf("%4d ", r + 1);
        for (c = view_col; c < view_col + VIEW_COLS && c < MAX_COLS; c++) {
            cell = sheet_get(r, c);
            sheet_format(r, c, text, CELL_W);
            if (cell->type == CELL_TEXT)
                printf("|%-*s", CELL_W, text);
            else
                printf("|%*s", CELL_W, text);
        }
        printf("|\n");
    }
}

static void print_help(void)
{
    printf("Commands:\n");
    printf("  A1 <input>    set a cell: a number, text, or =formula\n");
    printf("  A1            clear a cell\n");
    printf("  show A1       show the input and value of a cell\n");
    printf("  goto B10      move the view so B10 is at the top left\n");
    printf("  print         print the grid again\n");
    printf("  save <file>   save the sheet as CSV\n");
    printf("  load <file>   load a sheet from CSV\n");
    printf("  help, quit\n");
    printf("Formulas: + - * / ( ) and SUM, AVG, MIN, MAX over a range,\n");
    printf("  for example =A1*2 or =SUM(A1:A10)\n");
}

/* Cut leading and trailing white space. Returns the new start of s. */
static char *trim(char *s)
{
    char *end;

    while (isspace((unsigned char)*s))
        s++;
    end = s + strlen(s);
    while (end > s && isspace((unsigned char)end[-1]))
        end--;
    *end = '\0';
    return s;
}

/* Read a command argument that must be exactly one cell reference. */
static int ref_arg(const char *arg, int *row, int *col)
{
    const char *p = arg;
    int kind = sheet_parse_ref(&p, row, col);

    if (kind == 0 || *p != '\0') {
        printf("Expected a cell such as A1.\n");
        return 0;
    }
    if (kind < 0) {
        printf("That cell is outside the grid (A1 to SR%d).\n", MAX_ROWS);
        return 0;
    }
    return 1;
}

static void show_cell(int row, int col)
{
    const Cell *cell = sheet_get(row, col);
    char text[40];
    char name[3];

    sheet_col_name(col, name);
    if (cell->type == CELL_EMPTY) {
        printf("%s%d is empty\n", name, row + 1);
        return;
    }
    sheet_format(row, col, text, (int)sizeof(text) - 1);
    printf("%s%d input: %s\n", name, row + 1, cell->src);
    if (cell->type == CELL_FORMULA)
        printf("%s%d value: %s\n", name, row + 1, text);
}

int main(void)
{
    char line[LINE_LEN];
    char *cmd, *arg;
    const char *p;
    int row, col, kind, ch;
    size_t len;

    printf("cells - type help for commands\n");
    print_grid();

    for (;;) {
        printf("> ");
        fflush(stdout);
        if (!fgets(line, (int)sizeof(line), stdin))
            break;
        len = strlen(line);
        if (len == sizeof(line) - 1 && line[len - 1] != '\n') {
            do {
                ch = getchar();
            } while (ch != '\n' && ch != EOF);
            printf("That line is too long.\n");
            continue;
        }

        /* split into the first word and the rest */
        cmd = trim(line);
        if (*cmd == '\0')
            continue;
        arg = cmd;
        while (*arg && !isspace((unsigned char)*arg))
            arg++;
        if (*arg) {
            *arg++ = '\0';
            while (isspace((unsigned char)*arg))
                arg++;
        }

        /* "A1 <input>" sets a cell */
        p = cmd;
        kind = sheet_parse_ref(&p, &row, &col);
        if (kind != 0 && *p == '\0') {
            if (kind < 0)
                printf("That cell is outside the grid (A1 to SR%d).\n",
                       MAX_ROWS);
            else if (sheet_set(row, col, arg) != 0)
                printf("Out of memory.\n");
            else
                print_grid();
            continue;
        }

        if (ci_equal(cmd, "quit") || ci_equal(cmd, "exit")) {
            break;
        } else if (ci_equal(cmd, "help")) {
            print_help();
        } else if (ci_equal(cmd, "print")) {
            print_grid();
        } else if (ci_equal(cmd, "show")) {
            if (ref_arg(arg, &row, &col))
                show_cell(row, col);
        } else if (ci_equal(cmd, "goto")) {
            if (ref_arg(arg, &row, &col)) {
                view_row = row;
                view_col = col;
                print_grid();
            }
        } else if (ci_equal(cmd, "save")) {
            if (*arg == '\0')
                printf("Usage: save <file>\n");
            else if (sheet_save(arg) != 0)
                printf("Could not write %s\n", arg);
            else
                printf("Saved %s\n", arg);
        } else if (ci_equal(cmd, "load")) {
            if (*arg == '\0') {
                printf("Usage: load <file>\n");
                continue;
            }
            switch (sheet_load(arg)) {
            case 0:
                view_row = 0;
                view_col = 0;
                print_grid();
                break;
            case 1:
                printf("Could not open %s\n", arg);
                break;
            case 2:
                view_row = 0;
                view_col = 0;
                print_grid();
                printf("Loaded %s, but some data did not fit ", arg);
                printf("and was dropped.\n");
                break;
            default:
                print_grid();
                printf("Out of memory while loading %s\n", arg);
                break;
            }
        } else {
            printf("Unknown command. Type help for the list.\n");
        }
    }

    sheet_clear();
    return 0;
}
