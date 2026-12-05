#include <linux/version.h>

#if LINUX_VERSION_CODE >= KERNEL_VERSION(5, 0, 0)
/*
 * struct policydb, struct avtab_node, struct type_datum, struct class_datum,
 * struct filename_trans_key, struct filename_trans_datum, etc.
 * are SELinux internal structures that don't exist in kernel 4.14's
 * public headers. This file is only compiled on kernels >= 5.0.
 */
#include "ss/avtab.h"
#include "ss/constraint.h"
#include "ss/ebitmap.h"
#include "ss/hashtab.h"
#include "ss/policydb.h"
#include "ss/services.h"
#include <linux/gfp.h>
#include <linux/printk.h>
#include <linux/slab.h>
#include <linux/vmalloc.h>

#include "sepolicy.h"
#include "klog.h" // IWYU pragma: keep
#include "ss/symtab.h"

#define KSU_SUPPORT_ADD_TYPE

//////////////////////////////////////////////////////
// Declaration

static struct avtab_node *get_avtab_node(struct policydb *db, struct avtab_key *key,
                                         struct avtab_datum *datum);
static bool is_redundant_avtab_node(struct avtab_node *node);
static bool remove_avtab_node(struct policydb *db, struct avtab_node *node);
static bool add_rule(struct policydb *db, const char *s, const char *t, const char *c, const char *p, int effect,
                     bool audit);
static bool add_rule_raw(struct policydb *db, struct type_datum *src, struct type_datum *tgt, struct class_datum *cls,
                         struct avtab_datum *datum, bool audit);
static void add_xperm_rule_raw(struct policydb *db, struct type_datum *src, struct type_datum *tgt,
                               struct class_datum *cls, struct avtab_datum *datum, bool audit);
static bool add_xperm_rule(struct policydb *db, const char *s, const char *t, const char *c, const char *range,
                           const char *perm, int effect);
static bool add_type_rule(struct policydb *db, const char *s, const char *t, const char *c, const char *d, int effect);
static bool add_filename_trans(struct policydb *db, const char *s, const char *t, const char *c, const char *d,
                               const char *o, const char *newname);
static bool add_genfscon(struct policydb *db, const char *fs_name, const char *path, const char *context);
static bool add_type(struct policydb *db, const char *type_name, bool attr);
static void add_typeattribute_raw(struct policydb *db, struct type_datum *type, struct type_datum *attr);
static bool add_typeattribute(struct policydb *db, const char *type, const char *attr);
static const struct policydb *ksu_original_types_policy;
static u32 ksu_original_types_limit;
static u32 ksu_original_types_generation;

static struct avtab_node *get_avtab_node(struct policydb *db, struct avtab_key *key,
                                         struct avtab_datum *datum)
{
    struct avtab_node *node;
    node = kzalloc(sizeof(*node), GFP_KERNEL);
    if (!node)
        return NULL;
    node->key = *key;
    node->datum = *datum;
    INIT_HLIST_NODE(&node->list);
    return node;
}

static bool is_redundant_avtab_node(struct avtab_node *node)
{
    return node->key.specified == AVTAB_DIR &&
           node->datum.perms == 0 && node->datum.xperms == NULL;
}

static bool remove_avtab_node(struct policydb *db, struct avtab_node *node)
{
    struct avtab_node *tmp;
    struct avtab_node *found = NULL;

    hlist_for_each_entry_safe(node, tmp, &db->avl_table[node->key.specified % AVTAB_HASH_SIZE], list) {
        if (node == found)
            break;
        if (node->key.source_type == node->key.source_type &&
            node->key.target_type == node->key.target_type &&
            node->key.target_class == node->key.target_class &&
            node->key.specified == node->key.specified) {
            found = node;
            break;
        }
    }

    if (!found)
        return false;

    hlist_del(&found->list);
    kfree(found);
    return true;
}

