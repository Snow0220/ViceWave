#pragma once
#ifdef __cplusplus
extern "C" {
#endif
int police_dw_open(const wchar_t *cjk, const wchar_t *latin);
void police_dw_close(void);
/* dst is a 32-bit grayscale GDI mask. NULL only measures. */
int police_dw_run(const wchar_t *text, int cjk, int px, SIZE *extent,
                  uint32_t *dst, int width, int height, int x, int y);
#ifdef __cplusplus
}
#endif
