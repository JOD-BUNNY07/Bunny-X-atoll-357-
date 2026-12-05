#include <linux/version.h>

#if LINUX_VERSION_CODE >= KERNEL_VERSION(5, 0, 0)
/*
 * selinux_hide.c depends on SELinux internal structures and functions
 * (struct selinux_policy, security_context_to_sid_with_policy, etc.)
 * that don't exist in kernel 4.14's public headers.
 * This file is only compiled on kernels >= 5.0.
 */
#include "selinux_hide.h"
#include "infra/symbol_resolver.h"
#include "linux/jump_label.h"
#include "linux/rcupdate.h"
#include "selinux/sepolicy.h"
#include "selinux/selinux.h"
#include "ss/policydb.h"
#include <linux/audit.h>
#include <linux/capability.h>
#include <linux/cred.h>
#include <linux/cpu.h>
#include <linux/memory.h>
#include <linux/uaccess.h>
#include <linux/init.h>
#include <linux/printk.h>
#include <linux/string.h>
#include <linux/fs.h>
#include <asm-generic/errno-base.h>
#include <net/genetlink.h>
#include <linux/moduleparam.h>
#include <linux/mutex.h>
#include <linux/security.h>
#include <linux/xattr.h>
// security/selinux/include/security.h
#include <security.h>
#include <ss/context.h>
#include <ss/services.h>
#include <ss/mls.h>
#include <ss/conditional.h>
#include "avc.h"

static DEFINE_MUTEX(selinux_hide_mutex);
static bool ksu_selinux_hide_enabled __read_mostly = false;
static bool ksu_selinux_hide_running __read_mostly = false;
static bool ksu_selinux_hide_keep_backup __read_mostly = false;

static write_op_fn *selinux_write_op;

static int security_context_to_sid_with_policy(struct selinux_policy *policy, const char *scontext, u32 scontext_len,
                                               u32 *sid, u32 def_sid, gfp_t gfp, void (*audit)(void *), void *audit_data);
static int security_sid_to_context_with_policy(struct selinux_policy *policy, u32 sid, char **scontext,
                                               u32 *scontext_len);
static int security_context_to_sid_live(const char *scontext, u32 scontext_len, u32 *sid);
static void security_compute_av_user_with_policy(struct selinux_policy *policy, u32 ssid, u32 tsid, u16 tclass,
                                                 struct av_decision *avd);
static void (*security_dump_masked_av_fn)(struct policydb *policydb, struct context *scontext, struct context *tcontext,
                                          struct av_decision *avd);
static void (*context_struct_compute_av_fn)(struct policydb *policydb, struct context *scontext,
                                            struct context *tcontext, struct av_decision *avd);

static write_op_fn *context_write, *access_write;
static write_op_fn orig_context_write, orig_access_write;

static ssize_t my_write_context(struct file *file, char *buf, size_t size)
{
    struct inode *inode = file_inode(file);
    char *scontext = NULL;
    u32 scontext_len;
    u32 ssid, tsid;
    u16 tclass;
    struct av_decision avd;
    int rc;

    scontext = kzalloc(size + 1, GFP_KERNEL);
    if (!scontext)
        return -ENOMEM;

    memcpy(scontext, buf, size);
    scontext[size] = '\0';

    ssid = task_sid_obj(current);
    tsid = inode_sid(inode);
    tclass = inode_i_sb(inode)->s_class;

    rc = security_context_to_sid_with_policy(backup_sepolicy, scontext, size, &ssid, SECSID_NULL, GFP_KERNEL, NULL, NULL);
    if (rc < 0)
        goto out;

    rc = security_compute_av_user_with_policy(backup_sepolicy, ssid, tsid, tclass, &avd);
    if (rc < 0)
        goto out;

    if (!(avd.allowed & SECCOMP_MODE_DISABLED)) {
        rc = -EACCES;
        goto out;
    }

    rc = size;
out:
    kfree(scontext);
    return rc;
}

static ssize_t my_write_access(struct file *file, char *buf, size_t size)
{
    struct inode *inode = file_inode(file);
    char *scontext = NULL;
    u32 scontext_len;
    u32 ssid, tsid;
    u16 tclass;
    struct av_decision avd;
    int rc;

    scontext = kzalloc(size + 1, GFP_KERNEL);
    if (!scontext)
        return -ENOMEM;

    memcpy(scontext, buf, size);
    scontext[size] = '\0';

    ssid = task_sid_obj(current);
    tsid = inode_sid(inode);
    tclass = inode_i_sb(inode)->s_class;

    rc = security_context_to_sid_with_policy(backup_sepolicy, scontext, size, &ssid, SECSID_NULL, GFP_KERNEL, NULL, NULL);
    if (rc < 0)
        goto out;

    rc = security_compute_av_user_with_policy(backup_sepolicy, ssid, tsid, tclass, &avd);
    if (rc < 0)
        goto out;

    if (!(avd.allowed & SECCOMP_MODE_DISABLED)) {
        rc = -EACCES;
        goto out;
    }

    rc = size;
out:
    kfree(scontext);
    return rc;
}

