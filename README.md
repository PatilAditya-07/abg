# abg

A small command-line debugger for x86-64 Linux, written in C++ using `ptrace`. This is the first stage of a time-travel debugger. It currently supports forward execution and inspection of a single-threaded program.

## Commands

| Input | Action |
| --- | --- |
| `s` | Step one machine instruction. |
| `c` | Continue until the next stop or exit. |
| Ctrl+C | Pause a running target and inspect its state. |
| `d` | Detach and wait for the target to finish. |

## Build and run

Use an x86-64 Linux environment with G++ and permission to trace a child process. I developed this on Ubuntu under WSL. The debugger accepts an executable path followed by its arguments.

```bash
g++ -g abg.cpp -o abg
g++ -g -O0 -fno-omit-frame-pointer target.cpp -o target
./abg ./target
```

At the first `abg>` prompt, press `c` to reach the breakpoint in `main()`. Press `s` a few times to step into `compute()`, then `c` to finish. The program prints `Answer = 27` and exits with status 0.

To try pausing a running process, run `./abg /bin/sleep 30`, enter `c`, then press Ctrl+C. You can inspect the registers at the prompt and continue with `c`.

## Process control

I started with the same `fork()` and `execv()` sequence I used in my shell. The parent runs the debugger. The child calls `PTRACE_TRACEME` and loads the target using `execv(argv[1], argv + 1)`. This skips the debugger's name and passes the remaining arguments to the target.

The parent calls `waitpid()` at the start of each iteration. If the child has stopped, I can inspect it. If it has exited or died from a signal, I print the exit status or signal number and end the loop.

| Operation | How I used it |
| --- | --- |
| `PTRACE_TRACEME` | The child asks its parent to trace it. The first stop comes after a successful `execv()`. |
| `PTRACE_SINGLESTEP` | `s` runs one machine instruction. A completed step normally produces a `SIGTRAP` stop. |
| `PTRACE_CONT` | `c` resumes execution until the next stop or termination. |
| `PTRACE_DETACH` | `d` ends tracing and resumes the child. The parent still waits for it to finish. |
| `PTRACE_GETREGS` | Copies the stopped child's registers into a `user_regs_struct`. |
| `PTRACE_PEEKDATA` | Reads one word from the child's memory. I used the address in RSP. |

## Register and memory inspection

I compiled `target.cpp` with debug symbols, disabled optimization and kept frame pointers so I could follow the function calls. `main()` calls `compute(4)`, which calls `square(5)`. The square is 25, and `compute()` adds 2.

| Value | What it tells me |
| --- | --- |
| RIP | The address of the next instruction at a normal step stop. |
| RSP | The address of the top of the stack. |
| RBP | The base of the current stack frame once the function sets up its frame pointer. |
| RAX | A general-purpose register. These functions return their integer results in its lower 32 bits, called EAX. |
| `[RSP]` | The eight bytes stored at the address in RSP. Right after a `call`, these hold the return address. |

## Implementation notes

- **When to wait.** My first loop asked for a command before checking whether the child had stopped. I moved `waitpid()` to the top. I also kept invalid input inside the prompt loop because the child is already stopped and there is no new event to wait for.
- **Why sleep survived SIGTERM.** I ran `./abg /bin/sleep 100` and sent `SIGTERM` from another terminal. The debugger reported signal 15, but sleep eventually exited with status 0. I had passed 0 as the fourth argument to `PTRACE_CONT`, suppressing the signal. I now forward `SIGTERM` immediately and wait for the next event.
- **Why Ctrl+C resumed the child.** Both processes share the foreground process group. I made only the parent ignore `SIGINT`. My first attempt called `PTRACE_CONT` as soon as the child stopped, so it ran again before I could inspect it. Now the debugger returns to the prompt and suppresses `SIGINT` when I resume.
- **Why only RIP seemed to change.** I was stepping through startup code before `main()`. Many instructions leave RSP and RBP alone. I added `asm volatile("int3");` inside `main()` to stop just before the function call. This explains the two traps in the demo, one after loading the program and one at the breakpoint.

## How this helps with time travel

Consider one `call` instruction. It changes RIP, subtracts 8 from RSP and writes a return address to the stack. If I only move RIP back and execute the call again, the CPU pushes another return address. The stack is now 16 bytes below where it started.

To undo that call exactly, I would need the old register values and the bytes overwritten on the stack. This debugger already gives me a place to inspect that state between instructions. Saving and restoring it is the next step.

## References

- [Linux ptrace manual](https://man7.org/linux/man-pages/man2/ptrace.2.html)
- [Linux waitpid manual](https://man7.org/linux/man-pages/man2/waitpid.2.html)
- [Linux signals manual](https://man7.org/linux/man-pages/man7/signal.7.html)
- [My minimal unix shell: ash](https://github.com/PatilAditya-07/ash_m4shell)
