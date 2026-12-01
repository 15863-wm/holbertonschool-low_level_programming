# Valgrind Analysis

## Environment and commands

- Valgrind 3.18.1 (Memcheck). Programs built with the provided Makefile: `gcc -Wall -Wextra -Werror -pedantic -std=gnu89 -g` (no `-O`; `-g` gives line numbers).
- Command: `valgrind --leak-check=full --show-leak-kinds=all --track-origins=yes ./<program> 2>&1 | tee <file>`.
- Under Valgrind the heap addresses differ from the gdb runs (for example `0x4a8d080` vs `0x559d11ca36b0`). Only offsets and relationships matter.
- Related file: `memory_maps.md` (the step "after line 38" of `aliasing_example`).
- "Measured" means printed by Valgrind or the program. "Inference" is my reasoning.

## Program 1: aliasing_example

Source facts: line 12 allocates 20 bytes (5 ints) in `make_numbers`, called from `main` at line 30. Line 34 does `b = a`. Line 38 does `free(a)`. Line 42 reads `b[2]`, line 44 writes `b[3]`, line 45 reads `b[3]`.

### Summary

| # | Valgrind message | Line | Offset in block | Classification |
|---|---|---|---|---|
| 1 | Invalid read of size 4 | 42 | 8 bytes (`b[2]`) | use-after-free (read) |
| 2 | Invalid write of size 4 | 44 | 12 bytes (`b[3]`) | use-after-free (write) |
| 3 | Invalid read of size 4 | 45 | 12 bytes (`b[3]`) | use-after-free (read) |

### Memory object and lifetime violation (all three)

- **Object:** one heap block H of 20 bytes. Valgrind: "Block was alloc'd at malloc <- make_numbers (aliasing_example.c:12) <- main (aliasing_example.c:30)" and "free'd at free <- main (aliasing_example.c:38)".
- **Lifetime of H:** from line 12 to line 38.
- **Misuse:** `free(a)` ended the life of H. `b` is an alias of `a` (line 34 copied the address), so it still holds the address of H. It is a dangling pointer, and the three accesses go through it after H died.
- **Not a buffer overflow:** offsets 8 and 12 are inside the 20 bytes of H. The problem is when the access happens, not where. Valgrind says "free'd" for that reason.
- **Why Valgrind sees it:** Memcheck marks the bytes of a block as not accessible when it is freed and checks every load and store against that state.
- **Link to the memory map:** after line 38, `a` and `b` are still alive and still hold the old address; only H is gone.

### Details per issue

**Issue 1, read at line 42 (`b[2]`).** Reading memory that is no longer owned by the program. Measured: under Valgrind it printed `22` (the old value), in my gdb run the same words had changed (word 2 became `1739280449`). The same code gives different values, which is undefined behavior.

**Issue 2, write at line 44 (`b[3] = 1234`).** A write is more dangerous than a read: it can corrupt the allocator's bookkeeping or the data of a new block that reuses the address. Nothing visible happened here. Inference: with glibc, words 2-3 of a freed small block hold the tcache key (see `memory_maps.md`), so this write may overwrite it. I did not verify that.

**Issue 3, read at line 45 (`b[3]` in `printf`).** Same dead block, same offset as issue 2. It is a separate error context because it is a different instruction. The program printed `1234` back, which proves nothing about validity.

### Heap summary

- `in use at exit: 0 bytes in 0 blocks`, `All heap blocks were freed -- no leaks are possible`.
- `2 allocs, 2 frees`: one is H. Inference: the other pair is the stdio buffer for stdout, released at exit.
- Total bytes: 1,044 when stdout is the terminal and 4,116 when stdout goes through a pipe (`tee`). The difference is 1024 vs 4096 bytes of buffer, plus 20 for H. The total allocated is not a leak indicator; `in use at exit` is.
- `ERROR SUMMARY: 3 errors from 3 contexts`.

## Program 2: heap_example

Source facts: `struct Person { char *name; int age; }`. `person_new` allocates `sizeof(Person)` at line 14 and `len + 1` bytes for the name at line 21. In `main`: `alice` at line 51, `bob` at line 52. Lines 66-67 free `bob->name` then `bob`. Line 69 calls `person_free_partial(alice)`, which only does `free(p)` (line 41).

### Measured

