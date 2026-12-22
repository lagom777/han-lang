/* builtins.c — builtin functions + json + html helpers */
#include "ganada.h"
#include <math.h>
#include <time.h>
#include <dirent.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <signal.h>
#include <limits.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <strings.h>
#include "unitab.h"

/* ---------------------------------------------------------------- helpers */
typedef struct { char *p; size_t n, cap; } GB;

static void gb_init(GB *b) { b->cap = 128; b->n = 0; b->p = xmalloc(b->cap); b->p[0] = 0; }
static void gb_put(GB *b, const char *s, size_t n) {
    if (b->n + n + 1 > b->cap) { while (b->n + n + 1 > b->cap) b->cap *= 2; b->p = xrealloc(b->p, b->cap); }
    memcpy(b->p + b->n, s, n); b->n += n; b->p[b->n] = 0;
}
static void gb_cz(GB *b, const char *s) { gb_put(b, s, strlen(s)); }
static void gb_str(GB *b, Str *s) { gb_put(b, s->data, s->len); }
static void gb_ch(GB *b, char c) { gb_put(b, &c, 1); }
static Str *gb_done(GB *b) { return str_own(b->p, b->n); }

/* ---- 유니코드 표(unitab.h — 파이썬의 자료에서 생성) 찾기 */
static bool uni_in(const UniRange *t, int n, uint32_t cp) {
    int lo = 0, hi = n - 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        if (cp < t[mid].lo) hi = mid - 1;
        else if (cp > t[mid].hi) lo = mid + 1;
        else return true;
    }
    return false;
}

static uint32_t uni_pair(const UniPair *t, int n, uint32_t cp) {
    int lo = 0, hi = n - 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        if (cp < t[mid].from) hi = mid - 1;
        else if (cp > t[mid].from) lo = mid + 1;
        else return t[mid].to;
    }
    return cp;
}

static const char *uni_multi(const UniMulti *t, int n, uint32_t cp) {
    for (int i = 0; i < n; i++) if (t[i].from == cp) return t[i].to;
    return NULL;
}

/* 공백(str.isspace) — 다듬기·나누기·공백인가가 쓴다 */
static bool is_ws_cp(uint32_t cp) {
    if (cp < 0x80) return cp == ' ' || (cp >= 0x09 && cp <= 0x0D) || (cp >= 0x1C && cp <= 0x1F);
    for (int i = 0; i < UNI_COUNT(UNI_SPACE); i++) if (UNI_SPACE[i] == cp) return true;
    return false;
}

/* 글자(str.isalpha)인가. 예전엔 ASCII 밖을 거의 다 글자로 봐서 글자인가("😀") 가 참이었다. */
static bool is_alpha_cp(uint32_t cp) {
    if (cp < 0x80) return (cp >= 'a' && cp <= 'z') || (cp >= 'A' && cp <= 'Z');
    return uni_in(UNI_ALPHA, UNI_COUNT(UNI_ALPHA), cp);
}

/* 대소문자 짝(str.upper · str.lower 의 한 글자 대응). 예전엔 ASCII 만 바꿔서 대문자("é") 가 그대로였다.
 * 여러 글자로 바뀌는 것(ß → SS)과 그리스 끝 시그마는 b_case 가 따로 본다. */
static uint32_t cp_upper(uint32_t c) {
    if (c < 0x80) return c >= 'a' && c <= 'z' ? c - 32 : c;
    return uni_pair(UNI_UPPER, UNI_COUNT(UNI_UPPER), c);
}

static uint32_t cp_lower(uint32_t c) {
    if (c < 0x80) return c >= 'A' && c <= 'Z' ? c + 32 : c;
    return uni_pair(UNI_LOWER, UNI_COUNT(UNI_LOWER), c);
}

static bool cp_cased(uint32_t c) {
    return cp_upper(c) != c || cp_lower(c) != c || uni_multi(UNI_UPPER_MULTI, UNI_COUNT(UNI_UPPER_MULTI), c);
}

static void gb_cp(GB *b, uint32_t cp) {
    char u[4]; int n = 0;
    if (cp < 0x80) u[n++] = (char)cp;
    else if (cp < 0x800) { u[n++] = (char)(0xC0 | (cp >> 6)); u[n++] = (char)(0x80 | (cp & 0x3F)); }
    else if (cp < 0x10000) { u[n++] = (char)(0xE0 | (cp >> 12)); u[n++] = (char)(0x80 | ((cp >> 6) & 0x3F)); u[n++] = (char)(0x80 | (cp & 0x3F)); }
    else { u[n++] = (char)(0xF0 | (cp >> 18)); u[n++] = (char)(0x80 | ((cp >> 12) & 0x3F)); u[n++] = (char)(0x80 | ((cp >> 6) & 0x3F)); u[n++] = (char)(0x80 | (cp & 0x3F)); }
    gb_put(b, u, (size_t)n);
}

/* i 번째 바이트에서 시작하는 글자의 바이트 수(str_cplen 과 같은 셈 — 끝을 넘지 않게 자른다) */
static uint32_t cp_width(Str *s, uint32_t i) {
    unsigned char c = (unsigned char)s->data[i];
    uint32_t w = c < 0x80 ? 1 : (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : 4;
    return i + w > s->len ? s->len - i : w;
}

static Str *str_strip(Str *s, int left, int right);

/* 십진 숫자 하나를 읽는다: ASCII 0~9 또는 유니코드 십진 숫자(전각 １２, 아랍 ٣ …). 아니면 -1 */
static int nd_digit(const char **pp, const char *e) {
    const unsigned char *u = (const unsigned char *)*pp;
    if (*pp >= e) return -1;
    if (u[0] < 0x80) {
        if (u[0] < '0' || u[0] > '9') return -1;
        (*pp)++;
        return u[0] - '0';
    }
    uint32_t adv, cp = utf8_dec(*pp, &adv);
    if (*pp + adv > e) return -1;
    int lo = 0, hi = UNI_COUNT(UNI_DIGIT_ZERO) - 1, at = -1;
    while (lo <= hi) {                                  /* 0 의 자리에서 9칸 안이면 숫자다 */
        int mid = (lo + hi) / 2;
        if (UNI_DIGIT_ZERO[mid] <= cp) { at = mid; lo = mid + 1; } else hi = mid - 1;
    }
    if (at < 0 || cp - UNI_DIGIT_ZERO[at] > 9) return -1;
    *pp += adv;
    return (int)(cp - UNI_DIGIT_ZERO[at]);
}

/* 숫자 묶음: 숫자(_숫자)* — 밑줄은 숫자 사이에 하나씩만. 읽은 숫자를 ASCII 로 b 에 적는다 */
static int nd_run(const char **pp, const char *e, GB *b) {
    int got = 0;
    for (;;) {
        const char *q = *pp;
        if (got && q < e && *q == '_') q++;
        int d = nd_digit(&q, e);
        if (d < 0) break;
        gb_ch(b, (char)('0' + d));
        *pp = q; got = 1;
    }
    return got;
}

/* 파이썬 int() · float() 가 받는 글만 받아 strtoll · strtod 가 읽을 ASCII 로 돌려준다(malloc, 아니면 NULL).
 * 앞뒤 공백, 부호, 숫자 사이 밑줄(1_000), 유니코드 숫자. 실수는 소수점·지수·inf·nan 도.
 * strtod 를 바로 쓰면 16진수("0x10")·"nan(…)" 을 받고 "1_000"·"１２" 는 못 읽어서 참조 구현과 달랐다. */
static char *numstr_norm(Str *s, int allow_float) {
    Str *t = str_strip(s, 1, 1);
    const char *p = t->data, *e = t->data + t->len;
    GB b; gb_init(&b);
    if (p < e && (*p == '+' || *p == '-')) { if (*p == '-') gb_ch(&b, '-'); p++; }
    if (allow_float) {
        size_t left = (size_t)(e - p);
        if ((left == 3 && !strncasecmp(p, "inf", 3)) || (left == 8 && !strncasecmp(p, "infinity", 8))) { gb_cz(&b, "inf"); return b.p; }
        if (left == 3 && !strncasecmp(p, "nan", 3)) { gb_cz(&b, "nan"); return b.p; }
    }
    int got = nd_run(&p, e, &b);
    if (allow_float) {
        if (p < e && *p == '.') {
            p++; gb_ch(&b, '.');
            if (nd_run(&p, e, &b)) got = 1;
        }
        if (got && p < e && (*p == 'e' || *p == 'E')) {
            p++; gb_ch(&b, 'e');
            if (p < e && (*p == '+' || *p == '-')) gb_ch(&b, *p++);
            if (!nd_run(&p, e, &b)) got = 0;
        }
    }
    if (!got || p != e) { free(b.p); return NULL; }
    return b.p;
}

static Value need_arg(Interp *it, Value *args, int n, int i, const char *fn) {
    if (i >= n) g_error(it, FMT_CALL_ERR, fn, "missing argument");
    return args[i];
}

static bool is_num(Value v) { return v.tag == VT_INT || v.tag == VT_FLOAT || v.tag == VT_BOOL; }

static double num_d(Value v) {
    return v.tag == VT_INT ? (double)v.as.i : v.tag == VT_BOOL ? (double)v.as.b : v.as.f;
}

/* 실수 → 정수(버림). 64비트 밖·무한·NaN 은 C 변환이 UB 다(x86 은 최소정수, arm 은 끝값으로
 * 플랫폼마다 다른 쓰레기값) — 담을 수 없으니 오류 */
static int64_t f2i(Interp *it, double f, const char *fn) {
    if (!(f >= -9223372036854775808.0 && f < 9223372036854775808.0))
        g_error(it, FMT_CALL_ERR, fn, ERR_INT_OVERFLOW);
    return (int64_t)f;
}

/* python int(): trunc float, parse str, bool -> 0/1 */
static int64_t to_int64(Interp *it, Value v, const char *fn) {
    if (v.tag == VT_INT) return v.as.i;
    if (v.tag == VT_BOOL) return v.as.b;
    if (v.tag == VT_FLOAT) return f2i(it, v.as.f, fn);
    if (v.tag == VT_STR) {
        char *buf = numstr_norm(v.as.s, 0);
        if (!buf) g_error(it, FMT_CALL_ERR, fn, "invalid literal for int()");
        errno = 0;
        long long r = strtoll(buf, NULL, 10);
        int range = errno == ERANGE;     /* strtoll 은 끝값으로 붙인다 — free 전에 읽어 둔다 */
        free(buf);
        if (range) g_error(it, FMT_CALL_ERR, fn, ERR_INT_OVERFLOW);
        return (int64_t)r;
    }
    g_error(it, FMT_CALL_ERR, fn, "not a number");
}

static double to_float(Interp *it, Value v, const char *fn) {
    if (is_num(v)) return num_d(v);
    if (v.tag == VT_STR) {
        char *buf = numstr_norm(v.as.s, 1);
        if (!buf) g_error(it, FMT_CALL_ERR, fn, "could not convert string to float");
        double r = strtod(buf, NULL);
        free(buf);
        return r;
    }
    g_error(it, FMT_CALL_ERR, fn, "not a number");
}

static Str *need_str(Interp *it, Value v, const char *fn) {
    if (v.tag != VT_STR) g_error(it, FMT_CALL_ERR, fn, "expected string");
    return v.as.s;
}

static List *need_list(Interp *it, Value v, const char *fn) {
    if (v.tag != VT_LIST) g_error(it, FMT_CALL_ERR, fn, "expected list");
    return v.as.l;
}

static Dict *need_dict(Interp *it, Value v, const char *fn) {
    if (v.tag != VT_DICT) g_error(it, FMT_CALL_ERR, fn, "expected dict");
    return v.as.d;
}

/* 차례로 훑을 수 있는 값을 목록으로 본다. 참조 구현은 내장 함수 안에서 `for x in 값` 으로 돌아서
 * 문자열(글자 하나씩)과 사전(키들)도 받는다 — 목록만 받던 C 는 빈도("banana") 에서 오류였다. */
static List *need_seq(Interp *it, Value v, const char *fn) {
    if (v.tag == VT_LIST) return v.as.l;
    if (v.tag == VT_STR) {
        Str *s = v.as.s;
        List *l = list_new((long)str_cplen(s));
        for (uint32_t i = 0; i < s->len; ) {
            uint32_t w = cp_width(s, i);
            list_push(l, v_str(str_new(s->data + i, w)));
            i += w;
        }
        return l;
    }
    if (v.tag == VT_DICT) {
        List *l = list_new(v.as.d->n);
        for (long i = 0; i < v.as.d->n; i++) list_push(l, v.as.d->items[i].key);
        return l;
    }
    g_error(it, FMT_CALL_ERR, fn, "expected list");
}

/* `if not 값:` 으로 빈 것을 먼저 거르는 함수용 — 없음·0·거짓도 빈 목록으로 본다(참조 구현과 같게) */
static List *need_seq_f(Interp *it, Value v, const char *fn) {
    if (v.tag != VT_LIST && v.tag != VT_STR && v.tag != VT_DICT && v.tag != VT_FUNC && !v_truthy(v)) return list_new(0);
    return need_seq(it, v, fn);
}

static double need_num(Interp *it, Value v, const char *fn) {
    if (!is_num(v)) g_error(it, FMT_CALL_ERR, fn, "not a number");
    return num_d(v);
}

static int64_t int_of_v(Value v) { return v.tag == VT_INT ? v.as.i : (int64_t)(v.as.b != 0); }

/* 만들 원소 수가 상한을 넘으면 메모리를 잡아 보기 전에 끝낸다(범위(10**12) 는 기계를 멈추게 했다) */
static void check_count(Interp *it, uint64_t cnt) {
    if (cnt > SEQ_MAX_LEN) G_ERR0(it, ERR_TOO_LONG);
}

static List *list_copy(List *l) {
    List *c = list_new(l->n);
    for (long i = 0; i < l->n; i++) list_push(c, l->items[i]);
    return c;
}

/* 파이썬의 `v in c` — 문자열은 부분 문자열(찾는 값도 문자열이어야 한다), 목록은 같은 원소, 사전은 키 */
static int value_in(Interp *it, Value c, Value v, const char *fn) {
    if (c.tag == VT_STR) {
        if (v.tag != VT_STR) g_error(it, FMT_CALL_ERR, fn, "'in <string>' requires string as left operand");
        Str *sub = v.as.s;
        if (!sub->len) return 1;
        for (uint32_t i = 0; i + sub->len <= c.as.s->len; i++)
            if (!memcmp(c.as.s->data + i, sub->data, sub->len)) return 1;
        return 0;
    }
    if (c.tag == VT_LIST) {
        for (long i = 0; i < c.as.l->n; i++) if (v_eq(c.as.l->items[i], v)) return 1;
        return 0;
    }
    if (c.tag == VT_DICT) { Value out; return dict_get(c.as.d, v, &out); }
    g_error(it, FMT_CALL_ERR, fn, "argument not iterable");
}

/* 왼쪽부터 차례로 더한다(참조 구현의 _차례합): 정수끼리는 정수로, 실수를 만나면 그때부터 실수로.
 * 예전엔 정수와 실수를 따로 모아 끝에 합쳐서 합([1e16, 1, -1e16]) 의 끝자리가 달랐다. */
typedef struct { int isfloat; int64_t i; double f; } Acc;

static void acc_add(Interp *it, Acc *a, Value v, const char *fn) {
    if (!is_num(v)) g_error(it, FMT_CALL_ERR, fn, "unsupported operand");
    if (v.tag == VT_FLOAT) {
        if (!a->isfloat) { a->isfloat = 1; a->f = (double)a->i; }
        a->f += v.as.f;
    } else if (a->isfloat) a->f += (double)int_of_v(v);
    else if (__builtin_add_overflow(a->i, int_of_v(v), &a->i)) g_error(it, FMT_CALL_ERR, fn, ERR_INT_OVERFLOW);
}

/* 합 / 개수 — 정수 합이면 정수 나눗셈(참값에서 한 번만 반올림) */
static double acc_mean(Acc *a, long n) { return a->isfloat ? a->f / (double)n : int_div(a->i, (int64_t)n); }

static Str *str_strip(Str *s, int left, int right) {
    uint32_t a = 0, b = s->len;
    if (left) {
        while (a < b) {
            uint32_t adv; uint32_t cp = utf8_dec(s->data + a, &adv);
            if (!is_ws_cp(cp)) break;
            a += adv;
        }
    }
    if (right) {
        while (b > a) {
            /* find previous codepoint start */
            uint32_t p = b - 1;
            while (p > a && ((unsigned char)s->data[p] & 0xC0) == 0x80) p--;
            uint32_t adv; uint32_t cp = utf8_dec(s->data + p, &adv);
            if (!is_ws_cp(cp)) break;
            b = p;
        }
    }
    return str_new(s->data + a, b - a);
}

/* stable merge sort of Value array by v_cmp; may throw.
 * 내림차순도 같은 값끼리는 원래 차례를 지킨다 — 오름차순으로 정렬한 뒤 뒤집으면 차례가 거꾸로 됐다. */
static void msort(Interp *it, Value *a, Value *tmp, long lo, long hi, int desc, const char *fn) {
    if (hi - lo <= 1) return;
    long mid = (lo + hi) / 2;
    msort(it, a, tmp, lo, mid, desc, fn);
    msort(it, a, tmp, mid, hi, desc, fn);
    long i = lo, j = mid, k = lo;
    while (i < mid && j < hi) {
        bool err;
        int c = v_cmp(a[i], a[j], &err);
        if (err) g_error(it, FMT_CALL_ERR, fn, "unorderable types");
        tmp[k++] = (desc ? c >= 0 : c <= 0) ? a[i++] : a[j++];
    }
    while (i < mid) tmp[k++] = a[i++];
    while (j < hi) tmp[k++] = a[j++];
    for (i = lo; i < hi; i++) a[i] = tmp[i];
}

static void sort_list(Interp *it, List *l, int desc, const char *fn) {
    if (l->n < 2) return;
    List *tmp = list_new(l->n);                 /* GC 가 치우는 임시 공간 — 비교 오류로 빠져나가도 새지 않는다 */
    for (long i = 0; i < l->n; i++) list_push(tmp, v_nil());
    msort(it, l->items, tmp->items, 0, l->n, desc, fn);
    gc_keep_alive(tmp);
}

/* ---------------------------------------------------------------- core builtins */
static Value b_print(Interp *it, Value *args, int n) {
    for (int i = 0; i < n; i++) {
        if (i) fputc(' ', it->out);
        Str *s = v_stringify(args[i]);
        fwrite(s->data, 1, s->len, it->out);
    }
    fputc('\n', it->out);
    return v_nil();
}

static Value b_len(Interp *it, Value *args, int n) {
    Value v = need_arg(it, args, n, 0, BUILTIN_NAMES[B_GILI]);
    if (v.tag == VT_STR) return v_int(str_cplen(v.as.s));
    if (v.tag == VT_LIST) return v_int(v.as.l->n);
    if (v.tag == VT_DICT) return v_int(v.as.d->n);
    g_error(it, FMT_CALL_ERR, BUILTIN_NAMES[B_GILI], "object has no len()");
}

static Value b_number(Interp *it, Value *args, int n) {
    Value v = need_arg(it, args, n, 0, BUILTIN_NAMES[B_SUSJA]);
    const char *fn = BUILTIN_NAMES[B_SUSJA];
    if (v.tag == VT_STR) {
        /* '.' in s -> float, else int */
        if (memchr(v.as.s->data, '.', v.as.s->len)) return v_float(to_float(it, v, fn));
        return v_int(to_int64(it, v, fn));
    }
    if (v.tag == VT_FLOAT) return v_int(f2i(it, v.as.f, fn));
    if (v.tag == VT_BOOL) return v_int(v.as.b != 0);
    if (v.tag == VT_INT) return v;
    g_error(it, FMT_CALL_ERR, fn, "not a number");
}

static Value b_append(Interp *it, Value *args, int n) {
    List *l = need_list(it, need_arg(it, args, n, 0, BUILTIN_NAMES[B_CHUGA]), BUILTIN_NAMES[B_CHUGA]);
    list_push(l, need_arg(it, args, n, 1, BUILTIN_NAMES[B_CHUGA]));
    return v_nil();
}

static Value b_sum(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_HAB];
    List *l = need_seq(it, need_arg(it, args, n, 0, fn), fn);
    Acc a = {0, 0, 0};
    for (long i = 0; i < l->n; i++) acc_add(it, &a, l->items[i], fn);
    return a.isfloat ? v_float(a.f) : v_int(a.i);
}

static Value b_mean(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_PYEONGGYUN];
    List *l = need_seq_f(it, need_arg(it, args, n, 0, fn), fn);
    if (!l->n) G_ERR0(it, ERR_AVG_EMPTY);
    Acc a = {0, 0, 0};
    for (long i = 0; i < l->n; i++) acc_add(it, &a, l->items[i], fn);
    return v_float(acc_mean(&a, l->n));
}

static Value b_median(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_JUNGANGGABS];
    List *c = list_copy(need_seq(it, need_arg(it, args, n, 0, fn), fn));
    sort_list(it, c, 0, fn);
    if (!c->n) G_ERR0(it, ERR_MEDIAN_EMPTY);
    long m = c->n / 2;
    if (c->n % 2) return c->items[m];
    Value a = c->items[m - 1], b = c->items[m];
    /* 가운데 둘의 평균은 수여야 한다 — 예전엔 문자열·목록의 주소 비트를 실수로 읽어 쓰레기값을 냈다 */
    if (!is_num(a) || !is_num(b)) g_error(it, FMT_CALL_ERR, fn, "not a number");
    if (a.tag != VT_FLOAT && b.tag != VT_FLOAT)         /* 정수 합은 넘치지 않게 128비트로 */
        return v_float((double)((__int128)int_of_v(a) + (__int128)int_of_v(b)) / 2.0);
    return v_float((num_d(a) + num_d(b)) / 2.0);
}

/* pow 를 꼭 libm 으로 부른다. 그냥 pow(d, 2.0) 이라 쓰면 컴파일러가 d * d 로 바꾸는데, libm 의 pow 는
 * 끝자리가 그것과 다를 수 있다 — 참조 구현(파이썬의 **)은 libm 을 부르므로 같은 길로 간다. */
static double (*volatile libm_pow)(double, double) = pow;

static Value b_stdev(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_PYOJUNPYEONCHA];
    List *l = need_seq_f(it, need_arg(it, args, n, 0, fn), fn);
    if (!l->n) return v_int(0);
    Acc a = {0, 0, 0};
    for (long i = 0; i < l->n; i++) acc_add(it, &a, l->items[i], fn);
    double m = acc_mean(&a, l->n);
    double var = 0;
    for (long i = 0; i < l->n; i++) {
        double d = num_d(l->items[i]) - m;
        double sq = libm_pow(d, 2.0);           /* 참조 구현의 ** 2 와 같은 libm 길 */
        if (isinf(sq) && isfinite(d)) g_error(it, FMT_CALL_ERR, fn, "result too large");
        var += sq;
    }
    var /= (double)l->n;
    return v_float(sqrt(var));
}

static Value b_mode(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_CHOEBINGABS];
    List *l = need_seq_f(it, need_arg(it, args, n, 0, fn), fn);
    if (!l->n) G_ERR0(it, ERR_MODE_EMPTY);
    Dict *counts = dict_new();
    for (long i = 0; i < l->n; i++) {
        Value c;
        int64_t cur = dict_get(counts, l->items[i], &c) ? c.as.i : 0;
        dict_set(counts, l->items[i], v_int(cur + 1));
    }
    Value best = counts->items[0].key;
    int64_t bc = counts->items[0].val.as.i;
    for (long i = 1; i < counts->n; i++)
        if (counts->items[i].val.as.i > bc) { bc = counts->items[i].val.as.i; best = counts->items[i].key; }
    return best;
}

/* 참조 구현의 (a - b) 와 그 나눗셈을 값 그대로: 정수끼리 빼면 정수(64비트 둘의 차는 65비트라
 * 128비트에 담는다), 정수끼리 나누면 참값에 가장 가까운 실수. 전부 double 로 바꿔 셈하면
 * 2^53 위에서 끝자리가 달라진다. */
typedef struct { int isfloat; __int128 i; double f; } Wide;

static Wide wide_sub(Value a, Value b) {
    Wide w = {0, 0, 0};
    if (a.tag != VT_FLOAT && b.tag != VT_FLOAT) w.i = (__int128)int_of_v(a) - (__int128)int_of_v(b);
    else { w.isfloat = 1; w.f = num_d(a) - num_d(b); }
    return w;
}

static double wide_d(Wide w) { return w.isfloat ? w.f : (double)w.i; }

static double wide_div(Wide a, Wide b) {        /* b 는 0 이 아니다 */
    if (!a.isfloat && !b.isfloat) return int_div128(a.i, b.i);
    return wide_d(a) / wide_d(b);
}

static Value b_normalize(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_JEONGGYUHWA];
    List *l = need_seq_f(it, need_arg(it, args, n, 0, fn), fn);
    List *out = list_new(l->n);
    if (!l->n) return v_list(out);
    /* 최소·최대는 값 비교로 찾는다 — 예전엔 수가 아닌 원소도 실수인 척 읽었다(쓰레기값) */
    Value lo = l->items[0], hi = lo;
    for (long i = 1; i < l->n; i++) {
        bool err;
        int c = v_cmp(l->items[i], lo, &err);
        if (err) g_error(it, FMT_CALL_ERR, fn, "unorderable types");
        if (c < 0) lo = l->items[i];
        c = v_cmp(l->items[i], hi, &err);
        if (err) g_error(it, FMT_CALL_ERR, fn, "unorderable types");
        if (c > 0) hi = l->items[i];
    }
    if (v_eq(hi, lo)) { for (long i = 0; i < l->n; i++) list_push(out, v_int(0)); return v_list(out); }
    need_num(it, lo, fn); need_num(it, hi, fn);
    Wide range = wide_sub(hi, lo);
    if (wide_d(range) == 0) g_error(it, FMT_CALL_ERR, fn, "float division by zero");
    for (long i = 0; i < l->n; i++) {
        need_num(it, l->items[i], fn);
        list_push(out, v_float(wide_div(wide_sub(l->items[i], lo), range)));
    }
    return v_list(out);
}

static Value b_sort(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_JEONGRYEOL];
    List *c = list_copy(need_seq(it, need_arg(it, args, n, 0, fn), fn));
    sort_list(it, c, n > 1 && v_truthy(args[1]), fn);
    return v_list(c);
}

static Value b_topn(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_SANGWI];
    Value src = need_arg(it, args, n, 0, fn);
    int64_t cnt = n > 1 ? to_int64(it, args[1], fn) : 1;
    List *c = list_copy(need_seq(it, src, fn));
    sort_list(it, c, 1, fn);
    List *out = list_new(cnt);
    for (long i = 0; i < cnt && i < c->n; i++) list_push(out, c->items[i]);
    return v_list(out);
}

static Value b_maxmin(Interp *it, Value *args, int n, int ismax) {
    const char *fn = ismax ? BUILTIN_NAMES[B_CHOEDAE] : BUILTIN_NAMES[B_CHOESO];
    List *l = need_seq(it, need_arg(it, args, n, 0, fn), fn);
    if (!l->n) g_error(it, FMT_CALL_ERR, fn, "empty list");
    Value best = l->items[0];
    for (long i = 1; i < l->n; i++) {
        bool err;
        int c = v_cmp(l->items[i], best, &err);
        if (err) g_error(it, FMT_CALL_ERR, fn, "unorderable types");
        if (ismax ? c > 0 : c < 0) best = l->items[i];
    }
    gc_keep_alive(l);
    return best;
}

static Value b_range(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_BEOMWI];
    int64_t a = 0, b, step = 1;
    if (n == 1) { b = to_int64(it, args[0], fn); }
    else if (n == 2) { a = to_int64(it, args[0], fn); b = to_int64(it, args[1], fn); }
    else if (n >= 3) { a = to_int64(it, args[0], fn); b = to_int64(it, args[1], fn); step = to_int64(it, args[2], fn); }
    else g_error(it, FMT_CALL_ERR, fn, "missing argument");
    if (step == 0) g_error(it, FMT_CALL_ERR, fn, "step cannot be zero");
    /* 개수를 먼저 센다(부호 없는 셈이라 64비트 끝에서도 넘치지 않는다) — 너무 많으면 잡아 보기 전에 끝낸다 */
    uint64_t cnt = 0;
    if (step > 0 && a < b) cnt = ((uint64_t)b - (uint64_t)a - 1) / (uint64_t)step + 1;
    else if (step < 0 && a > b) cnt = ((uint64_t)a - (uint64_t)b - 1) / (0 - (uint64_t)step) + 1;
    check_count(it, cnt);
    List *out = list_new((long)cnt);
    uint64_t v = (uint64_t)a;
    for (uint64_t k = 0; k < cnt; k++) { list_push(out, v_int((int64_t)v)); v += (uint64_t)step; }
    return v_list(out);
}

static Value b_linspace(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_GANGYEOG];
    Value a = need_arg(it, args, n, 0, fn), b = need_arg(it, args, n, 1, fn);
    int64_t cnt = n > 2 ? to_int64(it, args[2], fn) : 0;
    if (cnt <= 1) {
        List *one = list_new(1);
        if (cnt == 1) list_push(one, a);
        return v_list(one);
    }
    check_count(it, (uint64_t)cnt);
    /* 양끝은 수여야 한다 — 예전엔 문자열·목록의 주소 비트를 실수로 읽었다 */
    double da = need_num(it, a, fn);
    need_num(it, b, fn);
    Wide parts = {0, cnt - 1, 0};
    double step = wide_div(wide_sub(b, a), parts);
    List *out = list_new(cnt);
    for (int64_t i = 0; i < cnt; i++) list_push(out, v_float(da + step * (double)i));
    return v_list(out);
}

/* ---------------------------------------------------------------- strings */
static Value b_split(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_NANUGI];
    Str *s = need_str(it, need_arg(it, args, n, 0, fn), fn);
    List *out = list_new(8);
    if (n > 1 && args[1].tag != VT_NIL) {       /* 구분자 없음 은 안 준 것과 같다(공백으로 나눈다) */
        Str *sep = need_str(it, args[1], fn);
        if (!sep->len) g_error(it, FMT_CALL_ERR, fn, "empty separator");
        uint32_t start = 0;
        for (uint32_t i = 0; i + sep->len <= s->len;) {
            if (!memcmp(s->data + i, sep->data, sep->len)) {
                list_push(out, v_str(str_new(s->data + start, i - start)));
                i += sep->len; start = i;
            } else i++;
        }
        list_push(out, v_str(str_new(s->data + start, s->len - start)));
    } else {
        /* whitespace split: runs, skip empties */
        uint32_t i = 0;
        while (i < s->len) {
            uint32_t adv; uint32_t cp = utf8_dec(s->data + i, &adv);
            if (is_ws_cp(cp)) { i += adv; continue; }
            uint32_t start = i;
            while (i < s->len) {
                cp = utf8_dec(s->data + i, &adv);
                if (is_ws_cp(cp)) break;
                i += adv;
            }
            list_push(out, v_str(str_new(s->data + start, i - start)));
        }
    }
    return v_list(out);
}

