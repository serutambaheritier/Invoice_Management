#include "ims.h"
#include "ds.h"
#include "security.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ============================================================================
 * Core Calculation Logic (Section 3 — Exact Integer Fixed-Point Arithmetic)
 * ============================================================================ */

Money ims_calc_tax(Money taxable_amount, int32_t tax_rate_bps) {
    if (taxable_amount <= 0 || tax_rate_bps <= 0) return 0;
    /* Split to prevent int64 overflow while performing exact half-up rounding:
     * (taxable_amount * tax_rate_bps + 5000) / 10000 */
    int64_t q = taxable_amount / 10000;
    int64_t r = taxable_amount % 10000;
    return q * (int64_t)tax_rate_bps + (r * (int64_t)tax_rate_bps + 5000) / 10000;
}

void ims_recalculate_invoice(Invoice *inv) {
    if (!inv) return;

    Money subtotal = 0;
    for (InvoiceItemNode *it = inv->items_head; it != NULL; it = it->next) {
        it->line_total = (Money)it->quantity * it->unit_price;
        subtotal += it->line_total;
    }
    inv->subtotal = subtotal;

    if (inv->discount_amount < 0) inv->discount_amount = 0;
    if (inv->discount_amount > inv->subtotal) inv->discount_amount = inv->subtotal;

    Money taxable = inv->subtotal - inv->discount_amount;
    inv->tax_total = ims_calc_tax(taxable, inv->tax_rate_bps);
    inv->grand_total = taxable + inv->tax_total;

    Money paid = 0;
    for (PaymentNode *p = inv->payments_head; p != NULL; p = p->next) {
        paid += p->amount;
    }
    inv->amount_paid = paid;
    inv->balance_due = inv->grand_total - inv->amount_paid;
    if (inv->balance_due < 0) inv->balance_due = 0;
}

/* ============================================================================
 * Context Initialization, Seeding & Destruction
 * ============================================================================ */

void ims_init(IMSContext *ctx, const char *data_dir, const char *export_dir) {
    memset(ctx, 0, sizeof(*ctx));
    ctx->user_email_idx   = ht_create(64);
    ctx->client_id_idx    = ht_create(128);
    ctx->catalog_code_idx = ht_create(128);
    ctx->invoice_id_idx   = ht_create(256);
    ctx->invoice_no_idx   = ht_create(256);

    ctx->next_user_id     = 1;
    ctx->next_client_id   = 1;
    ctx->next_catalog_id  = 1;
    ctx->next_invoice_id  = 1;
    ctx->next_invoice_seq = 1;
    ctx->next_item_id     = 1;
    ctx->next_payment_id  = 1;
    ctx->next_audit_id    = 1;

    ctx->current_date = ims_today();
    ims_safe_strcpy(ctx->data_dir, sizeof(ctx->data_dir), data_dir ? data_dir : "data");
    ims_safe_strcpy(ctx->export_dir, sizeof(ctx->export_dir), export_dir ? export_dir : "exports");
}

void ims_destroy(IMSContext *ctx) {
    if (!ctx) return;

    UserNode *un = ctx->users_head;
    while (un) { UserNode *nx = un->next; free(un); un = nx; }

    ClientNode *cn = ctx->clients_head;
    while (cn) { ClientNode *nx = cn->next; free(cn); cn = nx; }

    CatalogNode *catn = ctx->catalog_head;
    while (catn) { CatalogNode *nx = catn->next; free(catn); catn = nx; }

    InvoiceNode *in = ctx->invoices_head;
    while (in) {
        InvoiceNode *nx = in->next;
        ds_free_invoice_children(&in->data);
        free(in);
        in = nx;
    }

    AuditNode *an = ctx->audit_head;
    while (an) { AuditNode *nx = an->next; free(an); an = nx; }

    ht_destroy(ctx->user_email_idx);
    ht_destroy(ctx->client_id_idx);
    ht_destroy(ctx->catalog_code_idx);
    ht_destroy(ctx->invoice_id_idx);
    ht_destroy(ctx->invoice_no_idx);
    bst_destroy_clients(ctx->client_bst_root);

    memset(ctx, 0, sizeof(*ctx));
}

