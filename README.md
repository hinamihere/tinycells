# tinycells

tinycells is a small spreadsheet for the command prompt. It is written in strict C89 and has three source files. The program it builds is called `cells`.

You type one command per line. A cell holds a number, text or a formula.

## Build

You need a C compiler. With gcc:

```
gcc -std=c89 -pedantic -Wall -o cells main.c cells.c
```

The code uses only the C89 standard library. It has been built and tested with gcc from MinGW on Windows.

## Run

Start the program from the folder you built it in:

```
./cells
```

Set three cells, then ask for the third:

```
> A1 2
> A2 3
> A3 =A1+A2*2
> show A3
A3 input: =A1+A2*2
A3 value: 8
```

After each command that changes the sheet, the program prints the visible part of it. The first three of its 20 rows look like this:

```
     |    A     |    B     |    C     |    D     |    E     |    F     |    G     |    H     |
   1 |         2|total     |          |          |          |          |          |          |
   2 |         3|          |          |          |          |          |          |          |
   3 |         8|          |          |          |          |          |          |          |
```

Numbers are right-aligned and text is left-aligned.

## Commands

| Command | What it does |
|---|---|
| `A1 <input>` | Sets cell A1. The input is a number, text, or a formula that starts with `=`. |
| `A1` | Clears cell A1. |
| `show A1` | Prints what you typed into A1. For a formula it also prints the result. |
| `goto B10` | Moves the view so that B10 is the top left cell. |
| `print` | Prints the visible part of the sheet again. |
| `save <file>` | Saves the sheet as a CSV file. |
| `load <file>` | Replaces the sheet with the contents of a CSV file. |
| `help` | Lists the commands. |
| `quit` | Exits. Nothing is saved unless you ran `save`. |

Commands and cell names ignore case, so `a1` and `A1` are the same cell.

## Formulas

A formula starts with `=`. It can contain:

- numbers, such as `2` or `0.5`
- cell names, such as `A1`
- the operators `+`, `-`, `*` and `/`
- parentheses
- the functions `SUM`, `AVG`, `MIN` and `MAX`

A function takes one range or one cell, for example `=SUM(A1:A10)` or `=MAX(B2)`.

When you change a cell, every formula is calculated again.

An empty cell counts as 0 in arithmetic. The four functions skip empty cells and text cells.

## Errors

A formula that cannot be calculated shows one of these codes.

| Code | Cause |
|---|---|
| `#DIV/0!` | The formula divides by zero, or `AVG` found no numbers. |
| `#REF!` | The formula names a cell outside the sheet. |
| `#VALUE!` | The formula does arithmetic on a text cell. |
| `#CYCLE!` | The formula depends on its own result. |
| `#PARSE!` | The formula is not written correctly, or uses an unknown function. |
| `#DEPTH!` | The formula is nested more than 1000 levels deep. |

A formula that uses a cell with an error shows the same error.

## Files

`save` writes what you typed into each cell, so formulas are still formulas after `load`. The file is plain CSV.

## Limits

- The sheet has 1024 rows and 512 columns. The columns are named A to SR.
- The view is 8 columns wide and 20 rows tall.
- A cell is 10 characters wide on screen. Longer text is cut off, and a long number is rounded to fit.
- A command line can be about 1000 characters long.
- There is no graphical interface.

## Code layout

| File | Contents |
|---|---|
| `cells.c` | The engine. It stores the cells, calculates formulas, and reads and writes CSV files. |
| `cells.h` | The types and functions of the engine that other files can use. Each one has a comment that explains it. |
| `main.c` | The command prompt. |

The engine never prints and never reads input. `main.c` is the only file that uses standard input and standard output.

## Using the engine in another program

Another program can use the engine without the command prompt. Add `cells.c` and `cells.h` to the program and include `cells.h`. This example sets two cells and prints the result of a formula:

```c
#include <stdio.h>
#include "cells.h"

int main(void)
{
    char text[32];

    sheet_set(0, 0, "2");        /* A1 */
    sheet_set(1, 0, "=A1*21");   /* A2 */
    sheet_format(1, 0, text, 31);
    printf("%s\n", text);        /* prints 42 */
    sheet_clear();
    return 0;
}
```

Rows and columns are counted from 0, so A1 is row 0, column 0.

## License

tinycells is released under the MIT No Attribution license, also called MIT-0. You can use, change and share the code without giving credit. The full text is in `LICENSE`.
