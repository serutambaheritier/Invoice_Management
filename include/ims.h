#ifndef IMS_H
#define IMS_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

/* Exact decimal representation: 100 = 1.00 currency unit (DECIMAL(12,2) equivalent). */
typedef int64_t Money;

#define IMS_MAX_NAME        96
#define IMS_MAX_EMAIL       96
#define IMS_MAX_PHONE       32
#define IMS_MAX_ADDR        160
#define IMS_MAX_TAX_ID      40
#define IMS_MAX_CODE        32
#define IMS_MAX_DESC        128
#define IMS_MAX_REF         64
#define IMS_MAX_INV_NO      32
#define IMS_MAX_HASH_HEX    128  /* "salt_hex:hash_hex" */
#define IMS_MAX_NOTE        160

typedef enum {
    ROLE_ADMIN = 1,
    ROLE_BILLING_STAFF = 2,
    ROLE_CLIENT = 3
} UserRole;

typedef enum {
    INV_DRAFT = 0,
    INV_SENT = 1,
    INV_PARTIALLY_PAID = 2,
    INV_PAID = 3,
    INV_OVERDUE = 4,
    INV_CANCELLED = 5
} InvoiceStatus;

typedef enum {
    PAY_CASH = 1,
    PAY_BANK_TRANSFER = 2,
    PAY_MOBILE_MONEY = 3,
    PAY_CARD = 4
} PaymentMethod;

typedef enum {
    TAX_STANDARD = 1, /* 15.00% = 1500 bps */
    TAX_REDUCED  = 2, /* 5.00%  = 500 bps  */
    TAX_EXEMPT   = 3  /* 0.00%  = 0 bps    */
} TaxCategory;

typedef struct {
    int year;
    int month;
    int day;
} Date;

typedef struct {
    uint32_t user_id;
    char full_name[IMS_MAX_NAME];
    char email[IMS_MAX_EMAIL];
    char password_hash[IMS_MAX_HASH_HEX];
    UserRole role;
    uint32_t linked_client_id; /* 0 for staff/admin; >0 for ROLE_CLIENT */
    bool is_active;
} User;

typedef struct {
    uint32_t client_id;
    char company_name[IMS_MAX_NAME];
    char contact_person[IMS_MAX_NAME];
    char email[IMS_MAX_EMAIL];
    char phone[IMS_MAX_PHONE];
    char address[IMS_MAX_ADDR];
    char tax_id[IMS_MAX_TAX_ID];
    bool is_archived;
} Client;

typedef struct {
    uint32_t catalog_id;
    char item_code[IMS_MAX_CODE];
    char description[IMS_MAX_DESC];
    Money unit_price;          /* exact cents */
    TaxCategory default_tax;
    bool is_archived;
} CatalogItem;

typedef struct InvoiceItemNode {
    uint32_t item_id;
    uint32_t invoice_id;
    char item_code[IMS_MAX_CODE];
    char description[IMS_MAX_DESC];
    int32_t quantity;
    Money unit_price;          /* exact cents */
    Money line_total;          /* quantity * unit_price */
    struct InvoiceItemNode *next;
} InvoiceItemNode;

typedef struct PaymentNode {
    uint32_t payment_id;
    uint32_t invoice_id;
    Date payment_date;
    Money amount;              /* exact cents */
    PaymentMethod method;
    char reference_no[IMS_MAX_REF];
    struct PaymentNode *next;
} PaymentNode;

typedef struct Invoice {
    uint32_t invoice_id;
    char invoice_number[IMS_MAX_INV_NO]; /* DRAFT-XXXX until issued -> INV-YYYY-XXXX */
    uint32_t client_id;
    Date issue_date;
    int32_t payment_terms_days;
    Date due_date;
    Money subtotal;            /* sum(line_totals) */
    Money discount_amount;     /* flat discount in cents */
    int32_t tax_rate_bps;      /* basis points: 1500 = 15.00% */
    Money tax_total;           /* (subtotal - discount) * tax_rate_bps / 10000 */
    Money grand_total;         /* subtotal - discount + tax_total */
    Money amount_paid;         /* sum(recorded payments) */
    Money balance_due;         /* grand_total - amount_paid */
    InvoiceStatus status;
    bool is_locked;            /* locked upon approval & issuance */
    Money credit_note_amount;  /* optional adjustment / credit note */
    char notes[IMS_MAX_NOTE];
    InvoiceItemNode *items_head;
    InvoiceItemNode *items_tail;
    int32_t item_count;
    PaymentNode *payments_head;
    PaymentNode *payments_tail;
    int32_t payment_count;
} Invoice;

typedef struct AuditEntry {
    uint32_t audit_id;
    Date date;
    uint32_t actor_user_id;
    char actor_email[IMS_MAX_EMAIL];
    char action[48];
    char target[48];
    char details[IMS_MAX_NOTE];
} AuditEntry;

/* Forward declarations of data structure containers defined in ds.h */
typedef struct UserNode UserNode;
typedef struct ClientNode ClientNode;
typedef struct CatalogNode CatalogNode;
typedef struct InvoiceNode InvoiceNode;
typedef struct AuditNode AuditNode;
typedef struct HashTable HashTable;
typedef struct ClientBSTNode ClientBSTNode;

