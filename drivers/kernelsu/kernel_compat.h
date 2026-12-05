#ifndef __KSU_H_KERNEL_COMPAT
#define __KSU_H_KERNEL_COMPAT

#include <linux/fs.h>
#include <linux/version.h>

/*
 * ksu_copy_from_user_retry
 * try nofault copy first, if it fails, try with plain
 * paramters are the same as copy_from_user
 * 0 = success
 */
static long ksu_copy_from_user_retry(void *to, const void __user *from,
                                     unsigned long count)
{
#if LINUX_VERSION_CODE >= KERNEL_VERSION(5, 4, 0)
    long ret = copy_from_user_nofault(to, from, count);
    if (likely(!ret))
        return ret;
#endif
    // we faulted! fallback to slow path
    return copy_from_user(to, from, count);
}

/*
 * TWA_RESUME was introduced in kernel 5.8 for task_work_add().
 * Provide a fallback for kernel 4.14.
 */
#if LINUX_VERSION_CODE < KERNEL_VERSION(5, 8, 0) && !defined(TWA_RESUME)
#define TWA_RESUME true
#endif

#endif