static Value b_splitlines(Interp *it, Value *args, int n) {
    Str *s = n > 0 ? v_stringify(args[0]) : str_from("");
    List *out = list_new(8);
    uint32_t start = 0, i = 0;
    while (i < s->len) {
        unsigned char c = (unsigned char)s->data[i];
        uint32_t w = 0;                         /* 줄 끝 글자의 바이트 수(0 = 줄 끝 아님) */
        if (c == '\n' || c == '\r' || c == '\v' || c == '\f' || c == 0x1C || c == 0x1D || c == 0x1E) w = 1;
        else if (c == 0xC2 && (unsigned char)s->data[i + 1] == 0x85) w = 2;                  /* U+0085 */
        else if (c == 0xE2 && (unsigned char)s->data[i + 1] == 0x80
                 && ((unsigned char)s->data[i + 2] == 0xA8 || (unsigned char)s->data[i + 2] == 0xA9)) w = 3;   /* U+2028 · U+2029 */
        if (w) {
            list_push(out, v_str(str_new(s->data + start, i - start)));
            if (c == '\r' && i + 1 < s->len && s->data[i + 1] == '\n') i++;
            i += w; start = i;
        } else i++;
    }
    if (start < s->len) list_push(out, v_str(str_new(s->data + start, s->len - start)));
    return v_list(out);
}

static Value b_find(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_WICHI];
    Str *s = v_stringify(need_arg(it, args, n, 0, fn));
    Str *sub = v_stringify(need_arg(it, args, n, 1, fn));
    if (!sub->len) return v_int(0);
    for (uint32_t i = 0; i + sub->len <= s->len; i++) {
        if (!memcmp(s->data + i, sub->data, sub->len)) {
            /* codepoint index of byte i */
            long cp = 0;
            for (uint32_t j = 0; j < i;) {
                unsigned char c = (unsigned char)s->data[j];
                j += c < 0x80 ? 1 : (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : 4;
                cp++;
            }
            return v_int(cp);
        }
    }
    return v_int(-1);
}

static Value b_join(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_HABCHIGI];
    List *l = need_seq(it, need_arg(it, args, n, 0, fn), fn);
    Str *sep = n > 1 ? need_str(it, args[1], fn) : str_from("");   /* 구분자는 문자열만(예전엔 아무 값이나 글로 바꿨다) */
    GB b; gb_init(&b);
    for (long i = 0; i < l->n; i++) {
        if (i) gb_str(&b, sep);
        gb_str(&b, v_stringify(l->items[i]));
    }
    gc_keep_alive(l);
    return v_str(gb_done(&b));
}

static Value b_reverse(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_GEOKKURO];
    Value v = need_arg(it, args, n, 0, fn);
    if (v.tag == VT_STR) {
        Str *s = v.as.s;
        Str *r = gc_alloc(sizeof(Str) + s->len + 1, GC_STR);
        r->len = s->len; r->cplen = UINT32_MAX; r->flags = s->flags;
        uint32_t o = 0;
        uint32_t i = s->len;
        while (i > 0) {
            uint32_t p = i - 1;
            while (p > 0 && ((unsigned char)s->data[p] & 0xC0) == 0x80) p--;
            uint32_t clen = i - p;
            memcpy(r->data + o, s->data + p, clen);
            o += clen; i = p;
        }
        r->data[r->len] = 0;
        return v_str(r);
    }
    List *l = need_seq(it, v, fn);
    List *out = list_new(l->n);
    for (long i = l->n - 1; i >= 0; i--) list_push(out, l->items[i]);
    return v_list(out);
}

static Value b_case(Interp *it, Value *args, int n, int upper) {
    const char *fn = upper ? BUILTIN_NAMES[B_DAEMUNJA] : BUILTIN_NAMES[B_SOMUNJA];
    Str *s = need_str(it, need_arg(it, args, n, 0, fn), fn);
    GB b; gb_init(&b);
    uint32_t prev = 0;
    for (uint32_t i = 0; i < s->len; ) {
        uint32_t adv, cp = utf8_dec(s->data + i, &adv);
        if (i + adv > s->len) adv = s->len - i;
        const char *multi = cp < 0x80 ? NULL
            : upper ? uni_multi(UNI_UPPER_MULTI, UNI_COUNT(UNI_UPPER_MULTI), cp)
                    : uni_multi(UNI_LOWER_MULTI, UNI_COUNT(UNI_LOWER_MULTI), cp);
        uint32_t m = upper ? cp_upper(cp) : cp_lower(cp);
        if (!upper && cp == 0x3A3 && cp_cased(prev)) {  /* Σ 는 낱말 끝에서 ς 가 된다(ΑΣ → ας) */
            uint32_t nadv, next = i + adv < s->len ? utf8_dec(s->data + i + adv, &nadv) : 0;
            if (!cp_cased(next)) m = 0x3C2;
        }
        if (multi) gb_cz(&b, multi);                    /* ß → SS, İ → i̇ */
        else if (m == cp) gb_put(&b, s->data + i, adv); /* 안 바뀌는 글자는 바이트 그대로(깨진 UTF-8 도 보존) */
        else gb_cp(&b, m);
        prev = cp;
        i += adv;
    }
    return v_str(gb_done(&b));
}

static Value b_strip(Interp *it, Value *args, int n, int mode) {
    const char *fn = BUILTIN_NAMES[B_DADEUMGI];
    Str *s = need_str(it, need_arg(it, args, n, 0, fn), fn);
    return v_str(str_strip(s, mode & 1, mode & 2));
}

static Value b_truncate(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_MALJULIM];
    Str *s = v_stringify(need_arg(it, args, n, 0, fn));
    int64_t cnt = n > 1 ? to_int64(it, args[1], fn) : 0;
    if ((int64_t)str_cplen(s) <= cnt) return v_str(s);
    Str *cut = str_sub_cp(s, 0, cnt > 0 ? (long)cnt : 0);
    return v_str(str_concat(cut, str_from(STR_ELLIPSIS)));
}

static Value b_replace(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_BAKKUGI];
    Str *s = need_str(it, need_arg(it, args, n, 0, fn), fn);
    Str *old = need_str(it, need_arg(it, args, n, 1, fn), fn);
    Str *nw = need_str(it, need_arg(it, args, n, 2, fn), fn);
    GB b;
    if (!old->len) {
        /* 빈 문자열을 바꾸면 글자 사이마다(양끝 포함) 새 글이 들어간다 — 예전엔 그대로 돌려줬다 */
        if (((uint64_t)str_cplen(s) + 1) * nw->len + s->len > SEQ_MAX_LEN) G_ERR0(it, ERR_TOO_LONG);
        gb_init(&b);
        gb_str(&b, nw);
        for (uint32_t i = 0; i < s->len; ) {
            uint32_t w = cp_width(s, i);
            gb_put(&b, s->data + i, w);
            gb_str(&b, nw);
            i += w;
        }
        return v_str(gb_done(&b));
    }
    uint64_t hits = 0;                          /* 결과 길이를 먼저 센다 — 잡아 보다 메모리가 바닥나지 않게 */
    for (uint32_t i = 0; i + old->len <= s->len;) {
        if (!memcmp(s->data + i, old->data, old->len)) { hits++; i += old->len; } else i++;
    }
    if (nw->len > old->len && s->len + hits * (uint64_t)(nw->len - old->len) > SEQ_MAX_LEN) G_ERR0(it, ERR_TOO_LONG);
    gb_init(&b);
    uint32_t start = 0;
    for (uint32_t i = 0; i + old->len <= s->len;) {
        if (!memcmp(s->data + i, old->data, old->len)) {
            gb_put(&b, s->data + start, i - start);
            gb_str(&b, nw);
            i += old->len; start = i;
        } else i++;
    }
    gb_put(&b, s->data + start, s->len - start);
    return v_str(gb_done(&b));
}

static Value b_contains(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_POHAM];
    Value c = need_arg(it, args, n, 0, fn);
    Value v = need_arg(it, args, n, 1, fn);
    return v_bool(value_in(it, c, v, fn));
}

static Value b_startswith(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_SIJAG];
    Str *s = need_str(it, need_arg(it, args, n, 0, fn), fn);
    Str *pre = need_str(it, need_arg(it, args, n, 1, fn), fn);
    return v_bool(s->len >= pre->len && !memcmp(s->data, pre->data, pre->len));
}

static Value b_endswith(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_KKEUT];
    Str *s = need_str(it, need_arg(it, args, n, 0, fn), fn);
    Str *suf = need_str(it, need_arg(it, args, n, 1, fn), fn);
    return v_bool(s->len >= suf->len && !memcmp(s->data + s->len - suf->len, suf->data, suf->len));
}

static Value b_isnumber(Interp *it, Value *args, int n) {
    Value v = n > 0 ? args[0] : v_nil();
    if (v.tag == VT_BOOL) return v_bool(0);
    if (v.tag == VT_INT || v.tag == VT_FLOAT) return v_bool(1);
    if (v.tag != VT_STR) return v_bool(0);
    char *norm = numstr_norm(v.as.s, 1);
    free(norm);
    return v_bool(norm != NULL);
}

static Value b_isalpha(Interp *it, Value *args, int n) {
    Value v = n > 0 ? args[0] : v_nil();
    if (v.tag != VT_STR || !v.as.s->len) return v_bool(0);
    uint32_t i = 0;
    while (i < v.as.s->len) {
        uint32_t adv; uint32_t cp = utf8_dec(v.as.s->data + i, &adv);
        if (!is_alpha_cp(cp)) return v_bool(0);
        i += adv;
    }
    return v_bool(1);
}

static Value b_isspace(Interp *it, Value *args, int n) {
    Value v = n > 0 ? args[0] : v_nil();
    if (v.tag != VT_STR || !v.as.s->len) return v_bool(0);
    uint32_t i = 0;
    while (i < v.as.s->len) {
        uint32_t adv; uint32_t cp = utf8_dec(v.as.s->data + i, &adv);
        if (!is_ws_cp(cp)) return v_bool(0);
        i += adv;
    }
    return v_bool(1);
}

static Value b_type(Interp *it, Value *args, int n) {
    (void)it;
    return v_str(str_from(v_typename(need_arg(it, args, n, 0, BUILTIN_NAMES[B_TAIB]))));
}

/* ---------------------------------------------------------------- math */
static Value b_abs(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_JEOLDAESGABS];
    Value v = need_arg(it, args, n, 0, fn);
    if (v.tag == VT_INT && v.as.i == INT64_MIN) g_error(it, FMT_CALL_ERR, fn, ERR_INT_OVERFLOW);
    if (v.tag == VT_INT) return v_int(v.as.i < 0 ? -v.as.i : v.as.i);
    if (v.tag == VT_FLOAT) return v_float(fabs(v.as.f));
    if (v.tag == VT_BOOL) return v_int(v.as.b);
    g_error(it, FMT_CALL_ERR, fn, "bad operand for abs()");
}

/* round decimal string (shortest repr) half-up at `digits` fractional places.
 * writes result decimal string into out (cap bytes, cap >= 160) */
static void round_half_up(const char *in, int64_t digits, char *out, size_t cap) {
    /* digits comes straight from the program, and the plain form below spells out
     * one character per place while E + digits must stay in range.  A double
     * resolves nothing past ~330 places, so clamping changes no result. */
    if (digits > 100000) digits = 100000;
    else if (digits < -100000) digits = -100000;
    int neg = 0;
    const char *p = in;
    if (*p == '-') { neg = 1; p++; }
    /* collect digits */
    char dig[128]; int nd = 0;
    int fracdigits = 0, intdigits = 0, exp10 = 0, seendot = 0, seenany = 0;
    for (; *p; p++) {
        if (*p >= '0' && *p <= '9') {
            if (nd < 120) dig[nd++] = *p;
            if (seendot) fracdigits++; else intdigits++;
            if (*p != '0') seenany = 1;
        } else if (*p == '.') seendot = 1;
        else if (*p == 'e' || *p == 'E') { exp10 = atoi(p + 1); break; }
        else break;
    }
    (void)intdigits; (void)seenany;
    /* value = D x 10^(exp10 - fracdigits) = 0.D x 10^E */
    int lead = 0;
    while (lead < nd && dig[lead] == '0') lead++;
    if (lead == nd) { strcpy(out, "0"); return; }   /* zero */
    int m = nd - lead;
    int64_t E = (int64_t)exp10 - fracdigits + m;
    /* keep c = E + digits digits */
    int64_t c = E + digits;
    char kept[128]; int nk = 0;
    if (c <= 0) {
        if (c == 0 && dig[lead] >= '5') { kept[nk++] = '1'; }
        /* else zero */
    } else if (c >= m) {
        /* keep all significant digits + pad zeros (nk == c, else 10^-digits scale breaks) */
        if (c > 120) {
            /* c 를 120 으로 자르면 nk == c 가 깨져 결과가 10^(c-120) 만큼 어긋난다
             * (반올림(1.5, 200) 이 1.5e-81 로 나오던 원인). c >= m 은 반올림 자리가
             * 입력의 최하위 자리보다 아래라는 뜻이므로 값은 그대로다 — 유효숫자를
             * 지수형으로 그대로 적는다. value = 0.D x 10^E = D x 10^(E-m).
             * m <= 120 이라 부호 1 + m + 지수 22 < cap(160). */
            char *ov = out;
            if (neg) *ov++ = '-';
            memcpy(ov, dig + lead, (size_t)m); ov += m;
            snprintf(ov, cap - (size_t)(ov - out), "e%lld", (long long)(E - m));
            return;
        }
        memcpy(kept, dig + lead, m);
        memset(kept + m, '0', (size_t)(c - m));
        nk = (int)c;
    } else {
        memcpy(kept, dig + lead, c); nk = (int)c;
        if (dig[lead + c] >= '5') {
            int i = nk - 1;
            for (; i >= 0; i--) {
                if (kept[i] != '9') { kept[i]++; break; }
                kept[i] = '0';
            }
            if (i < 0) { memmove(kept + 1, kept, nk); kept[0] = '1'; nk++; E++; }
        }
    }
    if (nk == 0) { strcpy(out, "0"); return; }
    /* result = keptInt x 10^-digits.  Spelling every zero out needs digits+3
     * bytes, well past `out` once digits is large, so switch to the exponent
     * form there — the caller's strtod/strtoll read the same value from either. */
    int64_t need = (neg ? 1 : 0) + 1
                 + (digits <= 0 ? (int64_t)nk - digits
                                : ((int64_t)nk > digits ? (int64_t)nk + 1 : digits + 2));
    char *o = out;
    if (neg) *o++ = '-';
    if (need > (int64_t)cap) {
        memcpy(o, kept, (size_t)nk); o += nk;        /* nk <= 121: the exponent fits */
        snprintf(o, cap - (size_t)(o - out), "e%lld", (long long)-digits);
        return;
    }
    if (digits <= 0) {
        memcpy(o, kept, nk); o += nk;
        for (int64_t i = 0; i < -digits; i++) *o++ = '0';
    } else {
        int64_t intlen = (int64_t)nk - digits;
        if (intlen > 0) {
            memcpy(o, kept, intlen); o += intlen;
            *o++ = '.';
            memcpy(o, kept + intlen, digits); o += digits;
        } else {
            *o++ = '0'; *o++ = '.';
            for (int64_t i = 0; i < -intlen; i++) *o++ = '0';
            memcpy(o, kept, nk); o += nk;
        }
    }
    *o = 0;
}

static Value b_round(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_BANOLRIM];
    Value x = need_arg(it, args, n, 0, fn);
    int64_t digits = n > 1 ? to_int64(it, args[1], fn) : 0;
    if (digits > 400) digits = 400;             /* 실수는 e±308 안이다 — 그 밖의 자리는 값을 바꾸지 않는다 */
    else if (digits < -400) digits = -400;
    char buf[128];
    if (x.tag == VT_INT) snprintf(buf, sizeof buf, "%lld", (long long)x.as.i);
    else if (x.tag == VT_FLOAT) {
        /* 무한은 어느 자리로도 반올림할 수 없다(예전엔 그대로 돌려줬다). NaN 은 실수 결과일 때만 NaN */
        if (isinf(x.as.f) || (isnan(x.as.f) && n < 2)) g_error(it, FMT_CALL_ERR, fn, "cannot round");
        if (isnan(x.as.f)) return x;
        fmt_float(x.as.f, buf);
    } else if (x.tag == VT_STR) {
        /* 숫자 문자열도 받는다 — 참조 구현이 값을 글로 바꿔 십진수로 읽기 때문(반올림("2.5") 는 3) */
        Str *xs = x.as.s;
        if (memchr(xs->data, '_', xs->len)) {   /* 십진수 읽기는 밑줄을 자리와 상관없이 버린다("1__0" 은 10) */
            GB nb; gb_init(&nb);
            for (uint32_t i = 0; i < xs->len; i++) if (xs->data[i] != '_') gb_ch(&nb, xs->data[i]);
            xs = gb_done(&nb);
        }
        char *norm = numstr_norm(xs, 1);
        if (!norm) g_error(it, FMT_CALL_ERR, fn, "not a number");
        int isnan_ = strstr(norm, "nan") != NULL, bad = strstr(norm, "inf") != NULL || (isnan_ && n < 2);
        char *ep = strchr(norm, 'e');
        long ex = ep ? strtol(ep + 1, NULL, 10) : 0;   /* 넘치면 끝값 — 아래에서 걸린다 */
        size_t len = strlen(norm);
        if (!bad && !isnan_ && (len >= 100 || ex > 100000)) bad = 1;
        if (!bad && !isnan_) {
            /* 참조 구현은 십진 1000자리 정밀도로 반올림한다 — 결과가 그보다 길면 오류다(반올림("1e2000", 2)) */
            long before = 0, lead = -1, seen = 0;
            for (const char *q = norm; *q && *q != 'e'; q++) {
                if (*q == '.') { before = seen; continue; }
                if (*q < '0' || *q > '9') continue;
                if (lead < 0 && *q != '0') lead = seen;
                seen++;
                if (!strchr(norm, '.')) before = seen;
            }
            if (lead >= 0 && before - lead + ex + digits > 1000) bad = 1;
        }
        int tiny = !bad && !isnan_ && ex < -100000;
        if (!bad && !isnan_ && !tiny) memcpy(buf, norm, len + 1);
        free(norm);
        if (bad) g_error(it, FMT_CALL_ERR, fn, "cannot round");
        if (isnan_) return v_float(NAN);
        if (tiny) return n > 1 ? v_float(0.0) : v_int(0);
    } else g_error(it, FMT_CALL_ERR, fn, "not a number");
    char out[160];
    round_half_up(buf, digits, out, sizeof out);
    if (n > 1) return v_float(strtod(out, NULL));
    /* 정수로 돌려줄 때 64비트를 넘으면 오류 — strtoll 은 끝값으로 붙였고(반올림(1e30) 이 9223372036854775807),
     * 아주 큰 값은 지수 꼴로 와서 앞자리만 읽혔다(반올림(1e300) 이 1) */
    errno = 0;
    long long r = strtoll(out, NULL, 10);
    if (errno == ERANGE || strchr(out, 'e')) g_error(it, FMT_CALL_ERR, fn, ERR_INT_OVERFLOW);
    return v_int(r);
}

static Value b_commas(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_CHEONDANWI];
    Value v = need_arg(it, args, n, 0, fn);
    char buf[64];
    if (v.tag == VT_INT || v.tag == VT_BOOL) {
        snprintf(buf, sizeof buf, "%lld", (long long)(v.tag == VT_INT ? v.as.i : v.as.b));
    } else if (v.tag == VT_FLOAT) {
        Str *r = str_float_repr(v.as.f);        /* 1.0 은 "1.0" — 참조 구현의 {:,} 와 같게 */
        memcpy(buf, r->data, r->len + 1);
    } else g_error(it, FMT_CALL_ERR, fn, "not a number");
    /* insert commas into integer part */
    char *dot = strpbrk(buf, ".eE");
    int ilen = dot ? (int)(dot - buf) : (int)strlen(buf);
    int neg = buf[0] == '-';
    int dnum = ilen - neg;
    char out[80];
    char *o = out;
    if (neg) *o++ = '-';
    for (int i = 0; i < dnum; i++) {
        if (i && (dnum - i) % 3 == 0) *o++ = ',';
        *o++ = buf[neg + i];
    }
    if (dot) { strcpy(o, dot); o += strlen(dot); }
    *o = 0;
    return v_str(str_from(out));
}

static Value b_clamp(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_SAIGABS];
    Value v = need_arg(it, args, n, 0, fn), lo = need_arg(it, args, n, 1, fn), hi = need_arg(it, args, n, 2, fn);
    bool err;
    /* 비교할 수 없으면 v_cmp 는 0 을 준다 — 결과보다 err 를 먼저 봐야 한다(예전엔 오류 없이 값을 돌려줬다) */
    int c = v_cmp(v, lo, &err);
    if (err) g_error(it, FMT_CALL_ERR, fn, "unorderable types");
    if (c < 0) return lo;
    c = v_cmp(v, hi, &err);
    if (err) g_error(it, FMT_CALL_ERR, fn, "unorderable types");
    return c > 0 ? hi : v;
}

/* 절댓값을 부호 없이 센다 — -INT64_MIN 은 부호 있는 오버플로(UB)였다.
 * 값은 그대로다(2의 보수 그대로): |INT64_MIN| = 2^63 은 int64 에 안 담기므로
 * 예전처럼 INT64_MIN 이 나온다. */
static int64_t gcd64(int64_t a, int64_t b) {
    uint64_t x = a < 0 ? -(uint64_t)a : (uint64_t)a;
    uint64_t y = b < 0 ? -(uint64_t)b : (uint64_t)b;
    while (y) { uint64_t t = x % y; x = y; y = t; }
    return (int64_t)x;
}

static Value b_gcd(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_CHOEDAEGONGYAGSU];
    int64_t a = to_int64(it, need_arg(it, args, n, 0, fn), fn);
    int64_t b = to_int64(it, need_arg(it, args, n, 1, fn), fn);
    int64_t g = gcd64(a, b);
    if (g < 0) g_error(it, FMT_CALL_ERR, fn, ERR_INT_OVERFLOW);    /* 2^63 — 음수로 감겨 나왔다 */
    return v_int(g);
}

static Value b_lcm(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_CHOESOGONGBAESU];
    int64_t a = to_int64(it, need_arg(it, args, n, 0, fn), fn);
    int64_t b = to_int64(it, need_arg(it, args, n, 1, fn), fn);
    if (!a || !b) return v_int(0);
    int64_t g = gcd64(a, b), r;
    /* a*b/g 는 답이 int64 에 담기는 경우에도 중간곱이 넘쳐 UB 였다(3e9 * 4e9).
     * g 는 a 를 나누므로 a/g 를 먼저 줄여 곱하면 답이 담기는 한 넘치지 않는다.
     * 파이썬은 정수가 무한 자리라 늘 정확한 값을 주지만 여기서는 담을 수 없다 —
     * 넘치면(절댓값이 2^63 인 경우까지) 조용한 쓰레기값 대신 오류로 끝낸다. */
    if (__builtin_mul_overflow(a / g, b, &r) || r == INT64_MIN)
        g_error(it, FMT_CALL_ERR, fn, ERR_INT_OVERFLOW);
    return v_int(r < 0 ? -r : r);
}

static Value b_ceilfloor(Interp *it, Value *args, int n, int isceil) {
    const char *fn = isceil ? BUILTIN_NAMES[B_OLRIM] : BUILTIN_NAMES[B_NAERIM];
    Value v = need_arg(it, args, n, 0, fn);
    if (v.tag == VT_INT) return v;
    if (!is_num(v)) g_error(it, FMT_CALL_ERR, fn, "not a number");
    double d = num_d(v);
    return v_int(f2i(it, isceil ? ceil(d) : floor(d), fn));     /* 범위 밖·무한·NaN 은 오류(변환이 UB 였다) */
}

static Value b_sqrt(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_JEGOBGEUN];
    Value v = need_arg(it, args, n, 0, fn);
    if (!is_num(v)) g_error(it, FMT_CALL_ERR, fn, "not a number");
    double d = num_d(v);
    if (d < 0) g_error(it, FMT_CALL_ERR, fn, "math domain error");
    return v_float(sqrt(d));
}

static Value b_pow(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_GEODEUBJEGOB];
    Value a = need_arg(it, args, n, 0, fn), b = need_arg(it, args, n, 1, fn);
    if (!is_num(a) || !is_num(b)) g_error(it, FMT_CALL_ERR, fn, "not a number");
    if (a.tag != VT_FLOAT && b.tag != VT_FLOAT && int_of_v(b) >= 0) {      /* 참·거짓도 정수다 */
        int64_t base = int_of_v(a), e = int_of_v(b), r = 1;
        /* 마지막 제곱은 아무도 쓰지 않는데 그 자리에서 넘쳤다 — 거듭제곱(10, 16) 은
         * 답이 int64 에 담기는데도 UB 였다. 필요한 제곱만 하고, 정말 답이 안 담길
         * 때만 오류로 끝낸다(파이썬은 무한 자리 정수라 이 한계가 없다). */
        while (e > 0) {
            if ((e & 1) && __builtin_mul_overflow(r, base, &r))
                g_error(it, FMT_CALL_ERR, fn, ERR_INT_OVERFLOW);
            e >>= 1;
            if (e && __builtin_mul_overflow(base, base, &base))
                g_error(it, FMT_CALL_ERR, fn, ERR_INT_OVERFLOW);
        }
        return v_int(r);
    }
    double da = num_d(a), db = num_d(b);
    /* pow 는 이 셋을 조용히 inf·nan 으로 돌려준다 — 참조 구현은 오류다 */
    if (da == 0 && db < 0 && isfinite(db)) g_error(it, FMT_CALL_ERR, fn, "0 cannot be raised to a negative power");
    if (da < 0 && isfinite(da) && isfinite(db) && db != floor(db)) G_ERR0(it, ERR_POW_DOMAIN);
    double r = pow(da, db);
    if (isinf(r) && isfinite(da) && isfinite(db)) g_error(it, FMT_CALL_ERR, fn, "result too large");
    return v_float(r);
}

/* ---------------------------------------------------------------- io/system */
static Value b_input(Interp *it, Value *args, int n) {
    if (n > 0) {
        Str *s = v_stringify(args[0]);
        fwrite(s->data, 1, s->len, it->out);
        fflush(it->out);
    }
    char *line = NULL;
    size_t cap = 0;
    ssize_t r = getline(&line, &cap, stdin);
    if (r < 0) { free(line); return v_nil(); }
    while (r > 0 && line[r - 1] == '\n') line[--r] = 0;
    return v_str(str_own(line, (size_t)r));
}

static Value b_readfile(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_PAILILGGI];
    Str *p = v_stringify(need_arg(it, args, n, 0, fn));
    char *src = read_file_utf8(p->data);
    if (!src) g_error(it, ERR_FILE_READ, p->data);
    return v_str(str_own(src, strlen(src)));
}

static Value write_common(Interp *it, Value *args, int n, const char *mode, const char *fn) {
    Str *p = v_stringify(need_arg(it, args, n, 0, fn));
    Str *s = n > 1 ? v_stringify(args[1]) : str_from("");
    FILE *f = fopen(p->data, mode);
    if (!f) g_error(it, ERR_FILE_WRITE, p->data);
    fwrite(s->data, 1, s->len, f);
    fclose(f);
    return v_int(str_cplen(s));
}

static Value b_writefile(Interp *it, Value *args, int n) {
    return write_common(it, args, n, "wb", BUILTIN_NAMES[B_PAILSSEUGI]);
}

static Value b_appendfile(Interp *it, Value *args, int n) {
    return write_common(it, args, n, "ab", BUILTIN_NAMES[B_IEOSSEUGI]);
}

static Value b_fileexists(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_PAILJONJAE];
    Str *p = v_stringify(need_arg(it, args, n, 0, fn));
    struct stat st;
    return v_bool(stat(p->data, &st) == 0);
}

static int cstr_cmp(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }

static Value b_listdir(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_PAILMOGROG];
    Str *p = v_stringify(need_arg(it, args, n, 0, fn));
    DIR *d = opendir(p->data);
    if (!d) g_error(it, FMT_CALL_ERR, fn, strerror(errno));
    char **names = NULL; int cnt = 0, cap = 0;
    struct dirent *de;
    while ((de = readdir(d))) {
        if (!strcmp(de->d_name, ".") || !strcmp(de->d_name, "..")) continue;
        if (cnt == cap) { cap = cap ? cap * 2 : 16; names = realloc(names, sizeof(char *) * cap); }
        names[cnt++] = strdup(de->d_name);
    }
    closedir(d);
    qsort(names, cnt, sizeof(char *), cstr_cmp);
    List *out = list_new(cnt);
    for (int i = 0; i < cnt; i++) { list_push(out, v_str(str_from(names[i]))); free(names[i]); }
    free(names);
    return v_list(out);
}

static Value b_getcwd(Interp *it, Value *args, int n) {
    (void)args; (void)n; (void)it;
    char buf[4096];
    if (!getcwd(buf, sizeof buf)) return v_str(str_from(""));
    return v_str(str_from(buf));
}

static Value b_chdir(Interp *it, Value *args, int n) {
    Str *p = n > 0 ? v_stringify(args[0]) : str_from("");
    struct stat st;
    if (stat(p->data, &st) || !S_ISDIR(st.st_mode)) g_error(it, ERR_CD_NOFOLDER, p->data);
    if (chdir(p->data)) g_error(it, ERR_CD_NOFOLDER, p->data);
    return b_getcwd(it, args, 0);
}

static Value b_makedirs(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_POLDEOSAENGSEONG];
    Str *p = v_stringify(need_arg(it, args, n, 0, fn));
    char *tmp = strdup(p->data);
    for (char *q = tmp + 1; ; q++) {
        if (*q == '/' || !*q) {
            char save = *q;
            *q = 0;
            mkdir(tmp, 0777);
            *q = save;
            if (!save) break;
        }
    }
    free(tmp);
    return v_bool(1);
}

static Value b_delete(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_PAILSAGJE];
    Str *p = v_stringify(need_arg(it, args, n, 0, fn));
    struct stat st;
    if (stat(p->data, &st) == 0 && S_ISDIR(st.st_mode)) {
        DIR *d = opendir(p->data);
        int empty = 1;
        if (d) {
            struct dirent *de;
            while ((de = readdir(d)))
                if (strcmp(de->d_name, ".") && strcmp(de->d_name, "..")) { empty = 0; break; }
            closedir(d);
        }
        if (!empty) g_error(it, ERR_DEL_NOTEMPTY, p->data);
        rmdir(p->data);
        return v_bool(1);
    }
    if (stat(p->data, &st)) g_error(it, ERR_DEL_MISSING, p->data);
    unlink(p->data);
    return v_bool(1);
}

static Value b_copy(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_PAILBOGSA];
    Str *src = v_stringify(need_arg(it, args, n, 0, fn));
    Str *dst = v_stringify(need_arg(it, args, n, 1, fn));
    struct stat st;
    if (stat(src->data, &st) || !S_ISREG(st.st_mode)) g_error(it, ERR_COPY_MISSING, src->data);
    char *final = strdup(dst->data);
    struct stat ds;
    if (stat(dst->data, &ds) == 0 && S_ISDIR(ds.st_mode)) {
        const char *base = strrchr(src->data, '/');
        base = base ? base + 1 : src->data;
        free(final);
        final = malloc(strlen(dst->data) + strlen(base) + 2);
        sprintf(final, "%s/%s", dst->data, base);
    }
    FILE *fi = fopen(src->data, "rb");
    FILE *fo = final ? fopen(final, "wb") : NULL;
    if (!fi || !fo) {
        /* 원본이 읽기 금지면 fi 만 NULL 이고 fo 는 열려 있다 — 그 FILE* 을 닫지 않아
         * 파일서술자가 샜고, g_error 는 longjmp 라 final 도 그대로 샜다.
         * 경로 문구는 GC 문자열로 옮겨두고 final 을 여기서 반납한다. */
        if (fi) fclose(fi);
        if (fo) fclose(fo);
        Str *bad = str_from(final ? final : dst->data);
        free(final);
        g_error(it, ERR_FILE_WRITE, bad->data);
    }
    char buf[8192]; size_t r;
    while ((r = fread(buf, 1, sizeof buf, fi)) > 0) fwrite(buf, 1, r, fo);
    fclose(fi); fclose(fo);
    return v_str(str_own(final, strlen(final)));
}

