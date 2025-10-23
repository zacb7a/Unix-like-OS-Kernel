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

#include "kernel.h"
#include "config.h"
#include "globals.h"
#include "errno.h"

#include "util/debug.h"
#include "util/list.h"
#include "util/string.h"
#include "util/printf.h"

#include "proc/kthread.h"
#include "proc/proc.h"
#include "proc/sched.h"
#include "proc/proc.h"

#include "mm/slab.h"
#include "mm/page.h"
#include "mm/mmobj.h"
#include "mm/mm.h"
#include "mm/mman.h"

#include "vm/vmmap.h"

#include "fs/vfs.h"
#include "fs/vfs_syscall.h"
#include "fs/vnode.h"
#include "fs/file.h"

proc_t *curproc = NULL; /* global */
static slab_allocator_t *proc_allocator = NULL;

static list_t _proc_list;
static proc_t *proc_initproc = NULL; /* Pointer to the init process (PID 1) */

void proc_init()
{
    list_init(&_proc_list);
    proc_allocator = slab_allocator_create("proc", sizeof(proc_t));
    KASSERT(proc_allocator != NULL);
}

proc_t *
proc_lookup(int pid)
{
    proc_t *p;
    list_iterate_begin(&_proc_list, p, proc_t, p_list_link)
    {
        if (p->p_pid == pid)
        {
            return p;
        }
    }
    list_iterate_end();
    return NULL;
}

list_t *
proc_list()
{
    return &_proc_list;
}

size_t
proc_info(const void *arg, char *buf, size_t osize)
{
    const proc_t *p = (proc_t *)arg;
    size_t size = osize;
    proc_t *child;

    KASSERT(NULL != p);
    KASSERT(NULL != buf);

    iprintf(&buf, &size, "pid:          %i\n", p->p_pid);
    iprintf(&buf, &size, "name:         %s\n", p->p_comm);
    if (NULL != p->p_pproc)
    {
        iprintf(&buf, &size, "parent:       %i (%s)\n",
                p->p_pproc->p_pid, p->p_pproc->p_comm);
    }
    else
    {
        iprintf(&buf, &size, "parent:       -\n");
    }

#ifdef __MTP__
    int count = 0;
    kthread_t *kthr;
    list_iterate_begin(&p->p_threads, kthr, kthread_t, kt_plink)
    {
        ++count;
    }
    list_iterate_end();
    iprintf(&buf, &size, "thread count: %i\n", count);
#endif

    if (list_empty(&p->p_children))
    {
        iprintf(&buf, &size, "children:     -\n");
    }
    else
    {
        iprintf(&buf, &size, "children:\n");
    }
    list_iterate_begin(&p->p_children, child, proc_t, p_child_link)
    {
        iprintf(&buf, &size, "     %i (%s)\n", child->p_pid, child->p_comm);
    }
    list_iterate_end();

    iprintf(&buf, &size, "status:       %i\n", p->p_status);
    iprintf(&buf, &size, "state:        %i\n", p->p_state);

#ifdef __VFS__
#ifdef __GETCWD__
    if (NULL != p->p_cwd)
    {
        char cwd[256];
        lookup_dirpath(p->p_cwd, cwd, sizeof(cwd));
        iprintf(&buf, &size, "cwd:          %-s\n", cwd);
    }
    else
    {
        iprintf(&buf, &size, "cwd:          -\n");
    }
#endif /* __GETCWD__ */
#endif

#ifdef __VM__
    iprintf(&buf, &size, "start brk:    0x%p\n", p->p_start_brk);
    iprintf(&buf, &size, "brk:          0x%p\n", p->p_brk);
#endif

    return size;
}