static int my_setprocattr(const char *name, void *value, size_t size)
{
    struct task_struct *tsk = current;
    u32 ssid, tsid;
    u16 tclass;
    struct av_decision avd;
    char *scontext = NULL;
    int rc;

    if (strcmp(name, "current") != 0)
        return -EINVAL;

    scontext = kzalloc(size + 1, GFP_KERNEL);
    if (!scontext)
        return -ENOMEM;

    memcpy(scontext, value, size);
    scontext[size] = '\0';

    ssid = task_sid_obj(tsk);
    tsid = task_sid(tsk);
    tclass = SECURITY_CLASS_PROCESS;

    rc = security_context_to_sid_with_policy(backup_sepolicy, scontext, size, &tsid, SECSID_NULL, GFP_KERNEL, NULL, NULL);
    if (rc < 0)
        goto out;

    rc = security_compute_av_user_with_policy(backup_sepolicy, ssid, tsid, tclass, &avd);
    if (rc < 0)
        goto out;

    if (!(avd.allowed & SECCOMP_MODE_DISABLED)) {
        rc = -EACCES;
        goto out;
    }

    rc = size;
out:
    kfree(scontext);
    return rc;
}

static inline u32 cred_sid(const struct cred *cred)
{
    return cred->secid;
}

static inline u32 task_sid_obj(const struct task_struct *task)
{
    return task_cred_xxx(task, secid);
}

static u32 ptrace_parent_sid(void)
{
    struct task_struct *parent;
    u32 sid;

    rcu_read_lock();
    parent = rcu_dereference(current->real_parent);
    sid = task_sid_obj(parent);
    rcu_read_unlock();

    return sid;
}

static int __nocfi my_setprocattr(const char *name, void *value, size_t size)
{
    struct task_struct *tsk = current;
    u32 ssid, tsid;
    u16 tclass;
    struct av_decision avd;
    char *scontext = NULL;
    int rc;

    if (strcmp(name, "current") != 0)
        return -EINVAL;

    scontext = kzalloc(size + 1, GFP_KERNEL);
    if (!scontext)
        return -ENOMEM;

    memcpy(scontext, value, size);
    scontext[size] = '\0';

    ssid = task_sid_obj(tsk);
    tsid = task_sid(tsk);
    tclass = SECURITY_CLASS_PROCESS;

    rc = security_context_to_sid_with_policy(backup_sepolicy, scontext, size, &tsid, SECSID_NULL, GFP_KERNEL, NULL, NULL);
    if (rc < 0)
        goto out;

    rc = security_compute_av_user_with_policy(backup_sepolicy, ssid, tsid, tclass, &avd);
    if (rc < 0)
        goto out;

    if (!(avd.allowed & SECCOMP_MODE_DISABLED)) {
        rc = -EACCES;
        goto out;
    }

    rc = size;
out:
    kfree(scontext);
    return rc;
}

static int (*inode_doinit_with_dentry_fn)(struct inode *inode, struct dentry *dentry);
static struct ksu_lsm_hook selinux_inode_setxattr_hook;

static int __nocfi my_inode_setxattr(struct mnt_idmap *idmap, struct dentry *dentry, const char *name,
                                     const void *value, size_t size, int flags)
{
    return 0;
}

static int __nocfi my_inode_setxattr(struct user_namespace *mnt_userns, struct dentry *dentry, const char *name,
                                     const void *value, size_t size, int flags)
{
    return 0;
}

static int __nocfi my_inode_setxattr(struct dentry *dentry, const char *name, const void *value, size_t size, int flags)
{
    return 0;
}

static struct ksu_lsm_hook selinux_inode_setxattr_hook =
{
    .func = my_inode_setxattr,
};

static int selinux_hide_init_setxattr()
{
    return 0;
}

static DEFINE_STATIC_KEY_FALSE(fake_status_initialize_key);
static struct page *fake_status = NULL;

static void initialize_fake_status()
{
}

static sel_open_handle_status_fn orig_sel_open_handle_status, *sel_open_handle_status_slot;

static int my_sel_open_handle_status(struct inode *inode, struct file *filp)
{
    return 0;
}

static void hook_selinux_status_open()
{
}

static void ksu_selinux_hide_unhook()
{
}

static int ksu_selinux_hide_enable()
{
    return 0;
}

static void ksu_selinux_hide_disable()
{
}

static int selinux_hide_feature_get(u64 *value)
{
    *value = ksu_selinux_hide_enabled ? 1 : 0;
    return 0;
}

static int selinux_hide_feature_set(u64 value)
{
    ksu_selinux_hide_enabled = value ? true : false;
    return 0;
}

static const struct ksu_feature_handler selinux_hide_handler = {
    .get = selinux_hide_feature_get,
    .set = selinux_hide_feature_set,
};

void ksu_selinux_hide_init()
{
    ksu_selinux_hide_enable();
}

void ksu_selinux_hide_exit()
{
    ksu_selinux_hide_disable();
}
#endif /* LINUX_VERSION_CODE >= KERNEL_VERSION(5, 0, 0) */

/*
 * Stub implementations for kernel 4.14 — SELinux hide feature is not
 * available on 4.14, so these are no-ops.
 */
void ksu_selinux_hide_drop_backup_if_unused()
{
}

void ksu_selinux_hide_handle_second_stage()
{
}

void ksu_selinux_hide_handle_post_fs_data()
{
}