void ims_log_audit(IMSContext *ctx, const char *action, const char *target, const char *details) {
    if (!ctx) return;
    AuditEntry e;
    memset(&e, 0, sizeof(e));
    e.audit_id = ctx->next_audit_id++;
    e.date = ctx->current_date;
    if (ctx->logged_in_user) {
        e.actor_user_id = ctx->logged_in_user->user_id;
        ims_safe_strcpy(e.actor_email, sizeof(e.actor_email), ctx->logged_in_user->email);
    } else {
        e.actor_user_id = 0;
        ims_safe_strcpy(e.actor_email, sizeof(e.actor_email), "system");
    }
    ims_safe_strcpy(e.action, sizeof(e.action), action ? action : "");
    ims_safe_strcpy(e.target, sizeof(e.target), target ? target : "");
    ims_safe_strcpy(e.details, sizeof(e.details), details ? details : "");
    ds_append_audit(ctx, &e);
}

/* ============================================================================
 * Entity Creation & RBAC
 * ============================================================================ */

User *ims_create_user(IMSContext *ctx, const char *full_name, const char *email,
                      const char *plain_password, UserRole role, uint32_t linked_client_id,
                      char *err, size_t err_sz) {
    if (!full_name || !*full_name || !email || !*email || !plain_password || !*plain_password) {
        snprintf(err, err_sz, "Full name, email, and password are required.");
        return NULL;
    }
    if (ds_find_user_by_email(ctx, email) != NULL) {
        snprintf(err, err_sz, "A user with email '%s' already exists.", email);
        return NULL;
    }
    if (role == ROLE_CLIENT && ds_find_client_by_id(ctx, linked_client_id) == NULL) {
        snprintf(err, err_sz, "Client user must link to a valid Client ID.");
        return NULL;
    }

    User u;
    memset(&u, 0, sizeof(u));
    u.user_id = ctx->next_user_id++;
    ims_safe_strcpy(u.full_name, sizeof(u.full_name), full_name);
    ims_safe_strcpy(u.email, sizeof(u.email), email);
    sec_hash_password(plain_password, u.password_hash, sizeof(u.password_hash));
    u.role = role;
    u.linked_client_id = (role == ROLE_CLIENT) ? linked_client_id : 0;
    u.is_active = true;

    ds_append_user(ctx, &u);
    ims_log_audit(ctx, "USER_CREATE", u.email, ims_role_name(role));
    return ds_find_user_by_email(ctx, u.email);
}

Client *ims_create_client(IMSContext *ctx, const char *company_name, const char *contact_person,
                          const char *email, const char *phone, const char *address,
                          const char *tax_id, char *err, size_t err_sz) {
    if (!company_name || !*company_name || !email || !*email) {
        snprintf(err, err_sz, "Company name and email are required.");
        return NULL;
    }
    Client c;
    memset(&c, 0, sizeof(c));
    c.client_id = ctx->next_client_id++;
    ims_safe_strcpy(c.company_name, sizeof(c.company_name), company_name);
    ims_safe_strcpy(c.contact_person, sizeof(c.contact_person), contact_person);
    ims_safe_strcpy(c.email, sizeof(c.email), email);
    ims_safe_strcpy(c.phone, sizeof(c.phone), phone);
    ims_safe_strcpy(c.address, sizeof(c.address), address);
    ims_safe_strcpy(c.tax_id, sizeof(c.tax_id), tax_id);
    c.is_archived = false;

    ds_append_client(ctx, &c);
    char target[48];
    snprintf(target, sizeof(target), "CLIENT-%u", c.client_id);
    ims_log_audit(ctx, "CLIENT_CREATE", target, c.company_name);
    return ds_find_client_by_id(ctx, c.client_id);
}

CatalogItem *ims_create_catalog_item(IMSContext *ctx, const char *item_code, const char *desc,
                                     Money unit_price, TaxCategory default_tax,
                                     char *err, size_t err_sz) {
    if (!item_code || !*item_code || !desc || !*desc) {
        snprintf(err, err_sz, "Item code and description are required.");
        return NULL;
    }
    if (unit_price < 0) {
        snprintf(err, err_sz, "Unit price cannot be negative.");
        return NULL;
    }
    if (ds_find_catalog_by_code(ctx, item_code) != NULL) {
        snprintf(err, err_sz, "Catalog item code '%s' already exists.", item_code);
        return NULL;
    }

    CatalogItem item;
    memset(&item, 0, sizeof(item));
    item.catalog_id = ctx->next_catalog_id++;
    ims_safe_strcpy(item.item_code, sizeof(item.item_code), item_code);
    ims_safe_strcpy(item.description, sizeof(item.description), desc);
    item.unit_price = unit_price;
    item.default_tax = default_tax;
    item.is_archived = false;

    ds_append_catalog(ctx, &item);
    ims_log_audit(ctx, "CATALOG_CREATE", item.item_code, item.description);
    return ds_find_catalog_by_code(ctx, item.item_code);
}

