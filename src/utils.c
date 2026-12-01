#include "ims.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

void ims_safe_strcpy(char *dst, size_t dst_sz, const char *src) {
    if (!dst || dst_sz == 0) return;
    if (!src) {
        dst[0] = '\0';
        return;
    }
    size_t len = strlen(src);
    if (len >= dst_sz) len = dst_sz - 1;
    memcpy(dst, src, len);
    dst[len] = '\0';
}

int ims_str_icmp(const char *a, const char *b) {
    if (!a && !b) return 0;
    if (!a) return -1;
    if (!b) return 1;
    while (*a && *b) {
        int ca = tolower((unsigned char)*a);
        int cb = tolower((unsigned char)*b);
        if (ca != cb) return ca - cb;
        a++;
        b++;
    }
    return tolower((unsigned char)*a) - tolower((unsigned char)*b);
}

bool ims_str_contains_icase(const char *haystack, const char *needle) {
    if (!haystack || !needle) return false;
    if (*needle == '\0') return true;
    size_t nlen = strlen(needle);
    for (const char *p = haystack; *p != '\0'; p++) {
        size_t i = 0;
        while (i < nlen && p[i] != '\0' &&
               tolower((unsigned char)p[i]) == tolower((unsigned char)needle[i])) {
            i++;
        }
        if (i == nlen) return true;
    }
    return false;
}

