#include "ims.h"
#include "ds.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <direct.h>
#define IMS_MKDIR(p) _mkdir(p)
#else
#include <sys/stat.h>
#define IMS_MKDIR(p) mkdir((p), 0755)
#endif

static const char DB_MAGIC[8] = { 'I', 'M', 'S', '_', 'D', 'B', '0', '1' };

typedef struct {
    char magic[8];
    uint32_t next_user_id;
    uint32_t next_client_id;
    uint32_t next_catalog_id;
    uint32_t next_invoice_id;
    uint32_t next_invoice_seq;
    uint32_t next_item_id;
    uint32_t next_payment_id;
    uint32_t next_audit_id;
    uint32_t user_count;
    uint32_t client_count;
    uint32_t catalog_count;
    uint32_t invoice_count;
    uint32_t audit_count;
} DBHeader;

typedef struct {
    uint32_t invoice_id;
    char invoice_number[IMS_MAX_INV_NO];
    uint32_t client_id;
    Date issue_date;
    int32_t payment_terms_days;
    Date due_date;
    Money subtotal;
    Money discount_amount;
    int32_t tax_rate_bps;
    Money tax_total;
    Money grand_total;
    Money amount_paid;
    Money balance_due;
    InvoiceStatus status;
    bool is_locked;
    Money credit_note_amount;
    char notes[IMS_MAX_NOTE];
    int32_t item_count;
    int32_t payment_count;
} InvoiceRecord;

typedef struct {
    uint32_t item_id;
    uint32_t invoice_id;
    char item_code[IMS_MAX_CODE];
    char description[IMS_MAX_DESC];
    int32_t quantity;
    Money unit_price;
    Money line_total;
} InvoiceItemRecord;

typedef struct {
    uint32_t payment_id;
    uint32_t invoice_id;
    Date payment_date;
    Money amount;
    PaymentMethod method;
    char reference_no[IMS_MAX_REF];
} PaymentRecord;

static void build_db_path(const IMSContext *ctx, char *buf, size_t sz) {
    snprintf(buf, sz, "%s/ims_db.dat", ctx->data_dir);
}

