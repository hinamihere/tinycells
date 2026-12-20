/*
 * cells - a small spreadsheet in strict C89.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#define MAX_ROWS  1024
#define MAX_COLS  512   /* columns A..SR */

typedef enum {
    CELL_EMPTY,
    CELL_NUMBER,
    CELL_TEXT,
    CELL_FORMULA
} cell_type;

typedef struct {
    double value;   /* number, or result of a formula */
    char *src;      /* what the user typed; NULL when empty */
    cell_type type;
} Cell;

static Cell grid[MAX_ROWS][MAX_COLS];

int main(void)
{
    printf("cells\n");
    return 0;
}
