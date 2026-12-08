#include "json_dom.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __SWITCH__
#include <switch.h>
#endif

static char *xstrdup(const char *s) {
  if (!s) s = "";
  size_t n = strlen(s);
  char *p = malloc(n + 1);
  if (p) memcpy(p, s, n + 1);
  return p;
}

JsonVal *json_new_null(void) {
  JsonVal *v = calloc(1, sizeof(JsonVal));
  if (v) v->type = J_NULL;
  return v;
}

JsonVal *json_new_bool(int b) {
  JsonVal *v = calloc(1, sizeof(JsonVal));
  if (v) { v->type = J_BOOL; v->bval = b ? 1 : 0; }
  return v;
}

JsonVal *json_new_int(int64_t iv) {
  JsonVal *v = calloc(1, sizeof(JsonVal));
  if (v) { v->type = J_INT; v->ival = iv; }
  return v;
}

JsonVal *json_new_double(double dv) {
  JsonVal *v = calloc(1, sizeof(JsonVal));
  if (v) { v->type = J_DOUBLE; v->dval = dv; }
  return v;
}

JsonVal *json_new_str(const char *s) {
  JsonVal *v = calloc(1, sizeof(JsonVal));
  if (v) { v->type = J_STRING; v->sval = xstrdup(s); }
  return v;
}

JsonVal *json_new_array(void) {
  JsonVal *v = calloc(1, sizeof(JsonVal));
  if (v) v->type = J_ARRAY;
  return v;
}

JsonVal *json_new_object(void) {
  JsonVal *v = calloc(1, sizeof(JsonVal));
  if (v) v->type = J_OBJECT;
  return v;
}

void json_free(JsonVal *v) {
  if (!v) return;
  if (v->type == J_STRING) {
    free(v->sval);
  } else if (v->type == J_ARRAY || v->type == J_OBJECT) {
    for (size_t i = 0; i < v->len; i++) {
      if (v->keys) free(v->keys[i]);
      json_free(v->items[i]);
    }
    free(v->keys);
    free(v->items);
  }
  free(v);
}

JsonVal *json_clone(const JsonVal *v) {
  if (!v) return json_new_null();
  switch (v->type) {
    case J_NULL:   return json_new_null();
    case J_BOOL:   return json_new_bool(v->bval);
    case J_INT:    return json_new_int(v->ival);
    case J_DOUBLE: return json_new_double(v->dval);
    case J_STRING: return json_new_str(v->sval);
    case J_ARRAY: {
      JsonVal *a = json_new_array();
      for (size_t i = 0; i < v->len; i++)
        json_arr_push(a, json_clone(v->items[i]));
      return a;
    }
    case J_OBJECT: {
      JsonVal *o = json_new_object();
      for (size_t i = 0; i < v->len; i++)
        json_obj_set(o, v->keys[i], json_clone(v->items[i]));
      return o;
    }
  }
  return json_new_null();
}

void json_arr_push(JsonVal *arr, JsonVal *val) {
  if (!arr || arr->type != J_ARRAY || !val) return;
  if (arr->len >= arr->cap) {
    size_t ncap = arr->cap ? arr->cap * 2 : 8;
    JsonVal **ni = realloc(arr->items, ncap * sizeof(JsonVal *));
    if (!ni) return;
    arr->items = ni;
    arr->cap = ncap;
  }
  arr->items[arr->len++] = val;
}

void json_arr_remove(JsonVal *arr, size_t idx) {
  if (!arr || arr->type != J_ARRAY || idx >= arr->len) return;
  json_free(arr->items[idx]);
  for (size_t i = idx; i + 1 < arr->len; i++)
    arr->items[i] = arr->items[i + 1];
  arr->len--;
}

JsonVal *json_arr_get(const JsonVal *arr, size_t idx) {
  if (!arr || arr->type != J_ARRAY || idx >= arr->len) return NULL;
  return arr->items[idx];
}

JsonVal *json_obj_get(const JsonVal *obj, const char *key) {
  if (!obj || obj->type != J_OBJECT || !key) return NULL;
  for (size_t i = 0; i < obj->len; i++) {
    if (strcmp(obj->keys[i], key) == 0) return obj->items[i];
  }
  return NULL;
}