static Value b_rename(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_IREUMBAKKUGI];
    Str *old = v_stringify(need_arg(it, args, n, 0, fn));
    Str *nw = v_stringify(need_arg(it, args, n, 1, fn));
    struct stat st;
    if (stat(old->data, &st)) g_error(it, ERR_REN_MISSING, old->data);
    rename(old->data, nw->data);
    return v_bool(1);
}

static Value b_fileinfo(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_PAILJEONGBO];
    Str *p = v_stringify(need_arg(it, args, n, 0, fn));
    struct stat st;
    if (stat(p->data, &st)) g_error(it, ERR_INFO_MISSING, p->data);
    Dict *d = dict_new();
    dict_set(d, v_str(str_from(STR_JONGNYU)),
             v_str(str_from(S_ISDIR(st.st_mode) ? STR_POLDEEO : STR_PAIL)));
    dict_set(d, v_str(str_from(STR_KEUGI)), v_int((int64_t)st.st_size));
    dict_set(d, v_str(str_from(STR_SUJEONGSIGAG)), v_float((double)st.st_mtime));
    return v_dict(d);
}

static Value b_system(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_OEBUSILHAENG];
    Str *cmd = v_stringify(need_arg(it, args, n, 0, fn));
    fflush(it->out);
    int rc = system(cmd->data);
    if (rc == -1) return v_int(-1);
    if (WIFEXITED(rc)) return v_int(WEXITSTATUS(rc));
    return v_int(rc);
}

static Value b_datetime(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_NALJJASIGAN];
    time_t t;
    if (n > 0 && args[0].tag != VT_NIL) {
        Value v = args[0];
        if (v.tag == VT_INT || v.tag == VT_BOOL) t = (time_t)int_of_v(v);
        else if (v.tag == VT_FLOAT) {
            /* 소수는 내림(-1.5 는 -2초). 범위 밖·무한·NaN 은 time_t 로 바꾸는 것부터 정의되지 않은 동작이었다 */
            double f = floor(v.as.f);
            if (!(f >= -9223372036854775808.0 && f < 9223372036854775808.0))
                g_error(it, FMT_CALL_ERR, fn, "timestamp out of range");
            t = (time_t)f;
        } else g_error(it, FMT_CALL_ERR, fn, "not a number");      /* 숫자 문자열은 받지 않는다(참조 구현과 같게) */
    } else t = time(NULL);
    struct tm tmv;
    /* 연도가 int 에 안 담기는 시각이면 localtime_r 은 NULL 을 주고 tmv 는 채워지지 않는다 —
     * 예전엔 그 초기화 안 된 스택을 그대로 날짜로 찍었다 */
    if (!localtime_r(&t, &tmv)) g_error(it, FMT_CALL_ERR, fn, "timestamp out of range");
    char buf[64];
    if (!strftime(buf, sizeof buf, "%Y-%m-%d %H:%M:%S", &tmv)) g_error(it, FMT_CALL_ERR, fn, "timestamp out of range");
    return v_str(str_from(buf));
}

static const struct { const char *name; int code; } COLOR_TABLE[] = {
    { STR_COLOR_RED, 31 }, { STR_COLOR_GREEN, 32 }, { STR_COLOR_YELLOW, 33 },
    { STR_COLOR_BLUE, 34 }, { STR_COLOR_MAGENTA, 35 }, { STR_COLOR_CYAN, 36 },
    { STR_COLOR_GRAY, 90 }, { STR_COLOR_BOLD, 1 },
};

static Value b_color(Interp *it, Value *args, int n) {
    Str *text = n > 0 ? v_stringify(args[0]) : str_from("");
    Str *cname = n > 1 ? v_stringify(args[1]) : str_from("");
    int code = -1;
    for (size_t i = 0; i < sizeof(COLOR_TABLE) / sizeof(COLOR_TABLE[0]); i++)
        if (!strcmp(cname->data, COLOR_TABLE[i].name)) { code = COLOR_TABLE[i].code; break; }
    if (code < 0) {
        GB b; gb_init(&b);
        for (size_t i = 0; i < sizeof(COLOR_TABLE) / sizeof(COLOR_TABLE[0]); i++) {
            if (i) gb_cz(&b, ", ");
            gb_cz(&b, COLOR_TABLE[i].name);
        }
        g_error(it, ERR_BAD_COLOR, cname->data, b.p);
    }
    char pre[16];
    snprintf(pre, sizeof pre, "\x1b[%dm", code);
    GB b; gb_init(&b);
    gb_cz(&b, pre); gb_str(&b, text); gb_cz(&b, "\x1b[0m");
    return v_str(gb_done(&b));
}

static Value b_getenv(Interp *it, Value *args, int n) {
    Str *name = n > 0 ? v_stringify(args[0]) : str_from("");
    const char *v = getenv(name->data);
    if (v) return v_str(str_from(v));
    if (n > 1) return args[1];
    return v_nil();
}

static Value b_now(Interp *it, Value *args, int n) {
    (void)args; (void)n; (void)it;
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    return v_float((double)ts.tv_sec + (double)ts.tv_nsec / 1e9);
}

/* ---------------------------------------------------------------- dict helpers */
static Value b_keys(Interp *it, Value *args, int n) {
    Dict *d = need_dict(it, need_arg(it, args, n, 0, BUILTIN_NAMES[B_KIDEUL]), BUILTIN_NAMES[B_KIDEUL]);
    List *out = list_new(d->n);
    for (long i = 0; i < d->n; i++) list_push(out, d->items[i].key);
    return v_list(out);
}

static Value b_values(Interp *it, Value *args, int n) {
    Dict *d = need_dict(it, need_arg(it, args, n, 0, BUILTIN_NAMES[B_GABSDEUL]), BUILTIN_NAMES[B_GABSDEUL]);
    List *out = list_new(d->n);
    for (long i = 0; i < d->n; i++) list_push(out, d->items[i].val);
    return v_list(out);
}

static Value b_items(Interp *it, Value *args, int n) {
    Dict *d = need_dict(it, need_arg(it, args, n, 0, BUILTIN_NAMES[B_HANGMOGDEUL]), BUILTIN_NAMES[B_HANGMOGDEUL]);
    List *out = list_new(d->n);
    for (long i = 0; i < d->n; i++) {
        List *pair = list_new(2);
        list_push(pair, d->items[i].key);
        list_push(pair, d->items[i].val);
        list_push(out, v_list(pair));
    }
    return v_list(out);
}

static Value b_dictfrom(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_SAJEONMANDEULGI];
    List *ks = need_seq(it, need_arg(it, args, n, 0, fn), fn);
    List *vs = need_seq(it, need_arg(it, args, n, 1, fn), fn);
    Dict *d = dict_new();
    long m = ks->n < vs->n ? ks->n : vs->n;
    for (long i = 0; i < m; i++) dict_set(d, ks->items[i], vs->items[i]);
    gc_keep_alive(ks); gc_keep_alive(vs);
    return v_dict(d);
}

static Value b_dictget(Interp *it, Value *args, int n) {
    Value d = need_arg(it, args, n, 0, BUILTIN_NAMES[B_GABSEODGI]);
    Value k = need_arg(it, args, n, 1, BUILTIN_NAMES[B_GABSEODGI]);
    if (d.tag == VT_DICT) {
        Value out;
        if (dict_get(d.as.d, k, &out)) return out;
    }
    return n > 2 ? args[2] : v_nil();
}

static Value b_haskey(Interp *it, Value *args, int n) {
    Value d = need_arg(it, args, n, 0, BUILTIN_NAMES[B_KIISSNA]);
    Value k = need_arg(it, args, n, 1, BUILTIN_NAMES[B_KIISSNA]);
    if (d.tag != VT_DICT) return v_bool(0);
    Value out;
    return v_bool(dict_get(d.as.d, k, &out));
}

static Value b_merge(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_BYEONGHAB];
    Dict *out = dict_new();
    for (int i = 0; i < n; i++) {
        if (args[i].tag == VT_DICT) {
            Dict *d = args[i].as.d;
            for (long j = 0; j < d->n; j++) dict_set(out, d->items[j].key, d->items[j].val);
            continue;
        }
        /* 사전이 아니면 [키, 값] 쌍들의 목록(항목들() 이 돌려주는 꼴)도 받는다 */
        List *pairs = need_seq(it, args[i], fn);
        for (long j = 0; j < pairs->n; j++) {
            List *kv = need_seq(it, pairs->items[j], fn);
            if (kv->n != 2) g_error(it, FMT_CALL_ERR, fn, "expected [key, value] pairs");
            dict_set(out, kv->items[0], kv->items[1]);
        }
        gc_keep_alive(pairs);
    }
    return v_dict(out);
}

/* ---------------------------------------------------------------- higher order */
static Value b_map(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_BYEONHWAN];
    List *l = need_seq(it, need_arg(it, args, n, 0, fn), fn);
    Value f = need_arg(it, args, n, 1, fn);
    List *out = list_new(l->n);
    for (long i = 0; i < l->n; i++) list_push(out, apply_func(it, f, &l->items[i], 1));
    gc_keep_alive(l);
    return v_list(out);
}

static Value b_generate(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_SAENGSEONG];
    int64_t cnt = to_int64(it, need_arg(it, args, n, 0, fn), fn);
    Value f = need_arg(it, args, n, 1, fn);
    if (cnt > 0) check_count(it, (uint64_t)cnt);
    List *out = list_new(cnt > 0 ? cnt : 0);
    for (int64_t i = 0; i < cnt; i++) {
        Value iv = v_int(i);
        list_push(out, apply_func(it, f, &iv, 1));
    }
    return v_list(out);
}

static Value b_filter(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_GEOREUGI];
    List *l = need_seq(it, need_arg(it, args, n, 0, fn), fn);
    Value f = need_arg(it, args, n, 1, fn);
    List *out = list_new(l->n);
    for (long i = 0; i < l->n; i++)
        if (v_truthy(apply_func(it, f, &l->items[i], 1))) list_push(out, l->items[i]);
    gc_keep_alive(l);
    return v_list(out);
}

static Value b_partition(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_BUNHAL];
    List *l = need_seq(it, need_arg(it, args, n, 0, fn), fn);
    Value f = need_arg(it, args, n, 1, fn);
    List *yes = list_new(4), *no = list_new(4);
    for (long i = 0; i < l->n; i++) {
        if (v_truthy(apply_func(it, f, &l->items[i], 1))) list_push(yes, l->items[i]);
        else list_push(no, l->items[i]);
    }
    List *out = list_new(2);
    list_push(out, v_list(yes)); list_push(out, v_list(no));
    gc_keep_alive(l);
    return v_list(out);
}

static Value b_groupby(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_GEURUBHWA];
    List *l = need_seq(it, need_arg(it, args, n, 0, fn), fn);
    Value f = need_arg(it, args, n, 1, fn);
    Dict *out = dict_new();
    for (long i = 0; i < l->n; i++) {
        Value k = apply_func(it, f, &l->items[i], 1);
        Value ex;
        if (dict_get(out, k, &ex)) list_push(ex.as.l, l->items[i]);
        else {
            List *g = list_new(4);
            list_push(g, l->items[i]);
            dict_set(out, k, v_list(g));
        }
    }
    gc_keep_alive(l);
    return v_dict(out);
}

static Value b_reduce(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_JEOBGI];
    List *l = need_seq(it, need_arg(it, args, n, 0, fn), fn);
    Value acc = need_arg(it, args, n, 1, fn);
    Value f = need_arg(it, args, n, 2, fn);
    for (long i = 0; i < l->n; i++) {
        Value pair[2] = { acc, l->items[i] };
        acc = apply_func(it, f, pair, 2);
    }
    gc_keep_alive(l);
    return acc;
}

static Value b_format(Interp *it, Value *args, int n) {
    Str *templ = n > 0 ? v_stringify(args[0]) : str_from("");
    GB b; gb_init(&b);
    int hole = 0;
    uint32_t start = 0;
    uint32_t i = 0;
    while (i < templ->len) {
        if (templ->data[i] == '{' && i + 1 < templ->len && templ->data[i + 1] == '}') {
            gb_put(&b, templ->data + start, i - start);
            if (hole < n - 1) gb_str(&b, v_stringify(args[hole + 1]));
            else gb_cz(&b, "{}");
            hole++;
            i += 2; start = i;
        } else i++;
    }
    gb_put(&b, templ->data + start, templ->len - start);
    return v_str(gb_done(&b));
}

/* keyed sort: decorate (key, idx, val), stable sort by key */
typedef struct { Value key, val; long idx; } KEnt;

static void ksort(Interp *it, KEnt *a, KEnt *tmp, long lo, long hi, int desc, const char *fn) {
    if (hi - lo <= 1) return;
    long mid = (lo + hi) / 2;
    ksort(it, a, tmp, lo, mid, desc, fn);
    ksort(it, a, tmp, mid, hi, desc, fn);
    long i = lo, j = mid, k = lo;
    while (i < mid && j < hi) {
        bool err;
        int c = v_cmp(a[i].key, a[j].key, &err);
        if (err) g_error(it, FMT_CALL_ERR, fn, "unorderable types");
        tmp[k++] = (desc ? c >= 0 : c <= 0) ? a[i++] : a[j++];
    }
    while (i < mid) tmp[k++] = a[i++];
    while (j < hi) tmp[k++] = a[j++];
    for (i = lo; i < hi; i++) a[i] = tmp[i];
}

static Value b_sortby(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_JEONGRYEOLGIJUN];
    List *l = need_seq(it, need_arg(it, args, n, 0, fn), fn);
    Value f = need_arg(it, args, n, 1, fn);
    /* 임시 배열은 GC 가 치우는 덩어리로 잡는다 — 키함수나 비교가 오류로 빠져나가도 새지 않는다 */
    KEnt *a = gc_alloc(sizeof(KEnt) * (size_t)(l->n ? l->n : 1), GC_STR);
    KEnt *tmp = gc_alloc(sizeof(KEnt) * (size_t)(l->n ? l->n : 1), GC_STR);
    List *keys = list_new(l->n);         /* keys are only in `a`: keep them alive */
    for (long i = 0; i < l->n; i++) {
        a[i].val = l->items[i];
        a[i].key = apply_func(it, f, &l->items[i], 1);
        list_push(keys, a[i].key);
        a[i].idx = i;
    }
    ksort(it, a, tmp, 0, l->n, n > 2 && v_truthy(args[2]), fn);
    gc_keep_alive(keys);
    List *out = list_new(l->n);
    for (long i = 0; i < l->n; i++) list_push(out, a[i].val);
    gc_keep_alive(a); gc_keep_alive(tmp);
    gc_keep_alive(l);
    return v_list(out);
}

static Value b_topby(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_SANGWIGIJUN];
    List *l = need_seq(it, need_arg(it, args, n, 0, fn), fn);
    int64_t cnt = n > 1 ? to_int64(it, args[1], fn) : 1;
    Value f = need_arg(it, args, n, 2, fn);
    /* 임시 배열은 GC 가 치우는 덩어리로 잡는다 — 키함수나 비교가 오류로 빠져나가도 새지 않는다 */
    KEnt *a = gc_alloc(sizeof(KEnt) * (size_t)(l->n ? l->n : 1), GC_STR);
    KEnt *tmp = gc_alloc(sizeof(KEnt) * (size_t)(l->n ? l->n : 1), GC_STR);
    List *keys = list_new(l->n);         /* keys are only in `a`: keep them alive */
    for (long i = 0; i < l->n; i++) {
        a[i].val = l->items[i];
        a[i].key = apply_func(it, f, &l->items[i], 1);
        list_push(keys, a[i].key);
        a[i].idx = i;
    }
    ksort(it, a, tmp, 0, l->n, 1, fn);
    gc_keep_alive(keys);
    List *out = list_new(cnt);
    for (long i = 0; i < l->n && i < cnt; i++) list_push(out, a[i].val);
    gc_keep_alive(a); gc_keep_alive(tmp);
    gc_keep_alive(l);
    return v_list(out);
}

static Value b_bestby(Interp *it, Value *args, int n, int ismax) {
    const char *fn = ismax ? BUILTIN_NAMES[B_CHOEDAEGIJUN] : BUILTIN_NAMES[B_CHOESOGIJUN];
    List *l = need_seq_f(it, need_arg(it, args, n, 0, fn), fn);
    if (!l->n) G_ERR0(it, ismax ? ERR_ARGMAX_EMPTY : ERR_ARGMIN_EMPTY);
    Value f = need_arg(it, args, n, 1, fn);
    Value best = l->items[0], bestk = apply_func(it, f, &l->items[0], 1);
    for (long i = 1; i < l->n; i++) {
        Value k = apply_func(it, f, &l->items[i], 1);
        bool err;
        int c = v_cmp(k, bestk, &err);
        if (err) g_error(it, FMT_CALL_ERR, fn, "unorderable types");
        if (ismax ? c > 0 : c < 0) { best = l->items[i]; bestk = k; }
    }
    gc_keep_alive(l);
    return best;
}

static Value b_findfn(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_CHAJGI];
    List *l = need_seq(it, need_arg(it, args, n, 0, fn), fn);
    Value f = need_arg(it, args, n, 1, fn);
    for (long i = 0; i < l->n; i++)
        if (v_truthy(apply_func(it, f, &l->items[i], 1))) return l->items[i];
    gc_keep_alive(l);
    return v_nil();
}

static Value b_any(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_ISSNA];
    List *l = need_seq(it, need_arg(it, args, n, 0, fn), fn);
    Value f = need_arg(it, args, n, 1, fn);
    for (long i = 0; i < l->n; i++)
        if (v_truthy(apply_func(it, f, &l->items[i], 1))) return v_bool(1);
    gc_keep_alive(l);
    return v_bool(0);
}

static Value b_all(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_MODU];
    List *l = need_seq(it, need_arg(it, args, n, 0, fn), fn);
    Value f = need_arg(it, args, n, 1, fn);
    for (long i = 0; i < l->n; i++)
        if (!v_truthy(apply_func(it, f, &l->items[i], 1))) return v_bool(0);
    gc_keep_alive(l);
    return v_bool(1);
}

/* ---------------------------------------------------------------- list transforms */
static bool list_contains(List *l, Value v) {
    for (long i = 0; i < l->n; i++) if (v_eq(l->items[i], v)) return true;
    return false;
}

static Value b_unique(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_GOYU];
    List *l = need_seq(it, need_arg(it, args, n, 0, fn), fn);
    List *out = list_new(l->n);
    for (long i = 0; i < l->n; i++)
        if (!list_contains(out, l->items[i])) list_push(out, l->items[i]);
    gc_keep_alive(l);
    return v_list(out);
}

static Value b_count(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_GAESU];
    Value c = need_arg(it, args, n, 0, fn);
    Value v = need_arg(it, args, n, 1, fn);
    if (c.tag == VT_STR) {                      /* 문자열에서는 겹치지 않는 부분 문자열의 수 */
        Str *s = c.as.s, *sub = need_str(it, v, fn);
        if (!sub->len) return v_int((int64_t)str_cplen(s) + 1);
        int64_t hits = 0;
        for (uint32_t i = 0; i + sub->len <= s->len;) {
            if (!memcmp(s->data + i, sub->data, sub->len)) { hits++; i += sub->len; } else i++;
        }
        return v_int(hits);
    }
    List *l = need_list(it, c, fn);
    int64_t k = 0;
    for (long i = 0; i < l->n; i++) if (v_eq(l->items[i], v)) k++;
    return v_int(k);
}

static Value b_freq(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_BINDO];
    List *l = need_seq(it, need_arg(it, args, n, 0, fn), fn);
    Dict *d = dict_new();
    for (long i = 0; i < l->n; i++) {
        Value c;
        int64_t cur = dict_get(d, l->items[i], &c) ? c.as.i : 0;
        dict_set(d, l->items[i], v_int(cur + 1));
    }
    gc_keep_alive(l);
    return v_dict(d);
}

static Value b_chunk(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_MUKKEUM];
    Value src = need_arg(it, args, n, 0, fn);
    int64_t sz = to_int64(it, need_arg(it, args, n, 1, fn), fn);
    if (sz <= 0) G_ERR0(it, ERR_CHUNK_SIZE);
    if (src.tag == VT_STR) {                    /* 문자열은 글자 수대로 자른 부분 문자열들 */
        long total = (long)str_cplen(src.as.s);
        List *out = list_new(total / sz + 1);
        for (long i = 0; i < total; i += sz) {
            long e = sz > total - i ? total : i + (long)sz;
            list_push(out, v_str(str_sub_cp(src.as.s, i, e)));
        }
        return v_list(out);
    }
    if (src.tag == VT_DICT && !src.as.d->n) return v_list(list_new(0));
    List *l = need_list(it, src, fn);
    List *out = list_new(l->n / sz + 1);
    for (long i = 0; i < l->n; i += sz) {
        List *part = list_new(sz);
        for (long j = i; j - i < sz && j < l->n; j++) list_push(part, l->items[j]);
        list_push(out, v_list(part));
        if (sz > l->n - i) break;               /* i += sz 가 넘치지 않게 */
    }
    return v_list(out);
}

static Value b_flatten(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_PYEONGTANHWA];
    List *l = need_seq(it, need_arg(it, args, n, 0, fn), fn);
    List *out = list_new(l->n);
    for (long i = 0; i < l->n; i++) {
        if (l->items[i].tag == VT_LIST)
            for (long j = 0; j < l->items[i].as.l->n; j++) list_push(out, l->items[i].as.l->items[j]);
        else list_push(out, l->items[i]);
    }
    gc_keep_alive(l);
    return v_list(out);
}

static Value b_cumsum(Interp *it, Value *args, int n, int isprod) {
    const char *fn = isprod ? BUILTIN_NAMES[B_NUJEOGGOB] : BUILTIN_NAMES[B_NUJEOGHAB];
    List *l = need_seq(it, need_arg(it, args, n, 0, fn), fn);
    List *out = list_new(l->n);
    int64_t ia = isprod ? 1 : 0; double fa = ia; int anyfloat = 0;
    for (long i = 0; i < l->n; i++) {
        Value v = l->items[i];
        if (!is_num(v)) g_error(it, FMT_CALL_ERR, fn, "not a number");
        if (v.tag == VT_FLOAT && !anyfloat) { anyfloat = 1; fa = (double)ia; }
        if (anyfloat) {
            if (isprod) fa *= num_d(v);
            else fa += num_d(v);
            list_push(out, v_float(fa));
        } else {
            int64_t x = v.tag == VT_INT ? v.as.i : v.as.b;
            if (isprod ? __builtin_mul_overflow(ia, x, &ia) : __builtin_add_overflow(ia, x, &ia))
                g_error(it, FMT_CALL_ERR, fn, ERR_INT_OVERFLOW);
            list_push(out, v_int(ia));
        }
    }
    gc_keep_alive(l);
    return v_list(out);
}

static Value b_rotate(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_HOEJEON];
    List *l = need_seq(it, need_arg(it, args, n, 0, fn), fn);
    List *out = list_new(l->n);
    if (!l->n) return v_list(out);
    int64_t k = n > 1 ? to_int64(it, args[1], fn) : 0;
    k %= l->n; if (k < 0) k += l->n;
    for (long i = k; i < l->n; i++) list_push(out, l->items[i]);
    for (long i = 0; i < k; i++) list_push(out, l->items[i]);
    gc_keep_alive(l);
    return v_list(out);
}

static Value b_transpose(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_JEONCHI];
    List *rows = need_seq_f(it, need_arg(it, args, n, 0, fn), fn);
    List *out = list_new(4);
    if (!rows->n) return v_list(out);
    List *rs = list_new(rows->n);               /* 행마다 차례로 바꾼 것(문자열 행은 글자들) — GC 가 보게 목록에 둔다 */
    long minlen = -1;
    for (long i = 0; i < rows->n; i++) {
        List *r = need_seq(it, rows->items[i], fn);
        list_push(rs, v_list(r));
        if (minlen < 0 || r->n < minlen) minlen = r->n;
    }
    for (long c = 0; c < minlen; c++) {
        List *col = list_new(rs->n);
        for (long r = 0; r < rs->n; r++) list_push(col, rs->items[r].as.l->items[c]);
        list_push(out, v_list(col));
    }
    gc_keep_alive(rs); gc_keep_alive(rows);
    return v_list(out);
}

static Value b_zip(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_MUKKGI];
    List *a = need_seq(it, need_arg(it, args, n, 0, fn), fn);
    List *b = need_seq(it, need_arg(it, args, n, 1, fn), fn);
    long m = a->n < b->n ? a->n : b->n;
    List *out = list_new(m);
    for (long i = 0; i < m; i++) {
        List *pair = list_new(2);
        list_push(pair, a->items[i]);
        list_push(pair, b->items[i]);
        list_push(out, v_list(pair));
    }
    gc_keep_alive(a); gc_keep_alive(b);
    return v_list(out);
}

static Value b_setop(Interp *it, Value *args, int n, int op) {
    static const char *fns[3] = { BUILTIN_NAMES[B_GYOJIBHAB], BUILTIN_NAMES[B_HABJIBHAB], BUILTIN_NAMES[B_CHAJIBHAB] };
    const char *fn = fns[op];
    List *a = need_seq(it, need_arg(it, args, n, 0, fn), fn);
    Value bv = need_arg(it, args, n, 1, fn);
    List *out = list_new(4);
    if (op == 1) {          /* union */
        List *b = need_seq(it, bv, fn);
        for (long i = 0; i < a->n; i++)
            if (!list_contains(out, a->items[i])) list_push(out, a->items[i]);
        for (long i = 0; i < b->n; i++)
            if (!list_contains(out, b->items[i])) list_push(out, b->items[i]);
        gc_keep_alive(b);
    } else {                /* 교집합(0) · 차집합(2): 나 는 `x in 나` 로만 본다 — 문자열(부분 문자열)·사전(키)도 된다 */
        for (long i = 0; i < a->n; i++) {
            int in = value_in(it, bv, a->items[i], fn);
            if ((op == 0 ? in : !in) && !list_contains(out, a->items[i])) list_push(out, a->items[i]);
        }
    }
    gc_keep_alive(a);
    return v_list(out);
}

/* ---------------------------------------------------------------- random */
/* arc4random 은 macOS·BSD 와 glibc 2.36 부터 있다 — 그보다 옛 glibc(Ubuntu 22.04 등)나 musl 에선
 * 링크가 안 됐다. 없으면 /dev/urandom 으로 한 번 시드한 splitmix64 를 쓴다(파이썬 random 처럼
 * 암호용은 아니다). GANADA_NO_ARC4RANDOM 으로 대체 길을 강제할 수 있다. */
#if !defined(GANADA_NO_ARC4RANDOM) && (defined(__APPLE__) || defined(__FreeBSD__) || defined(__NetBSD__) \
    || defined(__OpenBSD__) || defined(__DragonFly__) \
    || (defined(__GLIBC__) && (__GLIBC__ > 2 || (__GLIBC__ == 2 && __GLIBC_MINOR__ >= 36))))
static uint64_t rand64(void) { uint64_t r; arc4random_buf(&r, sizeof r); return r; }
#else
static uint64_t rand64(void) {
    static uint64_t s;
    static int seeded;
    if (!seeded) {
        FILE *f = fopen("/dev/urandom", "rb");
        if (!f || fread(&s, sizeof s, 1, f) != 1)
            s = (uint64_t)time(NULL) ^ ((uint64_t)getpid() << 32) ^ (uint64_t)(uintptr_t)&s;
        if (f) fclose(f);
        seeded = 1;
    }
    uint64_t z = (s += 0x9e3779b97f4a7c15ULL);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}
#endif

/* [0, n) 의 고른 정수. n == 0 은 2^64 전체. 2^64 mod n 아래를 버려 나머지 치우침을 없앤다 */
static uint64_t rand_below(uint64_t n) {
    if (n == 0) return rand64();
    uint64_t lim = -n % n;
    for (;;) {
        uint64_t r = rand64();
        if (r >= lim) return r % n;
    }
}

static Value b_randomf(Interp *it, Value *args, int n) {
    (void)args; (void)n; (void)it;
    return v_float((double)(rand64() >> 11) * 0x1.0p-53);   /* 53비트 — 파이썬 random() 과 같은 촘촘함 */
}

static Value b_randint(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_MUJAGWIJEONGSU];
    int64_t a = to_int64(it, need_arg(it, args, n, 0, fn), fn);
    int64_t b = to_int64(it, need_arg(it, args, n, 1, fn), fn);
    if (b < a) g_error(it, FMT_CALL_ERR, fn, "empty range");
    /* 범위 크기를 uint32 로 잘라서 2^32 넘는 범위는 앞쪽만 나왔고, b - a + 1 은 넘칠 수 있었다 */
    uint64_t span = (uint64_t)b - (uint64_t)a + 1;           /* 0 이면 int64 전체 */
    return v_int((int64_t)((uint64_t)a + rand_below(span)));
}

static Value b_choice(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_MUJAGWISEONTAEG];
    Value src = need_arg(it, args, n, 0, fn);
    List *l = src.tag == VT_STR ? need_seq(it, src, fn) : need_list(it, src, fn);   /* 문자열이면 글자 하나 */
    if (!l->n) g_error(it, FMT_CALL_ERR, fn, "empty list");
    return l->items[(long)rand_below((uint64_t)l->n)];
}

/* ---------------------------------------------------------------- misc */
static Value b_raise(Interp *it, Value *args, int n) {
    Str *msg = n > 0 ? v_stringify(args[0]) : str_from(STR_OORYU);
    g_error(it, "%s", msg->data);
}

static Value pad_common(Interp *it, Value *args, int n, int mode, const char *fn) {
    Str *s = v_stringify(need_arg(it, args, n, 0, fn));
    int64_t width = to_int64(it, need_arg(it, args, n, 1, fn), fn);
    Str *fill = n > 2 ? v_stringify(args[2]) : str_from(" ");
    uint32_t fadv;
    utf8_dec(fill->len ? fill->data : " ", &fadv);
    char fc[4] = {0};
    memcpy(fc, fill->len ? fill->data : " ", fill->len ? fadv : 1);
    int64_t len = (int64_t)str_cplen(s);
    if (len >= width) return v_str(s);
    int64_t marg = width - len, left, right;
    if (marg > (SEQ_MAX_LEN - (int64_t)s->len) / (int64_t)fadv) G_ERR0(it, ERR_TOO_LONG);
    if (mode == 0) { left = marg; right = 0; }          /* rjust */
    else if (mode == 1) { left = 0; right = marg; }     /* ljust */
    else { left = marg / 2 + (marg & width & 1); right = marg - left; }  /* center */
    GB b; gb_init(&b);
    for (int64_t i = 0; i < left; i++) gb_put(&b, fc, fadv);
    gb_str(&b, s);
    for (int64_t i = 0; i < right; i++) gb_put(&b, fc, fadv);
    return v_str(gb_done(&b));
}

/* ---------------------------------------------------------------- module */
static char *mod_path_join(const char *base, const char *path) {
    size_t need = strlen(base) + strlen(path) + 2;
    char *full = malloc(need);
    snprintf(full, need, "%s/%s", base, path);
    int abs = full[0] == '/';
    size_t pc = strlen(full) / 2 + 2;
    char **parts = malloc(sizeof(char *) * pc);
    int np = 0;
    char *save = NULL;
    for (char *tok = strtok_r(full, "/", &save); tok; tok = strtok_r(NULL, "/", &save)) {
        if (!strcmp(tok, ".")) continue;
        if (!strcmp(tok, "..")) { if (np > 0) np--; continue; }
        parts[np++] = tok;
    }
    char *out = malloc(need + 1);   /* strtok_r cut `full` up: use its old length */
    out[0] = 0;
    if (abs) strcat(out, "/");
    for (int i = 0; i < np; i++) {
        strcat(out, parts[i]);
        if (i + 1 < np) strcat(out, "/");
    }
    if (!np && !abs) strcat(out, ".");
    free(parts); free(full);
    return out;
}