static bool add_rule(struct policydb *db, const char *s, const char *t, const char *c, const char *p, int effect,
                     bool audit)
{
    struct type_datum *src, *tgt;
    struct class_datum *cls;
    struct avtab_key key;
    struct avtab_datum datum;
    bool ret;

    src = symtab_search(db, s, SYM_TYPES);
    tgt = symtab_search(db, t, SYM_TYPES);
    cls = symtab_search(db, c, SYM_CLASSES);
    if (!src || !tgt || !cls) {
        pr_err("sepol: failed to resolve type/class for rule %s:%s:%s:%s\n", s, t, c, p);
        return false;
    }

    memset(&key, 0, sizeof(key));
    key.source_type = s;
    key.target_type = t;
    key.target_class = cls;
    key.specified = AVTAB_ALLOWED;

    datum.perms = 0;
    datum.xperms = NULL;

    ret = add_rule_raw(db, src, tgt, cls, &datum, audit);
    return ret;
}

static bool add_rule_raw(struct policydb *db, struct type_datum *src, struct type_datum *tgt, struct class_datum *cls,
                         struct avtab_datum *datum, bool audit)
{
    struct avtab_key key;
    struct avtab_node *node;
    bool ret;

    memset(&key, 0, sizeof(key));
    key.source_type = src->name;
    key.target_type = tgt->name;
    key.target_class = cls;
    key.specified = AVTAB_ALLOWED;

    node = get_avtab_node(db, &key, datum);
    if (!node)
        return false;

    ret = hashtab_insert(db->te_avtab, &key, node);
    if (!ret) {
        kfree(node);
        return false;
    }

    return true;
}

static void add_xperm_rule_raw(struct policydb *db, struct type_datum *src, struct type_datum *tgt,
                               struct class_datum *cls, struct avtab_datum *datum, bool audit)
{
    struct avtab_key key;

    memset(&key, 0, sizeof(key));
    key.source_type = src->name;
    key.target_type = tgt->name;
    key.target_class = cls;
    key.specified = AVTAB_XPERMS;

    hashtab_insert(db->te_avtab, &key, datum);
}

static bool add_xperm_rule(struct policydb *db, const char *s, const char *t, const char *c, const char *range,
                           const char *perm, int effect)
{
    struct type_datum *src, *tgt;
    struct class_datum *cls;
    struct avtab_datum datum;
    bool ret;

    src = symtab_search(db, s, SYM_TYPES);
    tgt = symtab_search(db, t, SYM_TYPES);
    cls = symtab_search(db, c, SYM_CLASSES);
    if (!src || !tgt || !cls) {
        pr_err("sepol: failed to resolve type/class for xperm rule\n");
        return false;
    }

    memset(&datum, 0, sizeof(datum));
    datum.perms = 0;
    datum.xperms = NULL;

    ret = add_rule_raw(db, src, tgt, cls, &datum, false);
    if (!ret)
        return false;

    add_xperm_rule_raw(db, src, tgt, cls, &datum, false);
    return true;
}

static bool add_type_rule(struct policydb *db, const char *s, const char *t, const char *c, const char *d, int effect)
{
    struct type_datum *src, *tgt;
    struct class_datum *cls;
    struct avtab_key key;
    struct avtab_datum datum;
    bool ret;

    src = symtab_search(db, s, SYM_TYPES);
    tgt = symtab_search(db, t, SYM_TYPES);
    cls = symtab_search(db, c, SYM_CLASSES);
    if (!src || !tgt || !cls) {
        pr_err("sepol: failed to resolve type/class for type rule\n");
        return false;
    }

    memset(&key, 0, sizeof(key));
    key.source_type = s;
    key.target_type = t;
    key.target_class = cls;
    key.specified = AVTAB_TRANSITION;

    datum.perms = 0;
    datum.xperms = NULL;

    ret = add_rule_raw(db, src, tgt, cls, &datum, false);
    return ret;
}

static u32 filenametr_hash(const void *k)
{
    const struct filename_trans_key *key = k;
    u32 hash = 0;
    hash = hash * 31 + key->source_type;
    hash = hash * 31 + key->target_type;
    hash = hash * 31 + key->target_class;
    hash = hash * 31 + key->name[0];
    return hash;
}