typedef struct {
    UserNode *users_head;
    UserNode *users_tail;
    size_t user_count;

    ClientNode *clients_head;
    ClientNode *clients_tail;
    size_t client_count;

    CatalogNode *catalog_head;
    CatalogNode *catalog_tail;
    size_t catalog_count;

    InvoiceNode *invoices_head;
    InvoiceNode *invoices_tail;
    size_t invoice_count;

    AuditNode *audit_head;
    AuditNode *audit_tail;
    size_t audit_count;

    /* Fast O(1) lookup Hash Tables */
    HashTable *user_email_idx;
    HashTable *client_id_idx;
    HashTable *catalog_code_idx;
    HashTable *invoice_id_idx;
    HashTable *invoice_no_idx;

    /* Binary Search Tree for sorted Client Directory traversal */
    ClientBSTNode *client_bst_root;

    /* Auto-incrementing IDs & sequential invoice counter */
    uint32_t next_user_id;
    uint32_t next_client_id;
    uint32_t next_catalog_id;
    uint32_t next_invoice_id;
    uint32_t next_invoice_seq;
    uint32_t next_item_id;
    uint32_t next_payment_id;
    uint32_t next_audit_id;

    Date current_date;
    User *logged_in_user;
    char data_dir[256];
    char export_dir[256];
} IMSContext;

/* Initialization & Lifecycle */
void ims_init(IMSContext *ctx, const char *data_dir, const char *export_dir);
void ims_destroy(IMSContext *ctx);
void ims_seed_defaults(IMSContext *ctx);

/* Calculation & Lifecycle Operations (src/calc.c) */
Money ims_calc_tax(Money taxable_amount, int32_t tax_rate_bps);
void ims_recalculate_invoice(Invoice *inv);
bool ims_add_invoice_item(IMSContext *ctx, Invoice *inv, const char *code,
                          const char *desc, int32_t qty, Money unit_price, char *err, size_t err_sz);
bool ims_update_invoice_item(Invoice *inv, uint32_t item_id, int32_t new_qty,
                             Money new_unit_price, char *err, size_t err_sz);
bool ims_remove_invoice_item(Invoice *inv, uint32_t item_id, char *err, size_t err_sz);
bool ims_approve_and_issue_invoice(IMSContext *ctx, Invoice *inv, char *err, size_t err_sz);
bool ims_cancel_invoice(IMSContext *ctx, Invoice *inv, const char *reason,
                        Money credit_note_amt, char *err, size_t err_sz);
bool ims_record_payment(IMSContext *ctx, Invoice *inv, Date pay_date, Money amount,
                        PaymentMethod method, const char *ref_no,
                        PaymentNode **out_payment, char *err, size_t err_sz);
int ims_refresh_overdue_statuses(IMSContext *ctx);

/* Audit & Entity Helpers */
void ims_log_audit(IMSContext *ctx, const char *action, const char *target, const char *details);
User *ims_create_user(IMSContext *ctx, const char *full_name, const char *email,
                      const char *plain_password, UserRole role, uint32_t linked_client_id,
                      char *err, size_t err_sz);
Client *ims_create_client(IMSContext *ctx, const char *company_name, const char *contact_person,
                          const char *email, const char *phone, const char *address,
                          const char *tax_id, char *err, size_t err_sz);
CatalogItem *ims_create_catalog_item(IMSContext *ctx, const char *item_code, const char *desc,
                                     Money unit_price, TaxCategory default_tax,
                                     char *err, size_t err_sz);
Invoice *ims_create_draft_invoice(IMSContext *ctx, uint32_t client_id, Date issue_date,
                                  int32_t payment_terms_days, int32_t tax_rate_bps,
                                  const char *notes, char *err, size_t err_sz);

/* RBAC Checks */
bool ims_can_access_invoice(const User *user, const Invoice *inv);

/* Storage (src/storage.c) */
bool ims_save_all(const IMSContext *ctx);
bool ims_load_all(IMSContext *ctx);

/* Utilities (src/utils.c) */
Date ims_today(void);
int ims_date_to_int(Date d);
bool ims_is_valid_date(Date d);
Date ims_add_days(Date d, int days);
int ims_days_between(Date from, Date to);
bool ims_parse_date(const char *str, Date *out);
void ims_format_date(Date d, char *buf, size_t sz);
bool ims_parse_money(const char *str, Money *out);
void ims_format_money(Money m, char *buf, size_t sz);
int32_t ims_tax_category_bps(TaxCategory cat);
const char *ims_role_name(UserRole role);
const char *ims_status_name(InvoiceStatus status);
const char *ims_payment_method_name(PaymentMethod method);
const char *ims_tax_category_name(TaxCategory cat);
bool ims_str_contains_icase(const char *haystack, const char *needle);
int ims_str_icmp(const char *a, const char *b);
void ims_safe_strcpy(char *dst, size_t dst_sz, const char *src);

/* Console UI (src/ui.c) */
void ims_run_cli(IMSContext *ctx);

#endif /* IMS_H */

