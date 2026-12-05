#ifndef LINUX_SUSFS_KSU_STUB_H
#define LINUX_SUSFS_KSU_STUB_H

#include <linux/cred.h>
#include <linux/mount.h>
#include <linux/version.h>

struct mount;
struct vfsmount;
struct user_arg_ptr;

/*
 * Stub declarations for KernelSU/KazeSU functions that SUSFS depends on.
 * When KernelSU/KazeSU is not integrated, these provide safe defaults.
 * When integrated, the real implementations override these weak symbols.
 */

/* Check if current process is in the KernelSU domain */
extern bool __weak susfs_is_current_ksu_domain(void);

/* Switch to KernelSU SELinux domain on given credentials */
extern void __weak setup_selinux(const char *domain, struct cred *cred);

/* KernelSU credentials */
extern struct cred *__weak ksu_cred;

/* SUSFS-specific KernelSU integration functions (used when CONFIG_KSU_SUSFS_* is enabled) */
extern struct static_key __weak ksu_su_compat_enabled;
extern int __weak ksu_handle_execveat(int *fd, struct filename **filename_ptr,
				void *argv, void *envp, int *flags);
extern int __weak ksu_handle_execveat_sucompat(int *fd, struct filename **filename_ptr,
				void *argv, void *envp, int *flags);
extern int __weak ksu_handle_post_execveat_sucompat(int *fd, struct filename **filename_ptr,
				void *argv, void *envp, int *flags, int *retval);
extern int __weak ksu_setup_preinit_file(struct filename **filename_ptr,
				struct user_arg_ptr *argv_user);
extern int __weak ksu_preinit_handle_post_execveat(int *fd, struct filename **filename_ptr,
				void *argv_user, void *envp_user,
				int *flags, int *retval, int *preinit_fd);
extern bool __weak __ksu_is_allow_uid_for_current(uid_t uid);
extern int __weak ksu_handle_faccessat(int *dfd, struct filename **filename,
				int *mode, int *__unused_flags);

/* Input hook */
extern struct static_key __weak ksu_is_input_hook_enabled;
extern int __weak ksu_handle_input_handle_event(unsigned int *type,
				unsigned int *code, int *value);

/* SUSFS mount namespace helpers (defined in fs/namespace.c when CONFIG_KSU_SUSFS_SUS_MOUNT is enabled) */
extern int __weak susfs_get_non_sus_mnt_id_from_mnt(struct mount *orig_mnt);
extern struct vfsmount *__weak susfs_get_non_sus_vfsmnt_from_vfsmnt(struct vfsmount *vfsmnt);

/* SUSFS kstat wrappers (defined in fs/namespace.c when CONFIG_KSU_SUSFS_SUS_KSTAT is enabled) */
extern int __weak calculate_f_flags_wrapper(struct vfsmount *mnt);
extern int __weak statfs_by_dentry_wrapper(struct dentry *dentry,
					struct kstatfs *buf);

/* Default: sys_reboot hook no-op (no KernelSU/KazeSU backend) */
extern int __weak ksu_handle_sys_reboot(int magic1, int magic2, unsigned int cmd,
				void __user **arg);

/* Default: sys_read hook no-op (no KernelSU/KazeSU backend) */
extern int __weak ksu_handle_sys_read(unsigned int fd,
			       char __user **buf_ptr, size_t *count_ptr);

/* Default: SUSFS SIDs disabled */
extern struct static_key __weak susfs_ksu_sid;
extern struct static_key __weak susfs_priv_app_sid;

/* Default: init rc hook disabled */
extern struct static_key __weak ksu_is_init_rc_hook_enabled;

#endif /* LINUX_SUSFS_KSU_STUB_H */