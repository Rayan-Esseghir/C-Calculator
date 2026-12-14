# Calc — Modular Scientific, Symbolic & Programmer Calculator in C

A fast, zero-dependency, cross-platform command-line scientific calculator written in standard C. Designed with a modular architecture, it combines floating-point and complex arithmetic, arbitrary-precision integers, exact rational numbers, symbolic algebra, numerical calculus, linear algebra, statistics, unit and date conversions, 2D plotting (SVG/PNG), bilingual English/Arabic support, and an embedded scripting engine.

## Key Features

* **Core & Complex Arithmetic:** Full operator precedence, implicit multiplication (`2(3+4)`), complex numbers (`(3+4i)*(1-2i)`, `exp(i*pi) + 1`, `sqrt(-16)`), user-defined variables, and multi-parameter functions (`f(x, y) = x^2 + y^2`).
* **Arbitrary-Precision & Exact Math:**
  * Automatic and explicit big-integer evaluation (`50!`, `big 2^100`).
  * Exact rational arithmetic (`rat 1/3 + 1/6 + 1/7` $\rightarrow$ `9/14`) and toggleable exact mode (`exact on|off`).
* **Symbolic Algebra & Numerical Calculus:**
  * Symbolic differentiation (`symdiff sin(x^2)`), algebraic expansion (`expand (x+1)^2`), and expression simplification (`simplify (x + 0) * 1`).
  * Numerical derivatives (`diff`), 1D/2D/3D Gaussian quadrature integration (`integrate`, `integrate2`, `integrate3`), root finding (`solve`, `nsolve`, `roots`), quadratic solver (`quad`), and series summation/products (`sigma`, `product`).
* **Linear Algebra & Statistics:**
  * Matrix determinant (`det`), inverse (`inv`), multiplication (`matmul`), transpose (`transpose`), eigenvalues (`eigen`), and linear system solver (`linsolve`).
  * Descriptive statistics (`stats`), linear regression (`fit`), Pearson correlation (`corr`), and Student's t-test (`ttest`).
* **Units, Dates & Finance:**
  * Inline dimensional unit arithmetic and conversions (`5 km + 300 m in m`, `100 C in F`, `convert 5 km to mi`) across length, mass, time, volume, area, speed, energy, pressure, power, data, angle, and temperature.
  * Calendar date arithmetic (`date 2026-12-31 - 2026-01-01`, `date 2026-01-01 + 31 days`) and loan amortization (`loan`).
* **Programmer & Number Theory Tools:**
  * Hexadecimal, binary, octal, and arbitrary base conversions (`0xFF + 0b101`, `hex`, `bin`, `oct`, `bases`, `base`), prime factorization (`factor`), continued-fraction approximation (`frac`), and Roman numerals (`roman`, `unroman`).
* **2D Plotting & Scripting:**
  * Export function plots directly to `.svg` or `.png` (`plot sin(x),cos(x) from -pi to pi save plot.svg`) or inspect ASCII value tables (`table`).
  * Built-in `for` and `while` loops, `.calcrc` startup scripts, script execution (`load`), and session persistence (`save`, `restore`).
* **Bilingual Support (English & Arabic):**
  * Built-in Arabic numeral and function preprocessing (`جذر(١٤٤)` $\rightarrow$ `12`) and localized help/constants (`lang ar | en`).

## Project Structure

```text
C-Calculator/
├── include/
│   └── calc.h              # Shared data structures, state definitions, and module prototypes
├── src/
│   ├── main.c              # Entry point, CLI flags, one-shot execution, and REPL loop
│   ├── commands.c          # Command dispatcher, scripting loops, number theory & finance
│   ├── eval.c              # Lexer, recursive-descent parser, complex & function evaluator
│   ├── bigint_rat.c        # Arbitrary-precision integers (BigInt) and exact rationals (Rat)
│   ├── symbolic.c          # Symbolic differentiation, simplification, and expansion
│   ├── calculus.c          # Numerical differentiation, 1D/2D/3D integration, solvers & series
│   ├── matrix_stats.c      # Matrix operations, linear systems, regression & hypothesis tests
│   ├── units_dates.c       # Inline unit expression parser, unit conversions & date math
│   ├── plot_gfx.c          # Function table generator and SVG/PNG plot renderer
│   ├── lineedit.c          # Cross-platform interactive line editor and command history
│   ├── session.c           # Session save/restore and .calcrc auto-loader
│   └── ...                 # Supporting state, web/UI, and localization modules
├── tests/
│   └── test_calc.c         # Automated unit & integration test suite (38 test cases)
├── web/                    # Optional web interface assets
└── Makefile                # Build automation
```

