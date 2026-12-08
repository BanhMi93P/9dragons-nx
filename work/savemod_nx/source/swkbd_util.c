#include "swkbd_util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <switch.h>

int swkbd_edit_text(const char *header, const char *initial, char *out, size_t out_cap, int maxlen) {
  if (!out || out_cap == 0) return 0;
  SwkbdConfig kbd;
  Result rc = swkbdCreate(&kbd, 0);
  if (R_FAILED(rc)) return 0;

  swkbdConfigMakePresetDefault(&kbd);
  swkbdConfigSetType(&kbd, SwkbdType_Normal);
  swkbdConfigSetKeySetDisableBitmask(&kbd, 0);
  swkbdConfigSetReturnButtonFlag(&kbd, 0);
  swkbdConfigSetBlurBackground(&kbd, 1);
  if (header && header[0]) swkbdConfigSetHeaderText(&kbd, header);
  if (initial && initial[0]) swkbdConfigSetInitialText(&kbd, initial);
  if (maxlen <= 0 || maxlen > 240) maxlen = 128;
  swkbdConfigSetStringLenMax(&kbd, (u32)maxlen);

  char tmp[768] = "";
  rc = swkbdShow(&kbd, tmp, sizeof(tmp));
  swkbdClose(&kbd);
  if (R_FAILED(rc)) return 0;

  snprintf(out, out_cap, "%s", tmp);
  return 1;
}

int swkbd_edit_i64(const char *header, int64_t initial, int64_t minv, int64_t maxv, int64_t *out_val) {
  if (!out_val) return 0;
  SwkbdConfig kbd;
  Result rc = swkbdCreate(&kbd, 0);
  if (R_FAILED(rc)) return 0;

  swkbdConfigMakePresetDefault(&kbd);
  swkbdConfigSetType(&kbd, SwkbdType_NumPad);
  if (minv < 0) swkbdConfigSetLeftOptionalSymbolKey(&kbd, "-");
  swkbdConfigSetReturnButtonFlag(&kbd, 0);
  swkbdConfigSetBlurBackground(&kbd, 1);
  if (header && header[0]) swkbdConfigSetHeaderText(&kbd, header);

  char init_s[32];
  snprintf(init_s, sizeof(init_s), "%lld", (long long)initial);
  swkbdConfigSetInitialText(&kbd, init_s);
  swkbdConfigSetStringLenMax(&kbd, 18);

  char tmp[64] = "";
  rc = swkbdShow(&kbd, tmp, sizeof(tmp));
  swkbdClose(&kbd);
  if (R_FAILED(rc) || !tmp[0]) return 0;

  char *endp = NULL;
  int64_t v = strtoll(tmp, &endp, 10);
  if (endp == tmp) return 0;
  if (v < minv) v = minv;
  if (v > maxv) v = maxv;
  *out_val = v;
  return 1;
}