static Value b_module(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_MODYUL];
    Str *p = v_stringify(need_arg(it, args, n, 0, fn));
    char *full = mod_path_join(it->base_dir, p->data);
    for (int i = 0; i < it->nmods; i++)
        if (!strcmp(it->mod_paths[i], full)) { free(full); return v_dict(it->mod_dicts[i]); }
    char *src = read_file_utf8(full);
    if (!src) { free(full); g_error(it, ERR_MODULE_FAIL, p->data); }
    Env *env = env_new(it, NULL);
    Dict *d = dict_new();
    env->shared = d;
    char *prev_dir = it->base_dir;
    int prev_line = it->cur_line;
    const char *slash = strrchr(full, '/');
    if (slash && slash != full) it->base_dir = strndup(full, (size_t)(slash - full));
    else if (slash == full) it->base_dir = strdup("/");
    else it->base_dir = strdup(".");
    Handler h;
    h.prev = it->top; it->top = &h;
    int code = _setjmp(h.jb);
    if (code == 0) {
        int nt;
        Tok *toks = lex_all(it, src, &nt);
        Node *ast = parse_all(it, toks);
        free(toks);                     /* the ast keeps no Tok pointers */
        exec_block(it, ast, env);
        it->top = h.prev;
    } else {
        it->top = h.prev;
        it->base_dir = prev_dir; it->cur_line = prev_line;
        free(full);
        if (code == GS_ERR) {
            char *inner = it->err; it->err = NULL;
            g_error(it, ERR_MODULE_INNER, p->data, inner);
        }
        g_throw(it, code);
    }
    it->base_dir = prev_dir; it->cur_line = prev_line;
    if (it->nmods == it->capmods) {
        it->capmods = it->capmods ? it->capmods * 2 : 8;
        it->mod_paths = realloc(it->mod_paths, sizeof(char *) * it->capmods);
        it->mod_dicts = realloc(it->mod_dicts, sizeof(Dict *) * it->capmods);
    }
    it->mod_paths[it->nmods] = full;
    it->mod_dicts[it->nmods] = d;
    it->nmods++;
    return v_dict(d);
}

/* ---------------------------------------------------------------- json */
static void json_bytes(GB *b, const char *data, uint32_t len) {
    gb_ch(b, '"');
    for (uint32_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)data[i];
        switch (c) {
        case '"': gb_cz(b, "\\\""); break;
        case '\\': gb_cz(b, "\\\\"); break;
        case '\b': gb_cz(b, "\\b"); break;
        case '\f': gb_cz(b, "\\f"); break;
        case '\n': gb_cz(b, "\\n"); break;
        case '\r': gb_cz(b, "\\r"); break;
        case '\t': gb_cz(b, "\\t"); break;
        default:
            if (c < 0x20) {
                char tmp[8];
                snprintf(tmp, sizeof tmp, "\\u%04x", c);
                gb_cz(b, tmp);
            } else gb_ch(b, (char)c);
        }
    }
    gb_ch(b, '"');
}

static void json_str(GB *b, Str *s) { json_bytes(b, s->data, s->len); }

static void json_float(GB *b, double f) {
    if (isnan(f)) gb_cz(b, "NaN");
    else if (isinf(f)) gb_cz(b, f < 0 ? "-Infinity" : "Infinity");
    else gb_str(b, str_float_repr(f));
}

static void json_key(GB *b, Value k, const char *fn) {
    if (k.tag == VT_STR) { json_str(b, k.as.s); return; }
    if (k.tag == VT_INT) { char t[24]; snprintf(t, sizeof t, "%lld", (long long)k.as.i); gb_cz(b, "\""); gb_cz(b, t); gb_cz(b, "\""); return; }
    if (k.tag == VT_FLOAT) { gb_cz(b, "\""); json_float(b, k.as.f); gb_cz(b, "\""); return; }
    if (k.tag == VT_BOOL) { gb_cz(b, k.as.b ? "\"true\"" : "\"false\""); return; }
    if (k.tag == VT_NIL) { gb_cz(b, "\"null\""); return; }
    free(b->p);
    g_error(gc_interp(), FMT_CALL_ERR, fn, "keys must be str, int, float, bool or None");
}

/* indent < 0 이면 한 줄(", " 로 잇는다). 0 이상이면 원소마다 줄을 바꾸고 indent 칸씩 들여 쓴다 —
 * 0 도 줄은 바꾼다(예전엔 들여쓰기 0·음수를 한 줄로 썼다). */
static void json_nl(GB *b, int64_t indent, int level, const char *fn) {
    gb_ch(b, '\n');
    int64_t k = indent * level;
    if (k > SEQ_MAX_LEN || (int64_t)b->n + k > SEQ_MAX_LEN) { free(b->p); g_error(gc_interp(), FMT_CALL_ERR, fn, ERR_TOO_LONG); }
    for (int64_t i = 0; i < k; i++) gb_ch(b, ' ');
}

#define JSON_MAX_DEPTH 2000        /* 읽기·쓰기 공통 — 큰 스택 스레드(256MB)에 넉넉하다 */

static void json_val(GB *b, Value v, int64_t indent, int level, const char *fn) {
    char tmp[48];
    if (level > JSON_MAX_DEPTH) {               /* 자기를 담은 목록(추가(가, 가))은 끝없이 내려간다 */
        free(b->p);
        g_error(gc_interp(), FMT_CALL_ERR, fn, "circular reference or nesting too deep");
    }
    switch (v.tag) {
    case VT_NIL: gb_cz(b, "null"); return;
    case VT_BOOL: gb_cz(b, v.as.b ? "true" : "false"); return;
    case VT_INT: snprintf(tmp, sizeof tmp, "%lld", (long long)v.as.i); gb_cz(b, tmp); return;
    case VT_FLOAT: json_float(b, v.as.f); return;
    case VT_STR: json_str(b, v.as.s); return;
    case VT_LIST: {
        List *l = v.as.l;
        if (!l->n) { gb_cz(b, "[]"); return; }
        gb_ch(b, '[');
        for (long i = 0; i < l->n; i++) {
            if (i) gb_ch(b, ',');
            if (indent >= 0) json_nl(b, indent, level + 1, fn);
            else if (i) gb_ch(b, ' ');
            json_val(b, l->items[i], indent, level + 1, fn);
        }
        if (indent >= 0) json_nl(b, indent, level, fn);
        gb_ch(b, ']');
        return;
    }
    case VT_DICT: {
        Dict *d = v.as.d;
        if (!d->n) { gb_cz(b, "{}"); return; }
        gb_ch(b, '{');
        for (long i = 0; i < d->n; i++) {
            if (i) gb_ch(b, ',');
            if (indent >= 0) json_nl(b, indent, level + 1, fn);
            else if (i) gb_ch(b, ' ');
            json_key(b, d->items[i].key, fn);
            gb_cz(b, ": ");
            json_val(b, d->items[i].val, indent, level + 1, fn);
        }
        if (indent >= 0) json_nl(b, indent, level, fn);
        gb_ch(b, '}');
        return;
    }
    case VT_FUNC:                               /* 함수는 JSON 이 못 된다(예전엔 "<함수 …>" 문자열로 썼다) */
        free(b->p);
        g_error(gc_interp(), FMT_CALL_ERR, fn, "function is not JSON serializable");
    }
}

static Value b_json_dumps(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_JEISEUNMUNJAYEOL];
    Value v = need_arg(it, args, n, 0, fn);
    int64_t indent = -1;
    if (n > 1) {
        indent = to_int64(it, args[1], fn);
        if (indent < 0) indent = 0;
        check_count(it, (uint64_t)indent);
    }
    GB b; gb_init(&b);
    json_val(&b, v, indent, 0, fn);
    return v_str(gb_done(&b));
}

typedef struct { const char *p; Interp *it; int depth; int bigfloat; } JP;   /* bigfloat: 64비트를 넘는 정수는 실수로(AI 응답) */

static void jp_ws(JP *j) {
    while (*j->p == ' ' || *j->p == '\t' || *j->p == '\n' || *j->p == '\r') j->p++;
}

static Value jp_value(JP *j);

/* JSON \u 는 정확히 4자리다. strtoul 은 뒤에 이어 붙은 hex 글자까지 삼켜서
 * "\u0041BCD" 를 U+41BCD 로 읽었고(파이썬은 "ABCD"), 앞의 공백·부호·0x 접두도
 * 받아줘서 "\u+041"·"\u 041" 이 조용히 통과했다(파이썬은 Invalid \uXXXX escape).
 * 4자리를 넘겨 읽지 않고, hex 가 아니면 0 을 돌려 호출자가 거절하게 한다. */
static int jp_hex4(const char *p, unsigned *out) {
    unsigned v = 0;
    for (int i = 0; i < 4; i++) {
        int c = (unsigned char)p[i], d;
        if (c >= '0' && c <= '9') d = c - '0';
        else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') d = c - 'A' + 10;
        else return 0;                               /* NUL 도 여기서 멈춘다 */
        v = (v << 4) | (unsigned)d;
    }
    *out = v;
    return 1;
}

static Value jp_string(JP *j) {
    GB b; gb_init(&b);
    j->p++;   /* opening quote */
    while (*j->p && *j->p != '"') {
        unsigned char c = (unsigned char)*j->p;
        if (c == '\\') {
            j->p++;
            switch (*j->p) {
            case 'n': gb_ch(&b, '\n'); j->p++; break;
            case 't': gb_ch(&b, '\t'); j->p++; break;
            case 'r': gb_ch(&b, '\r'); j->p++; break;
            case 'b': gb_ch(&b, '\b'); j->p++; break;
            case 'f': gb_ch(&b, '\f'); j->p++; break;
            case '/': gb_ch(&b, '/'); j->p++; break;
            case '"': gb_ch(&b, '"'); j->p++; break;
            case '\\': gb_ch(&b, '\\'); j->p++; break;
            case 'u': {
                /* a cut off escape must not skip past the terminator: each test
                 * proves the next byte is still inside the string */
                if (!j->p[1] || !j->p[2] || !j->p[3] || !j->p[4]) {
                    free(b.p);
                    g_error(j->it, ERR_JSON_PARSE, "bad escape");
                }
                unsigned code, lo;
                if (!jp_hex4(j->p + 1, &code)) {
                    free(b.p);
                    g_error(j->it, ERR_JSON_PARSE, "bad escape");
                }
                j->p += 5;
                /* 뒤가 진짜 하위 서러게이트일 때만 짝을 맞춘다 — 아니면 파이썬처럼
                 * 상위 서러게이트를 그대로 두고 다음 이스케이프를 따로 읽는다 */
                if (code >= 0xD800 && code <= 0xDBFF && j->p[0] == '\\' && j->p[1] == 'u'
                    && jp_hex4(j->p + 2, &lo) && lo >= 0xDC00 && lo <= 0xDFFF) {
                    code = 0x10000 + ((code - 0xD800) << 10) + (lo - 0xDC00);
                    j->p += 6;
                }
                char u8[4]; int un = 0;
                if (code < 0x80) u8[un++] = (char)code;
                else if (code < 0x800) { u8[un++] = (char)(0xC0 | (code >> 6)); u8[un++] = (char)(0x80 | (code & 0x3F)); }
                else if (code < 0x10000) { u8[un++] = (char)(0xE0 | (code >> 12)); u8[un++] = (char)(0x80 | ((code >> 6) & 0x3F)); u8[un++] = (char)(0x80 | (code & 0x3F)); }
                else { u8[un++] = (char)(0xF0 | (code >> 18)); u8[un++] = (char)(0x80 | ((code >> 12) & 0x3F)); u8[un++] = (char)(0x80 | ((code >> 6) & 0x3F)); u8[un++] = (char)(0x80 | (code & 0x3F)); }
                gb_put(&b, u8, un);
                break;
            }
            default: free(b.p); g_error(j->it, ERR_JSON_PARSE, "bad escape");
            }
        } else {
            if (c < 0x20) { free(b.p); g_error(j->it, ERR_JSON_PARSE, "control character in string"); }
            gb_ch(&b, (char)c);
            j->p++;
        }
    }
    if (*j->p != '"') { free(b.p); g_error(j->it, ERR_JSON_PARSE, "unterminated string"); }
    j->p++;
    return v_str(gb_done(&b));
}

static Value jp_value(JP *j) {
    jp_ws(j);
    char c = *j->p;
    if ((c == '{' || c == '[') && j->depth >= JSON_MAX_DEPTH)   /* "[[[[…" 가 C 스택을 다 쓰기 전에 */
        g_error(j->it, ERR_JSON_PARSE, "nesting too deep");
    if (c == '{') {
        j->p++;
        j->depth++;
        Dict *d = dict_new();
        jp_ws(j);
        if (*j->p == '}') { j->p++; j->depth--; return v_dict(d); }
        for (;;) {
            jp_ws(j);
            if (*j->p != '"') g_error(j->it, ERR_JSON_PARSE, "expected string key");
            Value k = jp_string(j);
            jp_ws(j);
            if (*j->p != ':') g_error(j->it, ERR_JSON_PARSE, "expected ':'");
            j->p++;
            Value v = jp_value(j);
            dict_set(d, k, v);
            jp_ws(j);
            if (*j->p == ',') { j->p++; continue; }
            if (*j->p == '}') { j->p++; j->depth--; return v_dict(d); }
            g_error(j->it, ERR_JSON_PARSE, "expected ',' or '}'");
        }
    }
    if (c == '[') {
        j->p++;
        j->depth++;
        List *l = list_new(8);
        jp_ws(j);
        if (*j->p == ']') { j->p++; j->depth--; return v_list(l); }
        for (;;) {
            list_push(l, jp_value(j));
            jp_ws(j);
            if (*j->p == ',') { j->p++; continue; }
            if (*j->p == ']') { j->p++; j->depth--; return v_list(l); }
            g_error(j->it, ERR_JSON_PARSE, "expected ',' or ']'");
        }
    }
    if (c == '"') return jp_string(j);
    if (!strncmp(j->p, "true", 4)) { j->p += 4; return v_bool(1); }
    if (!strncmp(j->p, "false", 5)) { j->p += 5; return v_bool(0); }
    if (!strncmp(j->p, "null", 4)) { j->p += 4; return v_nil(); }
    if (!strncmp(j->p, "NaN", 3)) { j->p += 3; return v_float(NAN); }
    if (!strncmp(j->p, "Infinity", 8)) { j->p += 8; return v_float(INFINITY); }
    if (!strncmp(j->p, "-Infinity", 9)) { j->p += 9; return v_float(-INFINITY); }
    if (c == '-' || (c >= '0' && c <= '9')) {
        /* JSON 수 문법 그대로: -?(0|[1-9]숫자*)(.숫자+)?([eE][+-]?숫자+)? — 맞는 데까지만 읽는다.
         * 예전엔 "01"·"1." 을 받았고, 64자 넘는 수는 잘라 읽었고, 큰 정수는 끝값으로 붙였다. */
        const char *start = j->p, *q = j->p;
        int isfloat = 0;
        if (*q == '-') q++;
        if (*q == '0') q++;
        else if (*q >= '1' && *q <= '9') { while (*q >= '0' && *q <= '9') q++; }
        else g_error(j->it, ERR_JSON_PARSE, "bad number");
        if (*q == '.' && q[1] >= '0' && q[1] <= '9') {
            isfloat = 1; q++;
            while (*q >= '0' && *q <= '9') q++;
        }
        if (*q == 'e' || *q == 'E') {
            const char *x = q + 1;
            if (*x == '+' || *x == '-') x++;
            if (*x >= '0' && *x <= '9') {
                isfloat = 1;
                while (*x >= '0' && *x <= '9') x++;
                q = x;
            }
        }
        j->p = q;
        size_t tl = (size_t)(q - start);
        char *tmp = xmalloc(tl + 1);
        memcpy(tmp, start, tl); tmp[tl] = 0;
        if (isfloat) { double f = strtod(tmp, NULL); free(tmp); return v_float(f); }
        errno = 0;
        long long r = strtoll(tmp, NULL, 10);
        int range = errno == ERANGE;
        double approx = range && j->bigfloat ? strtod(tmp, NULL) : 0;
        free(tmp);
        if (range && j->bigfloat) return v_float(approx);
        if (range) g_error(j->it, FMT_CALL_ERR, BUILTIN_NAMES[B_JEISEUNPASING], ERR_INT_OVERFLOW);
        return v_int(r);
    }
    g_error(j->it, ERR_JSON_PARSE, "unexpected character");
}

static Value b_json_loads(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_JEISEUNPASING];
    Str *s = need_str(it, need_arg(it, args, n, 0, fn), fn);
    JP j = { s->data, it, 0, 0 };
    Value v = jp_value(&j);
    jp_ws(&j);
    if (*j.p) g_error(it, ERR_JSON_PARSE, "trailing data");
    return v;
}

/* ---------------------------------------------------------------- AI */
/* AI 호출은 curl 프로그램에 맡긴다 — TLS·인증서·프록시를 직접 다루지 않으려고(이 바이너리는 libc·libm 만 쓴다).
 * 예전엔 키가 있어도 부르지 않고 늘 안내문만 돌려줬다.
 *   · 셸을 거치지 않고 fork + exec 한다.
 *   · 인증 키는 명령줄(ps 로 보인다)이 아니라 파이프로 넘기는 설정(-K)에 싣는다.
 *   · 물음은 표준입력으로 보낸다 — 길이 제한이 없고 디스크에 남지 않는다. */
typedef struct { int code; GB out, err; } CurlRes;     /* code: curl 종료코드(127 = curl 없음), -1 = 못 띄움 */

static int pipe_write(int fd, const char *p, size_t n) {
    while (n) {
        ssize_t k = write(fd, p, n);
        if (k < 0) { if (errno == EINTR) continue; return 0; }
        p += k; n -= (size_t)k;
    }
    return 1;
}

static void pipe_read(int fd, GB *b) {
    char buf[8192];
    for (;;) {
        ssize_t k = read(fd, buf, sizeof buf);
        if (k < 0 && errno == EINTR) continue;
        if (k <= 0) return;
        if (b->n + (size_t)k <= SEQ_MAX_LEN) gb_put(b, buf, (size_t)k);
    }
}

/* curl 설정 한 줄: 이름 = "앞글값". 값(주소·키)은 부르는 쪽이 보이는 ASCII 만 남겼다 —
 * 따옴표 안에서 특별한 것은 " 와 \ 뿐이다 */
static void conf_line(GB *b, const char *name, const char *pre, const char *val) {
    gb_cz(b, name); gb_cz(b, " = \""); gb_cz(b, pre);
    for (const char *p = val; *p; p++) {
        if (*p == '"' || *p == '\\') gb_ch(b, '\\');
        gb_ch(b, *p);
    }
    gb_cz(b, "\"\n");
}

/* auth: 키 앞에 붙는 머리글("x-api-key: " 등) · extra: 더 보낼 머리글(없으면 NULL) */
static void curl_post(const char *url, const char *auth, const char *key, const char *extra,
                      const char *body, size_t blen, CurlRes *r) {
    gb_init(&r->out); gb_init(&r->err);
    r->code = -1;
    GB conf; gb_init(&conf);
    conf_line(&conf, "url", "", url);
    conf_line(&conf, "header", auth, key);
    if (extra) conf_line(&conf, "header", "", extra);
    int fds[4][2];                                      /* 0 본문 · 1 응답 · 2 오류 · 3 설정 */
    int made = 0;
    while (made < 4 && pipe(fds[made]) == 0) made++;
    /* 부모 쪽 끝이 (표준 입출력이 닫힌 채 실행돼) 0~9 에 오면 아래 dup2 와 겹친다 — 높은 번호로 옮긴다 */
    int ok = made == 4;
    for (int i = 0; ok && i < 4; i++)
        for (int e = 0; e < 2; e++) {
            int hi = fcntl(fds[i][e], F_DUPFD_CLOEXEC, 10);
            if (hi < 0) { ok = 0; break; }
            close(fds[i][e]); fds[i][e] = hi;
        }
    fflush(NULL);
    void (*oldpipe)(int) = signal(SIGPIPE, SIG_IGN);    /* curl 이 먼저 끝나도 쓰다가 죽지 않게 */
    pid_t pid = ok ? fork() : -1;
    if (pid == 0) {
        signal(SIGPIPE, SIG_DFL);
        if (dup2(fds[0][0], 0) < 0 || dup2(fds[1][1], 1) < 0 || dup2(fds[2][1], 2) < 0 || dup2(fds[3][0], 3) < 0) _exit(126);
        for (int i = 4; i < 256; i++) close(i);     /* 서버의 듣는 소켓·열린 파일을 curl 이 붙들지 않게 */
        /* -q: 사용자의 .curlrc 를 안 읽는다 · speed: 10분 동안 한 바이트도 안 오면 끝낸다 — 긴 답은 다 쓸
         * 때까지 아무것도 안 오므로 짧게 잡으면 멀쩡한 답을 끊는다(공식 SDK 도 10분) */
        execlp("curl", "curl", "-q", "-K", "/dev/fd/3", "-g", "-sS", "--proto", "=http,https",
               "--connect-timeout", "30", "--speed-limit", "1", "--speed-time", "600",
               "-H", "Content-Type: application/json", "-H", "Expect:",
               "--data-binary", "@-", "-w", "\n%{http_code}", (char *)NULL);
        _exit(127);
    }
    if (pid > 0) {
        close(fds[0][0]); close(fds[1][1]); close(fds[2][1]); close(fds[3][0]);
        pipe_write(fds[3][1], conf.p, conf.n); close(fds[3][1]);
        pipe_write(fds[0][1], body, blen); close(fds[0][1]);
        pipe_read(fds[1][0], &r->out); close(fds[1][0]);
        pipe_read(fds[2][0], &r->err); close(fds[2][0]);
        int st = -1;
        while (waitpid(pid, &st, 0) < 0) if (errno != EINTR) { st = -1; break; }
        r->code = st != -1 && WIFEXITED(st) ? WEXITSTATUS(st) : -1;
    } else for (int i = 0; i < made; i++) { close(fds[i][0]); close(fds[i][1]); }
    signal(SIGPIPE, oldpipe);
    memset(conf.p, 0, conf.n);
    free(conf.p);
}

/* 응답 JSON — 못 읽으면 없음(참조 구현의 data = None). 오류를 던지지 않는다 */
static Value json_try(Interp *it, const char *text) {
    Handler h;
    h.prev = it->top; it->top = &h;
    int line = it->cur_line;
    volatile Value v = v_nil();
    int code = _setjmp(h.jb);
    if (code == 0) {
        JP j = { text, it, 0, 1 };
        Value got = jp_value(&j);
        jp_ws(&j);
        if (!*j.p) v = got;
    } else {
        it->cur_line = line;
        if (code == GS_ERR) { free(it->err); it->err = NULL; }
    }
    it->top = h.prev;
    return v;
}

static Value dict_at(Value d, const char *key) {
    Value out = v_nil();
    if (d.tag == VT_DICT && dict_get(d.as.d, v_str(str_from(key)), &out)) return out;
    return v_nil();
}

/* 앞뒤 공백을 뗀 환경변수(malloc) — 없거나 비었으면 NULL */
static char *env_trim(const char *name) {
    const char *s = getenv(name);
    if (!s) return NULL;
    while (*s && strchr(" \t\r\n\v\f", *s)) s++;
    size_t n = strlen(s);
    while (n && strchr(" \t\r\n\v\f", s[n - 1])) n--;
    return n ? strndup(s, n) : NULL;
}

static int visible_ascii(const char *s) {
    for (; *s; s++) if (*s < '!' || *s > '~') return 0;
    return 1;
}

/* AI 회사마다 다른 것 — 중간 업체를 거치지 않고 그 회사 서버를 바로 부른다(참조 구현의 _AI회사들 과 같은 값).
 * url_env 는 회사들의 공식 SDK 가 쓰는 이름과 뜻 그대로다: 같은 형식의 다른 서버로 보낼 때 쓴다(키도 그리 간다). */
enum { AI_ANTHROPIC, AI_OPENAI, AI_COUNT };
static const struct { const char *key_env, *url_env, *base, *path, *model; } AI_CO[AI_COUNT] = {
    { "ANTHROPIC_API_KEY", "ANTHROPIC_BASE_URL", "https://api.anthropic.com", "/v1/messages", "claude-opus-5-6" },
    { "OPENAI_API_KEY", "OPENAI_BASE_URL", "https://api.openai.com/v1", "/chat/completions", "gpt-6-luna" },
};
#define AI_DEFAULT AI_ANTHROPIC         /* 모델을 안 정했고 키가 둘 다 있거나 둘 다 없을 때 */
#define AI_MAX_TOKENS "16000"           /* Anthropic 은 답 길이의 상한을 꼭 보내야 한다 */

/* 모델 이름 → 회사. 이름을 안 정했으면(NULL) 키가 있는 회사 */
static int ai_company(Str *model) {
    if (model) return strncmp(model->data, "claude", 6) ? AI_OPENAI : AI_ANTHROPIC;
    for (int k = 0; k < AI_COUNT; k++) {
        int c = (AI_DEFAULT + k) % AI_COUNT;
        char *key = env_trim(AI_CO[c].key_env);
        if (key) { free(key); return c; }
    }
    return AI_DEFAULT;
}

/* 없음·빈 문자열은 '안 정함'(NULL) */
static Str *model_name(Value v) {
    if (v.tag == VT_NIL || (v.tag == VT_STR && !v.as.s->len)) return NULL;
    return v_stringify(v);
}

static Value b_model(Interp *it, Value *args, int n) {
    if (n > 0) it->ai_model = model_name(args[0]);
    return v_str(it->ai_model ? it->ai_model : str_from(AI_CO[ai_company(NULL)].model));
}

/* 키가 없을 때의 안내문. keys: 있어야 하는 환경변수 이름 */
static Str *ai_stub(Str *content, const char *keys) {
    Str *cut = str_sub_cp(content, 0, 30);
    size_t need = strlen(STR_AI_NO_KEY) + strlen(keys) + cut->len + 8;
    char *buf = xmalloc(need);
    snprintf(buf, need, STR_AI_NO_KEY, keys, cut->data);
    return str_own(buf, strlen(buf));
}

static Value list_first(Value l) { return l.tag == VT_LIST && l.as.l->n ? l.as.l->items[0] : v_nil(); }

static int str_is(Value v, const char *s) { return v.tag == VT_STR && !strcmp(v.as.s->data, s); }

/* "앞글 — 뒷글" 꼴의 AI 오류를 던진다 */
static void ai_fail(Interp *it, const char *a, const char *sep, const char *b, const char *end) __attribute__((noreturn));
static void ai_fail(Interp *it, const char *a, const char *sep, const char *b, const char *end) {
    GB m; gb_init(&m);
    gb_cz(&m, a);
    if (b) { gb_cz(&m, sep); gb_cz(&m, b); gb_cz(&m, end); }
    g_error(it, ERR_AI, gb_done(&m)->data);
}

/* system 이 NULL 이면 사용자 물음만 보낸다. model 은 넘겨받은 값(NULL·없음이면 모델() 로 정한 것, 그것도 없으면 기본) */
static Value ai_call(Interp *it, Str *system, Str *user, Value *model) {
    Str *name = model ? model_name(*model) : NULL;
    if (!name) name = it->ai_model;
    int co = ai_company(name), claude = co == AI_ANTHROPIC;
    char note[128];
    char *key = env_trim(AI_CO[co].key_env);
    if (!key) {                                 /* 키 없으면 안내 stub(오프라인에서도 안전) */
        if (name) snprintf(note, sizeof note, "%s", AI_CO[co].key_env);
        else snprintf(note, sizeof note, "%s%s%s", AI_CO[0].key_env, STR_AI_OR, AI_CO[1].key_env);
        return v_str(ai_stub(user, note));
    }
    char *base = env_trim(AI_CO[co].url_env);
    const char *from = base ? base : AI_CO[co].base;
    size_t bl = strlen(from), pl = strlen(AI_CO[co].path);
    while (bl && from[bl - 1] == '/') bl--;
    char *url = xmalloc(bl + pl + 1);
    memcpy(url, from, bl); memcpy(url + bl, AI_CO[co].path, pl + 1);
    free(base);
    int badkey = !visible_ascii(key);
    if (badkey || (strncmp(url, "http://", 7) && strncmp(url, "https://", 8)) || !visible_ascii(url)) {
        free(key); free(url);
        snprintf(note, sizeof note, badkey ? FMT_AI_BAD_KEY : FMT_AI_BAD_URL, badkey ? AI_CO[co].key_env : AI_CO[co].url_env);
        g_error(it, ERR_AI, note);
    }

    int sys = system && system->len;
    GB b; gb_init(&b);
    gb_cz(&b, "{\"model\": "); json_str(&b, name ? name : str_from(AI_CO[co].model));
    if (claude) {
        gb_cz(&b, ", \"max_tokens\": " AI_MAX_TOKENS);
        if (sys) { gb_cz(&b, ", \"system\": "); json_str(&b, system); }
    }
    gb_cz(&b, ", \"messages\": [");
    if (!claude && sys) { gb_cz(&b, "{\"role\": \"system\", \"content\": "); json_str(&b, system); gb_cz(&b, "}, "); }
    gb_cz(&b, "{\"role\": \"user\", \"content\": "); json_str(&b, user); gb_cz(&b, "}]}");

    CurlRes r;
    curl_post(url, claude ? "x-api-key: " : "Authorization: Bearer ", key,
              claude ? "anthropic-version: 2026-10-21" : NULL, b.p, b.n, &r);
    free(b.p); free(key); free(url);
    /* 아래는 전부 GC 문자열로 옮긴 뒤 던진다 — 오류로 빠져나가도 새지 않게 */
    Str *out = gb_done(&r.out), *err = gb_done(&r.err);
    if (r.code == 127) g_error(it, ERR_AI, STR_AI_NO_CURL);
    if (r.code != 0) {
        char *m = err->data;                    /* "curl: (6) Could not resolve host: …" 에서 앞을 뗀다 */
        if (!strncmp(m, "curl: (", 7)) { char *p = strstr(m, ") "); if (p) m = p + 2; }
        m[strcspn(m, "\r\n")] = 0;
        g_error(it, ERR_AI, *m ? m : "curl");
    }
    char *nl = strrchr(out->data, '\n');        /* -w 가 맨 끝에 붙인 "\n상태코드" */
    int status = nl ? atoi(nl + 1) : 0;
    if (nl) *nl = 0;
    Value data = json_try(it, out->data);
    Value e = dict_at(data, "error");           /* {"error": {"message": …}} 또는 {"error": "…"} */
    if (e.tag == VT_DICT) e = dict_at(e, "message");
    const char *msg = e.tag == VT_STR && e.as.s->len ? e.as.s->data : NULL;
    if (status < 200 || status >= 300) {
        snprintf(note, sizeof note, "HTTP %d", status);
        ai_fail(it, note, " \xE2\x80\x94 ", msg, "");
    }
    if (msg) g_error(it, ERR_AI, msg);          /* 200 으로 오는 오류도 있다 */

    Value ans = v_nil(), why;
    if (claude) {                               /* content 는 조각들의 목록 — 생각(thinking) 조각은 빼고 글만 잇는다 */
        Value parts = dict_at(data, "content");
        why = dict_at(data, "stop_reason");
        if (parts.tag == VT_LIST) {
            GB t; gb_init(&t);
            for (long i = 0; i < parts.as.l->n; i++) {
                Value p = parts.as.l->items[i], text = dict_at(p, "text");
                if (str_is(dict_at(p, "type"), "text") && text.tag == VT_STR) gb_str(&t, text.as.s);
            }
            ans = v_str(gb_done(&t));
        }
    } else {
        Value first = list_first(dict_at(data, "choices"));
        ans = dict_at(dict_at(first, "message"), "content");
        why = dict_at(first, "finish_reason");
    }
    if (str_is(why, "refusal")) g_error(it, ERR_AI, STR_AI_REFUSED);
    /* 빈 답은 제대로 끝났을 때만 답이다(뽑을 값이 없는 추출 등) — 길이 한도에 걸려 빈 것은 오류 */
    int fine = why.tag == VT_NIL || str_is(why, "end_turn") || str_is(why, "stop") || str_is(why, "stop_sequence");
    if (ans.tag != VT_STR || (!ans.as.s->len && !fine))
        ai_fail(it, STR_AI_NO_ANSWER, " (", why.tag == VT_STR && why.as.s->len ? why.as.s->data : NULL, ")");
    return ans;
}

