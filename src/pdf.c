#include "pdf.h"
#include "ds.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ============================================================================
 * Minimal Pure-C PDF 1.4 Stream & Document Writer
 * ============================================================================ */

typedef struct {
    char *buf;
    size_t len;
    size_t cap;
} StrBuf;

static void sb_init(StrBuf *sb) {
    sb->cap = 4096;
    sb->len = 0;
    sb->buf = (char *)malloc(sb->cap);
    if (sb->buf) sb->buf[0] = '\0';
}

static void sb_free(StrBuf *sb) {
    free(sb->buf);
    sb->buf = NULL;
    sb->len = sb->cap = 0;
}

static void sb_appendf(StrBuf *sb, const char *fmt, ...) {
    if (!sb->buf) return;
    va_list args;
    va_start(args, fmt);
    va_list copy;
    va_copy(copy, args);
    int needed = vsnprintf(NULL, 0, fmt, copy);
    va_end(copy);
    if (needed < 0) { va_end(args); return; }

    if (sb->len + (size_t)needed + 1 > sb->cap) {
        size_t new_cap = sb->cap * 2;
        while (new_cap < sb->len + (size_t)needed + 1) new_cap *= 2;
        char *tmp = (char *)realloc(sb->buf, new_cap);
        if (!tmp) { va_end(args); return; }
        sb->buf = tmp;
        sb->cap = new_cap;
    }
    vsnprintf(sb->buf + sb->len, sb->cap - sb->len, fmt, args);
    sb->len += (size_t)needed;
    va_end(args);
}

static void pdf_escape_str(const char *src, char *dst, size_t dst_sz) {
    size_t j = 0;
    if (!src) src = "";
    for (size_t i = 0; src[i] != '\0' && j + 4 < dst_sz; i++) {
        unsigned char c = (unsigned char)src[i];
        if (c == '(' || c == ')' || c == '\\') {
            dst[j++] = '\\';
            dst[j++] = (char)c;
        } else if (c >= 32 && c <= 126) {
            dst[j++] = (char)c;
        } else {
            dst[j++] = ' ';
        }
    }
    dst[j] = '\0';
}

static void pdf_text(StrBuf *sb, const char *font, int size, int x, int y,
                     double r, double g, double b, const char *text) {
    char esc[512];
    pdf_escape_str(text, esc, sizeof(esc));
    sb_appendf(sb, "BT /%s %d Tf %.2f %.2f %.2f rg 1 0 0 1 %d %d Tm (%s) Tj ET\n",
               font, size, r, g, b, x, y, esc);
}

static void pdf_rect_fill(StrBuf *sb, int x, int y, int w, int h,
                          double r, double g, double b) {
    sb_appendf(sb, "%.2f %.2f %.2f rg %d %d %d %d re f\n", r, g, b, x, y, w, h);
}

static void pdf_line(StrBuf *sb, int x1, int y1, int x2, int y2,
                     double r, double g, double b, double width) {
    sb_appendf(sb, "%.2f %.2f %.2f RG %.2f w %d %d m %d %d l S\n",
               r, g, b, width, x1, y1, x2, y2);
}