size_t
proc_list_info(const void *arg, char *buf, size_t osize)
{
    size_t size = osize;
    proc_t *p;

    KASSERT(NULL == arg);
    KASSERT(NULL != buf);

#if defined(__VFS__) && defined(__GETCWD__)
    iprintf(&buf, &size, "%5s %-13s %-18s %-s\n", "PID", "NAME", "PARENT", "CWD");
#else
    iprintf(&buf, &size, "%5s %-13s %-s\n", "PID", "NAME", "PARENT");
#endif

    list_iterate_begin(&_proc_list, p, proc_t, p_list_link)
    {
        char parent[64];
        if (NULL != p->p_pproc)
        {
            snprintf(parent, sizeof(parent),
                     "%3i (%s)", p->p_pproc->p_pid, p->p_pproc->p_comm);
        }
        else
        {
            snprintf(parent, sizeof(parent), "  -");
        }

#if defined(__VFS__) && defined(__GETCWD__)
        if (NULL != p->p_cwd)
        {
            char cwd[256];
            lookup_dirpath(p->p_cwd, cwd, sizeof(cwd));
            iprintf(&buf, &size, " %3i  %-13s %-18s %-s\n",
                    p->p_pid, p->p_comm, parent, cwd);
        }
        else
        {
            iprintf(&buf, &size, " %3i  %-13s %-18s -\n",
                    p->p_pid, p->p_comm, parent);
        }
#else
        iprintf(&buf, &size, " %3i  %-13s %-s\n",
                p->p_pid, p->p_comm, parent);
#endif
    }
    list_iterate_end();
    return size;
}

static pid_t next_pid = 0;

/**
 * Returns the next available PID.
 *
 * Note: Where n is the number of running processes, this algorithm is
 * worst case O(n^2). As long as PIDs never wrap around it is O(n).
 *
 * @return the next available PID
 */
static int
_proc_getid()
{
    proc_t *p;
    pid_t pid = next_pid;
    while (1)
    {
    failed:
        list_iterate_begin(&_proc_list, p, proc_t, p_list_link)
        {
            if (p->p_pid == pid)
            {
                if ((pid = (pid + 1) % PROC_MAX_COUNT) == next_pid)
                {
                    return -1;
                }
                else
                {
                    goto failed;
                }
            }
        }
        list_iterate_end();
        next_pid = (pid + 1) % PROC_MAX_COUNT;
        return pid;
    }
}

/*
 * The new process, although it isn't really running since it has no
 * threads, should be in the PROC_RUNNING state.
 *
 * Don't forget to set proc_initproc when you create the init
 * process. You will need to be able to reference the init process
 * when reparenting processes to the init process.
 */
proc_t *proc_create(char *name)
{
    KASSERT(name != NULL);

    proc_t *p = (proc_t *)slab_obj_alloc(proc_allocator);
    p->p_pid = _proc_getid();

    strncpy(p->p_comm, name, PROC_NAME_LEN);
    p->p_comm[PROC_NAME_LEN - 1] = '\0';

    p->p_state = PROC_RUNNING;
    p->p_status = 0;

    sched_queue_init(&p->p_wait);
    list_init(&p->p_threads);
    list_init(&p->p_children);
    list_init(&p->p_list_link);
    list_init(&(p->p_child_link));
    if (p->p_pid == PID_IDLE)
    {
        p->p_pproc = NULL;
        dbg(DBG_PRINT, "(GRADING1A)\n");
    }
    else
    {
        p->p_pproc = curproc;
        list_insert_head(&curproc->p_children, &p->p_child_link);
        dbg(DBG_PRINT, "(GRADING1C)\n");
    }
    KASSERT(PID_IDLE != p->p_pid || list_empty(&_proc_list));
    dbg(DBG_PRINT, "(GRADING1A 2.a)\n");

    KASSERT(PID_INIT != p->p_pid || PID_IDLE == curproc->p_pid);
    dbg(DBG_PRINT, "(GRADING1A 2.a)\n");

    p->p_state = PROC_RUNNING;
    list_init(&(p->p_wait.tq_list));
    p->p_wait.tq_size = 0;
    p->p_pagedir = pt_get(); // revise later
    list_insert_head(&_proc_list, &p->p_list_link);

    if (p->p_pid == PID_INIT)
    {
        proc_initproc = p;
        dbg(DBG_PRINT, "(GRADING1C)\n");
    }

    dbg(DBG_PRINT, "(GRADING1C)\n");
    return p;
}

/**
 * Cleans up as much as the process as can be done from within the
 * process. This involves:
 *    - Closing all open files (VFS)
 *    - Cleaning up VM mappings (VM)
 *    - Waking up its parent if it is waiting
 *    - Reparenting any children to the init process
 *    - Setting its status and state appropriately
 *
 * The parent will finish destroying the process within do_waitpid (make
 * sure you understand why it cannot be done here). Until the parent
 * finishes destroying it, the process is informally called a 'zombie'
 * process.
 *
 * This is also where any children of the current process should be
 * reparented to the init process (unless, of course, the current
 * process is the init process. However, the init process should not
 * have any children at the time it exits).
 *
 * Note: You do _NOT_ have to special case the idle process. It should
 * never exit this way.
 *
 * @param status the status to exit the process with
 */