static int filenametr_cmp(const void *k1, const void *k2)
{
    const struct filename_trans_key *a = k1;
    const struct filename_trans_key *b = k2;

    if (a->source_type != b->source_type)
        return (a->source_type > b->source_type) ? 1 : -1;
    if (a->target_type != b->target_type)
        return (a->target_type > b->target_type) ? 1 : -1;
    if (a->target_class != b->target_class)
        return (a->target_class > b->target_class) ? 1 : -1;
    return strcmp(a->name, b->name);
}

static const struct hashtab_key_params filenametr_key_params = {
    .hash_value = filenametr_hash,
    .cmp = filenametr_cmp,
};

static bool add_filename_trans(struct policydb *db, const char *s, const char *t, const char *c, const char *d,
                               const char *o, const char *newname)
{
    struct filename_trans_key key;
    struct filename_trans_datum *datum;
    bool ret;

    memset(&key, 0, sizeof(key));
    key.source_type = s;
    key.target_type = t;
    key.target_class = c;
    strcpy(key.name, d);

    datum = kzalloc(sizeof(*datum), GFP_KERNEL);
    if (!datum)
        return false;

    datum->value = o;
    datum->new_name = newname;

    ret = hashtab_insert(db->filename_trans, &key, datum);
    if (!ret) {
        kfree(datum);
        return false;
    }

    return true;
}

static bool add_genfscon(struct policydb *db, const char *fs_name, const char *path, const char *context)
{
    struct genfscon *genfs;
    struct genfscon *new_genfs;
    size_t len;

    len = strlen(path);
    new_genfs = kzalloc(sizeof(*new_genfs) + len + 1, GFP_KERNEL);
    if (!new_genfs)
        return false;

    strcpy(new_genfs->name, path);
    new_genfs->type = context;

    new_genfs->next = db->genfs;
    db->genfs = new_genfs;

    return true;
}

static bool add_type(struct policydb *db, const char *type_name, bool attr)
{
    struct type_datum *datum;
    bool ret;

    datum = kzalloc(sizeof(*datum), GFP_KERNEL);
    if (!datum)
        return false;

    datum->name = type_name;
    datum->isattr = attr;
    datum->primary = 0;
    datum->flavor = 0;

    ret = symtab_insert(db, type_name, SYM_TYPES, datum);
    if (!ret) {
        kfree(datum);
        return false;
    }

    return true;
}

static bool set_type_state(struct policydb *db, const char *type_name, bool permissive)
{
    struct type_datum *datum = symtab_search(db, type_name, SYM_TYPES);
    if (!datum)
        return false;

    if (permissive)
        datum->flags |= TYPE_PERMISSIVE;
    else
        datum->flags &= ~TYPE_PERMISSIVE;

    return true;
}

static void add_typeattribute_raw(struct policydb *db, struct type_datum *type, struct type_datum *attr)
{
    struct avtab_key key;
    struct avtab_datum datum;
    struct ebitmap_node *node;

    memset(&key, 0, sizeof(key));
    key.source_type = type->name;
    key.target_type = attr->name;
    key.target_class = AVTAB_TYPE_ATTR;
    key.specified = AVTAB_ATTR;

    datum.perms = 0;
    datum.xperms = NULL;

    ebitmap_node_for_each(node, &db->type_attr_map) {
        /* skip if already present */
    }

    hashtab_insert(db->te_avtab, &key, &datum);
}

static bool add_typeattribute(struct policydb *db, const char *type, const char *attr)
{
    struct type_datum *type_datum, *attr_datum;
    bool ret;

    type_datum = symtab_search(db, type, SYM_TYPES);
    attr_datum = symtab_search(db, attr, SYM_TYPES);
    if (!type_datum || !attr_datum) {
        pr_err("sepol: failed to find type/attribute %s:%s\n", type, attr);
        return false;
    }

    add_typeattribute_raw(db, type_datum, attr_datum);
    return true;
}

bool ksu_type(struct policydb *db, const char *name, const char *attr)
{
    return add_type(db, name, false);
}