## Building from Source

### Prerequisites

* **Compiler:** GCC or Clang (`gcc` with C99/C11 support)
* **Libraries:** Standard math library (`-lm`) and Winsock2 (`-lws2_32` on Windows)

### Windows (PowerShell / MinGW-w64)

```powershell
# Compile the main calculator executable
$src = Get-ChildItem .\src\*.c
gcc -O2 -Wall -I.\include $src -o .\calc.exe -lws2_32 -lm

# Compile and run the automated test suite
$libSrc = Get-ChildItem .\src\*.c -Exclude main.c
gcc -O2 -Wall -I.\include $libSrc .\tests\test_calc.c -o .\test_calc.exe -lws2_32 -lm
.\test_calc.exe
```

### Linux / macOS

```bash
# Compile the main calculator executable
gcc -O2 -Wall -Iinclude src/*.c -o calc -lm

# Compile and run the automated test suite
gcc -O2 -Wall -Iinclude $(ls src/*.c | grep -v main.c) tests/test_calc.c -o test_calc -lm
./test_calc
```

## Quick Start Examples

### Interactive Mode & One-Shot CLI

```bash
# Start interactive REPL
./calc

# Evaluate a single expression from the shell
./calc "5 km + 300 m in m"
# Output: = 5300 m

# Pipe expressions via stdin
echo "solve x^2 - 5*x + 6 = 0" | ./calc
```

### Interactive Session Examples

```text
> 2(3 + 4) + (3 + 4i)*(1 - 2i)
= 25 - 2i

> big 2^100
= 1267650600228229401496703205376

> rat 1/3 + 1/6 + 1/7
= 9/14

> symdiff sin(x^2)
= cos(x^2)*2*x

> integrate3 x+y+z x 0 1 y 0 1 z 0 1
= 1.5

> det 1 2, 3 4
= -2

> linsolve 2 1 5, 1 -1 1
x1 = 2
x2 = 1

> stats 2 4 4 4 5 5 7 9
mean      5
median    4.5
mode      4 (x3)

> 100 C in F
= 212 F

> date 2026-12-31 - 2026-01-01
364 days

> f(x) = x^2 + 1; f(5)
defined f(x)
= 26

> s = 0; for k = 1 to 5 { s += k }; print s
15

> plot sin(x),cos(x) from -pi to pi save trig_plot.svg
saved plot to trig_plot.svg
```

## Complete Command Reference

### CLI & Startup Modes

| Command | Description | Example |
| :--- | :--- | :--- |
| `calc` | Launch the interactive REPL prompt (`> `) | `./calc` |
| `calc "<expr\|cmd>"` | Evaluate a single expression or command and exit | `./calc "5 km + 300 m in m"` |
| `calc -f <file>` | Execute a script file line by line | `./calc -f script.txt` |
| `calc -h` \| `--help` | Display command-line usage options | `./calc -h` |

### General, Help & Output

| Command | Description | Example |
| :--- | :--- | :--- |
| `help` | Show quick-start syntax overview and help topics | `help` |
| `help commands` | List all built-in commands grouped by category | `help commands` |
| `help constants` \| `consts` | List all built-in mathematical/physical constants and `ans` | `consts` |
| `units` | List all supported unit abbreviations by category | `units` |
| `print <expr>` | Evaluate and print an expression (useful inside loops/scripts) | `print s` |
| `quit` \| `exit` | Exit the interactive calculator | `quit` |

### Variables, Functions & Session Management

| Command | Description | Example |
| :--- | :--- | :--- |
| `<var> = <expr>` | Assign a real or complex value to a variable (`ans` is read-only) | `r = 5` |
| `<var> <op>= <expr>` | Compound assignment (`+=`, `-=`, `*=`, `/=`, `^=`, `%=`) | `s += k` |
| `<op><expr>` | Continue calculation using previous `ans` (`*`, `/`, `^`, `%`, `+`) | `* 2` |
| `<fn>(<p1>[, ...]) = <expr>` | Define a user function with up to 6 parameters | `f(x, y) = x^2 + y^2` |
| `vars` | Display all active variables and their values | `vars` |
| `funcs` | Display all user-defined functions | `funcs` |
| `del <var>` | Delete a variable | `del r` |
| `clear` | Clear all variables and user-defined functions | `clear` |
| `history` | Show the last 20 evaluated expressions and results | `history` |
| `save <file>` | Save current modes, `ans`, variables, and functions to disk | `save session.txt` |
| `restore <file>` | Restore saved modes, variables, and functions from disk | `restore session.txt` |
| `load <file>` | Run commands from a script file (auto-loads `.calcrc` at startup) | `load demo.calc` |

