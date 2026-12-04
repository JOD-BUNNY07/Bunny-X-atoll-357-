#ifndef LINUX_SUSFS_COMPAT_H
#define LINUX_SUSFS_COMPAT_H

#include <linux/version.h>
#include <linux/jump_label.h>

/*
 * Kernel 4.14 compat for SUSFS.
 * On kernel 4.14, DEFINE_STATIC_KEY_TRUE/FALSE, static_branch_enable/disable,
 * static_key_enabled, and struct static_key_true/false all exist in
 * include/linux/jump_label.h, so no type aliases are needed.
 * This header is included for forward compatibility and to centralize
 * any future kernel-version-specific workarounds.
 */

#endif /* LINUX_SUSFS_COMPAT_H */
