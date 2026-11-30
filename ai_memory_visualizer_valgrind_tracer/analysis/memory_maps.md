# Memory Maps

This file describes, step by step, what happens in memory in two programs:
`stack_example.c` and `aliasing_example.c`.

- **Stack**: memory for local variables and function parameters. A function's
  stack frame is created when the function is called and is destroyed when it
  returns.
- **Heap**: memory requested with `malloc`. It stays valid until `free` is
  called on it, no matter which function created it.

On x86-64 Linux the stack grows **toward lower addresses**, so a deeper call
has a frame at a smaller address than its caller.

---

## Program 1: `stack_example.c`

### Summary

- Uses **only stack memory**. There is no `malloc`, so the heap is never used.
- `walk_stack` is recursive: `main` calls `walk_stack(0, 3)`, which calls
  `walk_stack(1, 3)`, and so on down to `walk_stack(3, 3)`.
- Every `walk_stack` call calls `dump_frame` twice: once on entry (`"enter"`)
  and once before returning (`"exit"`).

### Variables per frame

| Function     | Variable    | Storage | Value / meaning                          |
|--------------|-------------|---------|------------------------------------------|
| `walk_stack` | `depth`     | stack   | parameter, 0 to 3                        |
| `walk_stack` | `max_depth` | stack   | parameter, always 3                      |
| `walk_stack` | `marker`    | stack   | `depth * 10` (0, 10, 20, 30)             |
| `dump_frame` | `label`     | stack   | pointer to the string literal "enter"/"exit" (the literal itself is in read-only static memory, not stack or heap) |
| `dump_frame` | `depth`     | stack   | copy of the caller's `depth`             |
| `dump_frame` | `local_int` | stack   | `100 + depth` (100, 101, 102, 103)       |
| `dump_frame` | `local_buf` | stack   | 16 bytes; only `[0]` and `[1]` are set   |
| `dump_frame` | `p_local`   | stack   | holds `&local_int`                       |

### Step-by-step map

**Step 1: `main` calls `walk_stack(0, 3)`**
```
Stack (newest frame first, lower addresses)
  walk_stack  depth=0  max_depth=3  marker=0
  main
Heap: empty
```

**Step 2: `walk_stack(0)` calls `dump_frame("enter", 0)`**
```
Stack
  dump_frame  depth=0  local_int=100  local_buf="A"  p_local=&local_int
  walk_stack  depth=0  marker=0
  main
Heap: empty
```
When `dump_frame` returns, its frame is destroyed: `local_int`, `local_buf`
and `p_local` no longer exist.

**Step 3: recursion down to the deepest point (`depth = 3`)**
```
Stack
  dump_frame  depth=3  local_int=103  local_buf="D"  p_local=&local_int
  walk_stack  depth=3  marker=30
  walk_stack  depth=2  marker=20
  walk_stack  depth=1  marker=10
  walk_stack  depth=0  marker=0
  main
Heap: empty
```
All four `walk_stack` frames exist at the same time. Each has its own
`depth` and `marker`; they are separate variables at different addresses
(each deeper `&marker` is lower than the previous one).

**Step 4: unwinding**

`walk_stack(3)` does not recurse (`3 < 3` is false). It calls
`dump_frame("exit", 3)`, then returns. Then `walk_stack(2)` prints its exit,
and so on. The output order is:
```
enter 0, enter 1, enter 2, enter 3, exit 3, exit 2, exit 1, exit 0
```
Frames are removed in the reverse order they were created (last in, first out).
`marker` printed at exit has the same value and address as at enter for the
same depth, because that `walk_stack` frame stayed alive the whole time.

### Lifetimes

- `marker`, `depth`, `max_depth` (in `walk_stack`): from the call to
  `walk_stack` until that call returns. A frame at depth 0 lives longer than
  all deeper frames.
- `local_int`, `local_buf`, `p_local` (in `dump_frame`): only during one call
  to `dump_frame`. They are created and destroyed **8 times in total**
  (4 enter + 4 exit).

### Aliasing

- `p_local = &local_int`, so `p_local` and `&local_int` print the **same
  address**. They are two names for the same 4 bytes.
- The alias is safe because `p_local` is never used after `dump_frame`
  returns, and it is never returned to the caller.

### Other detail

`local_buf` has 16 bytes, but only `local_buf[0]` (`'A' + depth`, giving
`A`, `B`, `C`, `D`) and `local_buf[1]` (`'\0'`) are written. Bytes 2 to 15
are uninitialized. The program only reads `local_buf[0]`, so this is not a bug.

---
## Program 2: `aliasing_example.c`

### Summary

- `make_numbers` allocates an array of 5 `int` on the **heap** and returns its
  address.
- `main` stores that address in `a`, then copies it into `b`. Now `a` and `b`
  point to the **same heap block**.
- `free(a)` releases the block. `b` is then used to read and write freed
  memory: this is a **use-after-free**.

### Step-by-step map

**Step 1: start of `main`**
```
Stack
  main  a=NULL  b=NULL  n=5
Heap: empty
```