### Modes & Localization

| Command | Description | Example |
| :--- | :--- | :--- |
| `mode deg \| rad \| grad` | Set trigonometric angle unit (omit argument to view current) | `mode deg` |
| `precision <N>` | Set output significant digits (`1`–`17`; omit `N` to view current) | `precision 12` |
| `exact on \| off` | Toggle exact rational fraction output for standard expressions | `exact on` |
| `lang en \| ar` | Switch descriptions between English and Arabic (supports `٠-٩` and Arabic functions like `جذر(١٤٤)`) | `lang ar` |

### Arbitrary-Precision, Rationals & Number Theory

| Command | Description | Example |
| :--- | :--- | :--- |
| `big <expr>` | Evaluate integer math, powers, factorials, `gcd`, `fib`, and `comb` with arbitrary-precision `BigInt` | `big 2^100` |
| `rat <expr>` | Evaluate arithmetic as an exact reduced fraction `num/den` | `rat 1/3 + 1/6 + 1/7` |
| `frac <expr>` | Approximate a floating-point number as a reduced fraction | `frac 0.375` |
| `factor <int>` | Prime factorization of an integer (`2` to `9e15`) | `factor 360` |
| `hex <int>` | Convert an integer to hexadecimal (`0x...`) | `hex 255` |
| `bin <int>` | Convert an integer to binary (`0b...`) | `bin 42` |
| `oct <int>` | Convert an integer to octal (`0o...`) | `oct 64` |
| `bases <int>` | Show an integer in decimal, hex, octal, and binary at once | `bases 255` |
| `base <str> <from> <to>` | Convert a number string between bases `2` and `36` | `base ff 16 2` |
| `roman <int>` | Convert an integer (`1`–`3999`) to Roman numerals | `roman 2026` |
| `unroman <roman>` | Convert a Roman numeral string to decimal | `unroman XIV` |

### Algebra, Calculus & Symbolic Math

| Command | Description | Example |
| :--- | :--- | :--- |
| `quad <a> <b> <c>` | Solve $ax^2 + bx + c = 0$ (discriminant, real/complex roots, vertex) | `quad 1 -5 6` |
| `roots <c_n> ... <c_0>` | Find all complex roots of a polynomial from highest to lowest degree | `roots 1 0 1` |
| `solve <expr\|eq> [from <A> to <B>]` | Numerically find real roots in `[A, B]` (defaults to `[-1000, 1000]`) | `solve cos(x) = x from 0 to 2` |
| `nsolve <eq1>, <eq2>[, ...] at <x0> <y0>[ ...]` | Solve a nonlinear system from an initial guess (comma-separated equations) | `nsolve x^2+y^2=25, x-y=1 at 3 2` |
| `diff <expr> at <x0>` | Numerical derivative $f'(x_0)$ | `diff x^3 at 2` |
| `integrate <expr> from <A> to <B>` | Definite 1D integral $\int_A^B f(x)\,dx$ | `integrate sin(x) from 0 to pi` |
| `integrate2 <expr> x <a1> <b1> y <a2> <b2>` | Definite 2D double integral over $[a_1, b_1] \times [a_2, b_2]$ | `integrate2 x*y x 0 1 y 0 2` |
| `integrate3 <expr> x <a1> <b1> y <a2> <b2> z <a3> <b3>` | Definite 3D triple integral over $[a_1, b_1] \times [a_2, b_2] \times [a_3, b_3]$ | `integrate3 x+y+z x 0 1 y 0 1 z 0 1` |
| `symdiff <expr> [var]` | Symbolic differentiation (defaults to variable `x`) | `symdiff sin(x^2)` |
| `simplify <expr>` | Algebraic symbolic simplification | `simplify (x + 0) * 1` |
| `expand <expr>` | Expand products and integer powers symbolically | `expand (x+1)^2` |
| `sigma <expr> from <A> to <B>` | Finite summation $\sum_{k=\lceil A \rceil}^{\lfloor B \rfloor} f(k)$ using index `k` | `sigma k^2 from 1 to 10` |
| `product <expr> from <A> to <B>` | Finite product $\prod_{k=\lceil A \rceil}^{\lfloor B \rfloor} f(k)$ using index `k` | `product k from 1 to 5` |

