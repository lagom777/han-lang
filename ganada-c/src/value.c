/* value.c — values, strings (utf8), lists, dicts, formatting, interning */
#include "ganada.h"
#include <math.h>

Value v_nil(void) { Value v; v.tag = VT_NIL; v.as.i = 0; return v; }
Value v_bool(int b) { Value v; v.tag = VT_BOOL; v.as.b = b != 0; return v; }
Value v_int(int64_t i) { Value v; v.tag = VT_INT; v.as.i = i; return v; }
Value v_float(double f) { Value v; v.tag = VT_FLOAT; v.as.f = f; return v; }
Value v_str(Str *s) { Value v; v.tag = VT_STR; v.as.s = s; return v; }
Value v_list(List *l) { Value v; v.tag = VT_LIST; v.as.l = l; return v; }
Value v_dict(Dict *d) { Value v; v.tag = VT_DICT; v.as.d = d; return v; }

/* ---------------------------------------------------------------- strings */
/* 길이는 64비트로 재서 넘기 전에 막는다 — 넘으면 len 이 감기고, str_concat3 는 작은 버퍼에 큰 복사를 했다 */
static void check_len(uint64_t len) {
    if (len <= SEQ_MAX_LEN) return;
    Interp *it = gc_interp();
    if (it) g_error(it, "%s", ERR_TOO_LONG);
    fprintf(stderr, "fatal: string too long\n");
    exit(2);
}

Str *str_new(const char *data, size_t len) {
    check_len(len);
    Str *s = gc_alloc(sizeof(Str) + len + 1, GC_STR);
    s->len = (uint32_t)len; s->cplen = UINT32_MAX; s->flags = 0;
    memcpy(s->data, data, len); s->data[len] = 0;
    return s;
}

Str *str_from(const char *cstr) { return str_new(cstr, strlen(cstr)); }

Str *str_perm(const char *cstr) {
    uint32_t len = (uint32_t)strlen(cstr);
    Str *s = gc_alloc_perm(sizeof(Str) + len + 1, GC_STR);
    s->len = len; s->cplen = UINT32_MAX; s->flags = 0;
    memcpy(s->data, cstr, len); s->data[len] = 0;
    return s;
}

Str *str_own(char *data, size_t len) {
    if (len > SEQ_MAX_LEN) { free(data); check_len(len); }
    Str *s = gc_alloc(sizeof(Str) + len + 1, GC_STR);
    s->len = (uint32_t)len; s->cplen = UINT32_MAX; s->flags = 0;
    memcpy(s->data, data, len); s->data[len] = 0;
    free(data);
    return s;
}

Str *str_concat(Str *a, Str *b) {
    check_len((uint64_t)a->len + b->len);
    Str *s = gc_alloc(sizeof(Str) + a->len + b->len + 1, GC_STR);
    s->len = a->len + b->len; s->cplen = UINT32_MAX;
    s->flags = a->flags & b->flags;      /* html only if both html */
    memcpy(s->data, a->data, a->len);
    memcpy(s->data + a->len, b->data, b->len);
    s->data[s->len] = 0;
    return s;
}

Str *str_concat3(Str *a, Str *b, Str *c) {
    check_len((uint64_t)a->len + b->len + c->len);
    uint32_t n = a->len + b->len + c->len;
    Str *s = gc_alloc(sizeof(Str) + n + 1, GC_STR);
    s->len = n; s->cplen = UINT32_MAX;
    s->flags = a->flags & b->flags & c->flags;
    memcpy(s->data, a->data, a->len);
    memcpy(s->data + a->len, b->data, b->len);
    memcpy(s->data + a->len + b->len, c->data, c->len);
    s->data[n] = 0;
    return s;
}

/* decode one codepoint; returns codepoint, advances *adv by bytes read.
 * Every buffer handed here is NUL terminated (Str, source text, argv), so each
 * continuation test doubles as the bounds check: a byte in 0x80..0xBF cannot be
 * the terminator, which proves the byte after it is still inside the buffer.
 * Without it a string ending in a lone lead byte (\xF0) read up to 3 bytes past
 * the allocation — reachable from any %-encoded request path. */