/* Howard Hinnant's civil/days algorithms for exact calendar arithmetic. */
static int64_t days_from_civil(int y, unsigned m, unsigned d) {
    y -= (m <= 2);
    const int era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = (unsigned)(y - era * 400);
    const unsigned doy = (153 * (m + (m > 2 ? (unsigned)-3 : 9)) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return (int64_t)era * 146097 + (int64_t)doe - 719468;
}

static Date civil_from_days(int64_t z) {
    z += 719468;
    const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    const unsigned doe = (unsigned)(z - era * 146097);
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    int y = (int)(yoe) + (int)era * 400;
    const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const unsigned mp = (5 * doy + 2) / 153;
    const unsigned d = doy - (153 * mp + 2) / 5 + 1;
    const unsigned m = mp + (mp < 10 ? 3 : (unsigned)-9);
    y += (m <= 2);
    Date res = { y, (int)m, (int)d };
    return res;
}

Date ims_today(void) {
    time_t now = time(NULL);
    struct tm *lt = localtime(&now);
    if (!lt) {
        Date fallback = { 2026, 1, 1 };
        return fallback;
    }
    Date d = { lt->tm_year + 1900, lt->tm_mon + 1, lt->tm_mday };
    return d;
}

int ims_date_to_int(Date d) {
    return d.year * 10000 + d.month * 100 + d.day;
}

static bool is_leap_year(int y) {
    return (y % 4 == 0 && y % 100 != 0) || (y % 400 == 0);
}

bool ims_is_valid_date(Date d) {
    if (d.year < 1900 || d.year > 2100) return false;
    if (d.month < 1 || d.month > 12) return false;
    static const int mdays[12] = { 31,28,31,30,31,30,31,31,30,31,30,31 };
    int max_d = mdays[d.month - 1];
    if (d.month == 2 && is_leap_year(d.year)) max_d = 29;
    return d.day >= 1 && d.day <= max_d;
}

Date ims_add_days(Date d, int days) {
    int64_t serial = days_from_civil(d.year, (unsigned)d.month, (unsigned)d.day);
    return civil_from_days(serial + days);
}

int ims_days_between(Date from, Date to) {
    int64_t a = days_from_civil(from.year, (unsigned)from.month, (unsigned)from.day);
    int64_t b = days_from_civil(to.year, (unsigned)to.month, (unsigned)to.day);
    return (int)(b - a);
}

bool ims_parse_date(const char *str, Date *out) {
    if (!str || !out) return false;
    int y = 0, m = 0, d = 0;
    if (sscanf(str, "%d-%d-%d", &y, &m, &d) != 3) return false;
    Date parsed = { y, m, d };
    if (!ims_is_valid_date(parsed)) return false;
    *out = parsed;
    return true;
}

void ims_format_date(Date d, char *buf, size_t sz) {
    if (!buf || sz == 0) return;
    snprintf(buf, sz, "%04d-%02d-%02d", d.year, d.month, d.day);
}

bool ims_parse_money(const char *str, Money *out) {
    if (!str || !out) return false;
    while (isspace((unsigned char)*str)) str++;
    if (*str == '\0') return false;

    bool neg = false;
    if (*str == '-') {
        neg = true;
        str++;
    } else if (*str == '+') {
        str++;
    }
    if (*str == '$') str++;

    int64_t whole = 0;
    int64_t frac = 0;
    int frac_digits = 0;
    bool seen_digit = false;
    bool in_frac = false;

    while (*str != '\0' && !isspace((unsigned char)*str)) {
        char c = *str++;
        if (c == ',') {
            if (in_frac) return false;
            continue;
        }
        if (c == '.') {
            if (in_frac) return false;
            in_frac = true;
            continue;
        }
        if (!isdigit((unsigned char)c)) return false;
        seen_digit = true;
        int d = c - '0';
        if (!in_frac) {
            if (whole > 9999999999LL) return false; /* DECIMAL(12,2) guard */
            whole = whole * 10 + d;
        } else {
            if (frac_digits >= 2) return false;
            frac = frac * 10 + d;
            frac_digits++;
        }
    }
    while (isspace((unsigned char)*str)) str++;
    if (*str != '\0' || !seen_digit) return false;

    if (frac_digits == 1) frac *= 10;
    Money cents = whole * 100 + frac;
    *out = neg ? -cents : cents;
    return true;
}

void ims_format_money(Money m, char *buf, size_t sz) {
    if (!buf || sz == 0) return;
    bool neg = (m < 0);
    uint64_t abs_m = neg ? (uint64_t)(-(m + 1)) + 1ULL : (uint64_t)m;
    uint64_t whole = abs_m / 100ULL;
    uint64_t cents = abs_m % 100ULL;

    char whole_buf[32];
    snprintf(whole_buf, sizeof(whole_buf), "%llu", (unsigned long long)whole);
    size_t wlen = strlen(whole_buf);

    char comma_buf[48];
    size_t ci = 0;
    for (size_t i = 0; i < wlen; i++) {
        if (i > 0 && (wlen - i) % 3 == 0) {
            comma_buf[ci++] = ',';
        }
        comma_buf[ci++] = whole_buf[i];
    }
    comma_buf[ci] = '\0';

    snprintf(buf, sz, "%s$%s.%02llu", neg ? "-" : "", comma_buf, (unsigned long long)cents);
}

int32_t ims_tax_category_bps(TaxCategory cat) {
    switch (cat) {
        case TAX_STANDARD: return 1500;
        case TAX_REDUCED:  return 500;
        case TAX_EXEMPT:   return 0;
        default:           return 1500;
    }
}

const char *ims_role_name(UserRole role) {
    switch (role) {
        case ROLE_ADMIN:         return "Administrator";
        case ROLE_BILLING_STAFF: return "Billing Staff";
        case ROLE_CLIENT:        return "Client";
        default:                 return "Unknown";
    }
}

const char *ims_status_name(InvoiceStatus status) {
    switch (status) {
        case INV_DRAFT:          return "Draft";
        case INV_SENT:           return "Sent";
        case INV_PARTIALLY_PAID: return "Partially Paid";
        case INV_PAID:           return "Paid";
        case INV_OVERDUE:        return "Overdue";
        case INV_CANCELLED:      return "Cancelled";
        default:                 return "Unknown";
    }
}

const char *ims_payment_method_name(PaymentMethod method) {
    switch (method) {
        case PAY_CASH:          return "Cash";
        case PAY_BANK_TRANSFER: return "Bank Transfer";
        case PAY_MOBILE_MONEY:  return "Mobile Money";
        case PAY_CARD:          return "Card";
        default:                return "Unknown";
    }
}

const char *ims_tax_category_name(TaxCategory cat) {
    switch (cat) {
        case TAX_STANDARD: return "Standard (15%)";
        case TAX_REDUCED:  return "Reduced (5%)";
        case TAX_EXEMPT:   return "Exempt (0%)";
        default:           return "Standard (15%)";
    }
}