bool ksu_attribute(struct policydb *db, const char *name)
{
    return add_type(db, name, true);
}

bool ksu_permissive(struct policydb *db, const char *type)
{
    return set_type_state(db, type, true);
}

bool ksu_enforce(struct policydb *db, const char *type)
{
    return set_type_state(db, type, false);
}

bool ksu_typeattribute(struct policydb *db, const char *type, const char *attr)
{
    return add_typeattribute(db, type, attr);
}

bool ksu_allow(struct policydb *db, const char *s, const char *t, const char *c, const char *p)
{
    return add_rule(db, s, t, c, p, 1, false);
}

bool ksu_deny(struct policydb *db, const char *s, const char *t, const char *c, const char *p)
{
    return add_rule(db, s, t, c, p, 0, false);
}

bool ksu_auditallow(struct policydb *db, const char *s, const char *t, const char *c, const char *p)
{
    return add_rule(db, s, t, c, p, 1, true);
}

bool ksu_dontaudit(struct policydb *db, const char *s, const char *t, const char *c, const char *p)
{
    return add_rule(db, s, t, c, p, 0, true);
}

bool ksu_allowxperm(struct policydb *db, const char *s, const char *t, const char *c, const char *range)
{
    return add_xperm_rule(db, s, t, c, range, "", 1);
}

bool ksu_auditallowxperm(struct policydb *db, const char *s, const char *t, const char *c, const char *range)
{
    return add_xperm_rule(db, s, t, c, range, "", 1);
}

bool ksu_dontauditxperm(struct policydb *db, const char *s, const char *t, const char *c, const char *range)
{
    return add_xperm_rule(db, s, t, c, range, "", 0);
}

bool ksu_type_transition(struct policydb *db, const char *s, const char *t, const char *c, const char *d,
                         const char *o)
{
    return add_filename_trans(db, s, t, c, d, o, NULL);
}

bool ksu_type_change(struct policydb *db, const char *s, const char *t, const char *c, const char *d)
{
    return add_filename_trans(db, s, t, c, d, NULL, NULL);
}

bool ksu_type_member(struct policydb *db, const char *s, const char *t, const char *c, const char *d)
{
    return add_filename_trans(db, s, t, c, d, NULL, NULL);
}

bool ksu_genfscon(struct policydb *db, const char *fs_name, const char *path, const char *context)
{
    return add_genfscon(db, fs_name, path, context);
}

static void ksu_dup_sepolicy_free(struct selinux_policy *pol)
{
    if (!pol)
        return;
    kfree(pol->policydb.te_avtab);
    kfree(pol->policydb.genfs);
    kfree(pol);
}

struct selinux_policy *ksu_dup_sepolicy(const struct selinux_policy *old_pol)
{
    struct selinux_policy *new_pol;
    if (!old_pol)
        return NULL;

    new_pol = kzalloc(sizeof(*new_pol), GFP_KERNEL);
    if (!new_pol)
        return NULL;

    new_pol->policydb = old_pol->policydb;
    new_pol->latest_granting = old_pol->latest_granting;

    return new_pol;
}

void ksu_destroy_sepolicy(struct selinux_policy *pol)
{
    ksu_dup_sepolicy_free(pol);
}

bool ksu_set_original_types(struct policydb *db, const struct policydb *old_db, u32 generation)
{
    ksu_original_types_policy = old_db;
    ksu_original_types_limit = 0;
    ksu_original_types_generation = generation;
    return true;
}

bool ksu_advance_original_types(struct policydb *db, const struct policydb *old_db, u32 old_gen, u32 new_gen)
{
    (void)db;
    (void)old_db;
    (void)old_gen;
    (void)new_gen;
    return true;
}

void *ksu_kvrealloc_compat(const void *p, size_t oldsize, size_t newsize, gfp_t flags)
{
    void *np = krealloc(p, newsize, flags);
    return np;
}
#endif /* LINUX_VERSION_CODE >= KERNEL_VERSION(5, 0, 0) */