void proc_cleanup(int status)
{
    KASSERT(NULL != proc_initproc);
    dbg(DBG_PRINT, "(GRADING1A 2.b)\n");
    KASSERT(1 <= curproc->p_pid);
    dbg(DBG_PRINT, "(GRADING1A 2.b)\n");
    KASSERT(NULL != curproc->p_pproc);
    dbg(DBG_PRINT, "(GRADING1A 2.b)\n");

    ktqueue_t *parentq = &curproc->p_pproc->p_wait;
    // proc_t * parent=curproc->p_pproc;
    sched_broadcast_on(parentq);

    while (!list_empty(&curproc->p_children)) {
        list_link_t *link = curproc->p_children.l_prev; 
	    list_remove(link);
        list_insert_head(&proc_initproc->p_children, link);

        proc_t *child = list_item(link, proc_t, p_child_link);
        child->p_pproc = proc_initproc;
    }

    curproc->p_status = status;
    curproc->p_state = PROC_DEAD;

    KASSERT(NULL != curproc->p_pproc);
    dbg(DBG_PRINT, "(GRADING1A 2.b)\n");
    KASSERT(KT_EXITED == curthr->kt_state); //bug
    dbg(DBG_PRINT, "(GRADING1A 2.b)\n");

    dbg(DBG_PRINT, "(GRADING1A)\n");
}

/*
 * This has nothing to do with signals and kill(1).
 *
 * Calling this on the current process is equivalent to calling
 * do_exit().
 *
 * In Weenix, this is only called from proc_kill_all.
 */
void proc_kill(proc_t *p, int status)
{

    if (p == curproc)
    {
        dbg(DBG_PRINT, "(GRADING1C)\n");
        do_exit(status); /* not return */
    }
    else
    {
        list_t *list = &p->p_threads;
        for (list_t *next = list->l_next; next != list; next = next->l_next)
        {
            sched_cancel(list_item(next, kthread_t, kt_plink));
            // dbg(DBG_PRINT, "(GRADING1C)\n");
        }
        dbg(DBG_PRINT, "(GRADING1C)\n");
    }

    dbg(DBG_PRINT, "(GRADING1C)\n");
}

/*
 * Remember, proc_kill on the current process will _NOT_ return.
 * Don't kill direct children of the idle process.
 *
 * In Weenix, this is only called by sys_halt.
 */
void proc_kill_all()
{
    list_t *plist = (&_proc_list)->l_prev->l_prev->l_prev->l_prev;
    proc_t *proc;
    while (plist != &_proc_list)
    {
        proc = list_item(plist, proc_t, p_list_link);
        if (proc != curproc)
        {
            proc_kill(proc, 0);
            dbg(DBG_PRINT, "(GRADING1C)\n");
        }
        plist = plist->l_prev;
        dbg(DBG_PRINT, "(GRADING1C)\n");
    }

    dbg(DBG_PRINT, "(GRADING1C)\n");
    proc_kill(curproc, 0);
}

/*
 * This function is only called from kthread_exit.
 *
 * Unless you are implementing MTP, this just means that the process
 * needs to be cleaned up and a new thread needs to be scheduled to
 * run. If you are implementing MTP, a single thread exiting does not
 * necessarily mean that the process should be exited.
 */
void proc_thread_exited(void *retval)
{
    list_t *list = &curproc->p_threads;
    list_t *next = list->l_next;
    for (; next != list; next = next->l_next)
    {
        kthread_t *thr = list_item(next, kthread_t, kt_plink);
        // if (thr->kt_cancelled==0){
        //     dbg(DBG_PRINT, "(GRADING1?)\n");
        //     break;
        // }
        dbg(DBG_PRINT, "(GRADING1A)\n");
    }
    if (next == list)
    {
        proc_cleanup((int)retval);
        dbg(DBG_PRINT, "(GRADING1A)\n");
    }

    dbg(DBG_PRINT, "(GRADING1A)\n");
}

/* If pid is -1 dispose of one of the exited children of the current
 * process and return its exit status in the status argument, or if
 * all children of this process are still running, then this function
 * blocks on its own p_wait queue until one exits.
 *
 * If pid is greater than 0 and the given pid is a child of the
 * current process then wait for the given pid to exit and dispose
 * of it.
 *
 * If the current process has no children, or the given pid is not
 * a child of the current process return -ECHILD.
 *
 * Pids other than -1 and positive numbers are not supported.
 * Options other than 0 are not supported.
 */
