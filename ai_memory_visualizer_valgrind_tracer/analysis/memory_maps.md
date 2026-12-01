# Memory Maps

## Conventions and environment

- Built with the provided Makefile: `gcc -Wall -Wextra -Werror -pedantic -std=gnu89 -g`. There is no `-O` flag, so nothing is optimized; the maps below assume that.
- Addresses change between runs (ASLR). Only offsets and relationships between addresses are meaningful. In my runs, stack addresses started with `0x7fff` and heap addresses with `0x55`.
- "Measured" means printed by the program, gdb or Valgrind. "Inference" means my reasoning, not measured.
- AI usage: an LLM assistant (Claude) produced the first explanations and maps. I treated them as hypotheses and checked them against the source, the program output, gdb and Valgrind. The errors I found are in the last section.

## Stack vs heap

| | Stack | Heap |
|---|---|---|
| Created by | a function call (its frame) | `malloc` |
| Destroyed by | the function returning | `free` (or process exit) |
| Lifetime | the call that owns it | until `free` |
| Examples here | `marker`, `local_int`, `a`, `b`, `arr` | the 20-byte block in `aliasing_example` |
| Address prefix | `0x7fff...` | `0x55...` |

A pointer variable lives on the stack. The block it points to lives on the heap. Their lifetimes are independent.

---

## Program 1: stack_example.c

No heap allocation at all. Everything is on the stack.

Source structure:
- `dump_frame(label, depth)` (lines 3-17): locals `local_int` (line 5), `local_buf[16]` (line 6), `p_local = &local_int` (line 7).
- `walk_stack(depth, max_depth)` (lines 19-30): parameters `depth`, `max_depth`; local `marker = depth * 10` (line 21).
- `main` (lines 32-37): no local variables; calls `walk_stack(0, 3)`.

### Key execution points
1. Line 35: `main` calls `walk_stack(0, 3)`.
2. Line 22: `walk_stack(d)` calls `dump_frame("enter", d)`, which creates and destroys its own frame.
3. Lines 25-26: while `depth < max_depth`, `walk_stack` calls itself with `depth + 1`.
4. At `depth == 3` the condition is false, so recursion stops. Line 28 calls `dump_frame("exit", 3)`.
5. The calls return in reverse order: 3, 2, 1, 0.

### Measured values (one run, low digits of the address)

| depth | `&marker` | `marker` | `&local_int` (enter call) | `local_int` | `local_buf` | `local_buf[0]` |
|---|---|---|---|---|---|---|
| 0 | ...458f4 | 0 | ...458a4 | 100 | ...458b0 | A |
| 1 | ...458c4 | 10 | ...45874 | 101 | ...45880 | B |
| 2 | ...45894 | 20 | ...45844 | 102 | ...45850 | C |
| 3 | ...45864 | 30 | ...45814 | 103 | ...45820 | D |

Measured facts:
- Each recursion level has its own `marker` (different address, different value).
- Consecutive `marker` addresses differ by `0x30` (48 bytes), so the stack grows toward lower addresses.
- `&marker` is `0x50` above `&local_int` at the same depth. They belong to two different frames (`walk_stack` and `dump_frame`), not to one frame.
- Inside one `dump_frame`, `local_buf` is `0xc` above `local_int`. The order of variables in memory does not follow the order of declaration; the compiler decides.
- `p_local == &local_int` (both printed identical). This is aliasing inside one frame: a stack pointer to a stack variable.

### Map at the deepest point (inside `dump_frame("enter", 3)`), higher addresses first

| Frame | Variable | Address | Value |
|---|---|---|---|
| `main` | (no locals) | - | - |
| `walk_stack(0, 3)` | `marker` | ...458f4 | 0 |
| `walk_stack(1, 3)` | `marker` | ...458c4 | 10 |
| `walk_stack(2, 3)` | `marker` | ...45894 | 20 |
| `walk_stack(3, 3)` | `marker` | ...45864 | 30 |
| `dump_frame` | `local_int` | ...45814 | 103 |
| `dump_frame` | `local_buf` | ...45820 | "D" |
| `dump_frame` | `p_local` | not printed | ...45814 (its own address was not measured) |