void json_obj_set(JsonVal *obj, const char *key, JsonVal *val) {
  if (!obj || obj->type != J_OBJECT || !key || !val) return;
  for (size_t i = 0; i < obj->len; i++) {
    if (strcmp(obj->keys[i], key) == 0) {
      json_free(obj->items[i]);
      obj->items[i] = val;
      return;
    }
  }
  if (obj->len >= obj->cap) {
    size_t ncap = obj->cap ? obj->cap * 2 : 8;
    char **nk = realloc(obj->keys, ncap * sizeof(char *));
    if (!nk) return;
    obj->keys = nk;
    JsonVal **ni = realloc(obj->items, ncap * sizeof(JsonVal *));
    if (!ni) return;
    obj->items = ni;
    obj->cap = ncap;
  }
  obj->keys[obj->len] = xstrdup(key);
  obj->items[obj->len] = val;
  obj->len++;
}

void json_obj_del(JsonVal *obj, const char *key) {
  if (!obj || obj->type != J_OBJECT || !key) return;
  for (size_t i = 0; i < obj->len; i++) {
    if (strcmp(obj->keys[i], key) == 0) {
      free(obj->keys[i]);
      json_free(obj->items[i]);
      for (size_t j = i; j + 1 < obj->len; j++) {
        obj->keys[j] = obj->keys[j + 1];
        obj->items[j] = obj->items[j + 1];
      }
      obj->len--;
      return;
    }
  }
}

int64_t json_obj_get_i64(const JsonVal *obj, const char *key, int64_t defv) {
  JsonVal *v = json_obj_get(obj, key);
  if (!v) return defv;
  if (v->type == J_INT) return v->ival;
  if (v->type == J_DOUBLE) return (int64_t)v->dval;
  if (v->type == J_BOOL) return v->bval;
  if (v->type == J_STRING && v->sval) return strtoll(v->sval, NULL, 10);
  return defv;
}

double json_obj_get_f64(const JsonVal *obj, const char *key, double defv) {
  JsonVal *v = json_obj_get(obj, key);
  if (!v) return defv;
  if (v->type == J_DOUBLE) return v->dval;
  if (v->type == J_INT) return (double)v->ival;
  if (v->type == J_STRING && v->sval) return atof(v->sval);
  return defv;
}

int json_obj_get_bool(const JsonVal *obj, const char *key, int defv) {
  JsonVal *v = json_obj_get(obj, key);
  if (!v) return defv;
  if (v->type == J_BOOL) return v->bval;
  if (v->type == J_INT) return v->ival != 0;
  return defv;
}

const char *json_obj_get_str(const JsonVal *obj, const char *key, const char *defv) {
  JsonVal *v = json_obj_get(obj, key);
  if (!v || v->type != J_STRING || !v->sval) return defv;
  return v->sval;
}

void json_obj_set_i64(JsonVal *obj, const char *key, int64_t v) { json_obj_set(obj, key, json_new_int(v)); }
void json_obj_set_f64(JsonVal *obj, const char *key, double v)  { json_obj_set(obj, key, json_new_double(v)); }
void json_obj_set_bool(JsonVal *obj, const char *key, int b)    { json_obj_set(obj, key, json_new_bool(b)); }
void json_obj_set_str(JsonVal *obj, const char *key, const char *s) { json_obj_set(obj, key, json_new_str(s)); }

/* ---- Recursive-descent Parser ---- */
typedef struct {
  const char *p;
  const char *end;
} JParse;

typedef struct {
  char  *buf;
  size_t len;
  size_t cap;
} JBuf;

static void jb_push(JBuf *jb, const char *s, size_t n) {
  if (!s || n == 0) return;
  if (jb->len + n + 1 > jb->cap) {
    size_t ncap = jb->cap ? jb->cap * 2 : 256;
    while (ncap < jb->len + n + 1) ncap *= 2;
    char *nb = realloc(jb->buf, ncap);
    if (!nb) return;
    jb->buf = nb;
    jb->cap = ncap;
  }
  memcpy(jb->buf + jb->len, s, n);
  jb->len += n;
  jb->buf[jb->len] = '\0';
}

static void jb_ch(JBuf *jb, char c) { jb_push(jb, &c, 1); }