Invoice *ims_create_draft_invoice(IMSContext *ctx, uint32_t client_id, Date issue_date,
                                  int32_t payment_terms_days, int32_t tax_rate_bps,
                                  const char *notes, char *err, size_t err_sz) {
    Client *cl = ds_find_client_by_id(ctx, client_id);
    if (!cl) {
        snprintf(err, err_sz, "Client ID %u not found.", client_id);
        return NULL;
    }
    if (cl->is_archived) {
        snprintf(err, err_sz, "Cannot create invoice for archived client '%s'.", cl->company_name);
        return NULL;
    }
    if (!ims_is_valid_date(issue_date)) {
        snprintf(err, err_sz, "Invalid issue date.");
        return NULL;
    }
    if (payment_terms_days < 0 || payment_terms_days > 365) {
        snprintf(err, err_sz, "Payment terms must be between 0 and 365 days.");
        return NULL;
    }
    if (tax_rate_bps < 0 || tax_rate_bps > 10000) {
        snprintf(err, err_sz, "Tax rate must be between 0%% and 100%%.");
        return NULL;
    }

    Invoice inv;
    memset(&inv, 0, sizeof(inv));
    inv.invoice_id = ctx->next_invoice_id++;
    snprintf(inv.invoice_number, sizeof(inv.invoice_number), "DRAFT-%04u", inv.invoice_id);
    inv.client_id = client_id;
    inv.issue_date = issue_date;
    inv.payment_terms_days = payment_terms_days;
    inv.due_date = ims_add_days(issue_date, payment_terms_days);
    inv.tax_rate_bps = tax_rate_bps;
    inv.status = INV_DRAFT;
    inv.is_locked = false;
    ims_safe_strcpy(inv.notes, sizeof(inv.notes), notes ? notes : "");

    ds_append_invoice(ctx, &inv);
    ims_log_audit(ctx, "INVOICE_DRAFT", inv.invoice_number, cl->company_name);
    return ds_find_invoice_by_id(ctx, inv.invoice_id);
}

/* ============================================================================
 * Invoice Line Items, Approval/Issuance, Cancellation, Payments, Overdue
 * ============================================================================ */

bool ims_add_invoice_item(IMSContext *ctx, Invoice *inv, const char *code,
                          const char *desc, int32_t qty, Money unit_price,
                          char *err, size_t err_sz) {
    if (!inv) { snprintf(err, err_sz, "Invoice not found."); return false; }
    if (inv->is_locked || inv->status != INV_DRAFT) {
        snprintf(err, err_sz, "Cannot modify line items on a locked or non-draft invoice.");
        return false;
    }
    if (!desc || !*desc || qty <= 0 || unit_price < 0) {
        snprintf(err, err_sz, "Description required, quantity must be > 0, unit price >= 0.");
        return false;
    }

    InvoiceItemNode *node = (InvoiceItemNode *)calloc(1, sizeof(InvoiceItemNode));
    if (!node) { snprintf(err, err_sz, "Out of memory."); return false; }
    node->item_id = ctx->next_item_id++;
    node->invoice_id = inv->invoice_id;
    ims_safe_strcpy(node->item_code, sizeof(node->item_code), code ? code : "CUSTOM");
    ims_safe_strcpy(node->description, sizeof(node->description), desc);
    node->quantity = qty;
    node->unit_price = unit_price;
    node->line_total = (Money)qty * unit_price;

    if (!inv->items_head) inv->items_head = inv->items_tail = node;
    else {
        inv->items_tail->next = node;
        inv->items_tail = node;
    }
    inv->item_count++;
    ims_recalculate_invoice(inv);
    return true;
}

bool ims_update_invoice_item(Invoice *inv, uint32_t item_id, int32_t new_qty,
                             Money new_unit_price, char *err, size_t err_sz) {
    if (!inv) { snprintf(err, err_sz, "Invoice not found."); return false; }
    if (inv->is_locked || inv->status != INV_DRAFT) {
        snprintf(err, err_sz, "Invoice is locked.");
        return false;
    }
    if (new_qty <= 0 || new_unit_price < 0) {
        snprintf(err, err_sz, "Quantity must be > 0 and unit price >= 0.");
        return false;
    }
    for (InvoiceItemNode *it = inv->items_head; it; it = it->next) {
        if (it->item_id == item_id) {
            it->quantity = new_qty;
            it->unit_price = new_unit_price;
            ims_recalculate_invoice(inv);
            return true;
        }
    }
    snprintf(err, err_sz, "Line item ID %u not found.", item_id);
    return false;
}