static bool write_single_page_pdf(const char *out_path, const char *content_stream,
                                  size_t content_len, char *err, size_t err_sz) {
    FILE *fp = fopen(out_path, "wb");
    if (!fp) {
        snprintf(err, err_sz, "Unable to open '%s' for writing.", out_path);
        return false;
    }

    long offsets[8] = { 0 };
    fprintf(fp, "%%PDF-1.4\n%%\xE2\xE3\xCF\xD3\n");

    offsets[1] = ftell(fp);
    fprintf(fp, "1 0 obj\n<< /Type /Catalog /Pages 2 0 R >>\nendobj\n");

    offsets[2] = ftell(fp);
    fprintf(fp, "2 0 obj\n<< /Type /Pages /Kids [3 0 R] /Count 1 >>\nendobj\n");

    offsets[3] = ftell(fp);
    fprintf(fp,
            "3 0 obj\n"
            "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 612 792] "
            "/Resources << /Font << /F1 4 0 R /F2 5 0 R /F3 6 0 R >> >> "
            "/Contents 7 0 R >>\nendobj\n");

    offsets[4] = ftell(fp);
    fprintf(fp, "4 0 obj\n<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>\nendobj\n");

    offsets[5] = ftell(fp);
    fprintf(fp, "5 0 obj\n<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica-Bold >>\nendobj\n");

    offsets[6] = ftell(fp);
    fprintf(fp, "6 0 obj\n<< /Type /Font /Subtype /Type1 /BaseFont /Courier >>\nendobj\n");

    offsets[7] = ftell(fp);
    fprintf(fp, "7 0 obj\n<< /Length %zu >>\nstream\n", content_len);
    fwrite(content_stream, 1, content_len, fp);
    fprintf(fp, "\nendstream\nendobj\n");

    long xref_pos = ftell(fp);
    fprintf(fp, "xref\n0 8\n");
    fprintf(fp, "0000000000 65535 f \n");
    for (int i = 1; i <= 7; i++) {
        fprintf(fp, "%010ld 00000 n \n", offsets[i]);
    }
    fprintf(fp, "trailer\n<< /Size 8 /Root 1 0 R >>\nstartxref\n%ld\n%%%%EOF\n", xref_pos);

    fclose(fp);
    return true;
}