static void jb_utf8(JBuf *jb, uint32_t cp) {
  char u[4];
  if (cp <= 0x7Fu) { u[0] = (char)cp; jb_push(jb, u, 1); }
  else if (cp <= 0x7FFu) {
    u[0] = (char)(0xC0u | (cp >> 6));
    u[1] = (char)(0x80u | (cp & 0x3Fu));
    jb_push(jb, u, 2);
  } else if (cp <= 0xFFFFu) {
    u[0] = (char)(0xE0u | (cp >> 12));
    u[1] = (char)(0x80u | ((cp >> 6) & 0x3Fu));
    u[2] = (char)(0x80u | (cp & 0x3Fu));
    jb_push(jb, u, 3);
  } else {
    u[0] = (char)(0xF0u | (cp >> 18));
    u[1] = (char)(0x80u | ((cp >> 12) & 0x3Fu));
    u[2] = (char)(0x80u | ((cp >> 6) & 0x3Fu));
    u[3] = (char)(0x80u | (cp & 0x3Fu));
    jb_push(jb, u, 4);
  }
}

static int jhex4(const char *p, uint32_t *out) {
  uint32_t v = 0;
  for (int i = 0; i < 4; i++) {
    char c = p[i];
    v <<= 4;
    if (c >= '0' && c <= '9') v |= (uint32_t)(c - '0');
    else if (c >= 'a' && c <= 'f') v |= (uint32_t)(c - 'a' + 10);
    else if (c >= 'A' && c <= 'F') v |= (uint32_t)(c - 'A' + 10);
    else return 0;
  }
  *out = v;
  return 1;
}

static void skip_ws(JParse *jp) {
  while (jp->p < jp->end && (unsigned char)*jp->p <= 0x20) jp->p++;
}

static char *parse_raw_string(JParse *jp) {
  if (jp->p >= jp->end || *jp->p != '"') return NULL;
  jp->p++;
  JBuf jb = {0};
  while (jp->p < jp->end) {
    char c = *jp->p++;
    if (c == '"') {
      if (!jb.buf) { jb.buf = calloc(1, 1); }
      return jb.buf;
    }
    if (c == '\\' && jp->p < jp->end) {
      char e = *jp->p++;
      switch (e) {
        case '"':  jb_ch(&jb, '"'); break;
        case '\\': jb_ch(&jb, '\\'); break;
        case '/':  jb_ch(&jb, '/'); break;
        case 'b':  jb_ch(&jb, '\b'); break;
        case 'f':  jb_ch(&jb, '\f'); break;
        case 'n':  jb_ch(&jb, '\n'); break;
        case 'r':  jb_ch(&jb, '\r'); break;
        case 't':  jb_ch(&jb, '\t'); break;
        case 'u':
          if (jp->p + 4 <= jp->end) {
            uint32_t cp = 0;
            if (jhex4(jp->p, &cp)) {
              jp->p += 4;
              if (cp >= 0xD800u && cp <= 0xDBFFu && jp->p + 6 <= jp->end &&
                  jp->p[0] == '\\' && jp->p[1] == 'u') {
                uint32_t lo = 0;
                if (jhex4(jp->p + 2, &lo) && lo >= 0xDC00u && lo <= 0xDFFFu) {
                  jp->p += 6;
                  cp = 0x10000u + (((cp - 0xD800u) << 10) | (lo - 0xDC00u));
                }
              }
              jb_utf8(&jb, cp);
            }
          }
          break;
        default: jb_ch(&jb, e); break;
      }
    } else {
      jb_ch(&jb, c);
    }
  }
  free(jb.buf);
  return NULL;
}