bool ims_remove_invoice_item(Invoice *inv, uint32_t item_id, char *err, size_t err_sz) {
    if (!inv) { snprintf(err, err_sz, "Invoice not found."); return false; }
    if (inv->is_locked || inv->status != INV_DRAFT) {
        snprintf(err, err_sz, "Invoice is locked.");
        return false;
    }
    InvoiceItemNode *prev = NULL;
    InvoiceItemNode *cur = inv->items_head;
    while (cur) {
        if (cur->item_id == item_id) {
            if (prev) prev->next = cur->next;
            else inv->items_head = cur->next;
            if (inv->items_tail == cur) inv->items_tail = prev;
            free(cur);
            inv->item_count--;
            ims_recalculate_invoice(inv);
            return true;
        }
        prev = cur;
        cur = cur->next;
    }
    snprintf(err, err_sz, "Line item ID %u not found.", item_id);
    return false;
}

bool ims_approve_and_issue_invoice(IMSContext *ctx, Invoice *inv, char *err, size_t err_sz) {
    if (!ctx || !inv) { snprintf(err, err_sz, "Invoice not found."); return false; }
    if (inv->status != INV_DRAFT) {
        snprintf(err, err_sz, "Only Draft invoices can be approved and issued.");
        return false;
    }
    if (inv->item_count <= 0) {
        snprintf(err, err_sz, "Cannot issue an invoice with zero line items.");
        return false;
    }

    ims_recalculate_invoice(inv);
    ht_remove(ctx->invoice_no_idx, inv->invoice_number);

    uint32_t seq = ctx->next_invoice_seq++;
    snprintf(inv->invoice_number, sizeof(inv->invoice_number),
             "INV-%04d-%04u", inv->issue_date.year, seq);
    ht_put(ctx->invoice_no_idx, inv->invoice_number, inv);

    inv->is_locked = true;
    if (inv->grand_total == 0) {
        inv->status = INV_PAID;
    } else if (ims_date_to_int(ctx->current_date) > ims_date_to_int(inv->due_date)) {
        inv->status = INV_OVERDUE;
    } else {
        inv->status = INV_SENT;
    }

    char total_str[32];
    ims_format_money(inv->grand_total, total_str, sizeof(total_str));
    ims_log_audit(ctx, "INVOICE_ISSUE", inv->invoice_number, total_str);
    return true;
}

bool ims_cancel_invoice(IMSContext *ctx, Invoice *inv, const char *reason,
                        Money credit_note_amt, char *err, size_t err_sz) {
    if (!ctx || !inv) { snprintf(err, err_sz, "Invoice not found."); return false; }
    if (inv->status == INV_CANCELLED) {
        snprintf(err, err_sz, "Invoice is already Cancelled.");
        return false;
    }
    if (inv->status == INV_PAID) {
        snprintf(err, err_sz, "Fully Paid invoices cannot be cancelled.");
        return false;
    }
    if (credit_note_amt < 0 || credit_note_amt > inv->grand_total) {
        snprintf(err, err_sz, "Credit note amount must be between $0.00 and Grand Total.");
        return false;
    }

    inv->status = INV_CANCELLED;
    inv->is_locked = true;
    inv->credit_note_amount = credit_note_amt;
    if (reason && *reason) {
        ims_safe_strcpy(inv->notes, sizeof(inv->notes), reason);
    }

    char details[IMS_MAX_NOTE];
    char cn_str[32];
    ims_format_money(credit_note_amt, cn_str, sizeof(cn_str));
    snprintf(details, sizeof(details), "CreditNote=%s | %s", cn_str,
             (reason && *reason) ? reason : "Cancelled");
    ims_log_audit(ctx, "INVOICE_CANCEL", inv->invoice_number, details);
    return true;
}