bool ims_save_all(const IMSContext *ctx) {
    if (!ctx) return false;
    IMS_MKDIR(ctx->data_dir);
    IMS_MKDIR(ctx->export_dir);

    char path[300];
    build_db_path(ctx, path, sizeof(path));
    FILE *fp = fopen(path, "wb");
    if (!fp) return false;

    DBHeader hdr;
    memset(&hdr, 0, sizeof(hdr));
    memcpy(hdr.magic, DB_MAGIC, sizeof(DB_MAGIC));
    hdr.next_user_id     = ctx->next_user_id;
    hdr.next_client_id   = ctx->next_client_id;
    hdr.next_catalog_id  = ctx->next_catalog_id;
    hdr.next_invoice_id  = ctx->next_invoice_id;
    hdr.next_invoice_seq = ctx->next_invoice_seq;
    hdr.next_item_id     = ctx->next_item_id;
    hdr.next_payment_id  = ctx->next_payment_id;
    hdr.next_audit_id    = ctx->next_audit_id;
    hdr.user_count       = (uint32_t)ctx->user_count;
    hdr.client_count     = (uint32_t)ctx->client_count;
    hdr.catalog_count    = (uint32_t)ctx->catalog_count;
    hdr.invoice_count    = (uint32_t)ctx->invoice_count;
    hdr.audit_count      = (uint32_t)ctx->audit_count;

    if (fwrite(&hdr, sizeof(hdr), 1, fp) != 1) { fclose(fp); return false; }

    for (UserNode *n = ctx->users_head; n; n = n->next) {
        if (fwrite(&n->data, sizeof(User), 1, fp) != 1) { fclose(fp); return false; }
    }
    for (ClientNode *n = ctx->clients_head; n; n = n->next) {
        if (fwrite(&n->data, sizeof(Client), 1, fp) != 1) { fclose(fp); return false; }
    }
    for (CatalogNode *n = ctx->catalog_head; n; n = n->next) {
        if (fwrite(&n->data, sizeof(CatalogItem), 1, fp) != 1) { fclose(fp); return false; }
    }

    for (InvoiceNode *n = ctx->invoices_head; n; n = n->next) {
        const Invoice *inv = &n->data;
        InvoiceRecord rec;
        memset(&rec, 0, sizeof(rec));
        rec.invoice_id         = inv->invoice_id;
        ims_safe_strcpy(rec.invoice_number, sizeof(rec.invoice_number), inv->invoice_number);
        rec.client_id          = inv->client_id;
        rec.issue_date         = inv->issue_date;
        rec.payment_terms_days = inv->payment_terms_days;
        rec.due_date           = inv->due_date;
        rec.subtotal           = inv->subtotal;
        rec.discount_amount    = inv->discount_amount;
        rec.tax_rate_bps       = inv->tax_rate_bps;
        rec.tax_total          = inv->tax_total;
        rec.grand_total        = inv->grand_total;
        rec.amount_paid        = inv->amount_paid;
        rec.balance_due        = inv->balance_due;
        rec.status             = inv->status;
        rec.is_locked          = inv->is_locked;
        rec.credit_note_amount = inv->credit_note_amount;
        ims_safe_strcpy(rec.notes, sizeof(rec.notes), inv->notes);
        rec.item_count         = inv->item_count;
        rec.payment_count      = inv->payment_count;

        if (fwrite(&rec, sizeof(rec), 1, fp) != 1) { fclose(fp); return false; }

        for (InvoiceItemNode *it = inv->items_head; it; it = it->next) {
            InvoiceItemRecord irec;
            memset(&irec, 0, sizeof(irec));
            irec.item_id    = it->item_id;
            irec.invoice_id = it->invoice_id;
            ims_safe_strcpy(irec.item_code, sizeof(irec.item_code), it->item_code);
            ims_safe_strcpy(irec.description, sizeof(irec.description), it->description);
            irec.quantity   = it->quantity;
            irec.unit_price = it->unit_price;
            irec.line_total = it->line_total;
            if (fwrite(&irec, sizeof(irec), 1, fp) != 1) { fclose(fp); return false; }
        }

        for (PaymentNode *p = inv->payments_head; p; p = p->next) {
            PaymentRecord prec;
            memset(&prec, 0, sizeof(prec));
            prec.payment_id   = p->payment_id;
            prec.invoice_id   = p->invoice_id;
            prec.payment_date = p->payment_date;
            prec.amount       = p->amount;
            prec.method       = p->method;
            ims_safe_strcpy(prec.reference_no, sizeof(prec.reference_no), p->reference_no);
            if (fwrite(&prec, sizeof(prec), 1, fp) != 1) { fclose(fp); return false; }
        }
    }

    for (AuditNode *n = ctx->audit_head; n; n = n->next) {
        if (fwrite(&n->data, sizeof(AuditEntry), 1, fp) != 1) { fclose(fp); return false; }
    }

    fclose(fp);
    return true;
}

