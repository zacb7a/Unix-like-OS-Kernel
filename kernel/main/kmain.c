/******************************************************************************/
/* Important Fall 2025 CSCI 402 usage information:                            */
/*                                                                            */
/* This fils is part of CSCI 402 kernel programming assignments at USC.       */
/*         53616c7465645f5fd1e93dbf35cbffa3aef28f8c01d8cf2ffc51ef62b26a       */
/*         f9bda5a68e5ed8c972b17bab0f42e24b19daa7bd408305b1f7bd6c7208c1       */
/*         0e36230e913039b3046dd5fd0ba706a624d33dbaa4d6aab02c82fe09f561       */
/*         01b0fd977b0051f0b0ce0c69f7db857b1b5e007be2db6d42894bf93de848       */
/*         806d9152bd5715e9                                                   */
/* Please understand that you are NOT permitted to distribute or publically   */
/*         display a copy of this file (or ANY PART of it) for any reason.    */
/* If anyone (including your prospective employer) asks you to post the code, */
/*         you must inform them that you do NOT have permissions to do so.    */
/* You are also NOT permitted to remove or alter this comment block.          */
/* If this comment block is removed or altered in a submitted file, 20 points */
/*         will be deducted.                                                  */
/******************************************************************************/

#include "types.h"
#include "globals.h"
#include "kernel.h"
#include "errno.h"

#include "util/gdb.h"
#include "util/init.h"
#include "util/debug.h"
#include "util/string.h"
#include "util/printf.h"

#include "mm/mm.h"
#include "mm/page.h"
#include "mm/pagetable.h"
#include "mm/pframe.h"

#include "vm/vmmap.h"
#include "vm/shadowd.h"
#include "vm/shadow.h"
#include "vm/anon.h"

#include "main/acpi.h"
#include "main/apic.h"
#include "main/interrupt.h"
#include "main/gdt.h"

#include "proc/sched.h"
#include "proc/proc.h"
#include "proc/kthread.h"

#include "drivers/dev.h"
#include "drivers/blockdev.h"
#include "drivers/disk/ata.h"
#include "drivers/tty/virtterm.h"
#include "drivers/pci.h"

#include "api/exec.h"
#include "api/syscall.h"

#include "fs/vfs.h"
#include "fs/vnode.h"
#include "fs/vfs_syscall.h"
#include "fs/fcntl.h"
#include "fs/stat.h"

#include "test/kshell/kshell.h"
#include "test/s5fs_test.h"

GDB_DEFINE_HOOK(initialized)

extern void *faber_thread_test(int, void *);
extern void *sunghan_test(int, void *);
extern void *sunghan_deadlock_test(int, void *);

void      *bootstrap(int arg1, void *arg2);
void      *idleproc_run(int arg1, void *arg2);
kthread_t *initproc_create(void);
void      *initproc_run(int arg1, void *arg2);
void      *final_shutdown(void);

/**
 * This function is called from kmain, however it is not running in a
 * thread context yet. It should create the idle process which will
 * start executing idleproc_run() in a real thread context.  To start
 * executing in the new process's context call context_make_active(),
 * passing in the appropriate context. This function should _NOT_
 * return.
 *
 * Note: Don't forget to set curproc and curthr appropriately.
 *
 * @param arg1 the first argument (unused)
 * @param arg2 the second argument (unused)
 */
void * bootstrap(int arg1, void *arg2)
{
        /* If the next line is removed/altered in your submission, 20 points will be deducted. */
        dbgq(DBG_TEST, "SIGNATURE: 53616c7465645f5fa38594d2c95304f76d348bcfd6e186d8866d87204070198335c460fc086c5186891457a71f764129\n");
        /* necessary to finalize page table information */
        pt_template_init();

        proc_t *idle = proc_create("idle");
        KASSERT(idle != NULL && idle->p_pid == PID_IDLE);

        kthread_t *idle_thr = kthread_create(idle, idleproc_run, 0, NULL);
        KASSERT(idle_thr != NULL);

        curproc = idle;
        curthr  = idle_thr;

        KASSERT(NULL != curproc);                 
        dbg(DBG_PRINT, "(GRADING1A 1.a)\n");

        KASSERT(PID_IDLE == curproc->p_pid);      
        dbg(DBG_PRINT, "(GRADING1A 1.a)\n");

        KASSERT(NULL != curthr);                   
        dbg(DBG_PRINT, "(GRADING1A 1.a)\n");

        curthr->kt_state = KT_RUN;

	dbg(DBG_PRINT, "(GRADING1C)\n");

        context_make_active(&curthr->kt_ctx);
        
        panic("weenix returned to bootstrap()!!! BAD!!!\n");
        return NULL;
}

/**
 * Once we're inside of idleproc_run(), we are executing in the context of the
 * first process-- a real context, so we can finally begin running
 * meaningful code.
 *
 * This is the body of process 0. It should initialize all that we didn't
 * already initialize in kmain(), launch the init process (initproc_run),
 * wait for the init process to exit, then halt the machine.
 *
 * @param arg1 the first argument (unused)
 * @param arg2 the second argument (unused)
 */
