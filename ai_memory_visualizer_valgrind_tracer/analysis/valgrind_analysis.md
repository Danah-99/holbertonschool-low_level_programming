# Valgrind Analysis

Programs analyzed: `aliasing_example.c` and `heap_example.c`.

Both were compiled with `-g` (so Valgrind can report line numbers) and run with:
```
valgrind --leak-check=full --show-leak-kinds=all --track-origins=yes ./<program>
```

- `--leak-check=full`: shows where each leaked block was allocated.
- `--show-leak-kinds=all`: shows every leak category (definitely, indirectly, possibly, still reachable).
- `--track-origins=yes`: shows where uninitialized values come from.

---

## Program 1: `aliasing_example.c`

### Valgrind summary
```
ERROR SUMMARY: 3 errors from 3 contexts
All heap blocks were freed -- no leaks are possible
total heap usage: 2 allocs, 2 frees, 1,044 bytes allocated
```

### Memory object involved

One heap block of **20 bytes** (`5 * sizeof(int)`), allocated by `malloc` in
`make_numbers` (line 12), called from `main` (line 30).
Its address is stored in `a`, and `b = a` makes `b` an **alias** of the same block.
The block is freed by `free(a)` at line 38. After that, `a` and `b` still hold
the same address, but it no longer belongs to the program (dangling pointers).

### Error 1: Invalid read of size 4 (line 42)
```
Invalid read of size 4
   at main (aliasing_example.c:42)
 Address 0x4a8c488 is 8 bytes inside a block of size 20 free'd
   at free
   by main (aliasing_example.c:38)
 Block was alloc'd at
   at malloc
   by make_numbers (aliasing_example.c:12)
   by main (aliasing_example.c:30)
```
- **Type:** use-after-free (read).
- **Code:** `printf("  reading b[2]=%d\n", b[2]);`
- **Object:** the 20-byte block. Offset 8 / `sizeof(int)` 4 = index **2**, so this is `b[2]`.
- **Cause:** the block's lifetime ended at line 38 (`free(a)`). `b` is an alias of `a`,
  so freeing through `a` also invalidates every access through `b`.
  Reading 4 bytes (one `int`) from it is an invalid read.
- **Note:** the program still printed `22`. The freed memory had not been reused
  yet, so the old value was still there. That does not make the read valid;
  it is undefined behavior.

### Error 2: Invalid write of size 4 (line 44)
```
Invalid write of size 4
   at main (aliasing_example.c:44)
 Address 0x4a8c48c is 12 bytes inside a block of size 20 free'd
```
- **Type:** use-after-free (write).
- **Code:** `b[3] = 1234;`
- **Object:** same 20-byte block. Offset 12 / 4 = index **3**.
- **Cause:** writing into memory that was already returned to the allocator.
  This is more dangerous than a read: it can overwrite the allocator's internal
  data or another object that later reuses this memory.

### Error 3: Invalid read of size 4 (line 45)
```
Invalid read of size 4
   at main (aliasing_example.c:45)
 Address 0x4a8c48c is 12 bytes inside a block of size 20 free'd
```
- **Type:** use-after-free (read).
- **Code:** `printf("  wrote b[3]=%d\n", b[3]);`
- **Object:** same block, index 3 (the address just written in Error 2).
- **Cause:** same freed block, read back through the dangling alias `b`.

### Leaks
None. The 20-byte block is freed exactly once at line 38.
The bug is not a missing `free`, but using the memory **after** `free`.

### Link to memory map (Task 0)
The memory map showed `a = 0xH` and `b = 0xH` after `b = a`, and that `free(a)`
does not change either pointer. Valgrind confirms this: all three errors are
inside the same 20-byte block that was freed at line 38, and accessed through `b`.

---
## Program 2: `heap_example.c`

### Valgrind summary
```
in use at exit: 6 bytes in 1 blocks
total heap usage: 5 allocs, 4 frees, 1,066 bytes allocated

6 bytes in 1 blocks are definitely lost in loss record 1 of 1
   at malloc
   by person_new (heap_example.c:21)
   by main (heap_example.c:51)

LEAK SUMMARY:
   definitely lost: 6 bytes in 1 blocks
ERROR SUMMARY: 1 errors from 1 contexts
```