Inference (not measured): the 48 bytes between `walk_stack` frames contain `depth`, `max_depth`, `marker`, the return address and possibly saved registers and padding. I did not measure the breakdown.

### Lifetimes
- `marker` of `walk_stack(d)` is created when that call starts and destroyed when it returns. It is the same object at line 23 and line 29: its value is unchanged even though deeper calls ran in between.
- `local_int`, `local_buf` and `p_local` live only during one `dump_frame` call.
- The `enter` call and the `exit` call of `dump_frame` for the same depth are two different calls. They get the same addresses because the stack pointer is at the same place inside `walk_stack(d)` both times. The same address does not mean the same object.
- After `walk_stack(3)` returns, its `marker` (30) no longer exists. `marker` 20 in `walk_stack(2)` is intact.
- A read of a dead frame's old values would be undefined behavior, even if the old bytes are still there.

---

## Program 2: aliasing_example.c

Source structure:
- `make_numbers(n)` (ends at line 20): locals `i`, `arr`. Line 12 allocates `n * sizeof(int)` bytes; lines 16-17 set `arr[i] = i * 11`; line 19 returns `arr`.
- `main` (lines 22-48): locals `a`, `b`, `n = 5` (lines 24-26).

H = the single heap block: 20 bytes (`n = 5` ints; Valgrind reports a block of size 20).

### Step-by-step map

| After line | Stack | Heap | Notes |
|---|---|---|---|
| 26 | `main`: `a = NULL`, `b = NULL`, `n = 5` | nothing from this program | |
| 12 (inside `make_numbers`) | `make_numbers`: `arr` = address of H, `i = 0` | H allocated, contents uninitialized | `arr` and `i` are in a new frame above `main`'s |
| 19 | `make_numbers`: `arr` = address of H, `i = 5` | H = `[0, 11, 22, 33, 44]` | measured with `x/5dw a` |
| 30 | `make_numbers` frame is gone. `main`: `a` = address of H, `b = NULL` | H alive | `a` got a copy of the address value, not the block |
| 34 | `a` = `b` = address of H | H alive, two pointers to it | measured: `a` = `b` = `0x559d11ca36b0` |
| 38 (`free(a)`) | `a` and `b` unchanged | H freed | measured in gdb: `print a` and `print b` still `0x559d11ca36b0` |
| 42 | `b` dangling | read `b[2]` | undefined behavior |
| 44 | `b` dangling | write `b[3] = 1234` | undefined behavior |
| 45 | `b` dangling | read `b[3]` | undefined behavior |
| 47 | `main` frame ends, `a`, `b`, `n` die | nothing in use | no leak |

### Aliasing
- Line 34 (`b = a`) copies the address only. No data is copied.
- Before `free`, `a[2]` and `b[2]` both gave 22, because they read the same block.
- Writing through `b` would be visible through `a`, because there is only one block.

### Lifetimes
- `a`, `b` and `n` live until `main` returns (line 47).
- `arr` and `i` die when `make_numbers` returns (line 19). The block H does not die then: its lifetime is tied to `malloc`/`free`. What returns to `main` is a copy of the address.
- H lives from line 12 to line 38. After line 38, `a` and `b` are still alive and still hold the old address, but H is gone. A pointer's lifetime and its target's lifetime are different things.

### Measurements after `free(a)`
gdb, `x/5dw b` before and after `free(a)`:

| word | before | after | changed |
|---|---|---|---|
| 0 | 0 | 1506876579 | yes |
| 1 | 11 | 5 | yes |
| 2 | 22 | 1739280449 | yes |
| 3 | 33 | -1011990643 | yes |
| 4 | 44 | 44 | no |

Other observations of the same read:
- Plain run: `b[2]` printed -1777050799.
- Under Valgrind: `b[2]` printed 22.
- So `free` does not zero memory, does not set the pointers to `NULL`, and the content afterwards depends on the allocator in use.

Valgrind (3 errors from 3 contexts):
- Invalid read of size 4 at line 42, 8 bytes inside a block of size 20 that was freed at line 38.
- Invalid write of size 4 at line 44, 12 bytes inside the same block.
- Invalid read of size 4 at line 45, 12 bytes inside the same block.
- The block was allocated at `make_numbers` (line 12), called from `main` (line 30).
- Heap summary: 2 allocs, 2 frees, 1,044 bytes allocated, 0 bytes in use at exit, no leaks.