**Step 2: inside `make_numbers(5)`, after `malloc` and the loop**
```
Stack
  make_numbers  n=5  i=5  arr=0xH
  main          a=NULL  b=NULL  n=5
Heap
  0xH: block of 20 bytes (5 * sizeof(int))
       [0]=0  [1]=11  [2]=22  [3]=33  [4]=44
```
(`0xH` stands for the address returned by `malloc`.)

**Step 3: `make_numbers` returns, `a = make_numbers(n)`**
```
Stack
  main  a=0xH  b=NULL  n=5
Heap
  0xH: [0]=0  [1]=11  [2]=22  [3]=33  [4]=44
```
The frame of `make_numbers` is destroyed (`n`, `i`, `arr` no longer exist),
but the **heap block is still valid**. Only the address value was copied from
`arr` into `a`. `main` now owns the block through `a`.

**Step 4: `b = a`**
```
Stack
  main  a=0xH  b=0xH  n=5
Heap
  0xH: [0]=0  [1]=11  [2]=22  [3]=33  [4]=44
```
`b = a` copies the **address**, not the array. There is still only one block.
`a[2]` and `b[2]` both read the same 4 bytes (value 22).

**Step 5: `free(a)`**
```
Stack
  main  a=0xH  b=0xH  n=5
Heap
  0xH: FREED (20 bytes returned to the allocator)
```
`free(a)` does **not** change the value of `a` or `b`. Both still hold `0xH`,
but the block at `0xH` no longer belongs to the program. `a` and `b` are now
**dangling pointers**.

**Step 6: `printf("reading b[2]=%d", b[2])`**

Invalid read of 4 bytes at `0xH + 8` (index 2), inside a freed 20-byte block.
This is undefined behavior: it may print 22, print a different value if the
allocator reused those bytes, or crash.

**Step 7: `b[3] = 1234;` then `printf(..., b[3])`**

Invalid write of 4 bytes at `0xH + 12` (index 3), then another invalid read
at the same place. Writing into freed memory can corrupt the allocator's
internal data and cause a crash later, far from this line.

### Lifetimes

| Object              | Storage | Lifetime                                          |
|---------------------|---------|---------------------------------------------------|
| `n`, `i`, `arr` in `make_numbers` | stack | during the call to `make_numbers` only |
| heap block `0xH`    | heap    | from `malloc` in `make_numbers` until `free(a)` in `main` |
| `a`, `b`, `n` in `main` | stack | the whole run of `main`                      |

The pointer variables `a` and `b` live longer than the block they point to.
That gap (after `free(a)`) is exactly where the bug happens.

### Aliasing and ownership

- `arr` → `a` → `b`: the same address is passed along three variables.
- After `b = a`, `a` and `b` are **aliases**. Freeing through one invalidates
  the other.
- Ownership: `make_numbers` allocates and hands ownership to `main`. `main`
  frees the block once (correct), but keeps using it through `b` (wrong).
- There is **no memory leak**: the block is freed exactly once.
- Errors: 2 invalid reads (`b[2]`, `b[3]`) and 1 invalid write (`b[3] = 1234`),
  all on the freed block.

### Correct fix

Stop using the block after freeing it, and set both aliases to `NULL`:
```c
free(a);
a = NULL;
b = NULL;
```
Or move `free(a)` to after the last use of `b`.

---
## AI Corrections

### Correction 1: stack diagram direction (misleading)

**What the AI produced:** a stack diagram for `stack_example.c` with the
newest frame drawn at the top, labeled "top (last one added)", with no
mention of addresses.

**Why it was misleading:** "top" suggests higher addresses. On x86-64 Linux
the stack grows toward **lower** addresses, so the printed `&marker` for
depth 3 is **smaller** than for depth 0. A reader comparing the diagram with
the real output would think the addresses are wrong.

**Correction:** I added that the stack grows downward and that each deeper
frame has a lower address. The diagram order shows which frame is newest,
not which address is higher.

### Correction 2: same address means same variable (incorrect assumption)

**What the AI stated:** `dump_frame("enter", d)` and `dump_frame("exit", d)`
print the same `&local_int`, as if `local_int` were the same variable that
stayed alive between the two calls.

**Why it was wrong:** `local_int` of the "enter" call is destroyed when that
call returns. The "exit" call creates a **new** `local_int`. The address is
often the same only because both calls start from the same `walk_stack`
frame, so the same stack space is reused. This reuse is not guaranteed by
the C standard; it depends on the compiler.

**Correction:** same address does not mean same object. Each call to
`dump_frame` has its own `local_int`, with a lifetime limited to that call.

### Correction 3: `free` sets the pointer to NULL (common AI mistake)

**What an AI explanation commonly says:** "after `free(a)`, `a` becomes
NULL" or "`a` is invalid but `b` is still fine because it is a separate
pointer".

**Why it is wrong:** `free` takes the pointer **by value**. It cannot change
`a`, and it knows nothing about `b`. Both keep the value `0xH`. Since `b`
points to the same block as `a`, `b` is just as invalid as `a`.

**Correction:** after `free(a)`, both `a` and `b` hold `0xH`, and that address
points to freed memory. Any `b[i]` access is a use-after-free.