bool pdf_export_invoice(const IMSContext *ctx, const Invoice *inv,
                        const char *out_path, char *err, size_t err_sz) {
    if (!ctx || !inv || !out_path) {
        snprintf(err, err_sz, "Invalid PDF export arguments.");
        return false;
    }
    if (inv->status == INV_DRAFT) {
        snprintf(err, err_sz, "Only finalized (non-Draft) invoices can be exported to PDF.");
        return false;
    }

    const Client *cl = ds_find_client_by_id(ctx, inv->client_id);
    StrBuf sb;
    sb_init(&sb);

    /* Top Corporate Header Banner */
    pdf_rect_fill(&sb, 36, 706, 540, 56, 0.05, 0.42, 0.35);
    pdf_text(&sb, "F2", 20, 50, 734, 1.0, 1.0, 1.0, "INVOICE");
    pdf_text(&sb, "F1", 10, 50, 718, 0.88, 0.96, 0.94,
             "Invoice Management System | Official Financial Document");
    pdf_text(&sb, "F2", 13, 395, 735, 1.0, 1.0, 1.0, inv->invoice_number);

    char status_line[64];
    snprintf(status_line, sizeof(status_line), "STATUS: %s", ims_status_name(inv->status));
    pdf_text(&sb, "F2", 10, 395, 718, 0.92, 0.98, 0.96, status_line);

    /* Metadata & Bill-To Section */
    char issue_buf[24], due_buf[24], terms_buf[64];
    ims_format_date(inv->issue_date, issue_buf, sizeof(issue_buf));
    ims_format_date(inv->due_date, due_buf, sizeof(due_buf));
    snprintf(terms_buf, sizeof(terms_buf), "Net %d Days", inv->payment_terms_days);

    pdf_text(&sb, "F2", 10, 40, 682, 0.05, 0.42, 0.35, "BILL TO:");
    pdf_text(&sb, "F2", 11, 40, 666, 0.1, 0.1, 0.1, cl ? cl->company_name : "Unknown Client");
    if (cl) {
        char line[256];
        snprintf(line, sizeof(line), "Attn: %s | %s", cl->contact_person, cl->email);
        pdf_text(&sb, "F1", 9, 40, 652, 0.25, 0.25, 0.25, line);
        pdf_text(&sb, "F1", 9, 40, 639, 0.25, 0.25, 0.25, cl->address);
        snprintf(line, sizeof(line), "Phone: %s | Tax ID: %s", cl->phone, cl->tax_id);
        pdf_text(&sb, "F1", 9, 40, 626, 0.25, 0.25, 0.25, line);
    }

    pdf_text(&sb, "F2", 10, 385, 682, 0.05, 0.42, 0.35, "INVOICE DETAILS:");
    pdf_text(&sb, "F1", 9, 385, 666, 0.2, 0.2, 0.2, "Issue Date:");
    pdf_text(&sb, "F3", 9, 475, 666, 0.1, 0.1, 0.1, issue_buf);
    pdf_text(&sb, "F1", 9, 385, 652, 0.2, 0.2, 0.2, "Due Date:");
    pdf_text(&sb, "F3", 9, 475, 652, 0.1, 0.1, 0.1, due_buf);
    pdf_text(&sb, "F1", 9, 385, 638, 0.2, 0.2, 0.2, "Terms:");
    pdf_text(&sb, "F1", 9, 475, 638, 0.1, 0.1, 0.1, terms_buf);

    /* Line Items Table Header */
    int y = 596;
    pdf_rect_fill(&sb, 36, y, 540, 20, 0.05, 0.42, 0.35);
    pdf_text(&sb, "F2", 9, 42,  y + 6, 1.0, 1.0, 1.0, "Code");
    pdf_text(&sb, "F2", 9, 108, y + 6, 1.0, 1.0, 1.0, "Description");
    pdf_text(&sb, "F2", 9, 345, y + 6, 1.0, 1.0, 1.0, "Qty");
    pdf_text(&sb, "F2", 9, 395, y + 6, 1.0, 1.0, 1.0, "Unit Price");
    pdf_text(&sb, "F2", 9, 488, y + 6, 1.0, 1.0, 1.0, "Line Total");

    y -= 18;
    int row = 0;
    for (InvoiceItemNode *it = inv->items_head; it != NULL && y > 240; it = it->next) {
        if (row % 2 == 1) {
            pdf_rect_fill(&sb, 36, y - 3, 540, 16, 0.95, 0.97, 0.96);
        }
        char desc_trim[46];
        ims_safe_strcpy(desc_trim, sizeof(desc_trim), it->description);
        char qty_buf[16], up_buf[32], lt_buf[32];
        snprintf(qty_buf, sizeof(qty_buf), "%d", it->quantity);
        ims_format_money(it->unit_price, up_buf, sizeof(up_buf));
        ims_format_money(it->line_total, lt_buf, sizeof(lt_buf));

        pdf_text(&sb, "F3", 8, 42,  y + 2, 0.15, 0.15, 0.15, it->item_code);
        pdf_text(&sb, "F1", 9, 108, y + 2, 0.10, 0.10, 0.10, desc_trim);
        pdf_text(&sb, "F3", 9, 348, y + 2, 0.10, 0.10, 0.10, qty_buf);
        pdf_text(&sb, "F3", 9, 395, y + 2, 0.10, 0.10, 0.10, up_buf);
        pdf_text(&sb, "F3", 9, 488, y + 2, 0.10, 0.10, 0.10, lt_buf);

        y -= 17;
        row++;
    }

    pdf_line(&sb, 36, y + 6, 576, y + 6, 0.75, 0.80, 0.78, 0.8);

    /* Financial Summary Box */
    int sum_y = y - 16;
    char sub_s[32], disc_s[32], tax_s[32], grand_s[32], paid_s[32], bal_s[32], tax_lbl[48];
    ims_format_money(inv->subtotal, sub_s, sizeof(sub_s));
    ims_format_money(inv->discount_amount, disc_s, sizeof(disc_s));
    ims_format_money(inv->tax_total, tax_s, sizeof(tax_s));
    ims_format_money(inv->grand_total, grand_s, sizeof(grand_s));
    ims_format_money(inv->amount_paid, paid_s, sizeof(paid_s));
    ims_format_money(inv->balance_due, bal_s, sizeof(bal_s));
    snprintf(tax_lbl, sizeof(tax_lbl), "Tax (%d.%02d%%):",
             inv->tax_rate_bps / 100, inv->tax_rate_bps % 100);

    pdf_text(&sb, "F1", 9, 365, sum_y, 0.25, 0.25, 0.25, "Subtotal:");
    pdf_text(&sb, "F3", 9, 488, sum_y, 0.10, 0.10, 0.10, sub_s);

    pdf_text(&sb, "F1", 9, 365, sum_y - 15, 0.25, 0.25, 0.25, "Discount:");
    pdf_text(&sb, "F3", 9, 488, sum_y - 15, 0.10, 0.10, 0.10, disc_s);

    pdf_text(&sb, "F1", 9, 365, sum_y - 30, 0.25, 0.25, 0.25, tax_lbl);
    pdf_text(&sb, "F3", 9, 488, sum_y - 30, 0.10, 0.10, 0.10, tax_s);

    pdf_rect_fill(&sb, 360, sum_y - 52, 216, 18, 0.92, 0.96, 0.95);
    pdf_text(&sb, "F2", 10, 365, sum_y - 47, 0.05, 0.42, 0.35, "Grand Total:");
    pdf_text(&sb, "F3", 10, 488, sum_y - 47, 0.05, 0.42, 0.35, grand_s);

    pdf_text(&sb, "F1", 9, 365, sum_y - 67, 0.25, 0.25, 0.25, "Amount Paid:");
    pdf_text(&sb, "F3", 9, 488, sum_y - 67, 0.10, 0.10, 0.10, paid_s);

    pdf_text(&sb, "F2", 10, 365, sum_y - 84, 0.65, 0.12, 0.12, "Balance Due:");
    pdf_text(&sb, "F3", 10, 488, sum_y - 84, 0.65, 0.12, 0.12, bal_s);

    /* Notes & Payment History on Left */
    if (inv->notes[0] != '\0') {
        pdf_text(&sb, "F2", 9, 40, sum_y, 0.05, 0.42, 0.35, "NOTES:");
        char note_trim[56];
        ims_safe_strcpy(note_trim, sizeof(note_trim), inv->notes);
        pdf_text(&sb, "F1", 8, 40, sum_y - 14, 0.25, 0.25, 0.25, note_trim);
    }

    if (inv->payments_head != NULL) {
        int py = sum_y - 38;
        pdf_text(&sb, "F2", 9, 40, py, 0.05, 0.42, 0.35, "RECORDED PAYMENTS:");
        py -= 14;
        for (PaymentNode *p = inv->payments_head; p && py > 65; p = p->next) {
            char pd_s[24], pa_s[32], pline[256];
            ims_format_date(p->payment_date, pd_s, sizeof(pd_s));
            ims_format_money(p->amount, pa_s, sizeof(pa_s));
            snprintf(pline, sizeof(pline), "#%u | %s | %s | %s | Ref: %s",
                     p->payment_id, pd_s, pa_s, ims_payment_method_name(p->method), p->reference_no);
            pdf_text(&sb, "F1", 8, 40, py, 0.20, 0.20, 0.20, pline);
            py -= 12;
        }
    }

    /* Footer */
    pdf_line(&sb, 36, 52, 576, 52, 0.80, 0.84, 0.82, 0.6);
    pdf_text(&sb, "F1", 8, 40, 38, 0.45, 0.45, 0.45,
             "Thank you for your business. Monetary values stored with exact DECIMAL(12,2) integer precision.");

    bool ok = write_single_page_pdf(out_path, sb.buf, sb.len, err, err_sz);
    sb_free(&sb);
    return ok;
}