bool ims_record_payment(IMSContext *ctx, Invoice *inv, Date pay_date, Money amount,
                        PaymentMethod method, const char *ref_no,
                        PaymentNode **out_payment, char *err, size_t err_sz) {
    if (!ctx || !inv) { snprintf(err, err_sz, "Invoice not found."); return false; }
    if (inv->status == INV_DRAFT || inv->status == INV_CANCELLED || inv->status == INV_PAID) {
        snprintf(err, err_sz, "Cannot record payment for invoice in '%s' status.",
                 ims_status_name(inv->status));
        return false;
    }
    if (!ims_is_valid_date(pay_date)) {
        snprintf(err, err_sz, "Invalid payment date.");
        return false;
    }
    if (amount <= 0) {
        snprintf(err, err_sz, "Payment amount must be greater than zero.");
        return false;
    }
    if (amount > inv->balance_due) {
        char bal_str[32];
        ims_format_money(inv->balance_due, bal_str, sizeof(bal_str));
        snprintf(err, err_sz, "Payment exceeds Balance Due (%s).", bal_str);
        return false;
    }

    PaymentNode *p = (PaymentNode *)calloc(1, sizeof(PaymentNode));
    if (!p) { snprintf(err, err_sz, "Out of memory."); return false; }
    p->payment_id = ctx->next_payment_id++;
    p->invoice_id = inv->invoice_id;
    p->payment_date = pay_date;
    p->amount = amount;
    p->method = method;
    ims_safe_strcpy(p->reference_no, sizeof(p->reference_no), ref_no ? ref_no : "N/A");

    if (!inv->payments_head) inv->payments_head = inv->payments_tail = p;
    else {
        inv->payments_tail->next = p;
        inv->payments_tail = p;
    }
    inv->payment_count++;

    ims_recalculate_invoice(inv);
    if (inv->balance_due == 0) {
        inv->status = INV_PAID;
    } else if (ims_date_to_int(ctx->current_date) > ims_date_to_int(inv->due_date)) {
        inv->status = INV_OVERDUE;
    } else {
        inv->status = INV_PARTIALLY_PAID;
    }

    char amt_str[32];
    ims_format_money(amount, amt_str, sizeof(amt_str));
    char details[IMS_MAX_NOTE];
    snprintf(details, sizeof(details), "%s via %s (Ref: %s)",
             amt_str, ims_payment_method_name(method), p->reference_no);
    ims_log_audit(ctx, "PAYMENT_RECORD", inv->invoice_number, details);

    if (out_payment) *out_payment = p;
    return true;
}

int ims_refresh_overdue_statuses(IMSContext *ctx) {
    if (!ctx) return 0;
    int escalated = 0;
    int today_int = ims_date_to_int(ctx->current_date);

    for (InvoiceNode *n = ctx->invoices_head; n != NULL; n = n->next) {
        Invoice *inv = &n->data;
        if ((inv->status == INV_SENT || inv->status == INV_PARTIALLY_PAID) &&
            inv->balance_due > 0 &&
            today_int > ims_date_to_int(inv->due_date)) {
            inv->status = INV_OVERDUE;
            escalated++;
            ims_log_audit(ctx, "OVERDUE_ESCALATE", inv->invoice_number,
                          "Automatically flagged overdue past due date");
        }
    }
    return escalated;
}

bool ims_can_access_invoice(const User *user, const Invoice *inv) {
    if (!user || !inv) return false;
    if (user->role == ROLE_ADMIN || user->role == ROLE_BILLING_STAFF) return true;
    if (user->role == ROLE_CLIENT) {
        return user->linked_client_id == inv->client_id && inv->status != INV_DRAFT;
    }
    return false;
}

/* ============================================================================
 * Default Seed Data (First Run)
 * ============================================================================ */