uint32_t utf8_dec(const char *p, uint32_t *adv) {
    const unsigned char *u = (const unsigned char *)p;
    if (u[0] < 0x80) { *adv = 1; return u[0]; }
    if ((u[0] & 0xE0) == 0xC0 && (u[1] & 0xC0) == 0x80) {
        *adv = 2; return ((u[0] & 0x1F) << 6) | (u[1] & 0x3F);
    }
    if ((u[0] & 0xF0) == 0xE0 && (u[1] & 0xC0) == 0x80 && (u[2] & 0xC0) == 0x80) {
        *adv = 3; return ((u[0] & 0x0F) << 12) | ((u[1] & 0x3F) << 6) | (u[2] & 0x3F);
    }
    if ((u[0] & 0xF8) == 0xF0 && (u[1] & 0xC0) == 0x80 && (u[2] & 0xC0) == 0x80
        && (u[3] & 0xC0) == 0x80) {
        *adv = 4;
        return ((u[0] & 0x07) << 18) | ((u[1] & 0x3F) << 12) | ((u[2] & 0x3F) << 6) | (u[3] & 0x3F);
    }
    *adv = 1; return 0xFFFD;
}

uint32_t str_cplen(Str *s) {
    if (s->cplen != UINT32_MAX) return s->cplen;
    uint32_t n = 0;
    for (uint32_t i = 0; i < s->len;)
        i += (unsigned char)s->data[i] < 0x80 ? 1 :
             ((unsigned char)s->data[i] & 0xE0) == 0xC0 ? 2 :
             ((unsigned char)s->data[i] & 0xF0) == 0xE0 ? 3 : 4, n++;
    s->cplen = n;
    return n;
}