static Str *arg_text(Value *args, int n, int i, const char *def) {
    return i < n ? v_stringify(args[i]) : str_from(def);
}

static Value b_ai_q(Interp *it, Value *args, int n) {
    return ai_call(it, NULL, arg_text(args, n, 0, ""), n > 1 ? &args[1] : NULL);
}

static Value b_ai_sq(Interp *it, Value *args, int n) {
    Str *sys = arg_text(args, n, 0, ""), *user = arg_text(args, n, 1, "");
    return ai_call(it, sys, user, n > 2 ? &args[2] : NULL);
}

static Value b_ai_classify(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_BUNRYU];
    Str *text = arg_text(args, n, 0, "");
    List *choices = n > 1 ? need_seq(it, args[1], fn) : list_new(0);
    GB user; gb_init(&user);
    gb_cz(&user, STR_TEKST); gb_str(&user, text);
    gb_ch(&user, '\n'); gb_cz(&user, STR_BOGI);
    for (long i = 0; i < choices->n; i++) {
        if (i) gb_cz(&user, ", ");
        gb_str(&user, v_stringify(choices->items[i]));
    }
    gc_keep_alive(choices);
    return ai_call(it, str_from(STR_AI_SYS_CLASSIFY), gb_done(&user), n > 2 ? &args[2] : NULL);
}

static Value b_ai_summary(Interp *it, Value *args, int n) {
    Str *text = arg_text(args, n, 0, "");
    Str *sys = str_concat3(str_from(STR_AI_SYS_SUM_A), arg_text(args, n, 1, "3"), str_from(STR_AI_SYS_SUM_B));
    return ai_call(it, sys, text, n > 2 ? &args[2] : NULL);
}

static Value b_ai_translate(Interp *it, Value *args, int n) {
    Str *text = arg_text(args, n, 0, "");
    Str *sys = str_concat3(str_from(STR_AI_SYS_TR_A), arg_text(args, n, 1, STR_AI_DEF_LANG), str_from(STR_AI_SYS_TR_B));
    return ai_call(it, sys, text, n > 2 ? &args[2] : NULL);
}

static Value b_ai_extract(Interp *it, Value *args, int n) {
    Str *text = arg_text(args, n, 0, "");
    Str *instr = arg_text(args, n, 1, STR_AI_DEF_EXTRACT);      /* 예전엔 지시를 안 주면 빈칸을 보냈다 */
    GB user; gb_init(&user);
    gb_cz(&user, STR_YOCHEONG); gb_str(&user, instr);
    gb_ch(&user, '\n'); gb_cz(&user, STR_TEKST); gb_str(&user, text);
    return ai_call(it, str_from(STR_AI_SYS_EXTRACT), gb_done(&user), n > 2 ? &args[2] : NULL);
}

/* ---------------------------------------------------------------- html */
static Str *html_escape(Value v) {
    if (v.tag == VT_STR && (v.as.s->flags & 1)) return v.as.s;
    Str *s = v_stringify(v);
    GB b; gb_init(&b);
    for (uint32_t i = 0; i < s->len; i++) {
        char c = s->data[i];
        switch (c) {
        case '&': gb_cz(&b, "&amp;"); break;
        case '<': gb_cz(&b, "&lt;"); break;
        case '>': gb_cz(&b, "&gt;"); break;
        case '"': gb_cz(&b, "&quot;"); break;
        case '\'': gb_cz(&b, "&#39;"); break;
        default: gb_ch(&b, c);
        }
    }
    return gb_done(&b);
}

static Str *html_flag(Str *s) { s->flags |= 1; return s; }

static const char *DOC_STYLE =
    "body{font-family:sans-serif;max-width:40em;margin:2em auto;padding:0 1em;line-height:1.6}"
    "input,button{font:inherit;padding:.3em .6em;margin:.2em 0}"
    "button{cursor:pointer}ul{padding-left:1.2em}";

static Value b_document(Interp *it, Value *args, int n) {
    (void)it;
    GB b; gb_init(&b);
    gb_cz(&b, "<!DOCTYPE html><html lang=\"ko\"><head><meta charset=\"utf-8\">"
              "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">"
              "<title>");
    gb_str(&b, html_escape(n > 0 ? args[0] : v_str(str_from(""))));
    gb_cz(&b, "</title><style>");
    gb_cz(&b, DOC_STYLE);
    gb_cz(&b, "</style></head><body>\n");
    for (int i = 1; i < n; i++) {
        if (i > 1) gb_ch(&b, '\n');
        gb_str(&b, html_escape(args[i]));
    }
    gb_cz(&b, "\n</body></html>");
    return v_str(html_flag(gb_done(&b)));
}

static Value b_para(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_GEUL];
    Str *text = html_escape(n > 0 ? args[0] : v_str(str_from("")));
    int64_t size = n > 1 ? to_int64(it, args[1], fn) : 0;
    GB b; gb_init(&b);
    char tag = 'p';
    char open[8], close[8];
    if (size >= 1 && size <= 3) {
        snprintf(open, sizeof open, "<h%lld>", (long long)size);
        snprintf(close, sizeof close, "</h%lld>", (long long)size);
    } else {
        snprintf(open, sizeof open, "<%c>", tag);
        snprintf(close, sizeof close, "</%c>", tag);
    }
    gb_cz(&b, open); gb_str(&b, text); gb_cz(&b, close);
    return v_str(html_flag(gb_done(&b)));
}

static Value b_listtag(Interp *it, Value *args, int n) {
    Value items = n > 0 ? args[0] : v_list(list_new(0));
    if (items.tag != VT_LIST) G_ERR0(it, ERR_LISTARG);
    GB b; gb_init(&b);
    gb_cz(&b, "<ul>");
    for (long i = 0; i < items.as.l->n; i++) {
        gb_cz(&b, "<li>");
        gb_str(&b, html_escape(items.as.l->items[i]));
        gb_cz(&b, "</li>");
    }
    gb_cz(&b, "</ul>");
    return v_str(html_flag(gb_done(&b)));
}

static Value b_link(Interp *it, Value *args, int n) {
    (void)it;
    Str *href = html_escape(n > 0 ? args[0] : v_str(str_from("")));
    Str *text = html_escape(n > 1 ? args[1] : (n > 0 ? args[0] : v_str(str_from(""))));
    GB b; gb_init(&b);
    gb_cz(&b, "<a href=\""); gb_str(&b, href); gb_cz(&b, "\">"); gb_str(&b, text); gb_cz(&b, "</a>");
    return v_str(html_flag(gb_done(&b)));
}

static Value b_form(Interp *it, Value *args, int n) {
    (void)it;
    Str *action = html_escape(n > 0 ? args[0] : v_str(str_from("")));
    Value fields = n > 1 ? args[1] : v_list(list_new(0));
    if (fields.tag != VT_LIST) G_ERR0(it, ERR_FORMARG);
    Str *btn = html_escape(n > 2 ? args[2] : v_str(str_from(STR_BONAEGI)));
    GB b; gb_init(&b);
    gb_cz(&b, "<form action=\""); gb_str(&b, action); gb_cz(&b, "\" method=\"get\">");
    for (long i = 0; i < fields.as.l->n; i++) {
        Str *f = html_escape(fields.as.l->items[i]);
        gb_cz(&b, "<label>"); gb_str(&b, f); gb_cz(&b, " <input name=\""); gb_str(&b, f); gb_cz(&b, "\"></label><br>");
    }
    gb_cz(&b, "<button>"); gb_str(&b, btn); gb_cz(&b, "</button></form>");
    return v_str(html_flag(gb_done(&b)));
}

/* ================================================================ db, store, server
 *
 * The python reference builds 자료열기 / 저장소 / 서버 on sqlite3 and http.server.
 * Linking libsqlite3 would add an external dependency (the rule here is the C
 * standard library plus what is already used), so this section carries a small
 * table engine and a POSIX socket HTTP server instead.  Two consequences, both
 * deliberate:
 *   - files on disk use our own text format, not the SQLite format.  A file the
 *     python side wrote is refused with a clear message, never misread.
 *   - 실행/질의 take the SQL the language's own examples and tests use: CREATE
 *     TABLE / INSERT / SELECT / UPDATE / DELETE / DROP with WHERE, ORDER BY,
 *     LIMIT and ? bindings.  Anything outside that fails loudly as unsupported
 *     instead of guessing.
 *
 * Table cells are plain malloc memory, never Value: the collector traces the C
 * stack and the env chain only, so a Value parked in a malloc'd struct would be
 * swept while the table still pointed at it.
 *
 * The korean strings below sit here instead of tables.h because tables.h is
 * generated by tools/gen_tables.py, which is not ours to change.  Every one was
 * taken byte for byte from the python interpreter source with the generator's
 * own escaping rule.
 */
#define SRV_BANNER            "\xEA\xB0\x80\xEB\x82\x98\xEB\x8B\xA4 \xEC\x84\x9C\xEB\xB2\x84: http://localhost:" /* 가나다 서버: http://localhost: */
#define SRV_404               "404 \xEC\x97\x86\xEB\x8A\x94 \xEA\xB2\xBD\xEB\xA1\x9C: " /* 404 없는 경로:  */
#define SRV_500               "500 \xEC\x84\x9C\xEB\xB2\x84 \xEC\x98\xA4\xEB\xA5\x98: " /* 500 서버 오류:  */
#define ERR_SRV_ROUTES        "\xEC\x84\x9C\xEB\xB2\x84: \xEB\x9D\xBC\xEC\x9A\xB0\xED\x8A\xB8\xEB\x8A\x94 {\xEA\xB2\xBD\xEB\xA1\x9C:\xED\x95\xA8\xEC\x88\x98} \xEC\x82\xAC\xEC\xA0\x84\xEC\x9D\xB4\xEC\x96\xB4\xEC\x95\xBC \xED\x95\xA9\xEB\x8B\x88\xEB\x8B\xA4" /* 서버: 라우트는 {경로:함수} 사전이어야 합니다 */
#define ERR_DB_HANDLE         "%s: \xEC\xB2\xAB \xEC\x9D\xB8\xEC\x9E\x90\xEB\x8A\x94 \xEC\x9E\x90\xEB\xA3\x8C\xEC\x97\xB4\xEA\xB8\xB0() \xEA\xB0\x80 \xEB\x8F\x8C\xEB\xA0\xA4\xEC\xA4\x80 \xED\x95\xB8\xEB\x93\xA4\xEC\x9D\xB4\xEC\x96\xB4\xEC\x95\xBC \xED\x95\xA9\xEB\x8B\x88\xEB\x8B\xA4" /* %s: 첫 인자는 자료열기() 가 돌려준 핸들이어야 합니다 */
#define ERR_DB_BINDLIST       "%s: \xEC\x9D\xB8\xEC\x9E\x90\xEB\xAA\xA9\xEB\xA1\x9D\xEC\x9D\x80 \xEB\xAA\xA9\xEB\xA1\x9D\xEC\x9D\xB4\xEC\x96\xB4\xEC\x95\xBC \xED\x95\xA9\xEB\x8B\x88\xEB\x8B\xA4 \xE2\x80\x94 SQL \xEC\x9D\x98 ? \xEC\x9E\x90\xEB\xA6\xAC\xEC\x97\x90 \xEC\x88\x9C\xEC\x84\x9C\xEB\x8C\x80\xEB\xA1\x9C \xEB\x93\xA4\xEC\x96\xB4\xEA\xB0\x91\xEB\x8B\x88\xEB\x8B\xA4" /* %s: 인자목록은 목록이어야 합니다 — SQL 의 ? 자리에 순서대로 들어갑니다 */
#define ERR_DB_OPEN           "\xEC\x9E\x90\xEB\xA3\x8C\xEC\x97\xB4\xEA\xB8\xB0 \xEC\x98\xA4\xEB\xA5\x98: '%s' \xE2\x80\x94 %s" /* 자료열기 오류: '%s' — %s */
#define ERR_DB_EXEC           "\xEC\x8B\xA4\xED\x96\x89 \xEC\x98\xA4\xEB\xA5\x98: %s (\xEA\xB0\x92 \xEB\x81\xBC\xEC\x9B\x8C\xEB\x84\xA3\xEA\xB8\xB0\xEB\x8A\x94 \xEB\xAC\xB8\xEC\x9E\x90\xEC\x97\xB4 \xEC\x9E\x87\xEA\xB8\xB0 \xEB\x8C\x80\xEC\x8B\xA0 ? \xEC\x99\x80 \xEC\x9D\xB8\xEC\x9E\x90\xEB\xAA\xA9\xEB\xA1\x9D\xEC\x9D\x84 \xEC\x93\xB0\xEC\x84\xB8\xEC\x9A\x94)" /* 실행 오류: %s (값 끼워넣기는 문자열 잇기 대신 ? 와 인자목록을 쓰세요) */
#define ERR_DB_QUERY          "\xEC\xA7\x88\xEC\x9D\x98 \xEC\x98\xA4\xEB\xA5\x98: %s (\xEA\xB0\x92 \xEB\x81\xBC\xEC\x9B\x8C\xEB\x84\xA3\xEA\xB8\xB0\xEB\x8A\x94 \xEB\xAC\xB8\xEC\x9E\x90\xEC\x97\xB4 \xEC\x9E\x87\xEA\xB8\xB0 \xEB\x8C\x80\xEC\x8B\xA0 ? \xEC\x99\x80 \xEC\x9D\xB8\xEC\x9E\x90\xEB\xAA\xA9\xEB\xA1\x9D\xEC\x9D\x84 \xEC\x93\xB0\xEC\x84\xB8\xEC\x9A\x94)" /* 질의 오류: %s (값 끼워넣기는 문자열 잇기 대신 ? 와 인자목록을 쓰세요) */
#define ERR_STORE_HANDLE      "%s: \xEC\xB2\xAB \xEC\x9D\xB8\xEC\x9E\x90\xEB\x8A\x94 \xEC\xA0\x80\xEC\x9E\xA5\xEC\x86\x8C() \xEA\xB0\x80 \xEB\x8F\x8C\xEB\xA0\xA4\xEC\xA4\x80 \xEC\xA0\x80\xEC\x9E\xA5\xEC\x86\x8C\xEC\x97\xAC\xEC\x95\xBC \xED\x95\xA9\xEB\x8B\x88\xEB\x8B\xA4" /* %s: 첫 인자는 저장소() 가 돌려준 저장소여야 합니다 */
#define ERR_STORE_ARGS        "\xEC\xA0\x80\xEC\x9E\xA5\xEC\x86\x8C: \xEC\xA0\x80\xEC\x9E\xA5\xEC\x86\x8C(\xEA\xB2\xBD\xEB\xA1\x9C, \xEC\x9D\xB4\xEB\xA6\x84) \xE2\x80\x94 \xED\x8C\x8C\xEC\x9D\xBC \xEA\xB2\xBD\xEB\xA1\x9C\xEC\x99\x80 \xEC\xA0\x80\xEC\x9E\xA5\xEC\x86\x8C \xEC\x9D\xB4\xEB\xA6\x84 \xEB\x91\x98 \xEB\x8B\xA4 \xED\x95\x84\xEC\x9A\x94\xED\x95\xA9\xEB\x8B\x88\xEB\x8B\xA4" /* 저장소: 저장소(경로, 이름) — 파일 경로와 저장소 이름 둘 다 필요합니다 */
#define ERR_PUT_DICT          "\xEB\x84\xA3\xEA\xB8\xB0: \xEB\x91\x90 \xEB\xB2\x88\xEC\xA7\xB8 \xEC\x9D\xB8\xEC\x9E\x90\xEB\x8A\x94 \xEC\x82\xAC\xEC\xA0\x84\xEC\x9D\xB4\xEC\x96\xB4\xEC\x95\xBC \xED\x95\xA9\xEB\x8B\x88\xEB\x8B\xA4 \xE2\x80\x94 \xEB\x84\xA3\xEA\xB8\xB0(\xEC\xA0\x80\xEC\x9E\xA5\xEC\x86\x8C, {\x22\xED\x82\xA4\x22: \xEA\xB0\x92})" /* 넣기: 두 번째 인자는 사전이어야 합니다 — 넣기(저장소, {"키": 값}) */
#define ERR_FIND_DICT         "\xEC\xB0\xBE\xEA\xB8\xB0: \xEC\xA0\x80\xEC\x9E\xA5\xEC\x86\x8C \xEA\xB2\x80\xEC\x83\x89 \xEC\xA1\xB0\xEA\xB1\xB4\xEC\x9D\x80 \xEC\x82\xAC\xEC\xA0\x84\xEC\x9D\xB4\xEC\x96\xB4\xEC\x95\xBC \xED\x95\xA9\xEB\x8B\x88\xEB\x8B\xA4 \xE2\x80\x94 \xEC\xB0\xBE\xEA\xB8\xB0(\xEC\xA0\x80\xEC\x9E\xA5\xEC\x86\x8C, {\x22\xED\x82\xA4\x22: \xEA\xB0\x92})" /* 찾기: 저장소 검색 조건은 사전이어야 합니다 — 찾기(저장소, {"키": 값}) */
#define ERR_FIX_ARGS          "\xEA\xB3\xA0\xEC\xB9\x98\xEA\xB8\xB0: \xEA\xB3\xA0\xEC\xB9\x98\xEA\xB8\xB0(\xEC\xA0\x80\xEC\x9E\xA5\xEC\x86\x8C, \xEB\xB2\x88\xED\x98\xB8, \xEC\x82\xAC\xEC\xA0\x84) \xE2\x80\x94 \xEB\xB2\x88\xED\x98\xB8\xEC\x99\x80 \xEA\xB3\xA0\xEC\xB9\xA0 \xEB\x82\xB4\xEC\x9A\xA9 \xEC\x82\xAC\xEC\xA0\x84\xEC\x9D\xB4 \xED\x95\x84\xEC\x9A\x94\xED\x95\xA9\xEB\x8B\x88\xEB\x8B\xA4" /* 고치기: 고치기(저장소, 번호, 사전) — 번호와 고칠 내용 사전이 필요합니다 */
#define ERR_DEL_ARGS          "\xEB\xB9\xBC\xEA\xB8\xB0: \xEB\xB9\xBC\xEA\xB8\xB0(\xEC\xA0\x80\xEC\x9E\xA5\xEC\x86\x8C, \xEB\xB2\x88\xED\x98\xB8) \xE2\x80\x94 \xEC\xA7\x80\xEC\x9A\xB8 \xEA\xB8\xB0\xEB\xA1\x9D\xEC\x9D\x98 \xEB\xB2\x88\xED\x98\xB8\xEA\xB0\x80 \xED\x95\x84\xEC\x9A\x94\xED\x95\xA9\xEB\x8B\x88\xEB\x8B\xA4" /* 빼기: 빼기(저장소, 번호) — 지울 기록의 번호가 필요합니다 */
#define ERR_TX_HANDLE         "\xEA\xB1\xB0\xEB\x9E\x98: \xEC\xB2\xAB \xEC\x9D\xB8\xEC\x9E\x90\xEB\x8A\x94 \xEC\x9E\x90\xEB\xA3\x8C\xEC\x97\xB4\xEA\xB8\xB0() \xED\x95\xB8\xEB\x93\xA4\xEC\x9D\xB4\xEB\x82\x98 \xEC\xA0\x80\xEC\x9E\xA5\xEC\x86\x8C() \xEC\x97\xAC\xEC\x95\xBC \xED\x95\xA9\xEB\x8B\x88\xEB\x8B\xA4" /* 거래: 첫 인자는 자료열기() 핸들이나 저장소() 여야 합니다 */
#define STR_BEONHO            "\xEB\xB2\x88\xED\x98\xB8" /* 번호 */
#define STR_JARYO_COL         "\xEC\x9E\x90\xEB\xA3\x8C" /* 자료 */
#define STR_REQ_METHOD        "\xEB\xA9\x94\xEC\x84\x9C\xEB\x93\x9C" /* 메서드 */
#define STR_REQ_PATH          "\xEA\xB2\xBD\xEB\xA1\x9C" /* 경로 */
#define STR_REQ_QUERY         "\xEC\xA7\x88\xEC\x9D\x98" /* 질의 */
#define STR_REQ_BODY          "\xEB\xB3\xB8\xEB\xAC\xB8" /* 본문 */
#define STR_REQ_COOKIE        "\xEC\xBF\xA0\xED\x82\xA4" /* 쿠키 */
#define STR_RES_STATUS        "\xEC\x83\x81\xED\x83\x9C" /* 상태 */
#define STR_RES_HEADERS       "\xED\x97\xA4\xEB\x8D\x94" /* 헤더 */
#define STR_RES_SETCOOKIE     "\xEC\xBF\xA0\xED\x82\xA4\xEC\x84\xA4\xEC\xA0\x95" /* 쿠키설정 */
#define STR_COOKIE_VAL        "\xEA\xB0\x92" /* 값 */
#define STR_COOKIE_MAXAGE     "\xEB\xA7\x8C\xEB\xA3\x8C" /* 만료 */

/* handle marker keys: a source string cannot hold a \x01, so a program can
 * neither forge a handle nor collide with one */
#define HK_DB    "\x01" "db"
#define HK_STORE "\x01" "store"
#define HK_TAB   "\x01" "tab"

/* ---------------------------------------------------------------- cells */
enum { CELL_NULL, CELL_INT, CELL_REAL, CELL_TEXT };
enum { AFF_NONE, AFF_TEXT, AFF_NUM, AFF_INT, AFF_REAL };

typedef struct {
    uint8_t kind;
    int64_t i;
    double f;
    char *s;                        /* CELL_TEXT: malloc'd, NUL terminated */
    uint32_t slen;
} Cell;

static Cell cell_null(void) { Cell c; memset(&c, 0, sizeof c); c.kind = CELL_NULL; return c; }
static Cell cell_int(int64_t v) { Cell c = cell_null(); c.kind = CELL_INT; c.i = v; return c; }
static Cell cell_real(double v) { Cell c = cell_null(); c.kind = CELL_REAL; c.f = v; return c; }

static Cell cell_text(const char *s, uint32_t n) {
    Cell c = cell_null();
    c.kind = CELL_TEXT; c.slen = n;
    c.s = malloc((size_t)n + 1);
    memcpy(c.s, s, n); c.s[n] = 0;
    return c;
}

static void cell_clear(Cell *c) {
    if (c->kind == CELL_TEXT) free(c->s);
    *c = cell_null();
}

static Cell cell_dup(const Cell *o) {
    return o->kind == CELL_TEXT ? cell_text(o->s, o->slen) : *o;
}

static Cell cell_from_value(Value v) {
    switch (v.tag) {
    case VT_BOOL: return cell_int(v.as.b);
    case VT_INT: return cell_int(v.as.i);
    case VT_FLOAT: return cell_real(v.as.f);
    case VT_STR: return cell_text(v.as.s->data, v.as.s->len);
    default: return cell_null();
    }
}

static Value cell_to_value(const Cell *c) {
    switch (c->kind) {
    case CELL_INT: return v_int(c->i);
    case CELL_REAL: return v_float(c->f);
    case CELL_TEXT: return v_str(str_new(c->s, c->slen));
    default: return v_nil();
    }
}

/* text -> number the sqlite way: the whole string must be a numeric literal */
static int text_as_num(const char *s, uint32_t n, int64_t *ip, double *fp, int *isint) {
    char buf[64];
    if (n == 0 || n >= sizeof buf) return 0;
    memcpy(buf, s, n); buf[n] = 0;
    char *end;
    errno = 0;
    long long iv = strtoll(buf, &end, 10);
    if (end != buf && !*end && errno != ERANGE) { *ip = (int64_t)iv; *isint = 1; return 1; }
    errno = 0;
    double dv = strtod(buf, &end);
    if (end != buf && !*end) { *fp = dv; *isint = 0; return 1; }
    return 0;
}

/* column affinity, applied on store and on comparison */
static void cell_coerce(Cell *c, int aff) {
    if (aff == AFF_TEXT) {
        if (c->kind == CELL_INT) {
            char b[32];
            snprintf(b, sizeof b, "%lld", (long long)c->i);
            *c = cell_text(b, (uint32_t)strlen(b));
        } else if (c->kind == CELL_REAL) {
            Str *r = str_float_repr(c->f);
            *c = cell_text(r->data, r->len);
        }
        return;
    }
    if (aff == AFF_INT || aff == AFF_REAL || aff == AFF_NUM) {
        if (c->kind == CELL_TEXT) {
            int64_t iv = 0; double dv = 0; int isint = 0;
            if (text_as_num(c->s, c->slen, &iv, &dv, &isint)) {
                free(c->s);
                *c = isint ? cell_int(iv) : cell_real(dv);
            }
        }
        if (aff == AFF_REAL && c->kind == CELL_INT) *c = cell_real((double)c->i);
        if ((aff == AFF_INT || aff == AFF_NUM) && c->kind == CELL_REAL
            && c->f == floor(c->f) && fabs(c->f) < 9.0e18)
            *c = cell_int((int64_t)c->f);
    }
}

static int cell_class(const Cell *c) {          /* sqlite orders null < number < text */
    return c->kind == CELL_NULL ? 0 : c->kind == CELL_TEXT ? 2 : 1;
}

static int cell_cmp(const Cell *a, const Cell *b) {
    int ca = cell_class(a), cb = cell_class(b);
    if (ca != cb) return ca < cb ? -1 : 1;
    if (ca == 0) return 0;
    if (ca == 2) {
        uint32_t n = a->slen < b->slen ? a->slen : b->slen;
        int r = n ? memcmp(a->s, b->s, n) : 0;
        if (r) return r < 0 ? -1 : 1;
        return a->slen == b->slen ? 0 : (a->slen < b->slen ? -1 : 1);
    }
    if (a->kind == CELL_INT && b->kind == CELL_INT)
        return a->i == b->i ? 0 : (a->i < b->i ? -1 : 1);
    double x = a->kind == CELL_INT ? (double)a->i : a->f;
    double y = b->kind == CELL_INT ? (double)b->i : b->f;
    return x == y ? 0 : (x < y ? -1 : 1);
}

static int cell_truth(const Cell *c) {
    switch (c->kind) {
    case CELL_INT: return c->i != 0;
    case CELL_REAL: return c->f != 0;
    case CELL_TEXT: {
        int64_t iv = 0; double dv = 0; int isint = 0;
        if (!text_as_num(c->s, c->slen, &iv, &dv, &isint)) return 0;
        return isint ? iv != 0 : dv != 0;
    }
    default: return 0;
    }
}

/* ---------------------------------------------------------------- tables */
typedef struct { char *name; uint8_t aff; uint8_t rowid_alias; } DbCol;
typedef struct { int64_t rowid; Cell *cells; } DbRow;

typedef struct {
    char *name;
    DbCol *cols; int ncols;
    DbRow *rows; long nrows, caprows;
    int64_t seq;                    /* largest rowid ever handed out */
    int autoinc;
} DbTable;

typedef struct {
    char *path;                     /* NULL: ":memory:" */
    int id;                         /* handle id, never reused while the process runs */
    DbTable **tabs; int ntabs, captabs;
    int refs;                       /* open handles pointing here */
    int tx;                         /* 거래 nesting depth */
    DbTable **snap; int nsnap;      /* rollback copy, taken when tx goes 0 -> 1 */
} Db;

static Db **g_dbs;                  /* open databases, compacted on close */
static int g_ndbs, g_capdbs, g_dbseq;

static int ascii_lower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

/* case insensitive over ascii, exact over the rest (utf-8 names have no case) */
static int name_eq(const char *a, uint32_t an, const char *b, uint32_t bn) {
    if (an != bn) return 0;
    for (uint32_t i = 0; i < an; i++)
        if (ascii_lower((unsigned char)a[i]) != ascii_lower((unsigned char)b[i])) return 0;
    return 1;
}

static int name_eqz(const char *a, uint32_t an, const char *b) {
    return name_eq(a, an, b, (uint32_t)strlen(b));
}

static DbTable *tab_find(Db *db, const char *name, uint32_t n) {
    for (int i = 0; i < db->ntabs; i++)
        if (name_eqz(name, n, db->tabs[i]->name)) return db->tabs[i];
    return NULL;
}

static DbTable *tab_alloc(const char *name, uint32_t n) {
    DbTable *t = calloc(1, sizeof *t);
    t->name = malloc((size_t)n + 1);
    memcpy(t->name, name, n); t->name[n] = 0;
    return t;
}

static void db_attach(Db *db, DbTable *t) {
    if (db->ntabs == db->captabs) {
        db->captabs = db->captabs ? db->captabs * 2 : 4;
        db->tabs = realloc(db->tabs, sizeof(DbTable *) * (size_t)db->captabs);
    }
    db->tabs[db->ntabs++] = t;
}

static DbTable *tab_new(Db *db, const char *name, uint32_t n) {
    DbTable *t = tab_alloc(name, n);
    db_attach(db, t);
    return t;
}

static void tab_add_col(DbTable *t, const char *name, uint32_t n, int aff, int rowid_alias) {
    t->cols = realloc(t->cols, sizeof(DbCol) * (size_t)(t->ncols + 1));
    DbCol *c = &t->cols[t->ncols++];
    c->name = malloc((size_t)n + 1);
    memcpy(c->name, name, n); c->name[n] = 0;
    c->aff = (uint8_t)aff;
    c->rowid_alias = (uint8_t)rowid_alias;
}

static int tab_col_index(DbTable *t, const char *name, uint32_t n) {
    for (int i = 0; i < t->ncols; i++)
        if (name_eqz(name, n, t->cols[i].name)) return i;
    return -1;
}

static int tab_rowid_col(DbTable *t) {
    for (int i = 0; i < t->ncols; i++) if (t->cols[i].rowid_alias) return i;
    return -1;
}

/* column index for a name: -1 is the implicit rowid, -2 no such column.
 * "rowid" resolves to an INTEGER PRIMARY KEY column when the table has one, so
 * that SELECT rowid reports that column's name, as sqlite does. */
static int tab_resolve_col(DbTable *t, const char *name, uint32_t n) {
    int c = tab_col_index(t, name, n);
    if (c >= 0) return c;
    if (name_eqz(name, n, "rowid") || name_eqz(name, n, "oid") || name_eqz(name, n, "_rowid_")) {
        int alias = tab_rowid_col(t);
        return alias >= 0 ? alias : -1;
    }
    return -2;
}