### Heap objects created

| Object | Size | Allocated at | Freed? |
|---|---|---|---|
| `alice` (struct `Person`) | 16 bytes | line 14, from line 51 | yes, by `person_free_partial(alice)` |
| `alice->name` (`"Alice"` + `'\0'`) | **6 bytes** | line 21, from line 51 | **no** |
| `bob` (struct `Person`) | 16 bytes | line 14, from line 52 | yes, `free(bob)` |
| `bob->name` (`"Bob"` + `'\0'`) | 4 bytes | line 21, from line 52 | yes, `free(bob->name)` |
| stdout buffer (from `printf`) | 1024 bytes | inside the C library | yes, at exit |

Total: 16 + 6 + 16 + 4 + 1024 = **1,066 bytes**, 5 allocs, 4 frees.
This matches the heap summary exactly.

### Error: 6 bytes definitely lost
- **Type:** memory leak, **definitely lost** (leak due to lost ownership).
- **Object:** the 6-byte string `"Alice"` allocated at line 21 (`p->name = malloc(len + 1)`)
  during `person_new("Alice", 30)` (line 51). `len` is 5, so `len + 1` = 6 bytes.
- **Cause:** `person_free_partial(alice)` calls `free(p)` on the struct only.
  The only pointer to the 6-byte string was the field `alice->name`, which lives
  **inside** the struct. When the struct is freed, that pointer is destroyed with it.
  Now no pointer anywhere in the program holds the string's address, so it can
  never be freed. This is why Valgrind says **definitely** lost.
- **Why bob does not leak:** `main` frees in the correct order:
  `free(bob->name)` first (child), then `free(bob)` (parent).
- **Correct order for alice:** free the name before the struct:
  ```c
  free(p->name);
  free(p);
  ```

### No invalid reads or writes
All accesses happen while the blocks are alive, so there are no
`Invalid read` / `Invalid write` errors, and no uninitialized values.

---

## AI Corrections

### Correction 1: "the program allocated 1,044 bytes" (incorrect)

**AI interpretation:** for `aliasing_example`, Valgrind reports
`2 allocs, 2 frees, 1,044 bytes allocated`, so the program allocated 1,044 bytes
and made two allocations.

**Why it is wrong:** the code calls `malloc` **once**, for 20 bytes
(`5 * sizeof(int)`). The second allocation (1,024 bytes) is the stdout buffer
created internally by the C library the first time `printf` writes.
20 + 1,024 = 1,044. The same buffer explains `heap_example`:
1,066 - 1,024 = 42 bytes = 16 + 6 + 16 + 4 from the code.

**How I verified it:** I counted the `malloc` calls in the code and their sizes,
and the difference with the Valgrind total is exactly 1,024 in both programs.

### Correction 2: "alice's name is indirectly lost" (incorrect classification)

**AI interpretation:** the name string is reachable only through the struct,
so it should be reported as **indirectly lost**.

**Why it is wrong:** "indirectly lost" means the block is only reachable from
**another leaked block**. Here, the parent block (the `alice` struct) was **not**
leaked: it was freed. After that free, nothing points to the string at all,
so it is **definitely lost**. Valgrind's output confirms:
`definitely lost: 6 bytes`, `indirectly lost: 0 bytes`.
If the code had leaked the whole struct (no `free` at all), then the struct
would be definitely lost and the name would be indirectly lost.

### Correction 3: "b[2] printed 22, so the read is fine" (misleading)

**AI interpretation:** the output shows `reading b[2]=22`, the correct value,
so the access after `free` is harmless.

**Why it is wrong:** the value is still there only because the allocator has
not reused those bytes yet. The block's lifetime ended at line 38, so any access
is undefined behavior. Valgrind reports it as an invalid read regardless of the
value printed. With different allocation patterns, the same line could print
garbage or crash.