static JsonVal *parse_value(JParse *jp, int depth) {
  if (depth > 64) return NULL;
  skip_ws(jp);
  if (jp->p >= jp->end) return NULL;
  char c = *jp->p;
  if (c == '"') {
    char *s = parse_raw_string(jp);
    if (!s) return NULL;
    JsonVal *v = calloc(1, sizeof(JsonVal));
    if (v) { v->type = J_STRING; v->sval = s; } else free(s);
    return v;
  }
  if (c == '{') {
    jp->p++;
    JsonVal *obj = json_new_object();
    skip_ws(jp);
    if (jp->p < jp->end && *jp->p == '}') { jp->p++; return obj; }
    while (jp->p < jp->end) {
      skip_ws(jp);
      char *k = parse_raw_string(jp);
      if (!k) { json_free(obj); return NULL; }
      skip_ws(jp);
      if (jp->p >= jp->end || *jp->p != ':') { free(k); json_free(obj); return NULL; }
      jp->p++;
      JsonVal *val = parse_value(jp, depth + 1);
      if (!val) { free(k); json_free(obj); return NULL; }
      json_obj_set(obj, k, val);
      free(k);
      skip_ws(jp);
      if (jp->p < jp->end && *jp->p == ',') { jp->p++; continue; }
      if (jp->p < jp->end && *jp->p == '}') { jp->p++; return obj; }
      json_free(obj);
      return NULL;
    }
    json_free(obj);
    return NULL;
  }
  if (c == '[') {
    jp->p++;
    JsonVal *arr = json_new_array();
    skip_ws(jp);
    if (jp->p < jp->end && *jp->p == ']') { jp->p++; return arr; }
    while (jp->p < jp->end) {
      JsonVal *val = parse_value(jp, depth + 1);
      if (!val) { json_free(arr); return NULL; }
      json_arr_push(arr, val);
      skip_ws(jp);
      if (jp->p < jp->end && *jp->p == ',') { jp->p++; continue; }
      if (jp->p < jp->end && *jp->p == ']') { jp->p++; return arr; }
      json_free(arr);
      return NULL;
    }
    json_free(arr);
    return NULL;
  }
  if (jp->p + 4 <= jp->end && memcmp(jp->p, "true", 4) == 0) {
    jp->p += 4;
    return json_new_bool(1);
  }
  if (jp->p + 5 <= jp->end && memcmp(jp->p, "false", 5) == 0) {
    jp->p += 5;
    return json_new_bool(0);
  }
  if (jp->p + 4 <= jp->end && memcmp(jp->p, "null", 4) == 0) {
    jp->p += 4;
    return json_new_null();
  }
  if (jp->p + 3 <= jp->end && memcmp(jp->p, "NaN", 3) == 0) {
    jp->p += 3;
    return json_new_double(0.0);
  }
  if (jp->p + 8 <= jp->end && memcmp(jp->p, "Infinity", 8) == 0) {
    jp->p += 8;
    return json_new_double(0.0);
  }
  if (jp->p + 9 <= jp->end && memcmp(jp->p, "-Infinity", 9) == 0) {
    jp->p += 9;
    return json_new_double(0.0);
  }
  if (c == '-' || isdigit((unsigned char)c)) {
    const char *start = jp->p;
    int is_flt = 0;
    if (*jp->p == '-') jp->p++;
    while (jp->p < jp->end && isdigit((unsigned char)*jp->p)) jp->p++;
    if (jp->p < jp->end && *jp->p == '.') {
      is_flt = 1;
      jp->p++;
      while (jp->p < jp->end && isdigit((unsigned char)*jp->p)) jp->p++;
    }
    if (jp->p < jp->end && (*jp->p == 'e' || *jp->p == 'E')) {
      is_flt = 1;
      jp->p++;
      if (jp->p < jp->end && (*jp->p == '+' || *jp->p == '-')) jp->p++;
      while (jp->p < jp->end && isdigit((unsigned char)*jp->p)) jp->p++;
    }
    size_t n = (size_t)(jp->p - start);
    char num[64];
    if (n >= sizeof(num)) n = sizeof(num) - 1;
    memcpy(num, start, n);
    num[n] = '\0';
    if (is_flt) return json_new_double(strtod(num, NULL));
    return json_new_int(strtoll(num, NULL, 10));
  }
  return NULL;
}

JsonVal *json_parse(const char *src, size_t len) {
  if (!src || len == 0) return NULL;
  if (len >= 3 && (unsigned char)src[0] == 0xEF &&
      (unsigned char)src[1] == 0xBB && (unsigned char)src[2] == 0xBF) {
    src += 3;
    len -= 3;
  }
  JParse jp = { src, src + len };
  return parse_value(&jp, 0);
}

/* ---- Serializer ---- */
static void write_str(JBuf *jb, const char *s) {
  jb_ch(jb, '"');
  if (s) {
    for (const char *p = s; *p; p++) {
      unsigned char c = (unsigned char)*p;
      switch (c) {
        case '"':  jb_push(jb, "\\\"", 2); break;
        case '\\': jb_push(jb, "\\\\", 2); break;
        case '\b': jb_push(jb, "\\b", 2); break;
        case '\f': jb_push(jb, "\\f", 2); break;
        case '\n': jb_push(jb, "\\n", 2); break;
        case '\r': jb_push(jb, "\\r", 2); break;
        case '\t': jb_push(jb, "\\t", 2); break;
        default:
          if (c < 0x20) {
            char esc[8];
            snprintf(esc, sizeof(esc), "\\u%04x", c);
            jb_push(jb, esc, 6);
          } else {
            jb_ch(jb, (char)c);
          }
          break;
      }
    }
  }
  jb_ch(jb, '"');
}

static void write_indent(JBuf *jb, int indent) {
  for (int i = 0; i < indent; i++) jb_push(jb, "  ", 2);
}