static void tab_free(DbTable *t) {
    for (long r = 0; r < t->nrows; r++) {
        for (int c = 0; c < t->ncols; c++) cell_clear(&t->rows[r].cells[c]);
        free(t->rows[r].cells);
    }
    free(t->rows);
    for (int c = 0; c < t->ncols; c++) free(t->cols[c].name);
    free(t->cols);
    free(t->name);
    free(t);
}

static DbTable *tab_clone(const DbTable *o) {
    DbTable *t = tab_alloc(o->name, (uint32_t)strlen(o->name));
    t->seq = o->seq; t->autoinc = o->autoinc; t->ncols = o->ncols;
    t->cols = malloc(sizeof(DbCol) * (size_t)(o->ncols ? o->ncols : 1));
    for (int c = 0; c < o->ncols; c++) {
        t->cols[c] = o->cols[c];
        t->cols[c].name = strdup(o->cols[c].name);
    }
    t->nrows = t->caprows = o->nrows;
    if (o->nrows) {
        t->rows = malloc(sizeof(DbRow) * (size_t)o->nrows);
        for (long r = 0; r < o->nrows; r++) {
            t->rows[r].rowid = o->rows[r].rowid;
            t->rows[r].cells = malloc(sizeof(Cell) * (size_t)(o->ncols ? o->ncols : 1));
            for (int c = 0; c < o->ncols; c++)
                t->rows[r].cells[c] = cell_dup(&o->rows[r].cells[c]);
        }
    }
    return t;
}

/* rows stay in rowid order, so a plain scan matches sqlite's scan order */
static DbRow *tab_insert(DbTable *t, int64_t rowid) {
    if (t->nrows == t->caprows) {
        t->caprows = t->caprows ? t->caprows * 2 : 8;
        t->rows = realloc(t->rows, sizeof(DbRow) * (size_t)t->caprows);
    }
    long at = t->nrows;
    while (at > 0 && t->rows[at - 1].rowid > rowid) at--;
    memmove(&t->rows[at + 1], &t->rows[at], sizeof(DbRow) * (size_t)(t->nrows - at));
    t->nrows++;
    t->rows[at].rowid = rowid;
    t->rows[at].cells = malloc(sizeof(Cell) * (size_t)(t->ncols ? t->ncols : 1));
    for (int c = 0; c < t->ncols; c++) t->rows[at].cells[c] = cell_null();
    if (rowid > t->seq) t->seq = rowid;
    return &t->rows[at];
}

static long tab_find_rowid(DbTable *t, int64_t rowid) {
    for (long r = 0; r < t->nrows; r++) if (t->rows[r].rowid == rowid) return r;
    return -1;
}

static void tab_remove(DbTable *t, long at) {
    for (int c = 0; c < t->ncols; c++) cell_clear(&t->rows[at].cells[c]);
    free(t->rows[at].cells);
    memmove(&t->rows[at], &t->rows[at + 1], sizeof(DbRow) * (size_t)(t->nrows - at - 1));
    t->nrows--;
}

static int64_t tab_next_rowid(DbTable *t) {
    if (t->autoinc) return t->seq + 1;
    int64_t mx = 0;
    for (long r = 0; r < t->nrows; r++) if (t->rows[r].rowid > mx) mx = t->rows[r].rowid;
    return mx + 1;
}

static void db_drop_tables(DbTable ***tabs, int *n) {
    for (int i = 0; i < *n; i++) tab_free((*tabs)[i]);
    free(*tabs);
    *tabs = NULL; *n = 0;
}

/* ---------------------------------------------------------------- on disk */
#define DB_MAGIC "GANADA-DB 1\n"

static int64_t scan_int(const char **p) {
    char *e;
    long long v = strtoll(*p, &e, 10);
    *p = e;
    return (int64_t)v;
}

static double scan_real(const char **p) {
    char *e;
    double v = strtod(*p, &e);
    *p = e;
    return v;
}

static void db_put_cell(GB *b, const Cell *c) {
    char t[64];
    switch (c->kind) {
    case CELL_INT: snprintf(t, sizeof t, " I%lld", (long long)c->i); gb_cz(b, t); break;
    case CELL_REAL: gb_cz(b, " F"); gb_str(b, str_float_repr(c->f)); break;
    case CELL_TEXT: gb_cz(b, " S"); json_bytes(b, c->s, c->slen); break;
    default: gb_cz(b, " N");
    }
}

static void db_save(Interp *it, Db *db) {
    if (!db->path || db->tx) return;
    GB b; gb_init(&b);
    gb_cz(&b, DB_MAGIC);
    char t[80];
    for (int i = 0; i < db->ntabs; i++) {
        DbTable *tb = db->tabs[i];
        gb_cz(&b, "T ");
        json_bytes(&b, tb->name, (uint32_t)strlen(tb->name));
        snprintf(t, sizeof t, " %lld %d\n", (long long)tb->seq, tb->autoinc);
        gb_cz(&b, t);
        for (int c = 0; c < tb->ncols; c++) {
            gb_cz(&b, "C ");
            json_bytes(&b, tb->cols[c].name, (uint32_t)strlen(tb->cols[c].name));
            snprintf(t, sizeof t, " %d %d\n", tb->cols[c].aff, tb->cols[c].rowid_alias);
            gb_cz(&b, t);
        }
        for (long r = 0; r < tb->nrows; r++) {
            snprintf(t, sizeof t, "R %lld", (long long)tb->rows[r].rowid);
            gb_cz(&b, t);
            for (int c = 0; c < tb->ncols; c++) db_put_cell(&b, &tb->rows[r].cells[c]);
            gb_ch(&b, '\n');
        }
    }
    FILE *f = fopen(db->path, "wb");
    if (!f) { free(b.p); g_error(it, ERR_FILE_WRITE, db->path); }
    fwrite(b.p, 1, b.n, f);
    fclose(f);
    free(b.p);
}

/* a json escaped string at *p, appended to out; advances *p */
static int db_unesc(const char **p, GB *out) {
    const char *s = *p;
    if (*s != '"') return 0;
    s++;
    while (*s && *s != '"') {
        if (*s != '\\') { gb_ch(out, *s++); continue; }
        s++;
        switch (*s) {
        case 'n': gb_ch(out, '\n'); s++; break;
        case 't': gb_ch(out, '\t'); s++; break;
        case 'r': gb_ch(out, '\r'); s++; break;
        case 'b': gb_ch(out, '\b'); s++; break;
        case 'f': gb_ch(out, '\f'); s++; break;
        case '"': gb_ch(out, '"'); s++; break;
        case '\\': gb_ch(out, '\\'); s++; break;
        case 'u': {                                  /* the writer escapes only < 0x20 */
            /* a cut off escape must not read past the terminator: each test
             * proves the next byte is still inside the text */
            if (!s[1] || !s[2] || !s[3] || !s[4]) return 0;
            char hx[5] = { s[1], s[2], s[3], s[4], 0 };
            gb_ch(out, (char)strtoul(hx, NULL, 16));
            s += 5;
            break;
        }
        default: return 0;
        }
    }
    if (*s != '"') return 0;
    *p = s + 1;
    return 1;
}

static void db_skip_sp(const char **p) { while (**p == ' ' || **p == '\t') (*p)++; }

static int db_load(Db *db, const char *text, const char **why) {
    const char *p = text;
    if (strncmp(p, DB_MAGIC, strlen(DB_MAGIC))) {
        *why = !strncmp(p, "SQLite format 3", 15)
             ? "a SQLite file from the python implementation cannot be read here"
             : "file is not a database";
        return 0;
    }
    p += strlen(DB_MAGIC);
    DbTable *cur = NULL;
    while (*p) {
        char kind = *p;
        if (kind == '\n') { p++; continue; }
        p++;
        db_skip_sp(&p);
        if (kind == 'T') {
            GB nb; gb_init(&nb);
            if (!db_unesc(&p, &nb)) { free(nb.p); *why = "file is not a database"; return 0; }
            cur = tab_new(db, nb.p, (uint32_t)nb.n);
            free(nb.p);
            db_skip_sp(&p);
            cur->seq = scan_int(&p);
            db_skip_sp(&p);
            cur->autoinc = (int)scan_int(&p);
        /* every C line comes before the table's R lines, as db_save writes them.
         * A C line after a row would leave that row's cells array short of
         * t->ncols, and every later read of it runs off the allocation. */
        } else if (kind == 'C' && cur && !cur->nrows) {
            GB nb; gb_init(&nb);
            if (!db_unesc(&p, &nb)) { free(nb.p); *why = "file is not a database"; return 0; }
            db_skip_sp(&p);
            int aff = (int)scan_int(&p);
            db_skip_sp(&p);
            int ra = (int)scan_int(&p);
            tab_add_col(cur, nb.p, (uint32_t)nb.n, aff, ra);
            free(nb.p);
        } else if (kind == 'R' && cur) {
            DbRow *row = tab_insert(cur, scan_int(&p));
            for (int c = 0; c < cur->ncols; c++) {
                db_skip_sp(&p);
                char k = *p ? *p++ : 'N';
                if (k == 'I') row->cells[c] = cell_int(scan_int(&p));
                else if (k == 'F') row->cells[c] = cell_real(scan_real(&p));
                else if (k == 'S') {
                    GB vb; gb_init(&vb);
                    if (!db_unesc(&p, &vb)) { free(vb.p); *why = "file is not a database"; return 0; }
                    row->cells[c] = cell_text(vb.p, (uint32_t)vb.n);
                    free(vb.p);
                }
            }
        } else {
            *why = "file is not a database";
            return 0;
        }
        while (*p && *p != '\n') p++;
    }
    return 1;
}

/* ---------------------------------------------------------------- handles */
static Db *db_open(Interp *it, const char *path) {
    int memory = !strcmp(path, ":memory:");
    if (!memory)
        for (int i = 0; i < g_ndbs; i++)                 /* one file, one image */
            if (g_dbs[i] && g_dbs[i]->path && !strcmp(g_dbs[i]->path, path)) {
                g_dbs[i]->refs++;
                return g_dbs[i];
            }
    Db *db = calloc(1, sizeof *db);
    db->refs = 1;
    if (!memory) {
        db->path = strdup(path);
        FILE *f = fopen(path, "rb");
        if (!f) {                                        /* sqlite creates it too */
            f = fopen(path, "ab");
            if (!f) {
                free(db->path); free(db);
                g_error(it, ERR_DB_OPEN, path, "unable to open database file");
            }
            fclose(f);
            f = fopen(path, "rb");
        }
        if (f) {
            GB b; gb_init(&b);
            char tmp[8192];
            size_t got;
            while ((got = fread(tmp, 1, sizeof tmp, f)) > 0) gb_put(&b, tmp, got);
            fclose(f);
            const char *why = "file is not a database";
            if (b.n && !db_load(db, b.p, &why)) {
                free(b.p);
                db_drop_tables(&db->tabs, &db->ntabs);
                free(db->path); free(db);
                g_error(it, ERR_DB_OPEN, path, why);
            }
            free(b.p);
        }
    }
    if (g_ndbs == g_capdbs) {
        g_capdbs = g_capdbs ? g_capdbs * 2 : 4;
        g_dbs = realloc(g_dbs, sizeof(Db *) * (size_t)g_capdbs);
    }
    db->id = ++g_dbseq;
    g_dbs[g_ndbs++] = db;
    return db;
}

static void db_close(Db *db) {
    if (--db->refs > 0) return;
    for (int i = 0; i < g_ndbs; i++)
        if (g_dbs[i] == db) {
            memmove(&g_dbs[i], &g_dbs[i + 1], sizeof(Db *) * (size_t)(g_ndbs - i - 1));
            g_ndbs--;
            break;
        }
    db_drop_tables(&db->tabs, &db->ntabs);
    db_drop_tables(&db->snap, &db->nsnap);
    free(db->path);
    free(db);
}

/* a handle only ever names a still open database: ids are not recycled, so a
 * handle left over from 자료닫기 cannot land on a later database */
static Db *db_by_id(int id) {
    for (int i = 0; i < g_ndbs; i++) if (g_dbs[i]->id == id) return g_dbs[i];
    return NULL;
}

static int handle_id(Value v, const char *key) {
    if (v.tag != VT_DICT) return 0;
    Value slot;
    if (!dict_get(v.as.d, v_str(str_from(key)), &slot)) return 0;
    return slot.tag == VT_INT ? (int)slot.as.i : 0;
}

static Db *db_of_handle(Value v) {
    int id = handle_id(v, HK_DB);
    return id ? db_by_id(id) : NULL;
}

static Db *need_db(Interp *it, Value v, const char *fn, const char *errfmt) {
    Db *db = db_of_handle(v);
    if (!db) {
        if (handle_id(v, HK_DB)) g_error(it, errfmt, "Cannot operate on a closed database.");
        g_error(it, ERR_DB_HANDLE, fn);
    }
    return db;
}

static int store_of_handle(Value v, Db **dbp, DbTable **tp) {
    Db *db = handle_id(v, HK_STORE) ? db_by_id(handle_id(v, HK_STORE)) : NULL;
    Value name;
    if (!db || !dict_get(v.as.d, v_str(str_from(HK_TAB)), &name) || name.tag != VT_STR) return 0;
    *dbp = db;
    *tp = tab_find(db, name.as.s->data, name.as.s->len);
    return *tp != NULL;
}

static int is_store(Value v) { return handle_id(v, HK_STORE) != 0; }

static void need_store(Interp *it, Value v, const char *fn, Db **dbp, DbTable **tp) {
    if (!store_of_handle(v, dbp, tp)) g_error(it, ERR_STORE_HANDLE, fn);
}

/* ---------------------------------------------------------------- sql subset
 * One statement per call, like sqlite3's Connection.execute.  Supported:
 *   CREATE TABLE [IF NOT EXISTS] t (col type [PRIMARY KEY [AUTOINCREMENT]], ...)
 *   DROP TABLE [IF EXISTS] t
 *   INSERT INTO t [(cols)] VALUES (...), (...)
 *   SELECT * | col [AS name], ... FROM t [WHERE e] [ORDER BY col [ASC|DESC], ...]
 *          [LIMIT n [OFFSET m]]
 *   UPDATE t SET col = e, ... [WHERE e]
 *   DELETE FROM t [WHERE e]
 * Expressions: literals, ?, column refs, + - * / %, comparisons, IS [NOT] NULL,
 * AND / OR / NOT, parentheses.  Table level constraints are parsed and ignored
 * (no UNIQUE / CHECK / FOREIGN KEY enforcement); anything else is refused.
 */
enum { TK_EOF, TK_ID, TK_STR, TK_INT, TK_REAL, TK_PARAM, TK_PUNCT };
enum { SX_LIT, SX_COL, SX_BIN, SX_UN };
enum { SO_ADD, SO_SUB, SO_MUL, SO_DIV, SO_MOD, SO_EQ, SO_NE, SO_LT, SO_GT, SO_LE, SO_GE,
       SO_AND, SO_OR, SO_NOT, SO_NEG, SO_ISNULL, SO_NOTNULL };

typedef struct SqlEx SqlEx;
struct SqlEx {
    int kind, op;
    Cell lit;                       /* SX_LIT */
    int col, aff;                   /* SX_COL: index (-1 rowid) + affinity */
    SqlEx *a, *b;
    SqlEx *chain;                   /* teardown list */
};

typedef struct {
    Db *db;
    const char *p;
    int tk;
    char *tok; uint32_t tokn;       /* TK_ID / TK_STR text */
    int64_t ival;
    double rval;
    char punct[4];
    Value *binds; int nbinds, usedbinds;
    SqlEx *chain;
    char **owned; int nowned, capowned;
    int mutated;
    char err[200];
} Sq;

static void sq_err(Sq *q, const char *fmt, ...) {
    if (q->err[0]) return;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(q->err, sizeof q->err, fmt, ap);
    va_end(ap);
}

static char *sq_own(Sq *q, char *s) {
    if (q->nowned == q->capowned) {
        q->capowned = q->capowned ? q->capowned * 2 : 8;
        q->owned = realloc(q->owned, sizeof(char *) * (size_t)q->capowned);
    }
    q->owned[q->nowned++] = s;
    return s;
}

static void sq_teardown(Sq *q) {
    for (SqlEx *e = q->chain, *nx; e; e = nx) { nx = e->chain; cell_clear(&e->lit); free(e); }
    for (int i = 0; i < q->nowned; i++) free(q->owned[i]);
    free(q->owned);
    free(q->tok);
}

static SqlEx *ex_new(Sq *q, int kind) {
    SqlEx *e = calloc(1, sizeof *e);
    e->kind = kind;
    e->chain = q->chain; q->chain = e;
    return e;
}

static int sq_id_start(unsigned char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c >= 0x80;
}

static int sq_id_cont(unsigned char c) {
    return sq_id_start(c) || (c >= '0' && c <= '9') || c == '$';
}

static int sq_next(Sq *q) {
    free(q->tok); q->tok = NULL; q->tokn = 0;
    const char *p = q->p;
    for (;;) {
        while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r' || *p == '\f' || *p == '\v') p++;
        if (p[0] == '-' && p[1] == '-') { while (*p && *p != '\n') p++; continue; }
        if (p[0] == '/' && p[1] == '*') {
            p += 2;
            while (*p && !(p[0] == '*' && p[1] == '/')) p++;
            if (*p) p += 2;
            continue;
        }
        break;
    }
    if (!*p) { q->p = p; q->tk = TK_EOF; return 1; }
    unsigned char c = (unsigned char)*p;
    if (sq_id_start(c)) {
        const char *s = p;
        while (sq_id_cont((unsigned char)*p)) p++;
        q->tokn = (uint32_t)(p - s);
        q->tok = malloc(q->tokn + 1);
        memcpy(q->tok, s, q->tokn); q->tok[q->tokn] = 0;
        q->p = p; q->tk = TK_ID;
        return 1;
    }
    if (c == '"' || c == '`' || c == '[') {              /* quoted identifier */
        char close = c == '[' ? ']' : (char)c;
        p++;
        GB b; gb_init(&b);
        while (*p && *p != close) gb_ch(&b, *p++);
        if (*p != close) { free(b.p); sq_err(q, "unrecognized token"); return 0; }
        p++;
        q->tok = b.p; q->tokn = (uint32_t)b.n;
        q->p = p; q->tk = TK_ID;
        return 1;
    }
    if (c == '\'') {
        p++;
        GB b; gb_init(&b);
        for (;;) {
            if (!*p) { free(b.p); sq_err(q, "unrecognized token"); return 0; }
            if (*p == '\'') {
                if (p[1] == '\'') { gb_ch(&b, '\''); p += 2; continue; }
                p++;
                break;
            }
            gb_ch(&b, *p++);
        }
        q->tok = b.p; q->tokn = (uint32_t)b.n;
        q->p = p; q->tk = TK_STR;
        return 1;
    }
    if ((c >= '0' && c <= '9') || (c == '.' && p[1] >= '0' && p[1] <= '9')) {
        const char *s = p;
        int isreal = 0;
        while (*p >= '0' && *p <= '9') p++;
        if (*p == '.') { isreal = 1; p++; while (*p >= '0' && *p <= '9') p++; }
        if (*p == 'e' || *p == 'E') {
            isreal = 1; p++;
            if (*p == '+' || *p == '-') p++;
            while (*p >= '0' && *p <= '9') p++;
        }
        char buf[64];
        size_t n = (size_t)(p - s);
        if (n >= sizeof buf) { sq_err(q, "unrecognized token"); return 0; }
        memcpy(buf, s, n); buf[n] = 0;
        if (isreal) { q->rval = strtod(buf, NULL); q->tk = TK_REAL; }
        else {
            errno = 0;
            q->ival = (int64_t)strtoll(buf, NULL, 10);
            if (errno == ERANGE) { q->rval = strtod(buf, NULL); q->tk = TK_REAL; }
            else q->tk = TK_INT;
        }
        q->p = p;
        return 1;
    }
    if (c == '?') { q->p = p + 1; q->tk = TK_PARAM; return 1; }
    static const char *const OPS[] = { "<=", ">=", "<>", "!=", "==", NULL };
    for (int i = 0; OPS[i]; i++)
        if (!strncmp(p, OPS[i], 2)) {
            memcpy(q->punct, OPS[i], 3);
            q->p = p + 2; q->tk = TK_PUNCT;
            return 1;
        }
    if (strchr("()*,;=<>+-/%.", (int)c)) {
        q->punct[0] = (char)c; q->punct[1] = 0;
        q->p = p + 1; q->tk = TK_PUNCT;
        return 1;
    }
    sq_err(q, "unrecognized token: \"%c\"", (int)c);
    return 0;
}

static int sq_is_kw(Sq *q, const char *kw) {
    return q->tk == TK_ID && name_eqz(q->tok, q->tokn, kw);
}

static int sq_eat_kw(Sq *q, const char *kw) {
    return sq_is_kw(q, kw) ? sq_next(q) : 0;
}

static int sq_is_punct(Sq *q, const char *s) {
    return q->tk == TK_PUNCT && !strcmp(q->punct, s);
}

static int sq_eat_punct(Sq *q, const char *s) {
    return sq_is_punct(q, s) ? sq_next(q) : 0;
}

static const char *sq_tokdesc(Sq *q) {
    static char buf[64];
    if (q->tk == TK_EOF) return "end of input";
    if (q->tk == TK_PUNCT) { snprintf(buf, sizeof buf, "\"%s\"", q->punct); return buf; }
    if (q->tk == TK_PARAM) return "\"?\"";
    if (q->tok) { snprintf(buf, sizeof buf, "\"%.40s\"", q->tok); return buf; }
    return "a number";
}

static int sq_syntax(Sq *q) {
    sq_err(q, "near %s: syntax error", sq_tokdesc(q));
    return 0;
}

static int sq_need_punct(Sq *q, const char *s) {
    return sq_eat_punct(q, s) ? 1 : sq_syntax(q);
}

/* identifier: the name is owned by the context and outlives the statement */
static char *sq_name(Sq *q, uint32_t *n) {
    if (q->tk != TK_ID) { sq_syntax(q); return NULL; }
    char *s = sq_own(q, q->tok);
    *n = q->tokn;
    q->tok = NULL; q->tokn = 0;
    return sq_next(q) ? s : NULL;
}

/* ---- expressions ---- */
static SqlEx *sq_or_ex(Sq *q, DbTable *t);

static SqlEx *sq_primary(Sq *q, DbTable *t) {
    if (q->tk == TK_INT) {
        SqlEx *e = ex_new(q, SX_LIT);
        e->lit = cell_int(q->ival);
        return sq_next(q) ? e : NULL;
    }
    if (q->tk == TK_REAL) {
        SqlEx *e = ex_new(q, SX_LIT);
        e->lit = cell_real(q->rval);
        return sq_next(q) ? e : NULL;
    }
    if (q->tk == TK_STR) {
        SqlEx *e = ex_new(q, SX_LIT);
        e->lit = cell_text(q->tok, q->tokn);
        return sq_next(q) ? e : NULL;
    }
    if (q->tk == TK_PARAM) {
        SqlEx *e = ex_new(q, SX_LIT);
        int i = q->usedbinds++;
        if (i < q->nbinds) {
            Value v = q->binds[i];
            if (v.tag == VT_LIST || v.tag == VT_DICT || v.tag == VT_FUNC) {
                sq_err(q, "Error binding parameter %d - probably unsupported type.", i);
                return NULL;
            }
            e->lit = cell_from_value(v);
        }
        return sq_next(q) ? e : NULL;
    }
    if (sq_is_punct(q, "(")) {
        if (!sq_next(q)) return NULL;
        SqlEx *e = sq_or_ex(q, t);
        if (!e || !sq_need_punct(q, ")")) return NULL;
        return e;
    }
    if (q->tk == TK_ID) {
        if (sq_is_kw(q, "null")) {
            SqlEx *e = ex_new(q, SX_LIT);
            e->lit = cell_null();
            return sq_next(q) ? e : NULL;
        }
        uint32_t n;
        char *name = sq_name(q, &n);
        if (!name) return NULL;
        if (sq_is_punct(q, "(")) {
            sq_err(q, "unsupported SQL in the C implementation: no SQL functions (%s)", name);
            return NULL;
        }
        if (sq_is_punct(q, ".")) {                      /* table.column */
            if (!t || !name_eqz(name, n, t->name)) { sq_err(q, "no such column: %s", name); return NULL; }
            if (!sq_next(q)) return NULL;
            name = sq_name(q, &n);
            if (!name) return NULL;
        }
        if (!t) { sq_err(q, "no such column: %s", name); return NULL; }
        SqlEx *e = ex_new(q, SX_COL);
        e->col = tab_resolve_col(t, name, n);
        if (e->col == -2) { sq_err(q, "no such column: %s", name); return NULL; }
        e->aff = e->col < 0 ? AFF_INT : t->cols[e->col].aff;
        return e;
    }
    return sq_syntax(q), NULL;
}

static SqlEx *sq_unary(Sq *q, DbTable *t) {
    if (sq_is_punct(q, "-") || sq_is_punct(q, "+")) {
        int neg = sq_is_punct(q, "-");
        if (!sq_next(q)) return NULL;
        SqlEx *a = sq_unary(q, t);
        if (!a || !neg) return a;
        SqlEx *e = ex_new(q, SX_UN);
        e->op = SO_NEG; e->a = a;
        return e;
    }
    return sq_primary(q, t);
}

static SqlEx *sq_mul(Sq *q, DbTable *t) {
    SqlEx *a = sq_unary(q, t);
    while (a && (sq_is_punct(q, "*") || sq_is_punct(q, "/") || sq_is_punct(q, "%"))) {
        int op = sq_is_punct(q, "*") ? SO_MUL : sq_is_punct(q, "/") ? SO_DIV : SO_MOD;
        if (!sq_next(q)) return NULL;
        SqlEx *b = sq_unary(q, t);
        if (!b) return NULL;
        SqlEx *e = ex_new(q, SX_BIN);
        e->op = op; e->a = a; e->b = b;
        a = e;
    }
    return a;
}

static SqlEx *sq_add_ex(Sq *q, DbTable *t) {
    SqlEx *a = sq_mul(q, t);
    while (a && (sq_is_punct(q, "+") || sq_is_punct(q, "-"))) {
        int op = sq_is_punct(q, "+") ? SO_ADD : SO_SUB;
        if (!sq_next(q)) return NULL;
        SqlEx *b = sq_mul(q, t);
        if (!b) return NULL;
        SqlEx *e = ex_new(q, SX_BIN);
        e->op = op; e->a = a; e->b = b;
        a = e;
    }
    return a;
}

static SqlEx *sq_cmp(Sq *q, DbTable *t) {
    SqlEx *a = sq_add_ex(q, t);
    for (;;) {
        if (!a) return NULL;
        int op;
        if (sq_is_punct(q, "=") || sq_is_punct(q, "==")) op = SO_EQ;
        else if (sq_is_punct(q, "!=") || sq_is_punct(q, "<>")) op = SO_NE;
        else if (sq_is_punct(q, "<")) op = SO_LT;
        else if (sq_is_punct(q, ">")) op = SO_GT;
        else if (sq_is_punct(q, "<=")) op = SO_LE;
        else if (sq_is_punct(q, ">=")) op = SO_GE;
        else if (sq_is_kw(q, "is")) {
            if (!sq_next(q)) return NULL;
            int notnull = sq_is_kw(q, "not");
            if (notnull && !sq_next(q)) return NULL;
            if (!sq_is_kw(q, "null")) { sq_syntax(q); return NULL; }
            if (!sq_next(q)) return NULL;
            SqlEx *e = ex_new(q, SX_UN);
            e->op = notnull ? SO_NOTNULL : SO_ISNULL;
            e->a = a;
            a = e;
            continue;
        } else break;
        if (!sq_next(q)) return NULL;
        SqlEx *b = sq_add_ex(q, t);
        if (!b) return NULL;
        SqlEx *e = ex_new(q, SX_BIN);
        e->op = op; e->a = a; e->b = b;
        a = e;
    }
    return a;
}

static SqlEx *sq_not_ex(Sq *q, DbTable *t) {
    if (sq_is_kw(q, "not")) {
        if (!sq_next(q)) return NULL;
        SqlEx *a = sq_not_ex(q, t);
        if (!a) return NULL;
        SqlEx *e = ex_new(q, SX_UN);
        e->op = SO_NOT; e->a = a;
        return e;
    }
    return sq_cmp(q, t);
}

static SqlEx *sq_and_ex(Sq *q, DbTable *t) {
    SqlEx *a = sq_not_ex(q, t);
    while (a && sq_is_kw(q, "and")) {
        if (!sq_next(q)) return NULL;
        SqlEx *b = sq_not_ex(q, t);
        if (!b) return NULL;
        SqlEx *e = ex_new(q, SX_BIN);
        e->op = SO_AND; e->a = a; e->b = b;
        a = e;
    }
    return a;
}

static SqlEx *sq_or_ex(Sq *q, DbTable *t) {
    SqlEx *a = sq_and_ex(q, t);
    while (a && sq_is_kw(q, "or")) {
        if (!sq_next(q)) return NULL;
        SqlEx *b = sq_and_ex(q, t);
        if (!b) return NULL;
        SqlEx *e = ex_new(q, SX_BIN);
        e->op = SO_OR; e->a = a; e->b = b;
        a = e;
    }
    return a;
}

/* ---- evaluation ---- */
static Cell row_cell(DbRow *r, int col) {
    return col < 0 ? cell_int(r->rowid) : cell_dup(&r->cells[col]);
}

/* sqlite3VdbeIntValue 의 실수 → 정수: 범위 밖은 끝값으로 붙인다(C 의 변환은 UB). NaN 은 0 */
static int64_t sq_d2i(double d) {
    if (d != d) return 0;
    if (d <= -9223372036854775808.0) return INT64_MIN;
    if (d >= 9223372036854775807.0) return INT64_MAX;
    return (int64_t)d;
}

static void cell_num(const Cell *c, int64_t *ip, double *fp, int *isint) {
    if (c->kind == CELL_INT) { *ip = c->i; *isint = 1; return; }
    if (c->kind == CELL_REAL) { *fp = c->f; *isint = 0; return; }
    if (c->kind == CELL_TEXT && text_as_num(c->s, c->slen, ip, fp, isint)) return;
    *ip = 0; *isint = 1;                                /* sqlite: other text is 0 */
}

