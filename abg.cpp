#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <iostream>
#include <sys/ptrace.h>
#include <sys/user.h>
#include <sys/wait.h>
#include <unistd.h>

using namespace std;

void inspect(pid_t pid) {
    user_regs_struct regs{};
    if (ptrace(PTRACE_GETREGS, pid, nullptr, &regs) == -1) {
        perror("PTRACE_GETREGS");
        return;
    }

    cout << hex
         << "RIP: 0x" << regs.rip << "    RSP: 0x" << regs.rsp << '\n'
         << "RBP: 0x" << regs.rbp << "    RAX: 0x" << regs.rax << '\n'
         << dec;

    // A successful read can also return -1.
    errno = 0;
    long word = ptrace(PTRACE_PEEKDATA, pid, reinterpret_cast<void*>(regs.rsp), nullptr);
    if (word == -1 && errno != 0) {
        perror("PTRACE_PEEKDATA");
    } else {
        cout << "[RSP]: 0x" << hex << static_cast<unsigned long>(word) << dec << '\n';
    }
}

int main(int argc, char** argv) {
    if (argc < 2) {
        cerr << "Usage: " << argv[0] << " <executable> [arguments...]\n";
        return 1;
    }

    pid_t pid = fork();
    if (pid == -1) {
        perror("fork");
        return 1;
    }

    if (pid == 0) {
        if (ptrace(PTRACE_TRACEME, 0, nullptr, nullptr) == -1) {
            perror("PTRACE_TRACEME");
            _exit(1);
        }
        execv(argv[1], argv + 1);
        perror("execv");
        _exit(67);
    }

    // Only the parent ignores Ctrl+C. The child's SIGINT produces a trace stop.
    struct sigaction sa{};
    sa.sa_handler = SIG_IGN;
    sigemptyset(&sa.sa_mask);
    if (sigaction(SIGINT, &sa, nullptr) == -1) {
        perror("sigaction");
        kill(pid, SIGKILL);
        while (waitpid(pid, nullptr, 0) == -1 && errno == EINTR) {}
        return 1;
    }

    cout << "Target: " << argv[1] << "    PID: " << pid << '\n'
         << "s = step    c = continue    d = detach    Ctrl+C = pause\n";

    while (true) {
        int status;
        if (waitpid(pid, &status, 0) == -1) {
            if (errno == EINTR) continue;
            perror("waitpid");
            return 1;
        }

        if (WIFEXITED(status)) {
            cout << "Child exited with status " << WEXITSTATUS(status) << '\n';
            break;
        }
        if (WIFSIGNALED(status)) {
            int sig = WTERMSIG(status);
            cout << "Child terminated by signal " << sig << " (" << strsignal(sig) << ")\n";
            break;
        }
        if (!WIFSTOPPED(status)) continue;

        int sig = WSTOPSIG(status);
        cout << "\nStopped by signal " << sig << " (" << strsignal(sig) << ")\n";
        if (sig == SIGTERM) {
            if (ptrace(PTRACE_CONT, pid, nullptr, SIGTERM) == -1) {
                perror("PTRACE_CONT");
                return 1;
            }
            continue;
        }

        inspect(pid);

        // Consume debugger traps and pause requests. Forward other signals on resume.
        int pending = (sig == SIGTRAP || sig == SIGINT || sig == SIGSTOP) ? 0 : sig;
        while (true) {
            cout << "abg> " << flush;
            char opt;
            if (!(cin >> opt)) opt = 'd';

            auto request = PTRACE_CONT;
            switch (opt) {
                case 's': request = PTRACE_SINGLESTEP; break;
                case 'c': request = PTRACE_CONT; break;
                case 'd': request = PTRACE_DETACH; break;
                default:
                    cout << "Invalid command. Use s, c or d.\n";
                    continue;
            }

            if (ptrace(request, pid, nullptr, pending) == -1) {
                perror("ptrace");
                return 1;
            }
            if (opt == 'd') cout << "Detached. Waiting for child to exit.\n" << flush;
            break;
        }
    }
    return 0;
}
