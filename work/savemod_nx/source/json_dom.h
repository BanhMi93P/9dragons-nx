#ifndef JSON_DOM_H
#define JSON_DOM_H

#include <stddef.h>
#include <stdint.h>

typedef enum {
  J_NULL = 0,
  J_BOOL,
  J_INT,
  J_DOUBLE,
  J_STRING,
  J_ARRAY,
  J_OBJECT
} JsonType;

typedef struct JsonVal JsonVal;
struct JsonVal {
  JsonType  type;
  int       bval;
  int64_t   ival;
  double    dval;
  char     *sval;
  char    **keys;
  JsonVal **items;
  size_t    len;
  size_t    cap;
};

JsonVal *json_new_null(void);
JsonVal *json_new_bool(int b);
JsonVal *json_new_int(int64_t v);
JsonVal *json_new_double(double v);
JsonVal *json_new_str(const char *s);
JsonVal *json_new_array(void);
JsonVal *json_new_object(void);
JsonVal *json_clone(const JsonVal *v);
void     json_free(JsonVal *v);

JsonVal *json_parse(const char *src, size_t len);
char    *json_serialize(const JsonVal *v, int pretty, size_t *out_len);

JsonVal *json_obj_get(const JsonVal *obj, const char *key);
int64_t  json_obj_get_i64(const JsonVal *obj, const char *key, int64_t defv);
double   json_obj_get_f64(const JsonVal *obj, const char *key, double defv);
int      json_obj_get_bool(const JsonVal *obj, const char *key, int defv);
const char *json_obj_get_str(const JsonVal *obj, const char *key, const char *defv);

void json_obj_set(JsonVal *obj, const char *key, JsonVal *val);
void json_obj_set_i64(JsonVal *obj, const char *key, int64_t v);
void json_obj_set_f64(JsonVal *obj, const char *key, double v);
void json_obj_set_bool(JsonVal *obj, const char *key, int b);
void json_obj_set_str(JsonVal *obj, const char *key, const char *s);
void json_obj_del(JsonVal *obj, const char *key);

void     json_arr_push(JsonVal *arr, JsonVal *val);
void     json_arr_remove(JsonVal *arr, size_t idx);
JsonVal *json_arr_get(const JsonVal *arr, size_t idx);

char *nd_read_file(const char *path, size_t *out_len);
int   nd_write_atomic_file(const char *path, const void *data, size_t len);

#endif