static proc_t *find_dead_child(proc_t *parent, pid_t want)
{
    proc_t *c;
    list_iterate_begin(&parent->p_children, c, proc_t, p_child_link)
    {
        if ((want == -1 || c->p_pid == want) && c->p_state == PROC_DEAD)
        {
            return c;
        }
    }
    list_iterate_end();
    return NULL;
}

static int has_any_child(proc_t *parent)
{
    return !list_empty(&parent->p_children);
}

static pid_t
reap_child(proc_t *parent, proc_t *child, int *status_out)
{
    KASSERT(parent != NULL && child != NULL);
    KASSERT(child->p_state == PROC_DEAD);

    if (status_out)
    {
        *status_out = child->p_status;
    }

    kthread_t *t;
    list_iterate_begin(&child->p_threads, t, kthread_t, kt_plink)
    {
        KASSERT(t->kt_state == KT_EXITED);
        kthread_destroy(t);
    }
    list_iterate_end();

    if (list_link_is_linked(&child->p_child_link))
    {
        list_remove(&child->p_child_link);
    }
    list_remove(&child->p_list_link);

#if 0
    if (child->p_pagedir) {
            pt_destroy_pagedir(child->p_pagedir);
            child->p_pagedir = NULL;
    }
#endif

    /*
     *
     *
     * #ifdef __VM__
     *   if (child->p_vmmap) { vmmap_destroy(child->p_vmmap); child->p_vmmap = NULL; }
     * #endif
     * #ifdef __VFS__
     *   if (child->p_cwd)   { vput(child->p_cwd); child->p_cwd = NULL; }
     *   for (int i=0; i<NFILES; ++i) if (child->p_files[i]) fput(child->p_files[i]);
     * #endif
     */

    pid_t cpid = child->p_pid;
    slab_obj_free(proc_allocator, child);
    return cpid;
}

pid_t do_waitpid(pid_t pid, int options, int *status)
{

    if (options != 0)
        return -EINVAL;

    proc_t *parent = curproc;
    KASSERT(parent != NULL);

    if (!has_any_child(parent))
        return -ECHILD;

    if (pid == -1)
    {
        for (;;)
        {
            proc_t *z = find_dead_child(parent, -1);
            if (z != NULL)
            {
                proc_t *p = z;
                KASSERT(NULL != p);
                dbg(DBG_PRINT, "(GRADING1A 2.c)\n");

                KASSERT(-1 == pid || p->p_pid == pid);
                dbg(DBG_PRINT, "(GRADING1A 2.c)\n");

                KASSERT(NULL != p->p_pagedir);
                dbg(DBG_PRINT, "(GRADING1A 2.c)\n");

                return reap_child(parent, z, status);
            }

            sched_sleep_on(&parent->p_wait);
        }
    }
    else if (pid > 0)
    {
        proc_t *target = NULL, *c;
        list_iterate_begin(&parent->p_children, c, proc_t, p_child_link)
        {
            if (c->p_pid == pid)
            {
                target = c;
                break;
            }
        }
        list_iterate_end();
        if (target == NULL)
            return -ECHILD;

        for (;;)
        {
            if (target->p_state == PROC_DEAD)
            {
                proc_t *p = target;
                KASSERT(NULL != p);
                dbg(DBG_PRINT, "(GRADING1A 2.c)\n");

                KASSERT(-1 == pid || p->p_pid == pid);
                dbg(DBG_PRINT, "(GRADING1A 2.c)\n");

                KASSERT(NULL != p->p_pagedir);
                dbg(DBG_PRINT, "(GRADING1A 2.c)\n");
                return reap_child(parent, target, status);
            }
            sched_sleep_on(&parent->p_wait);
        }
    }
    else
    {
        return -EINVAL;
    }
}

/*
 * Cancel all threads and join with them (if supporting MTP), and exit from the current
 * thread.
 *
 * @param status the exit status of the process
 */
void do_exit(int status)
{
    // NOT_YET_IMPLEMENTED("PROCS: do_exit");

    dbg(DBG_PRINT, "(GRADING1C)\n");
    kthread_cancel(curthr, (void *)status);
}
