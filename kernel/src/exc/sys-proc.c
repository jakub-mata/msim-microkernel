#include <proc/process.h>

/** Spawn a process from a file inode.
 *
 * @return pid_t Pid of the new process.
 */
static int sys_proc_spawn(uint16_t proc_ino);

/** Waits for the process identified with the pid
 *
 * @return int exit code
 */
static int sys_proc_wait(pid_t pid);

int sys_proc_spawn(uint16_t proc_ino) {
    process_t* process = NULL;
    errno_t err = process_spawn(&process, proc_ino);
    if (err != EOK) {
        dprintk("Failed to spawn process.\n");
        return -1;
    }

    pid_t pid = process->pid;
    dprintk("Spawned process with pid %d.\n", pid);
    return pid;
}

int sys_proc_wait(pid_t pid) {
    process_t* process = process_get_by_pid(pid);
    if (process == NULL) {
        dprintk("Process with pid %d not found.\n", pid);
        return -1;
    }

    int exit_code;
    errno_t err = process_join(process, &exit_code);
    if (err != EOK) {
        dprintk("Failed to join process.\n");
        return -1;
    }

    dprintk("Process with pid %d joined with exit code %d.\n", pid, exit_code);
    return exit_code;
}