void ims_seed_defaults(IMSContext *ctx) {
    char err[128];

    Client *c1 = ims_create_client(ctx, "Apex Logistics Ltd", "Sarah Jenkins",
                                   "billing@apexlogistics.com", "+1-555-0142",
                                   "420 Harbor Blvd, Suite 300", "TAX-90412-US", err, sizeof(err));
    Client *c2 = ims_create_client(ctx, "BlueSky Retail Group", "Marcus Vance",
                                   "accounts@blueskyretail.com", "+1-555-0189",
                                   "88 Market Street, Floor 5", "TAX-77319-US", err, sizeof(err));
    Client *c3 = ims_create_client(ctx, "Crestwood Medical Clinic", "Dr. Elena Rostova",
                                   "finance@crestwoodmed.org", "+1-555-0211",
                                   "150 Oakridge Ave", "TAX-55104-US", err, sizeof(err));

    /* Default RBAC accounts */
    ims_create_user(ctx, "System Administrator", "admin@ims.local", "admin123",
                    ROLE_ADMIN, 0, err, sizeof(err));
    ims_create_user(ctx, "Claire Billing", "staff@ims.local", "staff123",
                    ROLE_BILLING_STAFF, 0, err, sizeof(err));
    if (c1) {
        ims_create_user(ctx, "Sarah Jenkins (Apex)", "client@apexlogistics.com", "client123",
                        ROLE_CLIENT, c1->client_id, err, sizeof(err));
    }
    if (c2) {
        ims_create_user(ctx, "Marcus Vance (BlueSky)", "client@blueskyretail.com", "client123",
                        ROLE_CLIENT, c2->client_id, err, sizeof(err));
    }

    /* Product & Service Catalog */
    ims_create_catalog_item(ctx, "SRV-CONS", "IT Systems Architecture Consulting (Hour)",
                            15000, TAX_STANDARD, err, sizeof(err));
    ims_create_catalog_item(ctx, "SRV-SUPP", "Monthly Managed Cloud Support Plan",
                            49900, TAX_STANDARD, err, sizeof(err));
    ims_create_catalog_item(ctx, "PRD-LIC",  "Enterprise Annual Software License",
                            120000, TAX_STANDARD, err, sizeof(err));
    ims_create_catalog_item(ctx, "SRV-TRN",  "On-site Staff Training Workshop",
                            85000, TAX_REDUCED, err, sizeof(err));
    ims_create_catalog_item(ctx, "EXP-AUD",  "Regulatory Compliance Audit Fee",
                            35000, TAX_EXEMPT, err, sizeof(err));

    /* Seed sample invoices showcasing all lifecycle stages */
    Date today = ctx->current_date;
    if (c1) {
        /* 1. Overdue invoice (issued 45 days ago, Net 30) with partial payment */
        Date old_issue = ims_add_days(today, -45);
        Invoice *inv1 = ims_create_draft_invoice(ctx, c1->client_id, old_issue, 30, 1500,
                                                 "Q3 Infrastructure Migration", err, sizeof(err));
        if (inv1) {
            ims_add_invoice_item(ctx, inv1, "PRD-LIC", "Enterprise Annual Software License", 1, 120000, err, sizeof(err));
            ims_add_invoice_item(ctx, inv1, "SRV-CONS", "IT Systems Architecture Consulting (Hour)", 6, 15000, err, sizeof(err));
            inv1->discount_amount = 10000; /* $100.00 discount */
            ims_approve_and_issue_invoice(ctx, inv1, err, sizeof(err));
            ims_record_payment(ctx, inv1, ims_add_days(old_issue, 10), 100000,
                               PAY_BANK_TRANSFER, "WIRE-88421", NULL, err, sizeof(err));
        }

        /* 2. Paid invoice */
        Date paid_issue = ims_add_days(today, -20);
        Invoice *inv2 = ims_create_draft_invoice(ctx, c1->client_id, paid_issue, 15, 1500,
                                                 "Monthly Support Retainer", err, sizeof(err));
        if (inv2) {
            ims_add_invoice_item(ctx, inv2, "SRV-SUPP", "Monthly Managed Cloud Support Plan", 1, 49900, err, sizeof(err));
            ims_approve_and_issue_invoice(ctx, inv2, err, sizeof(err));
            ims_record_payment(ctx, inv2, ims_add_days(paid_issue, 5), inv2->grand_total,
                               PAY_CARD, "CARD-44109", NULL, err, sizeof(err));
        }
    }

    if (c2) {
        /* 3. Sent / Pending invoice */
        Invoice *inv3 = ims_create_draft_invoice(ctx, c2->client_id, today, 30, 500,
                                                 "Staff Onboarding Workshop", err, sizeof(err));
        if (inv3) {
            ims_add_invoice_item(ctx, inv3, "SRV-TRN", "On-site Staff Training Workshop", 2, 85000, err, sizeof(err));
            ims_approve_and_issue_invoice(ctx, inv3, err, sizeof(err));
        }
    }

    if (c3) {
        /* 4. Draft invoice */
        Invoice *inv4 = ims_create_draft_invoice(ctx, c3->client_id, today, 15, 0,
                                                 "Annual Compliance Review (Draft)", err, sizeof(err));
        if (inv4) {
            ims_add_invoice_item(ctx, inv4, "EXP-AUD", "Regulatory Compliance Audit Fee", 1, 35000, err, sizeof(err));
        }
    }

    ims_refresh_overdue_statuses(ctx);
}