### Linear Algebra & Matrices

Matrix rows are separated by commas `,` and entries by spaces (up to $8 \times 10$).

| Command | Description | Example |
| :--- | :--- | :--- |
| `det <row1>, <row2>[, ...]` | Determinant of a square matrix | `det 1 2, 3 4` |
| `inv <row1>, <row2>[, ...]` | Inverse of a non-singular square matrix | `inv 1 2, 3 4` |
| `transpose <row1>, <row2>[, ...]` | Matrix transpose | `transpose 1 2 3, 4 5 6` |
| `eigen <row1>, <row2>[, ...]` | Eigenvalues of a square matrix | `eigen 4 2, 1 3` |
| `linsolve <row1>, <row2>[, ...]` | Solve $Ax = b$ from an $n \times (n+1)$ augmented matrix | `linsolve 2 1 5, 1 -1 1` |
| `matmul <A_rows> \| <B_rows>` | Multiply matrix $A$ by matrix $B$ separated by `\|` | `matmul 1 2, 3 4 \| 5 6, 7 8` |

### Statistics, Regression & Finance

| Command | Description | Example |
| :--- | :--- | :--- |
| `stats <x1> <x2> ...` | Summary statistics (count, sum, mean, median, mode, min, max, range, variance, std dev, RMS, geometric mean) | `stats 2 4 4 4 5 5 7 9` |
| `fit <x1> <y1>, <x2> <y2>[, ...]` | Ordinary least-squares linear regression $y = mx + b$ | `fit 1 2, 2 4, 3 6, 4 8` |
| `corr <x1> <y1>, <x2> <y2>[, ...]` | Pearson correlation $r$, $R^2$, $t$-stat, and $p$-value | `corr 1 2, 2 4, 3 6` |
| `ttest <x1> <x2> ... \| <mu0>` | One-sample Student's $t$-test against hypothesized mean $\mu_0$ | `ttest 10 11 12 11 10 \| 10.8` |
| `loan <principal> <rate_pct> <years>` | Monthly payment, total paid, and total interest | `loan 200000 5.5 30` |

### Plotting & Function Tables

| Command | Description | Example |
| :--- | :--- | :--- |
| `table <expr> [from <A> to <B>]` | Print a table of $(x, f(x))$ pairs | `table x^2 from 0 to 5` |
| `plot <expr1>[, <expr2>, ...] [from <A> to <B>]` | Render an ASCII plot in the terminal | `plot sin(x) from -pi to pi` |
| `plot <expr1>[, ...] from <A> to <B> save <file.svg\|.png>` | Export plot to an `.svg` vector graphic or `.png` image | `plot sin(x),cos(x) from -pi to pi save plot.svg` |

### Units, Dates & Control-Flow Scripting

| Command | Description | Example |
| :--- | :--- | :--- |
| `convert <val> <from> [to] <to>` | Convert a numeric value between compatible units | `convert 5 km to mi` |
| `<v1> <u1> [+|- <v2> <u2> ...] in\|to <u_out>` | Inline unit arithmetic and conversion | `5 km + 300 m in m` |
| `date <YYYY-MM-DD> - <YYYY-MM-DD>` | Compute exact days between two calendar dates | `date 2026-12-31 - 2026-01-01` |
| `date <YYYY-MM-DD> +\|- <N> <unit>` | Offset a date by `days`, `weeks`, `months`, or `years` | `date 2026-01-01 + 31 days` |
| `for <var> = <A> to <B> [step <S>] { <stmts> }` | Loop over a range (`;` separates statements inside `{ ... }`) | `s = 0; for k=1 to 5 { s += k }; print s` |
| `while <cond> { <stmts> }` | Loop while `<cond>` is non-zero | `i = 1; while i <= 4 { i *= 2 }; print i` |
| `# <text>` | Comment (ignored to end of line) | `# compute area` |

## Running the Test Suite

The test suite in `tests/test_calc.c` verifies 38 end-to-end capabilities across arithmetic, complex numbers, big integers, rationals, symbolic algebra, 3D integration, matrix operations, statistics, unit conversions, date math, scripting loops, Arabic input preprocessing, and SVG/PNG plot generation:

```text
$ ./test_calc
calc-pro test suite: 38 passed, 0 failed
```

## License

This project is open source and available under the [MIT License](LICENSE).