static Cell ex_eval(SqlEx *e, DbRow *r) {
    if (e->kind == SX_LIT) return cell_dup(&e->lit);
    if (e->kind == SX_COL) return row_cell(r, e->col);
    if (e->kind == SX_UN) {
        Cell a = ex_eval(e->a, r);
        Cell out = cell_null();
        switch (e->op) {
        case SO_NEG:
            if (a.kind != CELL_NULL) {
                int64_t i = 0; double f = 0; int isint = 0;
                cell_num(&a, &i, &f, &isint);
                /* sqlite: -최소정수 는 넘쳐서 실수로 간다 */
                out = isint && i != INT64_MIN ? cell_int(-i) : cell_real(isint ? -(double)i : -f);
            }
            break;
        case SO_NOT: if (a.kind != CELL_NULL) out = cell_int(!cell_truth(&a)); break;
        case SO_ISNULL: out = cell_int(a.kind == CELL_NULL); break;
        default: out = cell_int(a.kind != CELL_NULL);
        }
        cell_clear(&a);
        return out;
    }
    if (e->op == SO_AND || e->op == SO_OR) {             /* three valued logic */
        Cell a = ex_eval(e->a, r);
        int at = a.kind == CELL_NULL ? -1 : cell_truth(&a);
        cell_clear(&a);
        if (e->op == SO_AND && at == 0) return cell_int(0);
        if (e->op == SO_OR && at == 1) return cell_int(1);
        Cell b = ex_eval(e->b, r);
        int bt = b.kind == CELL_NULL ? -1 : cell_truth(&b);
        cell_clear(&b);
        if (e->op == SO_AND) {
            if (bt == 0) return cell_int(0);
            return (at < 0 || bt < 0) ? cell_null() : cell_int(1);
        }
        if (bt == 1) return cell_int(1);
        return (at < 0 || bt < 0) ? cell_null() : cell_int(0);
    }
    Cell a = ex_eval(e->a, r), b = ex_eval(e->b, r);
    Cell out = cell_null();
    if (e->op >= SO_EQ && e->op <= SO_GE) {
        if (a.kind != CELL_NULL && b.kind != CELL_NULL) {
            int aff = e->a->kind == SX_COL ? e->a->aff
                    : (e->b->kind == SX_COL ? e->b->aff : AFF_NONE);
            if (aff != AFF_NONE) { cell_coerce(&a, aff); cell_coerce(&b, aff); }
            int c = cell_cmp(&a, &b);
            out = cell_int(e->op == SO_EQ ? c == 0 : e->op == SO_NE ? c != 0
                         : e->op == SO_LT ? c < 0 : e->op == SO_GT ? c > 0
                         : e->op == SO_LE ? c <= 0 : c >= 0);
        }
    } else if (a.kind != CELL_NULL && b.kind != CELL_NULL) {
        int64_t ai = 0, bi = 0; double af = 0, bf = 0; int aint = 0, bint = 0;
        cell_num(&a, &ai, &af, &aint);
        cell_num(&b, &bi, &bf, &bint);
        /* sqlite(vdbe.c) 그대로: 정수 + - * 가 넘치면 실수로, 0 으로 나누면 NULL, 최소정수 / -1 은
         * 실수로, % 는 양쪽을 정수로 바꾸고 -1 은 1 로. C 의 / % 는 최소정수 / -1 이나 a % 0.5
         * (정수로 바꾸면 0)에서 SIGFPE 로 프로세스째 죽었다 — ? 로 받은 사용자 값으로도. */
        int64_t r = 0;
        int real = !(aint && bint), null = 0;
        if (!real) {
            switch (e->op) {
            case SO_ADD: real = __builtin_add_overflow(ai, bi, &r); break;
            case SO_SUB: real = __builtin_sub_overflow(ai, bi, &r); break;
            case SO_MUL: real = __builtin_mul_overflow(ai, bi, &r); break;
            case SO_DIV:                                  /* integer division */
                if (bi == 0) null = 1;
                else if (ai == INT64_MIN && bi == -1) real = 1;
                else r = ai / bi;
                break;
            default:
                if (bi == 0) null = 1;
                else r = bi == -1 ? 0 : ai % bi;
            }
            if (!real && !null) out = cell_int(r);
        }
        if (real) {
            double x = aint ? (double)ai : af, y = bint ? (double)bi : bf;
            switch (e->op) {
            case SO_ADD: out = cell_real(x + y); break;
            case SO_SUB: out = cell_real(x - y); break;
            case SO_MUL: out = cell_real(x * y); break;
            case SO_DIV: if (y != 0) out = cell_real(x / y); break;
            default: {
                int64_t ia = sq_d2i(x), ib = sq_d2i(y);
                if (ib != 0) out = cell_real((double)(ib == -1 ? 0 : ia % ib));
            }
            }
        }
    }
    cell_clear(&a); cell_clear(&b);
    return out;
}

static int row_matches(SqlEx *where, DbRow *r) {
    if (!where) return 1;
    Cell c = ex_eval(where, r);
    int ok = cell_truth(&c);
    cell_clear(&c);
    return ok;
}

/* ---- ORDER BY ---- */
typedef struct { int col, desc; } SortKey;
static struct { SortKey *keys; int nkeys; } g_sortctx;

static int row_order_cmp(const void *pa, const void *pb) {
    DbRow *ra = *(DbRow *const *)pa, *rb = *(DbRow *const *)pb;
    for (int k = 0; k < g_sortctx.nkeys; k++) {
        Cell a = row_cell(ra, g_sortctx.keys[k].col);
        Cell b = row_cell(rb, g_sortctx.keys[k].col);
        int c = cell_cmp(&a, &b);
        cell_clear(&a); cell_clear(&b);
        if (c) return g_sortctx.keys[k].desc ? -c : c;
    }
    return ra->rowid == rb->rowid ? 0 : (ra->rowid < rb->rowid ? -1 : 1);
}

/* ---- statements ---- */
static int sq_type_affinity(const char *type) {
    char low[64];
    size_t n = strlen(type);
    if (n >= sizeof low) n = sizeof low - 1;
    for (size_t i = 0; i < n; i++) low[i] = (char)ascii_lower((unsigned char)type[i]);
    low[n] = 0;
    if (!n) return AFF_NONE;
    if (strstr(low, "int")) return AFF_INT;
    if (strstr(low, "char") || strstr(low, "clob") || strstr(low, "text")) return AFF_TEXT;
    if (strstr(low, "blob")) return AFF_NONE;
    if (strstr(low, "real") || strstr(low, "floa") || strstr(low, "doub")) return AFF_REAL;
    return AFF_NUM;
}

static int sq_col_constraint_kw(Sq *q) {
    static const char *const K[] = { "primary", "not", "null", "unique", "check", "default",
                                     "collate", "references", "generated", "as",
                                     "constraint", "autoincrement", NULL };
    for (int i = 0; K[i]; i++) if (sq_is_kw(q, K[i])) return 1;
    return 0;
}

/* skip to the ',' or ')' that ends the current item */
static int sq_skip_item(Sq *q, int *pk, int *autoinc) {
    int depth = 0;
    while (q->tk != TK_EOF) {
        if (sq_is_punct(q, "(")) depth++;
        else if (sq_is_punct(q, ")")) {
            if (!depth) return 1;
            depth--;
        } else if (sq_is_punct(q, ",") && !depth) return 1;
        else if (!depth && q->tk == TK_ID) {
            if (pk && sq_is_kw(q, "primary")) *pk = 1;
            if (autoinc && sq_is_kw(q, "autoincrement")) *autoinc = 1;
        }
        if (!sq_next(q)) return 0;
    }
    return 1;
}

static int sq_create(Sq *q) {
    if (!sq_eat_kw(q, "table")) return sq_syntax(q);
    int ifnot = 0;
    if (sq_is_kw(q, "if")) {
        if (!sq_next(q) || !sq_eat_kw(q, "not") || !sq_eat_kw(q, "exists")) return sq_syntax(q);
        ifnot = 1;
    }
    uint32_t nn;
    char *name = sq_name(q, &nn);
    if (!name) return 0;
    if (tab_find(q->db, name, nn)) {
        if (ifnot) return 1;
        sq_err(q, "table %s already exists", name);
        return 0;
    }
    if (!sq_need_punct(q, "(")) return 0;
    DbTable *t = tab_alloc(name, nn);
    int ok = 0;
    for (;;) {
        if (sq_is_kw(q, "constraint") || sq_is_kw(q, "primary") || sq_is_kw(q, "unique")
            || sq_is_kw(q, "check") || sq_is_kw(q, "foreign")) {
            if (!sq_skip_item(q, NULL, NULL)) goto done;        /* table constraint: ignored */
        } else {
            uint32_t cn;
            char *cname = sq_name(q, &cn);
            if (!cname) goto done;
            GB type; gb_init(&type);
            while (q->tk == TK_ID && !sq_col_constraint_kw(q)) {
                gb_put(&type, q->tok, q->tokn);
                if (!sq_next(q)) { free(type.p); goto done; }
            }
            if (sq_is_punct(q, "(")) {                          /* VARCHAR(20) */
                int depth = 0;
                do {
                    if (sq_is_punct(q, "(")) depth++;
                    else if (sq_is_punct(q, ")")) depth--;
                    if (!sq_next(q)) { free(type.p); goto done; }
                } while (depth && q->tk != TK_EOF);
            }
            int pk = 0, autoinc = 0;
            if (!sq_skip_item(q, &pk, &autoinc)) { free(type.p); goto done; }
            int alias = pk && name_eqz(type.p, (uint32_t)type.n, "integer");
            tab_add_col(t, cname, cn, sq_type_affinity(type.p), alias);
            free(type.p);
            if (alias && autoinc) t->autoinc = 1;
        }
        if (sq_eat_punct(q, ",")) continue;
        break;
    }
    if (!sq_need_punct(q, ")")) goto done;
    db_attach(q->db, t);
    t = NULL;
    q->mutated = 1;
    ok = 1;
done:
    if (t) tab_free(t);
    return ok;
}

static int sq_drop(Sq *q) {
    if (!sq_eat_kw(q, "table")) return sq_syntax(q);
    int ifex = 0;
    if (sq_is_kw(q, "if")) {
        if (!sq_next(q) || !sq_eat_kw(q, "exists")) return sq_syntax(q);
        ifex = 1;
    }
    uint32_t nn;
    char *name = sq_name(q, &nn);
    if (!name) return 0;
    DbTable *t = tab_find(q->db, name, nn);
    if (!t) {
        if (ifex) return 1;
        sq_err(q, "no such table: %s", name);
        return 0;
    }
    for (int i = 0; i < q->db->ntabs; i++)
        if (q->db->tabs[i] == t) {
            memmove(&q->db->tabs[i], &q->db->tabs[i + 1],
                    sizeof(DbTable *) * (size_t)(q->db->ntabs - i - 1));
            q->db->ntabs--;
            break;
        }
    tab_free(t);
    q->mutated = 1;
    return 1;
}

static int sq_insert(Sq *q, int *changes) {
    if (!sq_eat_kw(q, "into")) return sq_syntax(q);
    uint32_t nn;
    char *name = sq_name(q, &nn);
    if (!name) return 0;
    DbTable *t = tab_find(q->db, name, nn);
    if (!t) { sq_err(q, "no such table: %s", name); return 0; }
    int *cols = NULL, ncols = 0, ok = 0;
    if (sq_is_punct(q, "(")) {
        if (!sq_next(q)) goto done;
        for (;;) {
            uint32_t cn;
            char *cname = sq_name(q, &cn);
            if (!cname) goto done;
            int ci = tab_col_index(t, cname, cn);
            if (ci < 0) { sq_err(q, "table %s has no column named %s", t->name, cname); goto done; }
            cols = realloc(cols, sizeof(int) * (size_t)(ncols + 1));
            cols[ncols++] = ci;
            if (sq_eat_punct(q, ",")) continue;
            break;
        }
        if (!sq_need_punct(q, ")")) goto done;
    } else {
        ncols = t->ncols;
        cols = malloc(sizeof(int) * (size_t)(ncols ? ncols : 1));
        for (int i = 0; i < ncols; i++) cols[i] = i;
    }
    if (!sq_eat_kw(q, "values")) {
        sq_err(q, "unsupported SQL in the C implementation: INSERT needs VALUES");
        goto done;
    }
    int rid_col = tab_rowid_col(t);
    for (;;) {
        if (!sq_need_punct(q, "(")) goto done;
        Cell *vals = calloc((size_t)(t->ncols ? t->ncols : 1), sizeof(Cell));
        int nv = 0, bad = 0;
        for (;;) {
            SqlEx *e = sq_or_ex(q, NULL);
            if (!e) { bad = 1; break; }
            if (nv >= ncols) {
                sq_err(q, "table %s has %d columns but %d values were supplied",
                       t->name, ncols, nv + 1);
                bad = 1;
                break;
            }
            vals[cols[nv]] = ex_eval(e, NULL);
            nv++;
            if (sq_eat_punct(q, ",")) continue;
            break;
        }
        if (!bad && nv != ncols) {
            sq_err(q, "table %s has %d columns but %d values were supplied", t->name, ncols, nv);
            bad = 1;
        }
        if (!bad && !sq_need_punct(q, ")")) bad = 1;
        int64_t rowid = -1;
        if (!bad && rid_col >= 0 && vals[rid_col].kind != CELL_NULL) {
            Cell c = cell_dup(&vals[rid_col]);
            cell_coerce(&c, AFF_INT);
            if (c.kind != CELL_INT) { sq_err(q, "datatype mismatch"); bad = 1; }
            else if (tab_find_rowid(t, c.i) >= 0) {
                sq_err(q, "UNIQUE constraint failed: %s.%s", t->name, t->cols[rid_col].name);
                bad = 1;
            } else rowid = c.i;
            cell_clear(&c);
        }
        if (bad) {
            for (int i = 0; i < t->ncols; i++) cell_clear(&vals[i]);
            free(vals);
            goto done;
        }
        if (rowid < 0) rowid = tab_next_rowid(t);
        DbRow *row = tab_insert(t, rowid);
        for (int i = 0; i < t->ncols; i++) {
            row->cells[i] = vals[i];
            cell_coerce(&row->cells[i], t->cols[i].aff);
        }
        if (rid_col >= 0) {
            cell_clear(&row->cells[rid_col]);
            row->cells[rid_col] = cell_int(rowid);
        }
        free(vals);
        (*changes)++;
        q->mutated = 1;
        if (sq_eat_punct(q, ",")) continue;
        break;
    }
    ok = 1;
done:
    free(cols);
    return ok;
}

static int sq_select(Sq *q, List *out) {
    char **raw = NULL, **alias = NULL;
    uint32_t *rawn = NULL;
    int nraw = 0, star = 0, ok = 0;
    int *cols = NULL;
    const char **names = NULL;
    DbRow **order = NULL;
    if (sq_is_kw(q, "distinct") || sq_is_kw(q, "all")) {
        sq_err(q, "unsupported SQL in the C implementation: near %s", sq_tokdesc(q));
        return 0;
    }
    if (sq_eat_punct(q, "*")) star = 1;
    else
        for (;;) {
            if (q->tk != TK_ID) {
                sq_err(q, "unsupported SQL in the C implementation: only column names in SELECT");
                goto done;
            }
            uint32_t n1;
            char *nm = sq_name(q, &n1);
            if (!nm) goto done;
            if (sq_is_punct(q, "(")) {
                sq_err(q, "unsupported SQL in the C implementation: no SQL functions (%s)", nm);
                goto done;
            }
            if (sq_is_punct(q, ".")) {
                if (!sq_next(q)) goto done;
                nm = sq_name(q, &n1);
                if (!nm) goto done;
            }
            char *al = NULL;
            if (sq_is_kw(q, "as")) {
                uint32_t n2;
                if (!sq_next(q)) goto done;
                al = sq_name(q, &n2);
                if (!al) goto done;
            }
            raw = realloc(raw, sizeof(char *) * (size_t)(nraw + 1));
            rawn = realloc(rawn, sizeof(uint32_t) * (size_t)(nraw + 1));
            alias = realloc(alias, sizeof(char *) * (size_t)(nraw + 1));
            raw[nraw] = nm; rawn[nraw] = n1; alias[nraw] = al;
            nraw++;
            if (sq_eat_punct(q, ",")) continue;
            break;
        }
    if (!sq_eat_kw(q, "from")) { sq_syntax(q); goto done; }
    uint32_t tn;
    char *tname = sq_name(q, &tn);
    if (!tname) goto done;
    DbTable *t = tab_find(q->db, tname, tn);
    if (!t) { sq_err(q, "no such table: %s", tname); goto done; }
    int ncols = star ? t->ncols : nraw;
    cols = malloc(sizeof(int) * (size_t)(ncols ? ncols : 1));
    names = malloc(sizeof(char *) * (size_t)(ncols ? ncols : 1));
    if (star)
        for (int i = 0; i < ncols; i++) { cols[i] = i; names[i] = t->cols[i].name; }
    else
        for (int i = 0; i < ncols; i++) {
            cols[i] = tab_resolve_col(t, raw[i], rawn[i]);
            if (cols[i] == -2) { sq_err(q, "no such column: %s", raw[i]); goto done; }
            names[i] = alias[i] ? alias[i] : (cols[i] < 0 ? "rowid" : t->cols[cols[i]].name);
        }
    SqlEx *where = NULL;
    if (sq_is_kw(q, "where")) {
        if (!sq_next(q)) goto done;
        where = sq_or_ex(q, t);
        if (!where) goto done;
    }
    SortKey keys[8];
    int nkeys = 0;
    if (sq_is_kw(q, "order")) {
        if (!sq_next(q) || !sq_eat_kw(q, "by")) { sq_syntax(q); goto done; }
        for (;;) {
            SqlEx *e = sq_primary(q, t);
            if (!e) goto done;
            if (e->kind != SX_COL) {
                sq_err(q, "unsupported SQL in the C implementation: only column names in ORDER BY");
                goto done;
            }
            if (nkeys == 8) { sq_err(q, "too many ORDER BY terms"); goto done; }
            keys[nkeys].col = e->col;
            keys[nkeys].desc = 0;
            if (sq_is_kw(q, "desc")) { keys[nkeys].desc = 1; if (!sq_next(q)) goto done; }
            else if (sq_is_kw(q, "asc") && !sq_next(q)) goto done;
            nkeys++;
            if (sq_eat_punct(q, ",")) continue;
            break;
        }
    }
    int64_t limit = -1, offset = 0;
    if (sq_is_kw(q, "limit")) {
        if (!sq_next(q)) goto done;
        SqlEx *e = sq_or_ex(q, NULL);
        if (!e) goto done;
        Cell c = ex_eval(e, NULL);
        int64_t iv = 0; double fv = 0; int isint = 0;
        cell_num(&c, &iv, &fv, &isint);
        limit = isint ? iv : (int64_t)fv;
        cell_clear(&c);
        if (sq_is_kw(q, "offset")) {
            if (!sq_next(q)) goto done;
            SqlEx *o = sq_or_ex(q, NULL);
            if (!o) goto done;
            Cell oc = ex_eval(o, NULL);
            cell_num(&oc, &iv, &fv, &isint);
            offset = isint ? iv : (int64_t)fv;
            cell_clear(&oc);
        }
    }
    long nmatch = 0;
    order = malloc(sizeof(DbRow *) * (size_t)(t->nrows ? t->nrows : 1));
    for (long r = 0; r < t->nrows; r++)
        if (row_matches(where, &t->rows[r])) order[nmatch++] = &t->rows[r];
    if (nkeys) {
        g_sortctx.keys = keys; g_sortctx.nkeys = nkeys;
        qsort(order, (size_t)nmatch, sizeof(DbRow *), row_order_cmp);
        g_sortctx.keys = NULL; g_sortctx.nkeys = 0;
    }
    for (long i = offset > 0 ? offset : 0; i < nmatch; i++) {
        if (limit >= 0 && i - (offset > 0 ? offset : 0) >= limit) break;
        Dict *d = dict_new();
        for (int c = 0; c < ncols; c++) {
            Cell v = row_cell(order[i], cols[c]);
            dict_set(d, v_str(str_from(names[c])), cell_to_value(&v));
            cell_clear(&v);
        }
        list_push(out, v_dict(d));
    }
    ok = 1;
done:
    free(order);
    free(cols);
    free((void *)names);
    free(raw); free(rawn); free(alias);
    return ok;
}

static int sq_update(Sq *q, int *changes) {
    uint32_t nn;
    char *name = sq_name(q, &nn);
    if (!name) return 0;
    DbTable *t = tab_find(q->db, name, nn);
    if (!t) { sq_err(q, "no such table: %s", name); return 0; }
    if (!sq_eat_kw(q, "set")) return sq_syntax(q);
    int *cols = NULL, nset = 0, ok = 0;
    SqlEx **vals = NULL;
    for (;;) {
        uint32_t cn;
        char *cname = sq_name(q, &cn);
        if (!cname) goto done;
        int ci = tab_col_index(t, cname, cn);
        if (ci < 0) { sq_err(q, "no such column: %s", cname); goto done; }
        if (t->cols[ci].rowid_alias) {
            sq_err(q, "unsupported SQL in the C implementation: cannot UPDATE the key column %s",
                   cname);
            goto done;
        }
        if (!sq_need_punct(q, "=")) goto done;
        SqlEx *e = sq_or_ex(q, t);
        if (!e) goto done;
        cols = realloc(cols, sizeof(int) * (size_t)(nset + 1));
        vals = realloc(vals, sizeof(SqlEx *) * (size_t)(nset + 1));
        cols[nset] = ci; vals[nset] = e;
        nset++;
        if (sq_eat_punct(q, ",")) continue;
        break;
    }
    SqlEx *where = NULL;
    if (sq_is_kw(q, "where")) {
        if (!sq_next(q)) goto done;
        where = sq_or_ex(q, t);
        if (!where) goto done;
    }
    for (long r = 0; r < t->nrows; r++) {
        if (!row_matches(where, &t->rows[r])) continue;
        Cell *fresh = malloc(sizeof(Cell) * (size_t)nset);
        for (int i = 0; i < nset; i++) fresh[i] = ex_eval(vals[i], &t->rows[r]);
        for (int i = 0; i < nset; i++) {
            cell_clear(&t->rows[r].cells[cols[i]]);
            t->rows[r].cells[cols[i]] = fresh[i];
            cell_coerce(&t->rows[r].cells[cols[i]], t->cols[cols[i]].aff);
        }
        free(fresh);
        (*changes)++;
        q->mutated = 1;
    }
    ok = 1;
done:
    free(cols);
    free(vals);
    return ok;
}

static int sq_delete(Sq *q, int *changes) {
    if (!sq_eat_kw(q, "from")) return sq_syntax(q);
    uint32_t nn;
    char *name = sq_name(q, &nn);
    if (!name) return 0;
    DbTable *t = tab_find(q->db, name, nn);
    if (!t) { sq_err(q, "no such table: %s", name); return 0; }
    SqlEx *where = NULL;
    if (sq_is_kw(q, "where")) {
        if (!sq_next(q)) return 0;
        where = sq_or_ex(q, t);
        if (!where) return 0;
    }
    for (long r = t->nrows - 1; r >= 0; r--)
        if (row_matches(where, &t->rows[r])) {
            tab_remove(t, r);
            (*changes)++;
            q->mutated = 1;
        }
    return 1;
}

/* one statement; 0 with q->err set on failure.  never throws. */
static int sql_run(Sq *q, const char *sql, int *changes, List *out) {
    q->p = sql;
    if (!sq_next(q)) return 0;
    if (q->tk == TK_EOF) return 1;
    int ok;
    if (sq_is_kw(q, "select")) {
        if (!sq_next(q)) return 0;
        ok = sq_select(q, out);
        *changes = -1;
    } else if (sq_is_kw(q, "insert")) {
        if (!sq_next(q)) return 0;
        ok = sq_insert(q, changes);
    } else if (sq_is_kw(q, "update")) {
        if (!sq_next(q)) return 0;
        ok = sq_update(q, changes);
    } else if (sq_is_kw(q, "delete")) {
        if (!sq_next(q)) return 0;
        ok = sq_delete(q, changes);
    } else if (sq_is_kw(q, "create")) {
        if (!sq_next(q)) return 0;
        ok = sq_create(q);
        *changes = -1;
    } else if (sq_is_kw(q, "drop")) {
        if (!sq_next(q)) return 0;
        ok = sq_drop(q);
        *changes = -1;
    } else if (sq_is_kw(q, "begin") || sq_is_kw(q, "commit") || sq_is_kw(q, "rollback")) {
        sq_err(q, "unsupported SQL in the C implementation: use %s() for transactions",
               BUILTIN_NAMES[B_GEORAE]);
        return 0;
    } else {
        return sq_syntax(q);
    }
    if (!ok) return 0;
    sq_eat_punct(q, ";");
    if (q->tk != TK_EOF) return sq_syntax(q);
    return 1;
}

/* count ? and spot a second statement before anything runs, as sqlite3 does */
static void sql_prescan(const char *sql, int *nparams, int *multi) {
    Sq c;
    memset(&c, 0, sizeof c);
    c.p = sql;
    *nparams = 0; *multi = 0;
    int semi = 0;
    while (sq_next(&c) && c.tk != TK_EOF) {
        if (c.tk == TK_PARAM) (*nparams)++;
        if (semi) { *multi = 1; break; }
        if (c.tk == TK_PUNCT && !strcmp(c.punct, ";")) semi = 1;
    }
    free(c.tok);
}

/* shared by 실행 and 질의 */
static int db_statement(Interp *it, Value *args, int n, const char *fn, const char *errfmt,
                        List *out) {
    Db *db = need_db(it, need_arg(it, args, n, 0, fn), fn, errfmt);
    Str *sql = v_stringify(need_arg(it, args, n, 1, fn));
    Value bindv = n > 2 ? args[2] : v_nil();
    if (n > 2 && bindv.tag != VT_LIST) g_error(it, ERR_DB_BINDLIST, fn);
    int nbinds = bindv.tag == VT_LIST ? (int)bindv.as.l->n : 0;
    int nparams = 0, multi = 0;
    sql_prescan(sql->data, &nparams, &multi);
    if (multi) g_error(it, errfmt, "You can only execute one statement at a time.");
    if (nparams != nbinds) {
        char m[160];
        snprintf(m, sizeof m, "Incorrect number of bindings supplied. The current statement uses "
                              "%d, and there are %d supplied.", nparams, nbinds);
        g_error(it, errfmt, m);
    }
    Sq q;
    memset(&q, 0, sizeof q);
    q.db = db;
    if (bindv.tag == VT_LIST) q.binds = bindv.as.l->items;
    q.nbinds = nbinds;
    int changes = 0;
    int ok = sql_run(&q, sql->data, &changes, out);
    int mutated = q.mutated;
    char msg[sizeof q.err];
    memcpy(msg, q.err, sizeof msg);
    sq_teardown(&q);
    if (!ok) g_error(it, errfmt, msg);
    if (mutated) db_save(it, db);
    return changes < 0 ? 0 : changes;
}

static Value b_db_open(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_JARYOYEOLGI];
    Str *path = v_stringify(need_arg(it, args, n, 0, fn));
    Db *db = db_open(it, path->data);
    Dict *d = dict_new();
    dict_set(d, v_str(str_from(HK_DB)), v_int(db->id));
    return v_dict(d);
}

static Value b_db_exec(Interp *it, Value *args, int n) {
    return v_int(db_statement(it, args, n, BUILTIN_NAMES[B_SILHAENG], ERR_DB_EXEC, NULL));
}

static Value b_db_query(Interp *it, Value *args, int n) {
    List *out = list_new(8);
    db_statement(it, args, n, BUILTIN_NAMES[B_JILUI], ERR_DB_QUERY, out);
    return v_list(out);
}

static Value b_db_close(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_JARYODADGI];
    Value h = need_arg(it, args, n, 0, fn);
    Db *db = db_of_handle(h);
    if (!db) {
        if (handle_id(h, HK_DB)) return v_nil();         /* closing twice is fine */
        g_error(it, ERR_DB_HANDLE, fn);
    }
    db_close(db);
    return v_nil();
}

/* ---------------------------------------------------------------- store (SQL hidden)
 * One row per record: rowid plus the record as json text, the same shape the
 * python version keeps in sqlite.  넣기/모두/찾기/고치기/빼기 use the table
 * directly instead of going through SQL.
 */
static int store_name_ok(Str *s) {                      /* python: 이름.isidentifier() */
    if (!s->len) return 0;
    uint32_t i = 0;
    for (int first = 1; i < s->len; first = 0) {
        uint32_t adv;
        uint32_t cp = utf8_dec(s->data + i, &adv);
        if (cp < 0x80) {
            int c = (int)cp, digit = c >= '0' && c <= '9';
            if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || digit || c == '_')) return 0;
            if (first && digit) return 0;
        } else if (!is_alpha_cp(cp)) return 0;
        i += adv;
    }
    return 1;
}

static int is_beonho(Value k) {
    return k.tag == VT_STR && k.as.s->len == strlen(STR_BEONHO)
        && !memcmp(k.as.s->data, STR_BEONHO, k.as.s->len);
}

static Value b_store(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_JEOJANGSO];
    if (n < 2) G_ERR0(it, ERR_STORE_ARGS);
    Str *path = v_stringify(args[0]);
    Str *name = v_stringify(args[1]);
    if (!store_name_ok(name)) g_error(it, ERR_STORE_NAME, name->data);
    Db *db = db_open(it, path->data);
    DbTable *t = tab_find(db, name->data, name->len);
    if (!t) {
        t = tab_new(db, name->data, name->len);
        tab_add_col(t, "id", 2, AFF_INT, 1);
        tab_add_col(t, STR_JARYO_COL, (uint32_t)strlen(STR_JARYO_COL), AFF_TEXT, 0);
        t->autoinc = 1;
        db_save(it, db);
    } else if (t->ncols != 2 || !t->cols[0].rowid_alias)
        g_error(it, FMT_CALL_ERR, fn, "that table exists with a different shape");
    Dict *d = dict_new();
    dict_set(d, v_str(str_from(HK_STORE)), v_int(db->id));
    dict_set(d, v_str(str_from(HK_TAB)), v_str(str_new(name->data, name->len)));
    return v_dict(d);
}

/* one row as a record: the stored json plus "번호" last, as in python */
static Value store_record(Interp *it, DbTable *t, long r) {
    Cell *c = &t->rows[r].cells[1];
    Value rec = v_nil();
    if (c->kind == CELL_TEXT) {
        JP j = { c->s, it, 0, 0 };
        rec = jp_value(&j);
    }
    if (rec.tag != VT_DICT) rec = v_dict(dict_new());
    dict_set(rec.as.d, v_str(str_from(STR_BEONHO)), v_int(t->rows[r].rowid));
    return rec;
}

static Value b_put(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_NEOHGI];
    Db *db; DbTable *t;
    need_store(it, need_arg(it, args, n, 0, fn), fn, &db, &t);
    Value rec = n > 1 ? args[1] : v_nil();
    if (rec.tag != VT_DICT) G_ERR0(it, ERR_PUT_DICT);
    Dict *keep = dict_new();                            /* 번호 is the store's to hand out */
    for (long i = 0; i < rec.as.d->n; i++)
        if (!is_beonho(rec.as.d->items[i].key))
            dict_set(keep, rec.as.d->items[i].key, rec.as.d->items[i].val);
    GB b; gb_init(&b);
    json_val(&b, v_dict(keep), -1, 0, fn);
    int64_t rowid = tab_next_rowid(t);
    DbRow *row = tab_insert(t, rowid);
    row->cells[0] = cell_int(rowid);
    row->cells[1] = cell_text(b.p, (uint32_t)b.n);
    free(b.p);
    db_save(it, db);
    return v_int(rowid);
}

static Value b_store_all(Interp *it, Value store) {
    Db *db; DbTable *t;
    need_store(it, store, BUILTIN_NAMES[B_MODU], &db, &t);
    List *out = list_new(t->nrows ? t->nrows : 1);
    for (long r = 0; r < t->nrows; r++) list_push(out, store_record(it, t, r));
    return v_list(out);
}

static Value b_store_find(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_CHAJGI];
    Db *db; DbTable *t;
    need_store(it, args[0], fn, &db, &t);
    Value cond = n > 1 ? args[1] : v_dict(dict_new());   /* no condition: every record */
    if (cond.tag != VT_DICT) G_ERR0(it, ERR_FIND_DICT);
    List *out = list_new(4);
    for (long r = 0; r < t->nrows; r++) {
        Value rec = store_record(it, t, r);
        int all = 1;
        for (long i = 0; i < cond.as.d->n && all; i++) {
            Value got;                                   /* a missing key never matches */
            all = dict_get(rec.as.d, cond.as.d->items[i].key, &got)
                  && v_eq(got, cond.as.d->items[i].val);
        }
        if (all) list_push(out, rec);
    }
    return v_list(out);
}