/* byte offset of codepoint index; negative counts from end; clamps to [0, len] */
long str_cp_byteoff(Str *s, long cpidx) {
    uint32_t total = str_cplen(s);
    if (cpidx < 0) cpidx += total;
    if (cpidx < 0) cpidx = 0;
    if (cpidx >= (long)total) return s->len;
    long off = 0;
    for (long k = 0; k < cpidx; k++) {
        unsigned char c = (unsigned char)s->data[off];
        off += c < 0x80 ? 1 : (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : 4;
    }
    return off;
}

Str *str_sub_cp(Str *s, long a, long b) {
    long ba = str_cp_byteoff(s, a), bb = str_cp_byteoff(s, b);
    if (bb < ba) bb = ba;
    Str *r = str_new(s->data + ba, (size_t)(bb - ba));
    r->flags = s->flags;
    return r;
}

Str *str_char_at(Str *s, long cpidx) { return str_sub_cp(s, cpidx, cpidx + 1); }

/* ---------------------------------------------------------------- lists */
/* cap 은 미리 잡을 양의 힌트일 뿐이다. 사용자 수(상위·묶음의 n, 생성의 개수)가 그대로 오면
 * sizeof(Value) * cap 이 넘쳐 작은 버퍼를 잡고 그 너머에 썼다(상위(목록, 2**60)). 많이
 * 미리 잡지 않는다 — 넘는 만큼은 list_push 가 늘린다. */
#define LIST_PREALLOC_MAX (1L << 16)

/* 목록이 자라다 메모리가 모자라면 프로그램을 끝내지 않고 오류를 던진다 — 시도/잡기로 잡힌다.
 * (범위(큰수) 같은 한 줄이 프로세스를 통째로 죽였다. 참조 구현도 여기서 잡히는 오류다.) */
static void list_no_memory(void) {
    Interp *it = gc_interp();
    if (it) g_error(it, "%s", ERR_NO_MEMORY);
    fprintf(stderr, "fatal: out of memory\n");
    exit(2);
}

List *list_new(long cap) {
    List *l = gc_alloc(sizeof(List), GC_LIST);
    l->n = 0; l->cap = cap < 4 ? 4 : cap > LIST_PREALLOC_MAX ? LIST_PREALLOC_MAX : cap;
    l->items = xmalloc(sizeof(Value) * l->cap);
    return l;
}

void list_push(List *l, Value v) {
    if (l->n == l->cap) {
        if (l->n >= SEQ_MAX_LEN) {
            Interp *it = gc_interp();
            if (it) g_error(it, "%s", ERR_TOO_LONG);
        }
        Value *grown = realloc(l->items, sizeof(Value) * (size_t)l->cap * 2);
        if (!grown) list_no_memory();          /* 목록은 그대로 둔 채 */
        l->items = grown;
        l->cap *= 2;
    }
    l->items[l->n++] = v;
}

/* ---------------------------------------------------------------- dicts */
static uint64_t mix64(uint64_t x) {
    x ^= x >> 30; x *= 0xbf58476d1ce4e5b9ULL;
    x ^= x >> 27; x *= 0x94d049bb133111ebULL;
    x ^= x >> 31; return x;
}

static uint64_t key_hash(Value k) {
    switch (k.tag) {
    case VT_STR: {
        uint64_t h = 1469598103934665603ULL;
        for (uint32_t i = 0; i < k.as.s->len; i++) {
            h ^= (unsigned char)k.as.s->data[i]; h *= 1099511628211ULL;
        }
        return h;
    }
    case VT_INT: return mix64((uint64_t)k.as.i + 0x9e3779b9ULL);
    case VT_FLOAT: {
        double f = k.as.f;
        if (f == floor(f) && f >= -9223372036854775808.0 && f < 9223372036854775808.0)
            return mix64((uint64_t)(int64_t)f + 0x9e3779b9ULL);   /* 1.0 == 1 (int64 범위 전부) */
        uint64_t u; memcpy(&u, &f, 8);
        return mix64(u ^ 0x51ed275bULL);
    }
    case VT_BOOL: return mix64((uint64_t)(k.as.b != 0) + 0x9e3779b9ULL);   /* 참 == 1 — 같은 키다 */
    case VT_NIL: return mix64(0xd1ce);
    default: return mix64((uint64_t)(uintptr_t)k.as.s);
    }
}

static void dict_rehash(Dict *d, uint32_t ncap) {
    free(d->idx);
    d->icap = ncap;
    d->idx = xcalloc(d->icap, sizeof(uint32_t));
    for (long i = 0; i < d->n; i++) {
        uint64_t h = key_hash(d->items[i].key);
        uint32_t m = d->icap - 1, p = (uint32_t)h & m;
        while (d->idx[p]) p = (p + 1) & m;
        d->idx[p] = (uint32_t)i + 1;
    }
}

Dict *dict_new(void) {
    Dict *d = gc_alloc(sizeof(Dict), GC_DICT);
    d->n = 0; d->cap = 8;
    d->items = xmalloc(sizeof(DEntry) * d->cap);
    d->icap = 16; d->idx = xcalloc(d->icap, sizeof(uint32_t));
    return d;
}

/* find position of key or -1 */
static long dict_find(Dict *d, Value key) {
    uint64_t h = key_hash(key);
    uint32_t m = d->icap - 1, p = (uint32_t)h & m;
    while (d->idx[p]) {
        if (v_eq(d->items[d->idx[p] - 1].key, key)) return (long)(d->idx[p] - 1);
        p = (p + 1) & m;
    }
    return -1;
}

/* 목록·사전은 키가 못 된다(바뀌는 값이라 같은 키를 다시 찾을 수 없다). 예전엔 주소로 해시해서
 * 조용히 들어갔고, 같은 내용의 다른 목록으로는 찾지 못했다. */
static void check_key(Value key) {
    if (key.tag != VT_LIST && key.tag != VT_DICT) return;
    Interp *it = gc_interp();
    if (it) g_error(it, ERR_UNHASHABLE, v_typename(key));
    fprintf(stderr, "fatal: unhashable dict key\n");
    exit(2);
}

void dict_set(Dict *d, Value key, Value val) {
    check_key(key);
    long pos = dict_find(d, key);
    if (pos >= 0) { d->items[pos].val = val; return; }
    if (d->n == d->cap) {
        d->cap *= 2;
        d->items = xrealloc(d->items, sizeof(DEntry) * d->cap);
    }
    if ((d->n + 1) * 10 >= d->icap * 7) dict_rehash(d, d->icap * 2);
    d->items[d->n].key = key;
    d->items[d->n].val = val;
    uint64_t h = key_hash(key);
    uint32_t m = d->icap - 1, p = (uint32_t)h & m;
    while (d->idx[p]) p = (p + 1) & m;
    d->idx[p] = (uint32_t)d->n + 1;
    d->n++;
}

bool dict_get(Dict *d, Value key, Value *out) {
    check_key(key);
    long pos = dict_find(d, key);
    if (pos < 0) return false;
    *out = d->items[pos].val;
    return true;
}

/* ---------------------------------------------------------------- truthy/eq/cmp */
bool v_truthy(Value v) {
    switch (v.tag) {
    case VT_LIST: return v.as.l->n > 0;
    case VT_DICT: return v.as.d->n > 0;
    case VT_STR: return v.as.s->len > 0;
    case VT_BOOL: return v.as.b != 0;
    case VT_NIL: return false;
    case VT_INT: return v.as.i != 0;
    case VT_FLOAT: return v.as.f != 0;
    default: return true;
    }
}

static int is_numeric(Value v) { return v.tag == VT_INT || v.tag == VT_FLOAT || v.tag == VT_BOOL; }

/* 정수와 실수를 값 그대로 견준다: -1 · 0 · 1, NaN 이면 2. 정수를 double 로 바꿔 견주면 2^53 위에서
 * 서로 다른 수가 같아진다(9007199254740993 == 9007199254740992.0 이 참이었다). */
static int cmp_int_dbl(int64_t i, double f) {
    if (isnan(f)) return 2;
    if (f >= 9223372036854775808.0) return -1;
    if (f < -9223372036854775808.0) return 1;
    int64_t t = (int64_t)f;                     /* 0 쪽으로 버림 — 범위 안이라 안전 */
    if (i != t) return i < t ? -1 : 1;
    double frac = f - (double)t;                /* 소수부가 있으면 |f| < 2^53 이라 정확하다 */
    return frac > 0 ? -1 : frac < 0 ? 1 : 0;
}

/* 두 수의 순서: -1 · 0 · 1, 한쪽이 NaN 이면 2 */
static int num_cmp(Value a, Value b) {
    int af = a.tag == VT_FLOAT, bf = b.tag == VT_FLOAT;
    if (af && bf) {
        if (isnan(a.as.f) || isnan(b.as.f)) return 2;
        return a.as.f < b.as.f ? -1 : a.as.f > b.as.f ? 1 : 0;
    }
    int64_t x = a.tag == VT_INT ? a.as.i : (int64_t)(a.as.b != 0);
    int64_t y = b.tag == VT_INT ? b.as.i : (int64_t)(b.as.b != 0);
    if (!af && !bf) return x < y ? -1 : x > y ? 1 : 0;
    if (af) { int c = cmp_int_dbl(y, a.as.f); return c == 2 ? 2 : -c; }
    return cmp_int_dbl(x, b.as.f);
}

static int bitlen128(unsigned __int128 x) {
    uint64_t hi = (uint64_t)(x >> 64), lo = (uint64_t)x;
    return hi ? 128 - __builtin_clzll(hi) : lo ? 64 - __builtin_clzll(lo) : 0;
}

/* 정수 n / d (d != 0) 의 참값에 가장 가까운 실수 — 파이썬의 int / int 와 같다. 둘을 double 로 바꿔
 * 나누면 2^53 위에서 두 번 반올림된다(9007199254740993 / 3 이 3002399751580330.5 였다, 답은 …331).
 * 128비트로 받는 것은 64비트 정수 둘의 차(65비트)까지 그대로 나누기 위해서다. */
double int_div128(__int128 n, __int128 d) {
    if (n == 0) return d < 0 ? -0.0 : 0.0;
    int neg = (n < 0) != (d < 0);
    unsigned __int128 a = n < 0 ? 0 - (unsigned __int128)n : (unsigned __int128)n;
    unsigned __int128 b = d < 0 ? 0 - (unsigned __int128)d : (unsigned __int128)d;
    double r;
    if (a < ((unsigned __int128)1 << 53) && b < ((unsigned __int128)1 << 53))
        r = (double)(uint64_t)a / (double)(uint64_t)b;              /* 둘 다 정확히 담긴다 */
    else {
        /* 몫을 55비트 넘게 정수로 구해(나머지는 '끈끈한 비트') 53비트로 한 번만 반올림한다 */
        int shift = 55 - (bitlen128(a) - bitlen128(b));
        if (shift < 0) shift = 0;
        unsigned __int128 num = a << shift;                         /* |n|, |d| < 2^66 이면 넘치지 않는다 */
        unsigned __int128 q = num / b;
        int sticky = (num % b) != 0;
        int drop = bitlen128(q) - 53;                               /* 2 이상 */
        unsigned __int128 low = q & (((unsigned __int128)1 << drop) - 1), half = (unsigned __int128)1 << (drop - 1);
        uint64_t mant = (uint64_t)(q >> drop);
        if (low > half || (low == half && (sticky || (mant & 1)))) mant++;
        r = ldexp((double)mant, drop - shift);
    }
    return neg ? -r : r;
}

double int_div(int64_t n, int64_t d) { return int_div128(n, d); }

bool v_eq(Value a, Value b) {
    if (is_numeric(a) && is_numeric(b)) return num_cmp(a, b) == 0;
    if (a.tag != b.tag) return false;
    switch (a.tag) {
    case VT_NIL: return true;
    case VT_STR: {
        Str *x = a.as.s, *y = b.as.s;
        return x->len == y->len && memcmp(x->data, y->data, x->len) == 0;
    }
    case VT_LIST: {
        if (a.as.l == b.as.l) return true;      /* 같은 목록은 NaN 을 담고 있어도 자기와 같다 */
        if (a.as.l->n != b.as.l->n) return false;
        for (long i = 0; i < a.as.l->n; i++)
            if (!v_eq(a.as.l->items[i], b.as.l->items[i])) return false;
        return true;
    }
    case VT_DICT: {
        if (a.as.d == b.as.d) return true;
        if (a.as.d->n != b.as.d->n) return false;
        for (long i = 0; i < a.as.d->n; i++) {
            Value ov;
            if (!dict_get(b.as.d, a.as.d->items[i].key, &ov)) return false;
            if (!v_eq(a.as.d->items[i].val, ov)) return false;
        }
        return true;
    }
    case VT_FUNC: return a.as.fn == b.as.fn;
    default: return false;
    }
}

int v_cmp(Value a, Value b, bool *err) {
    *err = false;
    if (is_numeric(a) && is_numeric(b)) { int c = num_cmp(a, b); return c == 2 ? 0 : c; }
    if (a.tag == VT_STR && b.tag == VT_STR) {
        Str *x = a.as.s, *y = b.as.s;
        uint32_t n = x->len < y->len ? x->len : y->len;
        int c = memcmp(x->data, y->data, n);
        if (c) return c < 0 ? -1 : 1;
        return x->len < y->len ? -1 : x->len > y->len ? 1 : 0;
    }
    if (a.tag == VT_LIST && b.tag == VT_LIST) {
        long n = a.as.l->n < b.as.l->n ? a.as.l->n : b.as.l->n;
        for (long i = 0; i < n; i++) {
            if (!v_eq(a.as.l->items[i], b.as.l->items[i])) {
                /* 처음 다른 자리에서 결과가 정해진다. NaN 이면(같지도 않고 순서도 없다) 0 —
                 * 예전엔 그 자리를 건너뛰고 다음 원소로 순서를 정했다 */
                int c = v_cmp(a.as.l->items[i], b.as.l->items[i], err);
                return *err ? 0 : c;
            }
        }
        return a.as.l->n < b.as.l->n ? -1 : a.as.l->n > b.as.l->n ? 1 : 0;
    }
    *err = true;
    return 0;
}

const char *v_typename(Value v) {
    switch (v.tag) {
    case VT_BOOL: return STR_TYPE_BOOL;
    case VT_NIL: return KW_EOBSEUM;
    case VT_INT: return STR_TYPE_INT;
    case VT_FLOAT: return STR_TYPE_FLOAT;
    case VT_STR: return STR_TYPE_STR;
    case VT_LIST: return STR_TYPE_LIST;
    case VT_DICT: return STR_TYPE_DICT;
    case VT_FUNC: return KW_HAMSU;
    }
    return STR_TYPE_UNKNOWN;
}

/* ---------------------------------------------------------------- float fmt */
void fmt_float(double x, char *buf) {
    if (isnan(x)) { strcpy(buf, "nan"); return; }
    if (isinf(x)) { strcpy(buf, x < 0 ? "-inf" : "inf"); return; }
    for (int p = 1; p <= 17; p++) {
        snprintf(buf, 40, "%.*g", p, x);
        if (strtod(buf, NULL) == x) return;
    }
    snprintf(buf, 40, "%.17g", x);
}

/* 파이썬 repr(float): 가장 짧게 되돌아오는 숫자열을, 지수가 -4 이상 16 미만이면 풀어서 쓰고
 * 아니면 지수 꼴로 쓴다. 예전엔 %g 를 그대로 써서 100.0 이 "1e+02" 였다. */
Str *str_float_repr(double x) {
    if (isnan(x)) return str_from("nan");
    if (isinf(x)) return str_from(x < 0 ? "-inf" : "inf");
    char e[48];
    for (int p = 0; p <= 16; p++) {
        snprintf(e, sizeof e, "%.*e", p, x);
        if (strtod(e, NULL) == x) break;
    }
    char digits[24], out[80];
    int nd = 0, neg = e[0] == '-';
    const char *q = e + neg;
    for (; *q && *q != 'e'; q++) if (*q != '.') digits[nd++] = *q;
    while (nd > 1 && digits[nd - 1] == '0') nd--;
    int e10 = atoi(q + 1), o = 0;
    if (neg) out[o++] = '-';
    if (e10 >= -4 && e10 < 16) {
        if (e10 < 0) {
            out[o++] = '0'; out[o++] = '.';
            for (int i = 0; i < -e10 - 1; i++) out[o++] = '0';
            for (int i = 0; i < nd; i++) out[o++] = digits[i];
        } else {
            for (int i = 0; i <= e10; i++) out[o++] = i < nd ? digits[i] : '0';
            out[o++] = '.';
            if (nd > e10 + 1) for (int i = e10 + 1; i < nd; i++) out[o++] = digits[i];
            else out[o++] = '0';
        }
        out[o] = 0;
    } else {
        out[o++] = digits[0];
        if (nd > 1) { out[o++] = '.'; for (int i = 1; i < nd; i++) out[o++] = digits[i]; }
        snprintf(out + o, sizeof out - (size_t)o, "e%c%02d", e10 < 0 ? '-' : '+', abs(e10));
    }
    return str_from(out);
}

/* ---------------------------------------------------------------- stringify
 * List/Dict can contain themselves (추가(가, 가)).  Walk without a visited set
 * overflowed the C stack (SIGSEGV).  Track heap object pointers and raise the
 * same Korean recursion/cycle error the reference implementation uses. */
typedef struct { char *p; size_t n, cap; } SBuf;

#define SS_MAX 512
static void *ss_stack[SS_MAX];
static int ss_n;

static void ss_reset(void) { ss_n = 0; }

/* 1 = pushed, 0 = cycle or depth cap (caller must raise) */
static int ss_push(void *p) {
    for (int i = 0; i < ss_n; i++)
        if (ss_stack[i] == p) return 0;
    if (ss_n >= SS_MAX) return 0;
    ss_stack[ss_n++] = p;
    return 1;
}
static void ss_pop(void) { if (ss_n > 0) ss_n--; }

static void ss_cycle(void) {
    Interp *it = gc_interp();
    if (it) g_error(it, "%s", ERR_RECURSION_ALT);
    /* no interp: should not happen after interp_new; abort rather than SIGSEGV */
    fprintf(stderr, "fatal: cycle in stringify without interp\n");
    exit(2);
}

static void sb_put(SBuf *b, const char *s, size_t n) {
    if (b->n + n + 1 > b->cap) {
        while (b->n + n + 1 > b->cap) b->cap *= 2;
        b->p = xrealloc(b->p, b->cap);
    }
    memcpy(b->p + b->n, s, n); b->n += n; b->p[b->n] = 0;
}
static void sb_cz(SBuf *b, const char *s) { sb_put(b, s, strlen(s)); }

static void stringify_into(SBuf *b, Value v) {
    char tmp[48];
    switch (v.tag) {
    case VT_BOOL: sb_cz(b, v.as.b ? KW_CHAM : KW_GEOJIS); return;
    case VT_NIL: sb_cz(b, KW_EOBSEUM); return;
    case VT_INT: snprintf(tmp, sizeof tmp, "%lld", (long long)v.as.i); sb_cz(b, tmp); return;
    case VT_FLOAT:
        if (v.as.f == floor(v.as.f) && fabs(v.as.f) < 9.0e18) {
            snprintf(tmp, sizeof tmp, "%lld", (long long)v.as.f);
        } else if (isfinite(v.as.f) && v.as.f == floor(v.as.f)) {
            /* 파이썬은 정수값 실수를 크기와 상관없이 str(int(v)) 로 쓴다(1e20 → 1000…0, C 는 1e+20 이었다).
             * 정수값 double 의 %.0f 는 그 정확한 십진 전개다 — 최대 309자리 */
            char big[330];
            snprintf(big, sizeof big, "%.0f", v.as.f);
            sb_cz(b, big); return;
        } else {
            fmt_float(v.as.f, tmp);
        }
        sb_cz(b, tmp); return;
    case VT_STR: sb_put(b, v.as.s->data, v.as.s->len); return;
    case VT_FUNC: {
        const char *nm = v.as.fn->name ? v.as.fn->name : "";
        size_t need = strlen(nm) + 32;
        char *buf = malloc(need);
        snprintf(buf, need, FMT_FUNC_REPR, nm);
        sb_cz(b, buf);
        free(buf);
        return;
    }
    case VT_LIST: {
        if (!ss_push(v.as.l)) ss_cycle();
        sb_cz(b, "[");
        for (long i = 0; i < v.as.l->n; i++) {
            if (i) sb_cz(b, ", ");
            stringify_into(b, v.as.l->items[i]);
        }
        sb_cz(b, "]");
        ss_pop();
        return;
    }
    case VT_DICT: {
        if (!ss_push(v.as.d)) ss_cycle();
        sb_cz(b, "{");
        for (long i = 0; i < v.as.d->n; i++) {
            if (i) sb_cz(b, ", ");
            stringify_into(b, v.as.d->items[i].key);
            sb_cz(b, ": ");
            stringify_into(b, v.as.d->items[i].val);
        }
        sb_cz(b, "}");
        ss_pop();
        return;
    }
    }
}

Str *v_stringify(Value v) {
    /* longjmp on cycle skips ss_pop — always reset at entry */
    ss_reset();
    SBuf b = { xmalloc(64), 0, 64 };
    b.p[0] = 0;
    stringify_into(&b, v);
    ss_reset();
    return str_own(b.p, b.n);
}

/* ---------------------------------------------------------------- interning */
static uint64_t fnv(const char *s, uint32_t len) {
    uint64_t h = 1469598103934665603ULL;
    for (uint32_t i = 0; i < len; i++) { h ^= (unsigned char)s[i]; h *= 1099511628211ULL; }
    return h;
}

const char *intern(Interp *it, const char *s, uint32_t len) {
    if (it->in * 10 >= it->icap * 7) {
        uint32_t ncap = it->icap ? it->icap * 2 : 1024;
        char **nt = calloc(ncap, sizeof(char *));
        for (uint32_t i = 0; i < it->icap; i++) {
            if (it->itab[i]) {
                uint32_t p = (uint32_t)fnv(it->itab[i], (uint32_t)strlen(it->itab[i])) & (ncap - 1);
                while (nt[p]) p = (p + 1) & (ncap - 1);
                nt[p] = it->itab[i];
            }
        }
        free(it->itab); it->itab = nt; it->icap = ncap;
    }
    uint32_t m = it->icap - 1, p = (uint32_t)fnv(s, len) & m;
    while (it->itab[p]) {
        if (strlen(it->itab[p]) == len && memcmp(it->itab[p], s, len) == 0)
            return it->itab[p];
        p = (p + 1) & m;
    }
    char *cp = malloc(len + 1);
    memcpy(cp, s, len); cp[len] = 0;
    it->itab[p] = cp; it->in++;
    return cp;
}

const char *intern_cz(Interp *it, const char *s) { return intern(it, s, (uint32_t)strlen(s)); }