void *idleproc_run(int arg1, void *arg2)
{
        int status;

        kthread_t *initthr = initproc_create();
        KASSERT(initthr != NULL && initthr->kt_proc != NULL);
        pid_t initpid = initthr->kt_proc->p_pid;
        KASSERT(initpid == PID_INIT);

        init_call_all();
        GDB_CALL_HOOK(initialized);
        intr_enable();
        sched_make_runnable(initthr);

        pid_t r = do_waitpid(initpid, 0, &status);
        KASSERT(r == initpid);



#ifdef __VFS__
        /* Once you have VFS remember to set the current working directory
         * of the idle and init processes */
        NOT_YET_IMPLEMENTED("VFS: idleproc_run");

        /* Here you need to make the null, zero, and tty devices using mknod */
        /* You can't do this until you have VFS, check the include/drivers/dev.h
         * file for macros with the device ID's you will need to pass to mknod */
        NOT_YET_IMPLEMENTED("VFS: idleproc_run");
#endif
       
        return final_shutdown();
}


/**
 * This function, called by the idle process (within 'idleproc_run'), creates the
 * process commonly refered to as the "init" process, which should have PID 1.
 *
 * The init process should contain a thread which begins execution in
 * initproc_run().
 *
 * @return a pointer to a newly created thread which will execute
 * initproc_run when it begins executing
 */
kthread_t *
initproc_create(void)
{
        proc_t *initp = proc_create("init");
        // KASSERT(initp != NULL);
        // KASSERT(initp->p_pid == PID_INIT);

        kthread_t *initthr = kthread_create(initp, initproc_run, 0, NULL);
        // KASSERT(initthr != NULL);

        KASSERT(NULL != initp);
        dbg(DBG_PRINT, "(GRADING1A 1.b)\n");

        KASSERT(PID_INIT == initp->p_pid);
        dbg(DBG_PRINT, "(GRADING1A 1.b)\n");

        KASSERT(NULL != initthr);
        dbg(DBG_PRINT, "(GRADING1A 1.b)\n");

	dbg(DBG_PRINT, "(GRADING1C)\n");

        return initthr;  /* 由 idleproc_run 再 sched_make_runnable(initthr) */
}


/**
 * The init thread's function changes depending on how far along your Weenix is
 * developed. Before VM/FI, you'll probably just want to have this run whatever
 * tests you've written (possibly in a new process). After VM/FI, you'll just
 * exec "/sbin/init".
 *
 * Both arguments are unused.
 *
 * @param arg1 the first argument (unused)
 * @param arg2 the second argument (unused)
 */

#ifdef __DRIVERS__
#include "test/kshell/kshell.h"

static int cmd_faber(kshell_t *ksh, int argc, char **argv)
{
    proc_t *p = proc_create("faber");
    KASSERT(p);
    kthread_t *t = kthread_create(p, faber_thread_test, 10, NULL); /* arg1 可设为 CS402TESTS(=10) */
    KASSERT(t);
    sched_make_runnable(t);
    int status = 0; do_waitpid(p->p_pid, 0, &status);
    return 0;
}

static int cmd_sunghan(kshell_t *ksh, int argc, char **argv)
{
    proc_t *p = proc_create("sunghan");
    KASSERT(p);
    kthread_t *t = kthread_create(p, sunghan_test, 0, NULL);
    KASSERT(t);
    sched_make_runnable(t);
    int status = 0; do_waitpid(p->p_pid, 0, &status);
    return 0;
}

static int cmd_deadlock(kshell_t *ksh, int argc, char **argv)
{
    proc_t *p = proc_create("sunghan_dl");
    KASSERT(p);
    kthread_t *t = kthread_create(p, sunghan_deadlock_test, 0, NULL);
    KASSERT(t);
    sched_make_runnable(t);
    int status = 0; do_waitpid(p->p_pid, 0, &status);
    return 0;
}
#endif /* __DRIVERS__ */

/* --------------------- initproc_run  --------------------- */
void *initproc_run(int arg1, void *arg2)
{
#ifndef __DRIVERS__
    do_exit(0);
    return NULL; /* not reached */
#else
    kshell_add_command("faber",   cmd_faber,    "run faber_thread_test");
    kshell_add_command("sunghan", cmd_sunghan,  "run sunghan_test");
    kshell_add_command("deadlk",  cmd_deadlock, "run sunghan_deadlock_test");

//     proc_t *ksproc = proc_create("kshell");
//     KASSERT(ksproc != NULL);
//     kthread_t *ksthr  = kthread_create(ksproc, kshell_proc_run, 0 /* tty0 */, NULL);
//     KASSERT(ksthr != NULL);
//     sched_make_runnable(ksthr);

//     int status = 0;
//     do_waitpid(ksproc->p_pid, 0, &status);
//     do_exit(0);
//     return NULL; /* not reached */

        int err = 0;
        kshell_t *ksh = kshell_create(0 /* tty0 */);
        KASSERT(ksh && "did not create a kernel shell as expected");

        while ((err = kshell_execute_next(ksh)) > 0) { /* loop */ }

        KASSERT(err == 0 && "kernel shell exited with an error\n");
        kshell_destroy(ksh);

        return NULL;
#endif
}