static void serialize_val(JBuf *jb, const JsonVal *v, int pretty, int indent) {
  if (!v) { jb_push(jb, "null", 4); return; }
  char num[64];
  switch (v->type) {
    case J_NULL: jb_push(jb, "null", 4); break;
    case J_BOOL: jb_push(jb, v->bval ? "true" : "false", v->bval ? 4 : 5); break;
    case J_INT:
      snprintf(num, sizeof(num), "%lld", (long long)v->ival);
      jb_push(jb, num, strlen(num));
      break;
    case J_DOUBLE:
      if (!isfinite(v->dval)) snprintf(num, sizeof(num), "0");
      else snprintf(num, sizeof(num), "%.9g", v->dval);
      jb_push(jb, num, strlen(num));
      break;
    case J_STRING: write_str(jb, v->sval); break;
    case J_ARRAY:
      jb_ch(jb, '[');
      if (v->len > 0) {
        int all_scalar = 1;
        for (size_t i = 0; i < v->len; i++) {
          if (v->items[i]->type == J_OBJECT || v->items[i]->type == J_ARRAY) { all_scalar = 0; break; }
        }
        if (pretty && (!all_scalar || v->len > 16)) {
          jb_ch(jb, '\n');
          for (size_t i = 0; i < v->len; i++) {
            write_indent(jb, indent + 1);
            serialize_val(jb, v->items[i], pretty, indent + 1);
            if (i + 1 < v->len) jb_ch(jb, ',');
            jb_ch(jb, '\n');
          }
          write_indent(jb, indent);
        } else {
          for (size_t i = 0; i < v->len; i++) {
            if (i > 0) jb_ch(jb, ',');
            serialize_val(jb, v->items[i], pretty, indent + 1);
          }
        }
      }
      jb_ch(jb, ']');
      break;
    case J_OBJECT:
      jb_ch(jb, '{');
      if (v->len > 0) {
        if (pretty) jb_ch(jb, '\n');
        for (size_t i = 0; i < v->len; i++) {
          if (pretty) write_indent(jb, indent + 1);
          write_str(jb, v->keys[i]);
          jb_push(jb, pretty ? ": " : ":", pretty ? 2 : 1);
          serialize_val(jb, v->items[i], pretty, indent + 1);
          if (i + 1 < v->len) jb_ch(jb, ',');
          if (pretty) jb_ch(jb, '\n');
        }
        if (pretty) write_indent(jb, indent);
      }
      jb_ch(jb, '}');
      break;
  }
}

char *json_serialize(const JsonVal *v, int pretty, size_t *out_len) {
  JBuf jb = {0};
  serialize_val(&jb, v, pretty, 0);
  if (pretty) jb_ch(&jb, '\n');
  if (!jb.buf) { jb.buf = calloc(1, 1); jb.len = 0; }
  if (out_len) *out_len = jb.len;
  return jb.buf;
}

char *nd_read_file(const char *path, size_t *out_len) {
  if (!path) return NULL;
  FILE *f = fopen(path, "rb");
  if (!f) return NULL;
  if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
  long sz = ftell(f);
  if (sz < 0) { fclose(f); return NULL; }
  fseek(f, 0, SEEK_SET);
  char *buf = malloc((size_t)sz + 1);
  if (!buf) { fclose(f); return NULL; }
  size_t rd = sz ? fread(buf, 1, (size_t)sz, f) : 0;
  fclose(f);
  buf[rd] = '\0';
  if (out_len) *out_len = rd;
  return buf;
}

int nd_write_atomic_file(const char *path, const void *data, size_t len) {
  if (!path) return -1;
  char tmp[512];
  snprintf(tmp, sizeof(tmp), "%s.tmp", path);
  FILE *f = fopen(tmp, "wb");
  if (!f) return -1;
  size_t wr = len ? fwrite(data, 1, len, f) : 0;
  int ferr = ferror(f);
  fclose(f);
  if (wr != len || ferr) { remove(tmp); return -1; }
  remove(path);
  if (rename(tmp, path) != 0) {
    FILE *df = fopen(path, "wb");
    if (!df) { remove(tmp); return -1; }
    size_t dwr = len ? fwrite(data, 1, len, df) : 0;
    int dferr = ferror(df);
    fclose(df);
    remove(tmp);
    if (dwr != len || dferr) return -1;
  }
#ifdef __SWITCH__
  fsdevCommitDevice("sdmc");
#endif
  return 0;
}
