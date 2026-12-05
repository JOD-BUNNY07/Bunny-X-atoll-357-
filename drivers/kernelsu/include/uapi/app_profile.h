#ifndef __KSU_UAPI_APP_PROFILE_H
#define __KSU_UAPI_APP_PROFILE_H

#include <linux/types.h>
#include <linux/capability.h>

#define KSU_MAX_GROUPS 8
#define FLAG_KSU_NO_NEW_PRIVS (1 << 0)
#define KSU_APP_PROFILE_VER 1
#define KSU_APP_PROFILE_PRESERVE_UID 9999

struct root_profile {
	__u32 uid;
	__u32 gid;
	int groups_count;
	__u32 groups[KSU_MAX_GROUPS];
	struct {
		kernel_cap_t effective;
		kernel_cap_t permitted;
		kernel_cap_t inheritable;
	} capabilities;
	int namespaces;
	char selinux_domain[64];
	int flags;
};

struct non_root_profile {
	bool umount_modules;
};

struct app_profile {
	__u32 curr_uid;
	char key[64];
	int version;
	bool allow_su;
	struct {
		struct root_profile profile;
	} rp_config;
};

#endif /* __KSU_UAPI_APP_PROFILE_H */