- `HEAP SUMMARY: in use at exit: 6 bytes in 1 blocks`, `total heap usage: 5 allocs, 4 frees, 4,138 bytes allocated`.
- `6 bytes in 1 blocks are definitely lost in loss record 1 of 1`, allocated by `malloc <- person_new (heap_example.c:21) <- main (heap_example.c:51)`.
- `LEAK SUMMARY: definitely lost: 6 bytes in 1 blocks`, `indirectly lost: 0`, `possibly lost: 0`.
- `ERROR SUMMARY: 1 errors from 1 contexts`.

### Issue 1: definitely lost, 6 bytes (leak due to lost ownership)

- **Object:** the name block of Alice: `"Alice"` is 5 characters plus the terminator, so 6 bytes. It was allocated at line 21 during the call at line 51.
- **Owner:** the only pointer to it was `alice->name`, stored inside the Person block A.
- **Misuse:** `person_free_partial(alice)` frees A (line 41) but not `A->name`. After that, the only pointer to the name block lived inside freed memory, and `alice` on the stack points to A, not to the name. When `main` returns, no reachable pointer leads to the name block. The program lost ownership of it without releasing it.
- **Why "definitely lost" and not "indirectly lost":** indirectly lost applies to blocks reachable only from other lost blocks. Here the parent block A was freed, not lost, so the name block has no lost parent. It is not "still reachable" either, because no pointer to it remains.
- **Why there is no invalid access:** Bob is released in the right order (name at line 66, then the struct at line 67), and `person_free_partial` never touches `A->name` after the free. Hypothetical, not run: swapping lines 66 and 67 would make `free(bob->name)` read from a freed struct, which Valgrind would report as an invalid read.
- **The "1 error" in the summary** is this leak. With `--leak-check=full`, a definite leak counts as an error. It is not an invalid read or write.
- **Link to the memory map:** step "after line 69": A is freed and `A.name` is alive with no pointer to it.

### Allocation accounting (consistency check)

- 5 allocs = Person A (16) + name A (6) + Person B (16) + name B (4) + the stdio buffer.
- `4,138 - (16 + 6 + 16 + 4) = 4,096`, the stdout buffer size when output goes through a pipe. This is consistent with `sizeof(Person) = 16`.
- 4 frees = `free(bob->name)`, `free(bob)`, `free(alice)` in `person_free_partial`, and (inference) the stdio buffer at exit.
- 4 program allocations minus 3 program frees leaves 1 live block of 6 bytes, which is exactly the leak.
- Inference: both 16-byte and 6-byte requests use the minimum glibc chunk (0x20), which would explain the `0x20` spacing between the addresses measured in gdb. I did not measure chunk sizes.

## Categories not observed

- **Uninitialized values:** none reported with `--track-origins=yes`. `make_numbers` writes all 5 ints (lines 16-17) and `person_new` copies the name and sets the terminator before returning, so everything read was initialized.
- **Invalid free / double free:** none. Each freed block is freed once.

## AI correction log

Each entry was checked against the source and the Valgrind output.

### 1. Wrong guess about the difference in total bytes allocated
- **What the AI said:** The total changed (1,044 vs 4,116 for the same program) probably because of the extra Valgrind options, or because of the environment.
- **Why it was incorrect:** The numbers do not depend on the options. `1,044 - 20 = 1,024` and `4,116 - 20 = 4,096`, and `heap_example` gives `4,138 - 42 = 4,096`. The 20 bytes are block H, and the rest is the stdio buffer. Its size depends on where stdout goes: terminal vs pipe.
- **How I verified:** I ran the same program with `--log-file` once with stdout on the terminal and once piped to `cat`. The totals were 1,044 and 4,116.
- **Corrected version:** Total bytes allocated includes the library's own buffers and is not evidence of a leak. The leak evidence is `in use at exit` and the loss records.

### 2. Incomplete prediction for aliasing_example
- **What the AI said:** Valgrind would report an invalid read at line 42 and an invalid write at line 44.
- **Why it was incomplete:** There are three errors. Line 45 reads `b[3]` in the `printf` right after the write.
- **How I verified:** `ERROR SUMMARY: 3 errors from 3 contexts`, with an invalid read at `aliasing_example.c:45`.
- **Corrected version:** The summary table lists all three accesses.

### 3. Earlier wrong claim, reused only as a warning
- **What the AI said:** Before seeing the source of `heap_example`, it said the printed addresses showed that there was no `free`.
- **Why it was wrong:** Addresses say nothing about frees. The source has three `free` calls, and Valgrind counts 4 frees in the run.
- **Corrected version:** Claims about frees come from the source or Valgrind, never from addresses.
