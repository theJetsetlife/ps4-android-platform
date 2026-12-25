/* SPDX-License-Identifier: BSD-2-Clause */
#include <string.h>

#include "bootconfig.h"

void bootconfig_init(struct bootconfig *bc) {
  bc->n = 0;
  bc->overflow = 0;
}

static int key_ok(const char *k) {
  if (!*k || strlen(k) >= BOOTCONFIG_KEY_MAX || *k == '.')
    return 0;
  for (; *k; k++)
    if (!((*k >= 'a' && *k <= 'z') || (*k >= 'A' && *k <= 'Z') ||
          (*k >= '0' && *k <= '9') || *k == '.' || *k == '_' || *k == '-'))
      return 0;
  return 1;
}

static int find(const struct bootconfig *bc, const char *key) {
  for (unsigned i = 0; i < bc->n; i++)
    if (!strcmp(bc->e[i].key, key))
      return (int)i;
  return -1;
}

int bootconfig_set(struct bootconfig *bc, const char *key, const char *value) {
  if (!key_ok(key) || strlen(value) >= BOOTCONFIG_VAL_MAX)
    return ABL_EFORMAT;
  for (const char *p = value; *p; p++)
    if (*p == '"' || *p == '\n')
      return ABL_EFORMAT;
  int i = find(bc, key);
  if (i < 0) {
    if (bc->n == BOOTCONFIG_ENTRIES) {
      bc->overflow = 1;
      return ABL_ENOSPC;
    }
    i = (int)bc->n++;
    strcpy(bc->e[i].key, key);
  }
  strcpy(bc->e[i].val, value);
  return ABL_OK;
}

const char *bootconfig_get(const struct bootconfig *bc, const char *key) {
  int i = find(bc, key);
  return i < 0 ? NULL : bc->e[i].val;
}

void bootconfig_del(struct bootconfig *bc, const char *key) {
  int i = find(bc, key);
  if (i < 0)
    return;
  memmove(&bc->e[i], &bc->e[i + 1], (bc->n - (unsigned)i - 1) * sizeof bc->e[0]);
  bc->n--;
}

static void trim(const char **s, const char **e) {
  while (*s < *e && (**s == ' ' || **s == '\t' || **s == '\r'))
    (*s)++;
  while (*e > *s && ((*e)[-1] == ' ' || (*e)[-1] == '\t' || (*e)[-1] == '\r'))
    (*e)--;
}

int bootconfig_merge_text(struct bootconfig *bc, const char *text, size_t len) {
  const char *p = text, *end = text + len;
  char key[BOOTCONFIG_KEY_MAX], val[BOOTCONFIG_VAL_MAX];

  while (p < end && *p) {
    const char *nl = p;
    while (nl < end && *nl && *nl != '\n')
      nl++;
    const char *s = p, *e = nl;
    p = nl < end && *nl == '\n' ? nl + 1 : nl;
    trim(&s, &e);
    if (s == e || *s == '#')
      continue;
    const char *eq = memchr(s, '=', (size_t)(e - s));
    if (!eq)
      return ABL_EFORMAT;
    const char *ks = s, *ke = eq, *vs = eq + 1, *ve = e;
    trim(&ks, &ke);
    trim(&vs, &ve);
    if (ke > ks && ke[-1] == '+')
      return ABL_EFORMAT; /* += arrays: not produced by AOSP; refuse */
    if (ve - vs >= 2 && *vs == '"' && ve[-1] == '"') {
      vs++;
      ve--;
    }
    if ((size_t)(ke - ks) >= sizeof key || (size_t)(ve - vs) >= sizeof val)
      return ABL_EFORMAT;
    memcpy(key, ks, (size_t)(ke - ks));
    key[ke - ks] = 0;
    memcpy(val, vs, (size_t)(ve - vs));
    val[ve - vs] = 0;
    int r = bootconfig_set(bc, key, val);
    if (r)
      return r;
  }
  return ABL_OK;
}

size_t bootconfig_append(const struct bootconfig *bc, uint8_t *buf,
                         size_t used, size_t cap) {
  if (bc->overflow || used > cap)
    return 0;
  size_t len = 0;
  for (unsigned i = 0; i < bc->n; i++)
    len += abl_strnlen(bc->e[i].key, BOOTCONFIG_KEY_MAX) + 4 +
           abl_strnlen(bc->e[i].val, BOOTCONFIG_VAL_MAX) + 2;
  if (len + 4 > BOOTCONFIG_MAX)
    return 0;

  /* At least one NUL after the text, size word 4-byte aligned in the initrd. */
  size_t padded = len + 1;
  while ((used + padded) % 4)
    padded++;
  size_t total = padded + 8 + BOOTCONFIG_MAGIC_LEN;
  if (total > cap - used)
    return 0;

  uint8_t *p = buf + used, *q = p;
  for (unsigned i = 0; i < bc->n; i++) {
    size_t kl = abl_strnlen(bc->e[i].key, BOOTCONFIG_KEY_MAX);
    size_t vl = abl_strnlen(bc->e[i].val, BOOTCONFIG_VAL_MAX);
    memcpy(q, bc->e[i].key, kl);
    q += kl;
    memcpy(q, " = \"", 4);
    q += 4;
    memcpy(q, bc->e[i].val, vl);
    q += vl;
    memcpy(q, "\"\n", 2);
    q += 2;
  }
  memset(q, 0, padded - len);
  uint32_t sum = 0;
  for (size_t i = 0; i < padded; i++)
    sum += p[i];
  abl_put_le32(p + padded, (uint32_t)padded);
  abl_put_le32(p + padded + 4, sum);
  memcpy(p + padded + 8, BOOTCONFIG_MAGIC, BOOTCONFIG_MAGIC_LEN);
  return used + total;
}