bool pdf_export_receipt(const IMSContext *ctx, const Invoice *inv,
                        const PaymentNode *payment, const char *out_path,
                        char *err, size_t err_sz) {
    if (!ctx || !inv || !payment || !out_path) {
        snprintf(err, err_sz, "Invalid receipt export arguments.");
        return false;
    }

    const Client *cl = ds_find_client_by_id(ctx, inv->client_id);
    StrBuf sb;
    sb_init(&sb);

    pdf_rect_fill(&sb, 36, 706, 540, 56, 0.05, 0.42, 0.35);
    pdf_text(&sb, "F2", 20, 50, 734, 1.0, 1.0, 1.0, "PAYMENT RECEIPT");
    pdf_text(&sb, "F1", 10, 50, 718, 0.88, 0.96, 0.94,
             "Invoice Management System | Official Transaction Confirmation");

    char rec_no[40];
    snprintf(rec_no, sizeof(rec_no), "REC-%04u", payment->payment_id);
    pdf_text(&sb, "F2", 14, 430, 734, 1.0, 1.0, 1.0, rec_no);

    char pd_s[24], amt_s[32], grand_s[32], bal_s[32];
    ims_format_date(payment->payment_date, pd_s, sizeof(pd_s));
    ims_format_money(payment->amount, amt_s, sizeof(amt_s));
    ims_format_money(inv->grand_total, grand_s, sizeof(grand_s));
    ims_format_money(inv->balance_due, bal_s, sizeof(bal_s));

    int y = 665;
    pdf_text(&sb, "F2", 11, 45, y, 0.05, 0.42, 0.35, "RECEIVED FROM:");
    pdf_text(&sb, "F2", 12, 45, y - 18, 0.1, 0.1, 0.1, cl ? cl->company_name : "Unknown Client");
    if (cl) {
        pdf_text(&sb, "F1", 10, 45, y - 34, 0.25, 0.25, 0.25, cl->email);
        pdf_text(&sb, "F1", 10, 45, y - 48, 0.25, 0.25, 0.25, cl->address);
    }

    pdf_rect_fill(&sb, 45, 515, 522, 85, 0.95, 0.98, 0.97);
    pdf_line(&sb, 45, 515, 567, 515, 0.05, 0.42, 0.35, 1.0);
    pdf_line(&sb, 45, 600, 567, 600, 0.05, 0.42, 0.35, 1.0);

    pdf_text(&sb, "F2", 10, 60, 580, 0.2, 0.2, 0.2, "Invoice Number:");
    pdf_text(&sb, "F3", 10, 210, 580, 0.1, 0.1, 0.1, inv->invoice_number);

    pdf_text(&sb, "F2", 10, 60, 562, 0.2, 0.2, 0.2, "Payment Date:");
    pdf_text(&sb, "F3", 10, 210, 562, 0.1, 0.1, 0.1, pd_s);

    pdf_text(&sb, "F2", 10, 60, 544, 0.2, 0.2, 0.2, "Payment Method:");
    pdf_text(&sb, "F1", 10, 210, 544, 0.1, 0.1, 0.1, ims_payment_method_name(payment->method));

    pdf_text(&sb, "F2", 10, 60, 526, 0.2, 0.2, 0.2, "Transaction Reference:");
    pdf_text(&sb, "F3", 10, 210, 526, 0.1, 0.1, 0.1, payment->reference_no);

    pdf_text(&sb, "F2", 12, 60, 475, 0.05, 0.42, 0.35, "AMOUNT PAID:");
    pdf_text(&sb, "F3", 14, 210, 475, 0.05, 0.42, 0.35, amt_s);

    pdf_text(&sb, "F1", 10, 60, 448, 0.25, 0.25, 0.25, "Invoice Grand Total:");
    pdf_text(&sb, "F3", 10, 210, 448, 0.1, 0.1, 0.1, grand_s);

    pdf_text(&sb, "F1", 10, 60, 430, 0.25, 0.25, 0.25, "Remaining Balance Due:");
    pdf_text(&sb, "F3", 10, 210, 430, 0.1, 0.1, 0.1, bal_s);

    pdf_text(&sb, "F1", 10, 60, 412, 0.25, 0.25, 0.25, "Current Invoice Status:");
    pdf_text(&sb, "F2", 10, 210, 412, 0.1, 0.1, 0.1, ims_status_name(inv->status));

    pdf_line(&sb, 36, 52, 576, 52, 0.80, 0.84, 0.82, 0.6);
    pdf_text(&sb, "F1", 8, 40, 38, 0.45, 0.45, 0.45,
             "This receipt confirms the recorded payment in the Invoice Management System audit ledger.");

    bool ok = write_single_page_pdf(out_path, sb.buf, sb.len, err, err_sz);
    sb_free(&sb);
    return ok;
}