bool ims_load_all(IMSContext *ctx) {
    if (!ctx) return false;
    IMS_MKDIR(ctx->data_dir);
    IMS_MKDIR(ctx->export_dir);

    char path[300];
    build_db_path(ctx, path, sizeof(path));
    FILE *fp = fopen(path, "rb");
    if (!fp) return false;

    DBHeader hdr;
    if (fread(&hdr, sizeof(hdr), 1, fp) != 1 || memcmp(hdr.magic, DB_MAGIC, sizeof(DB_MAGIC)) != 0) {
        fclose(fp);
        return false;
    }

    ctx->next_user_id     = hdr.next_user_id;
    ctx->next_client_id   = hdr.next_client_id;
    ctx->next_catalog_id  = hdr.next_catalog_id;
    ctx->next_invoice_id  = hdr.next_invoice_id;
    ctx->next_invoice_seq = hdr.next_invoice_seq;
    ctx->next_item_id     = hdr.next_item_id;
    ctx->next_payment_id  = hdr.next_payment_id;
    ctx->next_audit_id    = hdr.next_audit_id;

    for (uint32_t i = 0; i < hdr.user_count; i++) {
        User u;
        if (fread(&u, sizeof(User), 1, fp) != 1) { fclose(fp); return false; }
        ds_append_user(ctx, &u);
    }

    for (uint32_t i = 0; i < hdr.client_count; i++) {
        Client c;
        if (fread(&c, sizeof(Client), 1, fp) != 1) { fclose(fp); return false; }
        ds_append_client(ctx, &c);
    }

    for (uint32_t i = 0; i < hdr.catalog_count; i++) {
        CatalogItem item;
        if (fread(&item, sizeof(CatalogItem), 1, fp) != 1) { fclose(fp); return false; }
        ds_append_catalog(ctx, &item);
    }

    for (uint32_t i = 0; i < hdr.invoice_count; i++) {
        InvoiceRecord rec;
        if (fread(&rec, sizeof(rec), 1, fp) != 1) { fclose(fp); return false; }

        Invoice inv;
        memset(&inv, 0, sizeof(inv));
        inv.invoice_id         = rec.invoice_id;
        ims_safe_strcpy(inv.invoice_number, sizeof(inv.invoice_number), rec.invoice_number);
        inv.client_id          = rec.client_id;
        inv.issue_date         = rec.issue_date;
        inv.payment_terms_days = rec.payment_terms_days;
        inv.due_date           = rec.due_date;
        inv.subtotal           = rec.subtotal;
        inv.discount_amount    = rec.discount_amount;
        inv.tax_rate_bps       = rec.tax_rate_bps;
        inv.tax_total          = rec.tax_total;
        inv.grand_total        = rec.grand_total;
        inv.amount_paid        = rec.amount_paid;
        inv.balance_due        = rec.balance_due;
        inv.status             = rec.status;
        inv.is_locked          = rec.is_locked;
        inv.credit_note_amount = rec.credit_note_amount;
        ims_safe_strcpy(inv.notes, sizeof(inv.notes), rec.notes);

        for (int32_t j = 0; j < rec.item_count; j++) {
            InvoiceItemRecord irec;
            if (fread(&irec, sizeof(irec), 1, fp) != 1) {
                ds_free_invoice_children(&inv);
                fclose(fp);
                return false;
            }
            InvoiceItemNode *node = (InvoiceItemNode *)calloc(1, sizeof(InvoiceItemNode));
            if (!node) {
                ds_free_invoice_children(&inv);
                fclose(fp);
                return false;
            }
            node->item_id    = irec.item_id;
            node->invoice_id = irec.invoice_id;
            ims_safe_strcpy(node->item_code, sizeof(node->item_code), irec.item_code);
            ims_safe_strcpy(node->description, sizeof(node->description), irec.description);
            node->quantity   = irec.quantity;
            node->unit_price = irec.unit_price;
            node->line_total = irec.line_total;
            if (!inv.items_head) inv.items_head = inv.items_tail = node;
            else { inv.items_tail->next = node; inv.items_tail = node; }
            inv.item_count++;
        }

        for (int32_t j = 0; j < rec.payment_count; j++) {
            PaymentRecord prec;
            if (fread(&prec, sizeof(prec), 1, fp) != 1) {
                ds_free_invoice_children(&inv);
                fclose(fp);
                return false;
            }
            PaymentNode *p = (PaymentNode *)calloc(1, sizeof(PaymentNode));
            if (!p) {
                ds_free_invoice_children(&inv);
                fclose(fp);
                return false;
            }
            p->payment_id   = prec.payment_id;
            p->invoice_id   = prec.invoice_id;
            p->payment_date = prec.payment_date;
            p->amount       = prec.amount;
            p->method       = prec.method;
            ims_safe_strcpy(p->reference_no, sizeof(p->reference_no), prec.reference_no);
            if (!inv.payments_head) inv.payments_head = inv.payments_tail = p;
            else { inv.payments_tail->next = p; inv.payments_tail = p; }
            inv.payment_count++;
        }

        ds_append_invoice(ctx, &inv);
    }

    for (uint32_t i = 0; i < hdr.audit_count; i++) {
        AuditEntry e;
        if (fread(&e, sizeof(AuditEntry), 1, fp) != 1) { fclose(fp); return false; }
        ds_append_audit(ctx, &e);
    }

    fclose(fp);
    return true;
}