Evidence about the changed words:
- Address `0x559d11ca36b0` shifted right by 12 bits is `0x559d11ca3`. Words 0 and 1 together are `0x5_59d11ca3` (1506876579 and 5), which is exactly that value. This matches a tcache `next` pointer with safe-linking and a NULL target. Words 2 and 3 would be the tcache key, which is random and cannot be checked by arithmetic.
- This is strong evidence but not proof: I have not read the glibc source. Under Valgrind, whose own allocator replaces glibc's, the old value 22 stayed, which is consistent with the change coming from glibc's `free`.

---

## AI correction log

All entries come from the assistant used during this work. Each was found by comparing its claim with the source code, the program output, gdb or Valgrind.

### 1. Wrong frame for `marker`
- **What the AI said:** `&marker` is at `+0x50` from `local_int` inside the same frame, in an "ordering of variables inside one frame" explanation.
- **Why it was wrong:** The AI reasoned from the printed output before it had the source. `local_int`, `local_buf` and `p_local` are locals of `dump_frame` (lines 5-7), while `marker` is a local of `walk_stack` (line 21). They are in different frames.
- **How I verified:** I read lines 1-32 of `stack_example.c` and matched each variable to its function.
- **Corrected version:** The `0x50` is the distance between a `walk_stack` local and a `dump_frame` local across two frames.

### 2. Same address at `enter` and `exit` does not prove a persistent frame
- **What the AI said:** The identical addresses and values at `[enter]` and `[exit]` confirm that the frame stayed constant for the whole call.
- **Why it was misleading:** `dump_frame("enter", d)` (line 22) and `dump_frame("exit", d)` (line 28) are two separate calls. Each creates and destroys its own `local_int`. They share addresses because the stack pointer is at the same place in `walk_stack(d)` both times. Equal values come from recomputing `100 + depth`.
- **How I verified:** Source lines 22 and 28. The only object that is the same across both prints is `marker`, which lives in `walk_stack`.
- **Corrected version:** Same address does not mean same object. `marker` persists across the deeper calls; `local_int` does not.

### 3. "No free according to the printed addresses"
- **What the AI said:** About `heap_example`, that the printed addresses show there is no `free`.
- **Why it was wrong:** Addresses say nothing about whether `free` is called. The source calls `free(p)` (line 41), `free(bob->name)` (line 66) and `free(bob)` (line 67).
- **How I verified:** Read the source of `heap_example.c`.
- **Corrected version:** Conclusions about frees must come from the source or from Valgrind, not from the addresses.

### 4. Shifted line numbers
- **What the AI said:** Lines such as 126, 151 and 152 for `heap_example.c`.
- **Why it was wrong:** `cat -n` on several files continues the numbering from one file to the next, so the numbers were shifted by 85.
- **How I verified:** I compared that screenshot with a single-file `cat -n` of `heap_example.c` and got 41, 66 and 67.
- **Corrected version:** Every line number in this document comes from a single-file listing.

### 5. Incomplete Valgrind prediction
- **What the AI said:** Valgrind would report an invalid read at line 42 and an invalid write at line 44.
- **Why it was incomplete:** There are three errors. Line 45 reads `b[3]` in the `printf` after the write at line 44, so it is a third use-after-free access.
- **How I verified:** The Valgrind output lists "3 errors from 3 contexts", including an invalid read at `aliasing_example.c:45`.
- **Corrected version:** The table above lists all three accesses.

### 6. Wrong decoding of the changed words
- **What the AI said:** Words 0 and 1 after `free` look like "an encrypted pointer and a key".
- **Why it was wrong:** On a 64-bit system a tcache entry is an 8-byte `next` pointer (words 0-1) followed by an 8-byte key (words 2-3). Words 0 and 1 are one pointer, not a pointer and a key.
- **How I verified:** I computed `0x559d11ca36b0 >> 12 = 0x559d11ca3` and compared it with words 0 and 1 (`1506876579`, `5`). They match.
- **Corrected version:** See "Evidence about the changed words". The mechanism is still labeled as strong evidence, not proof.
