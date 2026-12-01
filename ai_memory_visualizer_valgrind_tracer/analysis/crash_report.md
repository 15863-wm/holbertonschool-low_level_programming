# Crash Report: crash_example

## Environment

- Built with the provided Makefile: `gcc -Wall -Wextra -Werror -pedantic -std=gnu89 -g` (no `-O`).
- Evidence collected: normal run, gdb, Valgrind 3.18.1 (Memcheck), and the source (38 lines).
- "Measured" means printed by the program, gdb or Valgrind. "Inference" is my reasoning.

## Description of the crash

- Normal run: the program prints `requesting n=0`, then `Segmentation fault (core dumped)`. Exit code 139 (128 + 11, signal SIGSEGV).
- gdb: the faulting instruction is `movl $0x2a,(%rax)` in `main`, at `crash_example.c:32` (`nums[0] = 42;`). It stores the 4-byte value 42 at the address held in `rax`.
- Faulting address (`si_addr`): `0x0`.
- Locals at the crash: `nums = 0x0`, `n = 0`.
- Backtrace: a single frame, `main`. The crash happens in `main` itself, not in a called function.
- Valgrind: `Invalid write of size 4 at crash_example.c:32`, `Address 0x0 is not stack'd, malloc'd or (recently) free'd`, `Access not within mapped region at address 0x0`.

## Root cause analysis

The root cause is a missing check on a return value. It is not the dereference itself.

- `allocate_numbers(n)` (lines 4-20) reports failure by returning `NULL`. Lines 9-10 return `NULL` when `n <= 0`, before any `malloc`.
- `main` sets `n = 0` (line 25) and calls `allocate_numbers(n)` (line 30). The function returns `NULL`, which is stored in `nums`.
- `main` never tests `nums` before using it. Line 32 writes through it.

The crash line (32) is not where the mistake was made. The mistake is the missing test between lines 30 and 32.

## Causal chain

1. Line 25: `n = 0`. The program prints `requesting n=0`.
2. Line 30: `allocate_numbers(0)` runs. Line 9 (`n <= 0`) is true, so line 10 returns `NULL`. No `malloc` is called.
3. Line 30: `nums` receives `NULL`. It already held `NULL` from line 24, so its value does not change.
4. Line 32: `nums[0] = 42` compiles to `movl $0x2a,(%rax)` with `rax = 0` (measured). The program stores 4 bytes at address 0.
5. The CPU translates address 0 and finds no mapped page. It raises a page fault, and the kernel sends SIGSEGV.
6. No handler is installed, so the process terminates with the default action. The exit code is 139.

## Why the memory access is invalid

- **Memory region:** neither stack nor heap. Address `0x0` is in no object. Valgrind says it is not on the stack, not in a live malloc block and not in a recently freed block. The page at address 0 is not mapped into the process.
- **Heap usage at the crash:** Valgrind reports `1 allocs, 0 frees, 4,096 bytes`, still reachable. Line 10 returns before `malloc` at line 12, so the program allocated nothing. The only block is most likely the stdout buffer (4,096 bytes when output goes through a pipe, as in my other runs). That identification is an inference.
- **Why it is invalid:** a pointer may be dereferenced only while it points to a live object. `NULL` points to no object by definition. The access violates the lifetime and validity rules, not a bounds rule.
- **Why the compiler did not stop it:** the code is valid C syntactically and type-wise. The `-Wall -Wextra -Werror -pedantic` flags do not prove that `allocate_numbers` returns `NULL` at runtime, because `n` is only known at runtime.

## Category of undefined behavior

- **Null pointer dereference (write).** In C, dereferencing a null pointer is undefined behavior. The segfault is one possible outcome, not a guaranteed one.
- Not a use-after-free: nothing was freed. Not a dangling stack pointer: no local address escaped. Not a buffer overflow: the index is 0 and nothing was allocated. Not a stack overflow: there is no recursion, the backtrace has one frame, and Valgrind says the main thread stack size used was 8388608.
- The `NULL` was a valid, deliberate error signal from `allocate_numbers`. What failed was the caller ignoring it. CERT rule ERR33-C (detect and handle standard library errors) covers the same habit for library functions.

## Why the outcome was not guaranteed

- Undefined behavior does not promise a crash. In `aliasing_example`, reading freed memory did not crash. Here the crash is reliable because address 0 is not mapped on this system.
- The behavior depends on the platform, and an optimizing compiler is allowed to assume the pointer is not `NULL`. The Makefile has no `-O`, so I did not test optimized builds.

## Suggested fix (optional, not applied)

Test the result right after the call and stop on failure:

```c
nums = allocate_numbers(n);
if (!nums)
{
	printf("allocation failed or n <= 0\n");
	return 1;
}
```

- This fixes the root cause (the unchecked return value), not only the crash line.
- A second decision is needed: whether `n = 0` is a legitimate input. If it is, `allocate_numbers` should not return `NULL`, or the caller should skip the write. That depends on the intended behavior of the program, which I do not know.

## AI suggestions and critique

Every verdict was checked against the source, gdb and Valgrind.

### 1. Hypothesis made before reading the source: where `NULL` comes from
- **What the AI said:** Before it had the code, it said `NULL` probably came from an explicit assignment or an uninitialized pointer, and that a failed `malloc` was unlikely. It also guessed a function like `make_array(n)` returning `NULL` for `n <= 0`.
- **Verdict:** partly speculative. The hypothesis "failed malloc is unlikely" was correct. The guess that the pointer comes from a function returning `NULL` for `n <= 0` turned out right, but it was a guess then, and it was named wrongly.
- **Evidence:** the source shows `allocate_numbers` and lines 9-10. Valgrind's `1 allocs` was only consistent with that, it did not prove it.

### 2. Claim that the heap block "still reachable" means the program allocated something
- **What the AI said:** At first, that the single 4,096-byte block meant the program had allocated something, then corrected it to the stdout buffer.
- **Verdict:** wrong, then corrected. The program calls `malloc` only at line 12, after the early return, so the block cannot come from the program.
- **Evidence:** lines 9-12 of the source and `1 allocs, 0 frees, 4,096 bytes` in the Valgrind summary.

### 3. Entry for an independent AI tool (to fill in by me)
- **What I asked:** (paste the exact prompt, with the source only, no gdb or Valgrind output)
- **What the tool said:** (paste each claim)
- **Verdict per claim:** (correct / speculative / wrong, with the measured evidence: `si_addr = 0x0`, `movl $0x2a,(%rax)`, `nums = 0x0`, `n = 0`, a backtrace with one frame)
