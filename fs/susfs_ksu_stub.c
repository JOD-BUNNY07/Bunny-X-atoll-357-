#include <linux/cred.h>
#include <linux/fs.h>
#include <linux/version.h>
#include <linux/susfs.h>
#include <linux/susfs_ksu_stub.h>

/*
 * Weak stub implementations for KernelSU/KazeSU functions that SUSFS depends on.
 * When KernelSU/KazeSU is integrated, the real implementations (non-weak) override these.
 */

/* Default: not in ksu domain */
bool __weak susfs_is_current_ksu_domain(void)
{
	return false;
}

/* Default: no-op selinux setup */
void __weak setup_selinux(const char *domain, struct cred *cred)
{
	/* no-op without KernelSU/KazeSU */
}

/* Default: no ksu credentials */
struct cred *__weak ksu_cred;

/* Default: su_compat disabled */
struct static_key __weak ksu_su_compat_enabled;

/* Default: all exec hooks return 0 (not a su session) */
int __weak ksu_handle_execveat(int *fd, struct filename **filename_ptr,
				void *argv, void *envp, int *flags)
{
	return 0;
}

int __weak ksu_handle_execveat_sucompat(int *fd, struct filename **filename_ptr,
				void *argv, void *envp, int *flags)
{
	return 0;
}

int __weak ksu_handle_post_execveat_sucompat(int *fd, struct filename **filename_ptr,
				void *argv, void *envp, int *flags, int *retval)
{
	return 0;
}

int __weak ksu_setup_preinit_file(struct filename **filename_ptr,
				struct user_arg_ptr *argv_user)
{
	return -1;
}

int __weak ksu_preinit_handle_post_execveat(int *fd, struct filename **filename_ptr,
				void *argv_user, void *envp_user,
				int *flags, int *retval, int *preinit_fd)
{
	return 0;
}

/* Default: not allowed */
bool __weak __ksu_is_allow_uid_for_current(uid_t uid)
{
	return false;
}

int __weak ksu_handle_faccessat(int *dfd, struct filename **filename,
				int *mode, int *__unused_flags)
{
	return 0;
}

/* Default: input hook disabled */
struct static_key __weak ksu_is_input_hook_enabled;

int __weak ksu_handle_input_handle_event(unsigned int *type,
				unsigned int *code, int *value)
{
	return 0;
}

/* Default: non-sus mnt id is the same as the mnt id */
int __weak susfs_get_non_sus_mnt_id_from_mnt(struct mount *orig_mnt)
{
	/* Stub without full struct mount definition — safe default */
	return 0;
}

struct vfsmount *__weak susfs_get_non_sus_vfsmnt_from_vfsmnt(struct vfsmount *vfsmnt)
{
	if (vfsmnt) {
		mntget(vfsmnt);
	}
	return vfsmnt;
}

/* Default kstat wrappers */
int __weak calculate_f_flags_wrapper(struct vfsmount *mnt)
{
	return mnt ? mnt->mnt_flags : 0;
}

int __weak statfs_by_dentry_wrapper(struct dentry *dentry,
					struct kstatfs *buf)
{
	if (!dentry || !buf)
		return -EINVAL;
	/* Stub: vfs_statfs requires struct path *, dentry alone is insufficient */
	return -ENOSYS;
}

/* Default: faccessat check allows access (no KernelSU/KazeSU backend) */
bool __weak susfs_faccessat_check(int dfd, const char __user *filename, int mode)
{
	return false;
}

/* Default: stat hook no-op (no KernelSU/KazeSU backend) */
int __weak ksu_handle_stat(int *dfd, struct filename **filename, int *flags)
{
	return 0;
}

/* Default: vfs_fstat hook no-op (no KernelSU/KazeSU backend) */
void __weak ksu_handle_vfs_fstat(int fd, loff_t *kstat_size_ptr)
{
}

/* Default: sys_reboot hook no-op (no KernelSU/KazeSU backend) */
int __weak ksu_handle_sys_reboot(int magic1, int magic2, unsigned int cmd,
				void __user **arg)
{
	return 0;
}

/* Default: sys_read hook no-op (no KernelSU/KazeSU backend) */
int __weak ksu_handle_sys_read(unsigned int fd,
			       char __user **buf_ptr,
			       size_t *count_ptr)
{
	return 0;
}

/* Default: SUSFS SIDs disabled */
struct static_key __weak susfs_ksu_sid;
struct static_key __weak susfs_priv_app_sid;

/* Default: init rc hook disabled */
struct static_key __weak ksu_is_init_rc_hook_enabled;