static Value b_store_fix(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_GOCHIGI];
    Db *db; DbTable *t;
    need_store(it, need_arg(it, args, n, 0, fn), fn, &db, &t);
    if (n < 3 || args[2].tag != VT_DICT) G_ERR0(it, ERR_FIX_ARGS);
    long at = tab_find_rowid(t, to_int64(it, args[1], fn));
    if (at < 0) return v_bool(0);
    Value rec = store_record(it, t, at);
    Dict *upd = args[2].as.d;
    Dict *merged = dict_new();                          /* python: d.update() key order */
    for (long i = 0; i < rec.as.d->n; i++) {
        Value k = rec.as.d->items[i].key, nv;
        if (is_beonho(k)) continue;
        dict_set(merged, k, dict_get(upd, k, &nv) ? nv : rec.as.d->items[i].val);
    }
    for (long i = 0; i < upd->n; i++)
        if (!is_beonho(upd->items[i].key))
            dict_set(merged, upd->items[i].key, upd->items[i].val);
    GB b; gb_init(&b);
    json_val(&b, v_dict(merged), -1, 0, fn);
    cell_clear(&t->rows[at].cells[1]);
    t->rows[at].cells[1] = cell_text(b.p, (uint32_t)b.n);
    free(b.p);
    db_save(it, db);
    return v_bool(1);
}

static Value b_store_remove(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_PPAEGI];
    Db *db; DbTable *t;
    need_store(it, need_arg(it, args, n, 0, fn), fn, &db, &t);
    if (n < 2) G_ERR0(it, ERR_DEL_ARGS);
    long at = tab_find_rowid(t, to_int64(it, args[1], fn));
    if (at < 0) return v_bool(0);
    tab_remove(t, at);
    db_save(it, db);
    return v_bool(1);
}

/* ---------------------------------------------------------------- 거래
 * Writes inside the function stay in memory; success flushes once, failure puts
 * back the copy taken on entry and rethrows.
 */
static Value b_transaction(Interp *it, Value *args, int n) {
    Value h = n > 0 ? args[0] : v_nil();
    Db *db = NULL;
    DbTable *t;
    if (is_store(h)) store_of_handle(h, &db, &t);
    else db = db_of_handle(h);
    if (!db) G_ERR0(it, ERR_TX_HANDLE);
    Value fnv = n > 1 ? args[1] : v_nil();
    if (db->tx == 0) {
        db_drop_tables(&db->snap, &db->nsnap);
        if (db->ntabs) {
            db->snap = malloc(sizeof(DbTable *) * (size_t)db->ntabs);
            for (int i = 0; i < db->ntabs; i++) db->snap[i] = tab_clone(db->tabs[i]);
        }
        db->nsnap = db->ntabs;
    }
    db->tx++;
    Handler hd;
    hd.prev = it->top;
    it->top = &hd;
    int code = _setjmp(hd.jb);
    if (code == 0) {
        apply_func(it, fnv, NULL, 0);
        it->top = hd.prev;
        if (--db->tx == 0) {
            db_drop_tables(&db->snap, &db->nsnap);
            db_save(it, db);
        }
        return v_nil();
    }
    it->top = hd.prev;
    db_drop_tables(&db->tabs, &db->ntabs);
    db->tabs = db->snap;
    db->ntabs = db->captabs = db->nsnap;
    db->snap = NULL; db->nsnap = 0;
    db->tx = 0;
    g_throw(it, code);
}

/* ---------------------------------------------------------------- http server
 * One connection at a time, HTTP/1.0 with Content-Length: what python's
 * HTTPServer + BaseHTTPRequestHandler default to.  A route gets the request
 * dict {메서드,경로,질의,본문,쿠키} and answers with a string (200 html) or
 * {상태,헤더,본문,쿠키설정}.  Unknown paths go to the static folder if one was
 * given, otherwise 404.
 */
static const char *const SRV_HTML = "text/html; charset=utf-8";

static const struct { const char *ext, *type; } MIME_TABLE[] = {
    { ".html", "text/html; charset=utf-8" }, { ".css", "text/css; charset=utf-8" },
    { ".js", "text/javascript; charset=utf-8" }, { ".png", "image/png" },
    { ".jpg", "image/jpeg" }, { ".jpeg", "image/jpeg" }, { ".svg", "image/svg+xml" },
    { ".ico", "image/x-icon" }, { ".json", "application/json; charset=utf-8" },
    { ".txt", "text/plain; charset=utf-8" },
};

static const char *mime_of(const char *path) {
    const char *dot = strrchr(path, '.');
    if (dot) {
        char ext[16];
        size_t n = strlen(dot);
        if (n < sizeof ext) {
            for (size_t i = 0; i <= n; i++) ext[i] = (char)ascii_lower((unsigned char)dot[i]);
            for (size_t i = 0; i < sizeof MIME_TABLE / sizeof MIME_TABLE[0]; i++)
                if (!strcmp(ext, MIME_TABLE[i].ext)) return MIME_TABLE[i].type;
        }
    }
    return "application/octet-stream";
}

static const char *reason_of(int code) {
    switch (code) {
    case 200: return "OK";
    case 201: return "Created";
    case 204: return "No Content";
    case 301: return "Moved Permanently";
    case 302: return "Found";
    case 303: return "See Other";
    case 304: return "Not Modified";
    case 400: return "Bad Request";
    case 401: return "Unauthorized";
    case 403: return "Forbidden";
    case 404: return "Not Found";
    case 405: return "Method Not Allowed";
    case 500: return "Internal Server Error";
    case 501: return "Not Implemented";
    case 503: return "Service Unavailable";
    default: return "???";
    }
}

static int hexval(int c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

/* urllib.parse.quote(s, safe='') */
static void pct_enc(GB *b, const char *s, uint32_t n) {
    static const char *const HEX = "0123456789ABCDEF";
    for (uint32_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)s[i];
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')
            || c == '_' || c == '.' || c == '-' || c == '~')
            gb_ch(b, (char)c);
        else { gb_ch(b, '%'); gb_ch(b, HEX[c >> 4]); gb_ch(b, HEX[c & 15]); }
    }
}

/* urllib.parse.unquote / unquote_plus; a broken escape stays as written */
static Str *pct_dec(const char *s, uint32_t n, int plus) {
    GB b; gb_init(&b);
    for (uint32_t i = 0; i < n; i++) {
        if (plus && s[i] == '+') { gb_ch(&b, ' '); continue; }
        if (s[i] == '%' && i + 2 < n) {
            int hi = hexval((unsigned char)s[i + 1]), lo = hexval((unsigned char)s[i + 2]);
            if (hi >= 0 && lo >= 0) { gb_ch(&b, (char)(hi * 16 + lo)); i += 2; continue; }
        }
        gb_ch(&b, s[i]);
    }
    return gb_done(&b);
}

/* urllib.parse.parse_qs: '&' separated; a pair with no '=' or an empty value is
 * dropped, an empty name is kept, and the first value of a name wins */
static Dict *parse_qs(const char *s, uint32_t n) {
    Dict *d = dict_new();
    uint32_t i = 0;
    while (i < n) {
        uint32_t e = i;
        while (e < n && s[e] != '&') e++;
        uint32_t eq = i;
        while (eq < e && s[eq] != '=') eq++;
        if (eq < e && e > eq + 1) {
            Value k = v_str(pct_dec(s + i, eq - i, 1)), seen;
            if (!dict_get(d, k, &seen)) dict_set(d, k, v_str(pct_dec(s + eq + 1, e - eq - 1, 1)));
        }
        i = e + 1;
    }
    return d;
}

static Dict *parse_cookies(const char *s) {
    Dict *d = dict_new();
    if (!s) return d;
    uint32_t n = (uint32_t)strlen(s), i = 0;
    for (;;) {
        uint32_t e = i;
        while (e < n && s[e] != ';') e++;
        uint32_t a = i, z = e;
        while (a < z && (s[a] == ' ' || s[a] == '\t')) a++;
        while (z > a && (s[z - 1] == ' ' || s[z - 1] == '\t')) z--;
        uint32_t eq = a;
        while (eq < z && s[eq] != '=') eq++;
        if (eq > a)
            dict_set(d, v_str(pct_dec(s + a, eq - a, 0)),
                     v_str(eq < z ? pct_dec(s + eq + 1, z - eq - 1, 0) : str_from("")));
        if (e >= n) break;
        i = e + 1;
    }
    return d;
}

static void write_all(int fd, const char *p, size_t n) {
    while (n) {
        ssize_t w = write(fd, p, n);
        if (w <= 0) return;
        p += (size_t)w;
        n -= (size_t)w;
    }
}

/* a header a route built out of its own request data must not be able to end the
 * header block: a CR or LF in there opens a second, attacker written response
 * (splitting).  No legitimate header carries one, so drop them. */
static void gb_hdr(GB *b, Str *s) {
    for (uint32_t i = 0; i < s->len; i++)
        if (s->data[i] != '\r' && s->data[i] != '\n') gb_ch(b, s->data[i]);
}

static void srv_send(int fd, int code, Dict *headers, Dict *setcookie,
                     const char *body, size_t blen) {
    GB b; gb_init(&b);
    char line[80];
    snprintf(line, sizeof line, "HTTP/1.0 %d %s\r\n", code, reason_of(code));
    gb_cz(&b, line);
    if (headers)
        for (long i = 0; i < headers->n; i++) {
            gb_hdr(&b, v_stringify(headers->items[i].key));
            gb_cz(&b, ": ");
            gb_hdr(&b, v_stringify(headers->items[i].val));
            gb_cz(&b, "\r\n");
        }
    if (setcookie)
        for (long i = 0; i < setcookie->n; i++) {
            Value val = setcookie->items[i].val;
            int has_age = 0;
            int64_t age = 0;
            if (val.tag == VT_DICT) {                    /* {"값": ..., "만료": 초} */
                Value tmp;
                if (dict_get(val.as.d, v_str(str_from(STR_COOKIE_MAXAGE)), &tmp)) {
                    has_age = 1;
                    age = tmp.tag == VT_FLOAT ? (int64_t)tmp.as.f
                        : tmp.tag == VT_INT ? tmp.as.i : tmp.tag == VT_BOOL ? tmp.as.b : 0;
                }
                val = dict_get(val.as.d, v_str(str_from(STR_COOKIE_VAL)), &tmp)
                    ? tmp : v_str(str_from(""));
            }
            Str *k = v_stringify(setcookie->items[i].key);
            Str *v = v_stringify(val);
            gb_cz(&b, "Set-Cookie: ");
            pct_enc(&b, k->data, k->len);
            gb_ch(&b, '=');
            pct_enc(&b, v->data, v->len);
            gb_cz(&b, "; Path=/; HttpOnly");
            if (has_age) {
                snprintf(line, sizeof line, "; Max-Age=%lld", (long long)age);
                gb_cz(&b, line);
            }
            gb_cz(&b, "\r\n");
        }
    snprintf(line, sizeof line, "Content-Length: %llu\r\n\r\n", (unsigned long long)blen);
    gb_cz(&b, line);
    gb_put(&b, body, blen);
    write_all(fd, b.p, b.n);
    free(b.p);
}

static void srv_send_html(int fd, int code, const char *prefix, Str *tail) {
    Dict *h = dict_new();
    dict_set(h, v_str(str_from("Content-Type")), v_str(str_from(SRV_HTML)));
    GB b; gb_init(&b);
    gb_cz(&b, prefix);
    /* the tail is the request path / method / error text and this page is
     * text/html: unescaped it makes every route's 404 a reflected xss */
    if (tail) gb_str(&b, html_escape(v_str(tail)));
    srv_send(fd, code, h, NULL, b.p, b.n);
    free(b.p);
}

/* headers + body, or NULL when the peer went away */
static char *srv_read_request(int fd, size_t *hdrend_out, size_t *total_out) {
    GB b; gb_init(&b);
    size_t hdrend = 0;
    for (;;) {
        for (size_t i = 0; i + 1 < b.n && !hdrend; i++) {
            if (b.p[i] == '\n' && b.p[i + 1] == '\n') hdrend = i + 2;
            else if (i + 3 < b.n && !memcmp(b.p + i, "\r\n\r\n", 4)) hdrend = i + 4;
        }
        if (hdrend) break;
        char tmp[4096];
        ssize_t got = read(fd, tmp, sizeof tmp);
        if (got <= 0 || b.n > (16u << 20)) { free(b.p); return NULL; }
        gb_put(&b, tmp, (size_t)got);
    }
    size_t clen = 0;
    for (size_t i = 0; i + 15 < hdrend; i++)
        if ((i == 0 || b.p[i - 1] == '\n') && name_eq(b.p + i, 15, "content-length:", 15)) {
            clen = (size_t)strtoull(b.p + i + 15, NULL, 10);
            break;
        }
    while (b.n < hdrend + clen) {
        char tmp[4096];
        ssize_t got = read(fd, tmp, sizeof tmp);
        if (got <= 0) break;
        gb_put(&b, tmp, (size_t)got);
        /* Content-Length is the client's word: without the ceiling the header
         * loop already has, one request streams us out of memory */
        if (b.n > (16u << 20)) { free(b.p); return NULL; }
    }
    *hdrend_out = hdrend;
    *total_out = b.n;
    return b.p;
}

static Str *srv_header(char *req, size_t hdrend, const char *name) {
    size_t nl = strlen(name);
    for (size_t i = 0; i + nl < hdrend; i++)
        if ((i == 0 || req[i - 1] == '\n') && name_eq(req + i, (uint32_t)nl, name, (uint32_t)nl)) {
            const char *p = req + i + nl;
            while (*p == ' ' || *p == '\t') p++;
            const char *e = p;
            while (e < req + hdrend && *e != '\r' && *e != '\n') e++;
            return str_new(p, (size_t)(e - p));
        }
    return NULL;
}

static void srv_static(int fd, Str *dir, Str *path) {
    char root[PATH_MAX], full[PATH_MAX * 2], real[PATH_MAX];
    GB p; gb_init(&p);
    gb_str(&p, path);
    if (!p.n || p.p[p.n - 1] == '/') gb_cz(&p, "index.html");
    const char *rel = p.p;
    while (*rel == '/') rel++;
    int ok = realpath(dir->data, root) && strlen(root) + strlen(rel) + 2 < sizeof full;
    if (ok) snprintf(full, sizeof full, "%s/%s", root, rel);
    free(p.p);
    struct stat st;
    size_t rootlen = ok ? strlen(root) : 0;
    if (!ok || !realpath(full, real)
        || !(!strcmp(real, root) || (!strncmp(real, root, rootlen) && real[rootlen] == '/'))
        || stat(real, &st) || !S_ISREG(st.st_mode)) {
        srv_send_html(fd, 404, SRV_404, path);
        return;
    }
    FILE *f = fopen(real, "rb");
    if (!f) { srv_send_html(fd, 404, SRV_404, path); return; }
    GB body; gb_init(&body);
    char tmp[8192];
    size_t got;
    while ((got = fread(tmp, 1, sizeof tmp, f)) > 0) gb_put(&body, tmp, got);
    fclose(f);
    Dict *h = dict_new();
    dict_set(h, v_str(str_from("Content-Type")), v_str(str_from(mime_of(real))));
    srv_send(fd, 200, h, NULL, body.p, body.n);
    free(body.p);
}

/* 0 when the request was answered, else the interpreter signal to rethrow */
static int srv_one(Interp *it, int fd, Dict *routes, Str *staticdir) {
    size_t hdrend = 0, total = 0;
    char *req = srv_read_request(fd, &hdrend, &total);
    if (!req) return 0;
    char *sp1 = strchr(req, ' ');
    char *eol = strpbrk(req, "\r\n");
    if (!sp1 || !eol || sp1 > eol) { free(req); return 0; }
    *sp1 = 0;
    char *method = req;
    char *target = sp1 + 1;
    char *sp2 = strchr(target, ' ');
    if (sp2 && sp2 < eol) *sp2 = 0;
    else *eol = 0;
    char *hash = strchr(target, '#');                    /* urlsplit drops the fragment */
    if (hash) *hash = 0;
    char *qmark = strchr(target, '?');
    uint32_t plen = (uint32_t)(qmark ? (size_t)(qmark - target) : strlen(target));
    Str *path = pct_dec(target, plen, 0);
    Dict *query = qmark ? parse_qs(qmark + 1, (uint32_t)strlen(qmark + 1)) : dict_new();
    Str *ctype = srv_header(req, hdrend, "content-type:");
    Str *cookie = srv_header(req, hdrend, "cookie:");
    Str *body = str_new(req + hdrend, total - hdrend);
    if (!strcmp(method, "POST") && ctype
        && !strncmp(ctype->data, "application/x-www-form-urlencoded", 33)) {
        Dict *form = parse_qs(body->data, body->len);    /* form fields join 질의, body wins */
        for (long i = 0; i < form->n; i++) dict_set(query, form->items[i].key, form->items[i].val);
    }
    int get_or_post = !strcmp(method, "GET") || !strcmp(method, "POST");
    Value route;
    if (get_or_post && !dict_get(routes, v_str(path), &route)) {
        if (staticdir) srv_static(fd, staticdir, path);
        else srv_send_html(fd, 404, SRV_404, path);
        free(req);
        return 0;
    }
    if (!get_or_post) {
        Str *m = str_from(method);
        free(req);
        srv_send_html(fd, 501, "501 Unsupported method: ", m);
        return 0;
    }
    Dict *reqd = dict_new();
    dict_set(reqd, v_str(str_from(STR_REQ_METHOD)), v_str(str_from(method)));
    dict_set(reqd, v_str(str_from(STR_REQ_PATH)), v_str(path));
    dict_set(reqd, v_str(str_from(STR_REQ_QUERY)), v_dict(query));
    dict_set(reqd, v_str(str_from(STR_REQ_BODY)), v_str(body));
    dict_set(reqd, v_str(str_from(STR_REQ_COOKIE)),
             v_dict(parse_cookies(cookie ? cookie->data : NULL)));
    free(req);

    Value arg = v_dict(reqd);
    Value result;
    Handler h;
    h.prev = it->top;
    it->top = &h;
    int code = _setjmp(h.jb);
    if (code) {
        it->top = h.prev;
        if (code != GS_ERR) return code;
        srv_send_html(fd, 500, SRV_500, str_from(it->err ? it->err : ""));
        return 0;
    }
    result = apply_func(it, route, &arg, 1);
    it->top = h.prev;
    if (result.tag == VT_DICT) {
        Value st, hd, bd, ck;
        int status = dict_get(result.as.d, v_str(str_from(STR_RES_STATUS)), &st)
                   ? (int)to_int64(it, st, BUILTIN_NAMES[B_SEOBEO]) : 200;
        Dict *headers = NULL;
        if (dict_get(result.as.d, v_str(str_from(STR_RES_HEADERS)), &hd)
            && hd.tag == VT_DICT && hd.as.d->n)
            headers = hd.as.d;
        else {
            headers = dict_new();
            dict_set(headers, v_str(str_from("Content-Type")), v_str(str_from(SRV_HTML)));
        }
        Str *out = dict_get(result.as.d, v_str(str_from(STR_REQ_BODY)), &bd)
                 ? v_stringify(bd) : str_from("");
        Dict *cookies = dict_get(result.as.d, v_str(str_from(STR_RES_SETCOOKIE)), &ck)
                        && ck.tag == VT_DICT ? ck.as.d : NULL;
        srv_send(fd, status, headers, cookies, out->data, out->len);
    } else {
        Str *out = v_stringify(result);
        Dict *headers = dict_new();
        dict_set(headers, v_str(str_from("Content-Type")), v_str(str_from(SRV_HTML)));
        srv_send(fd, 200, headers, NULL, out->data, out->len);
    }
    return 0;
}

static volatile sig_atomic_t g_srv_stop;
static void srv_on_sigint(int sig) { (void)sig; g_srv_stop = 1; }

static Value b_server(Interp *it, Value *args, int n) {
    const char *fn = BUILTIN_NAMES[B_SEOBEO];
    int port = n > 0 ? (int)to_int64(it, args[0], fn) : 8000;
    if (n > 1 && args[1].tag != VT_DICT) G_ERR0(it, ERR_SRV_ROUTES);
    Dict *routes = n > 1 ? args[1].as.d : dict_new();
    Str *staticdir = n > 2 ? v_stringify(args[2]) : NULL;
    int srv = socket(AF_INET, SOCK_STREAM, 0);
    if (srv < 0) g_error(it, FMT_CALL_ERR, fn, strerror(errno));
    int one = 1;
    setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    struct sockaddr_in a;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    a.sin_port = htons((uint16_t)port);
    if (bind(srv, (struct sockaddr *)&a, sizeof a) || listen(srv, 8)) {
        int e = errno;
        close(srv);
        g_error(it, FMT_CALL_ERR, fn, strerror(e));
    }
    socklen_t alen = sizeof a;
    if (!getsockname(srv, (struct sockaddr *)&a, &alen)) port = ntohs(a.sin_port);
    fprintf(it->out, "%s%d\n", SRV_BANNER, port);
    fflush(it->out);
    struct sigaction sa, oldint;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = srv_on_sigint;
    g_srv_stop = 0;
    sigaction(SIGINT, &sa, &oldint);                     /* Ctrl-C ends the loop, like python */
    void (*oldpipe)(int) = signal(SIGPIPE, SIG_IGN);     /* a client hangup is not fatal */
    int rethrow = 0;
    while (!g_srv_stop && !rethrow) {
        int fd = accept(srv, NULL, NULL);
        if (fd < 0) {
            if (errno == EINTR) continue;
            break;
        }
        /* 한 번에 한 연결만 처리한다 — 파이썬 참조 구현(http.server.HTTPServer,
         * 스레드 없음)과 같은 설계고, 손으로 쓴 C 서버에 스레드·다중화를 넣는 것은
         * 얻는 것보다 위험이 크다. 그래서 조용한 연결 하나가 다음 요청을 이 시간만큼
         * 막는다. 30초는 브라우저의 예비 연결(preconnect) 하나만으로도 체감이 되므로
         * 5초로 줄인다 — 읽기 한 번당 5초이니 정상 요청(로컬·LAN)은 넉넉하다.
         * 남는 한계: 5초보다 자주 1바이트씩 흘려보내는 상대는 계속 붙어 있을 수 있고
         * (총 시한이 아니라 읽기별 시한이다), 응답을 읽어가지 않는 상대는 write 에서
         * 기다린다(보내기 시한은 큰 정적 파일 전송을 끊을 위험이 있어 두지 않았다). */
        struct timeval tv = { 5, 0 };                    /* a stalled peer must not wedge us */
        setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
        rethrow = srv_one(it, fd, routes, staticdir);
        close(fd);
    }
    sigaction(SIGINT, &oldint, NULL);
    signal(SIGPIPE, oldpipe);
    close(srv);
    if (rethrow) g_throw(it, rethrow);
    return v_nil();
}

/* ---------------------------------------------------------------- dispatch */
Value builtin_dispatch(Interp *it, int id, Value *args, int n) {
    switch (id) {
    case B_CHULRYEOG: return b_print(it, args, n);
    case B_GILI: return b_len(it, args, n);
    case B_SUSJA: return b_number(it, args, n);
    case B_CHUGA: return b_append(it, args, n);
    case B_HAB: return b_sum(it, args, n);
    case B_PYEONGGYUN: return b_mean(it, args, n);
    case B_JUNGANGGABS: return b_median(it, args, n);
    case B_PYOJUNPYEONCHA: return b_stdev(it, args, n);
    case B_CHOEBINGABS: return b_mode(it, args, n);
    case B_JEONGGYUHWA: return b_normalize(it, args, n);
    case B_JEONGRYEOL: return b_sort(it, args, n);
    case B_SANGWI: return b_topn(it, args, n);
    case B_CHOEDAE: return b_maxmin(it, args, n, 1);
    case B_CHOESO: return b_maxmin(it, args, n, 0);
    case B_BEOMWI: return b_range(it, args, n);
    case B_GANGYEOG: return b_linspace(it, args, n);
    case B_NANUGI: return b_split(it, args, n);
    case B_JULNANUGI: return b_splitlines(it, args, n);
    case B_WICHI: return b_find(it, args, n);
    case B_HABCHIGI: return b_join(it, args, n);
    case B_GEOKKURO: return b_reverse(it, args, n);
    case B_MODEL: return b_model(it, args, n);
    case B_JILMUN: return b_ai_q(it, args, n);
    case B_CHEGYEJILMUN: return b_ai_sq(it, args, n);
    case B_BUNRYU: return b_ai_classify(it, args, n);
    case B_YOYAG: return b_ai_summary(it, args, n);
    case B_BEONYEOG: return b_ai_translate(it, args, n);
    case B_CHUCHUL: return b_ai_extract(it, args, n);
    case B_DAEMUNJA: return b_case(it, args, n, 1);
    case B_SOMUNJA: return b_case(it, args, n, 0);
    case B_DADEUMGI: return b_strip(it, args, n, 3);
    case B_OENDADEUMGI: return b_strip(it, args, n, 1);
    case B_OREUNDADEUMGI: return b_strip(it, args, n, 2);
    case B_MALJULIM: return b_truncate(it, args, n);
    case B_BAKKUGI: return b_replace(it, args, n);
    case B_POHAM: return b_contains(it, args, n);
    case B_SIJAG: return b_startswith(it, args, n);
    case B_KKEUT: return b_endswith(it, args, n);
    case B_SUSJAINGA: return b_isnumber(it, args, n);
    case B_GEULJAINGA: return b_isalpha(it, args, n);
    case B_GONGBAEGINGA: return b_isspace(it, args, n);
    case B_TAIB: return b_type(it, args, n);
    case B_JEOLDAESGABS: return b_abs(it, args, n);
    case B_BANOLRIM: return b_round(it, args, n);
    case B_CHEONDANWI: return b_commas(it, args, n);
    case B_SAIGABS: return b_clamp(it, args, n);
    case B_CHOEDAEGONGYAGSU: return b_gcd(it, args, n);
    case B_CHOESOGONGBAESU: return b_lcm(it, args, n);
    case B_OLRIM: return b_ceilfloor(it, args, n, 1);
    case B_NAERIM: return b_ceilfloor(it, args, n, 0);
    case B_JEGOBGEUN: return b_sqrt(it, args, n);
    case B_GEODEUBJEGOB: return b_pow(it, args, n);
    case B_IBRYEOG: return b_input(it, args, n);
    case B_PAILILGGI: return b_readfile(it, args, n);
    case B_PAILSSEUGI: return b_writefile(it, args, n);
    case B_IEOSSEUGI: return b_appendfile(it, args, n);
    case B_PAILJONJAE: return b_fileexists(it, args, n);
    case B_PAILMOGROG: return b_listdir(it, args, n);
    case B_HYEONJAEWICHI: return b_getcwd(it, args, n);
    case B_WICHIBYEONGYEONG: return b_chdir(it, args, n);
    case B_POLDEOSAENGSEONG: return b_makedirs(it, args, n);
    case B_PAILSAGJE: return b_delete(it, args, n);
    case B_PAILBOGSA: return b_copy(it, args, n);
    case B_IREUMBAKKUGI: return b_rename(it, args, n);
    case B_PAILJEONGBO: return b_fileinfo(it, args, n);
    case B_OEBUSILHAENG: return b_system(it, args, n);
    case B_NALJJASIGAN: return b_datetime(it, args, n);
    case B_SAEGCHIL: return b_color(it, args, n);
    case B_HWANGYEONGBYEONSU: return b_getenv(it, args, n);
    case B_MODYUL: return b_module(it, args, n);
    case B_JIGEUM: return b_now(it, args, n);
    case B_KIDEUL: return b_keys(it, args, n);
    case B_GABSDEUL: return b_values(it, args, n);
    case B_HANGMOGDEUL: return b_items(it, args, n);
    case B_GABSEODGI: return b_dictget(it, args, n);
    case B_KIISSNA: return b_haskey(it, args, n);
    case B_JEISEUNPASING: return b_json_loads(it, args, n);
    case B_JEISEUNMUNJAYEOL: return b_json_dumps(it, args, n);
    case B_BYEONHWAN: return b_map(it, args, n);
    case B_SAENGSEONG: return b_generate(it, args, n);
    case B_GEOREUGI: return b_filter(it, args, n);
    case B_BUNHAL: return b_partition(it, args, n);
    case B_GEURUBHWA: return b_groupby(it, args, n);
    case B_JEOBGI: return b_reduce(it, args, n);
    case B_SEOSIG: return b_format(it, args, n);
    case B_JEONGRYEOLGIJUN: return b_sortby(it, args, n);
    case B_SANGWIGIJUN: return b_topby(it, args, n);
    case B_CHOEDAEGIJUN: return b_bestby(it, args, n, 1);
    case B_CHOESOGIJUN: return b_bestby(it, args, n, 0);
    case B_CHAJGI:                                  /* 찾기(저장소, 조건) or 찾기(목록, 함수) */
        return n > 0 && is_store(args[0]) ? b_store_find(it, args, n) : b_findfn(it, args, n);
    case B_ISSNA: return b_any(it, args, n);
    case B_MODU:                                    /* 모두(저장소) or 모두(목록, 함수) */
        return n > 0 && is_store(args[0]) ? b_store_all(it, args[0]) : b_all(it, args, n);
    case B_GOYU: return b_unique(it, args, n);
    case B_GAESU: return b_count(it, args, n);
    case B_BINDO: return b_freq(it, args, n);
    case B_MUKKEUM: return b_chunk(it, args, n);
    case B_PYEONGTANHWA: return b_flatten(it, args, n);
    case B_MUKKGI: return b_zip(it, args, n);
    case B_NUJEOGHAB: return b_cumsum(it, args, n, 0);
    case B_NUJEOGGOB: return b_cumsum(it, args, n, 1);
    case B_HOEJEON: return b_rotate(it, args, n);
    case B_JEONCHI: return b_transpose(it, args, n);
    case B_MUJAGWI: return b_randomf(it, args, n);
    case B_MUJAGWIJEONGSU: return b_randint(it, args, n);
    case B_MUJAGWISEONTAEG: return b_choice(it, args, n);
    case B_BYEONGHAB: return b_merge(it, args, n);
    case B_SAJEONMANDEULGI: return b_dictfrom(it, args, n);
    case B_BALSAENG: return b_raise(it, args, n);
    case B_OENJJOGCHAEUGI: return pad_common(it, args, n, 0, BUILTIN_NAMES[B_OENJJOGCHAEUGI]);
    case B_OREUNJJOGCHAEUGI: return pad_common(it, args, n, 1, BUILTIN_NAMES[B_OREUNJJOGCHAEUGI]);
    case B_GAUNDECHAEUGI: return pad_common(it, args, n, 2, BUILTIN_NAMES[B_GAUNDECHAEUGI]);
    case B_GYOJIBHAB: return b_setop(it, args, n, 0);
    case B_HABJIBHAB: return b_setop(it, args, n, 1);
    case B_CHAJIBHAB: return b_setop(it, args, n, 2);
    case B_MUNSEO: return b_document(it, args, n);
    case B_GEUL: return b_para(it, args, n);
    case B_MOGROG: return b_listtag(it, args, n);
    case B_YEONGYEOL: return b_link(it, args, n);
    case B_IBRYEOGPOM: return b_form(it, args, n);
    case B_SEOBEO: return b_server(it, args, n);
    case B_JARYOYEOLGI: return b_db_open(it, args, n);
    case B_SILHAENG: return b_db_exec(it, args, n);
    case B_JILUI: return b_db_query(it, args, n);
    case B_JARYODADGI: return b_db_close(it, args, n);
    case B_JEOJANGSO: return b_store(it, args, n);
    case B_NEOHGI: return b_put(it, args, n);
    case B_GOCHIGI: return b_store_fix(it, args, n);
    case B_PPAEGI: return b_store_remove(it, args, n);
    case B_GEORAE: return b_transaction(it, args, n);
    }
    g_error(it, FMT_CALL_ERR, "builtin", "bad id");
}
