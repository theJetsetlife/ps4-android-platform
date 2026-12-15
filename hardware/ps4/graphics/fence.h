#pragma once
#ifdef __cplusplus
extern "C" {
#endif
/* Borrow both inputs. -1 means no fence. On success return 0 and give
 * the caller an owned descriptor or -1. Errors return negative errno
 * and leave the output unchanged. */
int ps4_merge_fences(int acquire, int release, int *out_fd);
#ifdef __cplusplus
}
#endif
