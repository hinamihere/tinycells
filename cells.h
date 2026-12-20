/*
 * cells.h declares the spreadsheet engine of tinycells.
 *
 * The engine stores the cells, calculates formulas, and reads and writes CSV
 * files. It never prints and never reads input, so any front end can call it.
 *
 * Every function counts rows and columns from 0. Cell A1 is row 0, column 0.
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

#ifndef CELLS_H
#define CELLS_H

#define MAX_ROWS 1024
#define MAX_COLS 512    /* the columns are named A to SR */
#define MAX_SRC  1024   /* sheet_load drops the end of a longer cell input */

typedef enum {
    CELL_EMPTY,
    CELL_NUMBER,
    CELL_TEXT,
    CELL_FORMULA
} cell_type;

/* The result codes of a formula. */
enum {
    ERR_NONE,   /* the formula has a value */
    ERR_DIV0,   /* it divides by zero, or AVG found no numbers */
    ERR_REF,    /* it names a cell outside the grid */
    ERR_VALUE,  /* it does arithmetic on a text cell */
    ERR_CYCLE,  /* it depends on its own result */
    ERR_PARSE,  /* it is not written correctly */
    ERR_DEPTH   /* it is nested deeper than the engine allows */
};

/* One cell. Read cells through sheet_get. Only the engine changes them. */
typedef struct {
    double value;   /* the number, or the result of the formula */
    char *src;      /* what the user typed, or NULL when the cell is empty */
    cell_type type;
    int err;        /* ERR_* code of the formula result */
    int state;      /* used by the engine while it evaluates formulas */
} Cell;

/*
 * Set a cell from raw input and calculate every formula again.
 * Text that starts with '=' is a formula. Text that is a decimal number is a
 * number. Any other text is text. Empty or NULL text clears the cell.
 * Returns 0 on success.
 * Returns 1 if the cell is outside the grid.
 * Returns 2 if memory ran out. The cell keeps its old contents.
 */
int sheet_set(int row, int col, const char *text);

/* Return a read-only view of a cell, or NULL if it is outside the grid. */
const Cell *sheet_get(int row, int col);

/* Empty the whole grid and free its memory. */
void sheet_clear(void);

/*
 * Write what a cell shows into buf, using at most `width` characters.
 * buf must hold width + 1 chars, and width must be under 64.
 * An empty cell gives an empty string. A formula with an error gives the
 * name of the error, such as "#DIV/0!".
 * A number is rounded to fewer digits until it fits. If it still does not
 * fit, buf is filled with '#'.
 */
void sheet_format(int row, int col, char *buf, int width);

/* Save the raw input of every cell as CSV. Returns 0 on success, 1 on failure. */
int sheet_save(const char *path);

/*
 * Replace the sheet with the contents of a CSV file.
 * Returns 0 on success.
 * Returns 1 if the file could not be opened. The sheet is unchanged.
 * Returns 2 if the file loaded but some data was dropped. That happens when
 * the file has too many rows or columns, or a field longer than MAX_SRC.
 * Returns 3 if memory ran out part way through.
 */
int sheet_load(const char *path);

/* Write the letters of a column into buf. Column 0 is A. buf holds 3 chars. */
void sheet_col_name(int col, char *buf);

/*
 * Read a cell reference such as "B12" at *pp.
 * Returns 0 if the text is not a reference. *pp does not move.
 * Returns 1 if the reference is valid. row and col are set, and *pp moves
 * past the reference.
 * Returns -1 if the reference names a cell outside the grid. *pp moves past
 * the reference.
 */
int sheet_parse_ref(const char **pp, int *row, int *col);

#endif
