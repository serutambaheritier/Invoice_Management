#include "ims.h"
#include "ds.h"
#include "security.h"
#include "pdf.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ============================================================================
 * Safe Console Input Helpers
 * ============================================================================ */

static void trim_newline(char *s) {
    if (!s) return;
    size_t len = strlen(s);
    while (len > 0 && (s[len - 1] == '\n' || s[len - 1] == '\r')) {
        s[--len] = '\0';
    }
}

static bool prompt_line(const char *label, char *buf, size_t sz, bool allow_empty) {
    for (;;) {
        printf("%s", label);
        fflush(stdout);
        if (!fgets(buf, (int)sz, stdin)) return false;
        trim_newline(buf);
        if (allow_empty || buf[0] != '\0') return true;
        printf("  [!] Input cannot be empty.\n");
    }
}

static bool prompt_int(const char *label, int *out, int min_v, int max_v) {
    char buf[64];
    for (;;) {
        if (!prompt_line(label, buf, sizeof(buf), false)) return false;
        char *end = NULL;
        long val = strtol(buf, &end, 10);
        if (end && *end == '\0' && val >= min_v && val <= max_v) {
            *out = (int)val;
            return true;
        }
        printf("  [!] Enter an integer between %d and %d.\n", min_v, max_v);
    }
}

static bool prompt_money(const char *label, Money *out, bool allow_zero) {
    char buf[64];
    for (;;) {
        if (!prompt_line(label, buf, sizeof(buf), false)) return false;
        Money m = 0;
        if (ims_parse_money(buf, &m)) {
            if (m > 0 || (allow_zero && m == 0)) {
                *out = m;
                return true;
            }
        }
        printf("  [!] Enter a valid non-negative decimal amount (e.g. 125.50).\n");
    }
}

static bool prompt_date_default(const char *label, Date def_date, Date *out) {
    char buf[64], def_s[24];
    ims_format_date(def_date, def_s, sizeof(def_s));
    for (;;) {
        printf("%s [%s]: ", label, def_s);
        fflush(stdout);
        if (!fgets(buf, sizeof(buf), stdin)) return false;
        trim_newline(buf);
        if (buf[0] == '\0') {
            *out = def_date;
            return true;
        }
        if (ims_parse_date(buf, out)) return true;
        printf("  [!] Invalid date format. Use YYYY-MM-DD.\n");
    }
}

static void print_divider(void) {
    printf("--------------------------------------------------------------------------------\n");
}

static void pause_enter(void) {
    char tmp[16];
    printf("\nPress Enter to continue...");
    fflush(stdout);
    fgets(tmp, sizeof(tmp), stdin);
}

/* ============================================================================
 * Display Helpers
 * ============================================================================ */

static void print_client_row(const Client *c, void *udata) {
    bool show_archived = *(bool *)udata;
    if (!show_archived && c->is_archived) return;
    printf("  %-4u | %-26.26s | %-18.18s | %-24.24s | %-12.12s | %s\n",
           c->client_id, c->company_name, c->contact_person,
           c->email, c->tax_id, c->is_archived ? "Archived" : "Active");
}

static void print_invoice_summary_row(const IMSContext *ctx, const Invoice *inv) {
    const Client *cl = ds_find_client_by_id(ctx, inv->client_id);
    char due_s[16], grand_s[20], bal_s[20];
    ims_format_date(inv->due_date, due_s, sizeof(due_s));
    ims_format_money(inv->grand_total, grand_s, sizeof(grand_s));
    ims_format_money(inv->balance_due, bal_s, sizeof(bal_s));
    printf("  %-4u | %-14.14s | %-22.22s | %-10s | %-13s | %-13s | %s\n",
           inv->invoice_id, inv->invoice_number,
           cl ? cl->company_name : "Unknown",
           due_s, grand_s, bal_s, ims_status_name(inv->status));
}

static void view_invoice_detail(const IMSContext *ctx, const Invoice *inv) {
    if (!inv) return;
    const Client *cl = ds_find_client_by_id(ctx, inv->client_id);
    char issue_s[24], due_s[24];
    ims_format_date(inv->issue_date, issue_s, sizeof(issue_s));
    ims_format_date(inv->due_date, due_s, sizeof(due_s));

    print_divider();
    printf("INVOICE: %s (ID: %u)   |   Status: %s   |   Locked: %s\n",
           inv->invoice_number, inv->invoice_id, ims_status_name(inv->status),
           inv->is_locked ? "YES" : "NO");
    printf("Client : %s (ID: %u) | Tax ID: %s\n",
           cl ? cl->company_name : "Unknown", inv->client_id, cl ? cl->tax_id : "-");
    printf("Issue  : %s   |   Due: %s   |   Terms: Net %d days\n",
           issue_s, due_s, inv->payment_terms_days);
    if (inv->notes[0] != '\0') printf("Notes  : %s\n", inv->notes);
    print_divider();
    printf("  Line Items (%d):\n", inv->item_count);
    printf("  %-4s | %-10s | %-30s | %-5s | %-12s | %-12s\n",
           "ID", "Code", "Description", "Qty", "Unit Price", "Line Total");
    for (InvoiceItemNode *it = inv->items_head; it; it = it->next) {
        char up_s[24], lt_s[24];
        ims_format_money(it->unit_price, up_s, sizeof(up_s));
        ims_format_money(it->line_total, lt_s, sizeof(lt_s));
        printf("  %-4u | %-10.10s | %-30.30s | %-5d | %-12s | %-12s\n",
               it->item_id, it->item_code, it->description, it->quantity, up_s, lt_s);
    }
    print_divider();
    char sub_s[24], disc_s[24], tax_s[24], grand_s[24], paid_s[24], bal_s[24];
    ims_format_money(inv->subtotal, sub_s, sizeof(sub_s));
    ims_format_money(inv->discount_amount, disc_s, sizeof(disc_s));
    ims_format_money(inv->tax_total, tax_s, sizeof(tax_s));
    ims_format_money(inv->grand_total, grand_s, sizeof(grand_s));
    ims_format_money(inv->amount_paid, paid_s, sizeof(paid_s));
    ims_format_money(inv->balance_due, bal_s, sizeof(bal_s));
    printf("  Subtotal     : %s\n", sub_s);
    printf("  Discount     : %s\n", disc_s);
    printf("  Tax (%2d.%02d%%) : %s\n", inv->tax_rate_bps / 100, inv->tax_rate_bps % 100, tax_s);
    printf("  Grand Total  : %s\n", grand_s);
    printf("  Amount Paid  : %s\n", paid_s);
    printf("  Balance Due  : %s\n", bal_s);
    if (inv->credit_note_amount > 0) {
        char cn_s[24];
        ims_format_money(inv->credit_note_amount, cn_s, sizeof(cn_s));
        printf("  Credit Note  : %s\n", cn_s);
    }

    if (inv->payments_head) {
        print_divider();
        printf("  Payments (%d):\n", inv->payment_count);
        for (PaymentNode *p = inv->payments_head; p; p = p->next) {
            char pd_s[24], pa_s[24];
            ims_format_date(p->payment_date, pd_s, sizeof(pd_s));
            ims_format_money(p->amount, pa_s, sizeof(pa_s));
            printf("  PayID %-3u | %s | %-12s | %-14s | Ref: %s\n",
                   p->payment_id, pd_s, pa_s, ims_payment_method_name(p->method), p->reference_no);
        }
    }
    print_divider();
}

static Invoice *select_invoice_interactive(const IMSContext *ctx, bool only_accessible) {
    char query[64];
    if (!prompt_line("Enter Invoice ID or Number (e.g. 1 or INV-2026-0001): ", query, sizeof(query), false)) {
        return NULL;
    }
    Invoice *inv = ds_find_invoice_by_number(ctx, query);
    if (!inv) {
        char *end = NULL;
        unsigned long id = strtoul(query, &end, 10);
        if (end && *end == '\0' && id > 0) {
            inv = ds_find_invoice_by_id(ctx, (uint32_t)id);
        }
    }
    if (!inv) {
        printf("  [!] Invoice '%s' not found.\n", query);
        return NULL;
    }
    if (only_accessible && !ims_can_access_invoice(ctx->logged_in_user, inv)) {
        printf("  [!] Access denied: you do not have permission to view this invoice.\n");
        return NULL;
    }
    return inv;
}

/* ============================================================================
 * FR-09 Financial Dashboard (Uses Min-Heap Priority Queue for Overdue List)
 * ============================================================================ */

static void ui_financial_dashboard(const IMSContext *ctx) {
    Money total_invoiced = 0;
    Money total_collected = 0;
    Money total_outstanding = 0;
    int counts[6] = { 0 };

    InvoiceMinHeap *overdue_heap = heap_create(16);

    for (InvoiceNode *n = ctx->invoices_head; n; n = n->next) {
        Invoice *inv = &n->data;
        counts[inv->status]++;
        if (inv->status != INV_DRAFT && inv->status != INV_CANCELLED) {
            total_invoiced += inv->grand_total;
            total_collected += inv->amount_paid;
            total_outstanding += inv->balance_due;
        }
        if (inv->status == INV_OVERDUE) {
            heap_push(overdue_heap, inv, ims_date_to_int(inv->due_date));
        }
    }

    char inv_s[24], col_s[24], out_s[24], today_s[24];
    ims_format_money(total_invoiced, inv_s, sizeof(inv_s));
    ims_format_money(total_collected, col_s, sizeof(col_s));
    ims_format_money(total_outstanding, out_s, sizeof(out_s));
    ims_format_date(ctx->current_date, today_s, sizeof(today_s));

    printf("\n=== FINANCIAL DASHBOARD (System Date: %s) ===\n", today_s);
    print_divider();
    printf("  Total Invoiced (Issued) : %s\n", inv_s);
    printf("  Total Collected Revenue : %s\n", col_s);
    printf("  Total Outstanding Bal.  : %s\n", out_s);
    print_divider();
    printf("  Invoice Status Breakdown: Draft=%d | Sent=%d | Partial=%d | Paid=%d | Overdue=%d | Cancelled=%d\n",
           counts[INV_DRAFT], counts[INV_SENT], counts[INV_PARTIALLY_PAID],
           counts[INV_PAID], counts[INV_OVERDUE], counts[INV_CANCELLED]);
    print_divider();
    printf("  OVERDUE INVOICES (Ordered by Earliest Due Date via Min-Heap):\n");
    if (heap_is_empty(overdue_heap)) {
        printf("  No overdue invoices.\n");
    } else {
        printf("  %-4s | %-14s | %-22s | %-10s | %-7s | %-13s\n",
               "ID", "Invoice #", "Client", "Due Date", "Overdue", "Balance Due");
        HeapItem hi;
        while (heap_pop(overdue_heap, &hi)) {
            const Client *cl = ds_find_client_by_id(ctx, hi.invoice->client_id);
            char due_s[16], bal_s[20];
            ims_format_date(hi.invoice->due_date, due_s, sizeof(due_s));
            ims_format_money(hi.invoice->balance_due, bal_s, sizeof(bal_s));
            int days_late = ims_days_between(hi.invoice->due_date, ctx->current_date);
            printf("  %-4u | %-14.14s | %-22.22s | %-10s | %4dd   | %-13s\n",
                   hi.invoice->invoice_id, hi.invoice->invoice_number,
                   cl ? cl->company_name : "Unknown", due_s, days_late, bal_s);
        }
    }
    heap_destroy(overdue_heap);
    print_divider();
    printf("  [Data Structures Active] Linked Lists (5 tables), Hash Tables (%zu/%zu/%zu/%zu keys), BST (Client Directory), Min-Heap (Overdue Queue)\n",
           ctx->user_email_idx->size, ctx->client_id_idx->size,
           ctx->catalog_code_idx->size, ctx->invoice_no_idx->size);
    pause_enter();
}

/* ============================================================================
 * FR-02 Client Directory
 * ============================================================================ */

static void ui_client_directory(IMSContext *ctx) {
    for (;;) {
        printf("\n=== CLIENT DIRECTORY (BST Sorted + Hash Indexed) ===\n");
        printf("1. List Active Clients (Alphabetical BST Traversal)\n");
        printf("2. List All Clients (Including Archived)\n");
        printf("3. Search Clients\n");
        printf("4. Create New Client\n");
        printf("5. Update Client\n");
        printf("6. Archive / Restore Client\n");
        printf("0. Back\n");
        int ch = 0;
        if (!prompt_int("Select option: ", &ch, 0, 6) || ch == 0) return;

        if (ch == 1 || ch == 2) {
            bool show_arch = (ch == 2);
            print_divider();
            printf("  %-4s | %-26s | %-18s | %-24s | %-12s | %s\n",
                   "ID", "Business Name", "Contact Person", "Email", "Tax ID", "Status");
            print_divider();
            bst_inorder_clients(ctx->client_bst_root, print_client_row, &show_arch);
            print_divider();
        } else if (ch == 3) {
            char q[64];
            if (!prompt_line("Search by business name, contact, email, or tax ID: ", q, sizeof(q), false)) continue;
            print_divider();
            int found = 0;
            for (ClientNode *n = ctx->clients_head; n; n = n->next) {
                const Client *c = &n->data;
                if (ims_str_contains_icase(c->company_name, q) ||
                    ims_str_contains_icase(c->contact_person, q) ||
                    ims_str_contains_icase(c->email, q) ||
                    ims_str_contains_icase(c->tax_id, q)) {
                    bool show = true;
                    print_client_row(c, &show);
                    found++;
                }
            }
            if (found == 0) printf("  No matching clients found.\n");
            print_divider();
        } else if (ch == 4) {
            char name[IMS_MAX_NAME], contact[IMS_MAX_NAME], email[IMS_MAX_EMAIL];
            char phone[IMS_MAX_PHONE], addr[IMS_MAX_ADDR], tax[IMS_MAX_TAX_ID], err[128];
            if (!prompt_line("Business Name : ", name, sizeof(name), false)) continue;
            if (!prompt_line("Contact Person: ", contact, sizeof(contact), false)) continue;
            if (!prompt_line("Email         : ", email, sizeof(email), false)) continue;
            if (!prompt_line("Phone         : ", phone, sizeof(phone), true)) continue;
            if (!prompt_line("Billing Addr  : ", addr, sizeof(addr), true)) continue;
            if (!prompt_line("Tax ID        : ", tax, sizeof(tax), true)) continue;
            Client *c = ims_create_client(ctx, name, contact, email, phone, addr, tax, err, sizeof(err));
            if (c) {
                ims_save_all(ctx);
                printf("  [+] Client '%s' created with ID %u.\n", c->company_name, c->client_id);
            } else {
                printf("  [!] Error: %s\n", err);
            }
        } else if (ch == 5) {
            int cid = 0;
            if (!prompt_int("Client ID to update: ", &cid, 1, 1000000)) continue;
            Client *c = ds_find_client_by_id(ctx, (uint32_t)cid);
            if (!c) { printf("  [!] Client not found.\n"); continue; }
            char buf[IMS_MAX_ADDR];
            printf("Leave blank to keep existing value.\n");
            printf("Business Name [%s]: ", c->company_name);
            if (fgets(buf, sizeof(buf), stdin)) { trim_newline(buf); if (buf[0]) ims_safe_strcpy(c->company_name, sizeof(c->company_name), buf); }
            printf("Contact Person [%s]: ", c->contact_person);
            if (fgets(buf, sizeof(buf), stdin)) { trim_newline(buf); if (buf[0]) ims_safe_strcpy(c->contact_person, sizeof(c->contact_person), buf); }
            printf("Email [%s]: ", c->email);
            if (fgets(buf, sizeof(buf), stdin)) { trim_newline(buf); if (buf[0]) ims_safe_strcpy(c->email, sizeof(c->email), buf); }
            printf("Phone [%s]: ", c->phone);
            if (fgets(buf, sizeof(buf), stdin)) { trim_newline(buf); if (buf[0]) ims_safe_strcpy(c->phone, sizeof(c->phone), buf); }
            printf("Address [%s]: ", c->address);
            if (fgets(buf, sizeof(buf), stdin)) { trim_newline(buf); if (buf[0]) ims_safe_strcpy(c->address, sizeof(c->address), buf); }
            printf("Tax ID [%s]: ", c->tax_id);
            if (fgets(buf, sizeof(buf), stdin)) { trim_newline(buf); if (buf[0]) ims_safe_strcpy(c->tax_id, sizeof(c->tax_id), buf); }

            ds_rebuild_indexes(ctx);
            ims_log_audit(ctx, "CLIENT_UPDATE", c->company_name, "Profile updated");
            ims_save_all(ctx);
            printf("  [+] Client updated.\n");
        } else if (ch == 6) {
            int cid = 0;
            if (!prompt_int("Client ID to toggle archive: ", &cid, 1, 1000000)) continue;
            Client *c = ds_find_client_by_id(ctx, (uint32_t)cid);
            if (!c) { printf("  [!] Client not found.\n"); continue; }
            c->is_archived = !c->is_archived;
            ims_log_audit(ctx, c->is_archived ? "CLIENT_ARCHIVE" : "CLIENT_RESTORE",
                          c->company_name, "Status toggled");
            ims_save_all(ctx);
            printf("  [+] Client '%s' is now %s.\n", c->company_name,
                   c->is_archived ? "Archived" : "Active");
        }
    }
}

/* ============================================================================
 * FR-03 Product & Service Catalog
 * ============================================================================ */

static void list_catalog(const IMSContext *ctx, bool include_archived) {
    print_divider();
    printf("  %-10s | %-34s | %-12s | %-15s | %s\n",
           "Code", "Description", "Unit Price", "Tax Category", "Status");
    print_divider();
    for (CatalogNode *n = ctx->catalog_head; n; n = n->next) {
        const CatalogItem *it = &n->data;
        if (!include_archived && it->is_archived) continue;
        char price_s[24];
        ims_format_money(it->unit_price, price_s, sizeof(price_s));
        printf("  %-10.10s | %-34.34s | %-12s | %-15s | %s\n",
               it->item_code, it->description, price_s,
               ims_tax_category_name(it->default_tax),
               it->is_archived ? "Archived" : "Active");
    }
    print_divider();
}

static void ui_catalog(IMSContext *ctx) {
    for (;;) {
        printf("\n=== PRODUCT & SERVICE CATALOG ===\n");
        printf("1. List Active Catalog Items\n");
        printf("2. List All Items (Including Archived)\n");
        printf("3. Add New Catalog Item\n");
        printf("4. Update Item Price / Description\n");
        printf("5. Archive / Restore Item\n");
        printf("0. Back\n");
        int ch = 0;
        if (!prompt_int("Select option: ", &ch, 0, 5) || ch == 0) return;

        if (ch == 1 || ch == 2) {
            list_catalog(ctx, ch == 2);
        } else if (ch == 3) {
            char code[IMS_MAX_CODE], desc[IMS_MAX_DESC], err[128];
            Money price = 0;
            int tax_ch = 1;
            if (!prompt_line("Item Code (e.g. SRV-DEV): ", code, sizeof(code), false)) continue;
            if (!prompt_line("Description            : ", desc, sizeof(desc), false)) continue;
            if (!prompt_money("Unit Price ($)         : ", &price, true)) continue;
            if (!prompt_int("Default Tax (1=Standard 15%, 2=Reduced 5%, 3=Exempt 0%): ", &tax_ch, 1, 3)) continue;
            CatalogItem *item = ims_create_catalog_item(ctx, code, desc, price, (TaxCategory)tax_ch, err, sizeof(err));
            if (item) {
                ims_save_all(ctx);
                printf("  [+] Catalog item '%s' added.\n", item->item_code);
            } else {
                printf("  [!] Error: %s\n", err);
            }
        } else if (ch == 4) {
            char code[IMS_MAX_CODE];
            if (!prompt_line("Item Code to update: ", code, sizeof(code), false)) continue;
            CatalogItem *it = ds_find_catalog_by_code(ctx, code);
            if (!it) { printf("  [!] Item not found.\n"); continue; }
            char buf[IMS_MAX_DESC];
            printf("Description [%s]: ", it->description);
            if (fgets(buf, sizeof(buf), stdin)) { trim_newline(buf); if (buf[0]) ims_safe_strcpy(it->description, sizeof(it->description), buf); }
            Money new_p = 0;
            if (prompt_money("New Unit Price ($): ", &new_p, true)) {
                it->unit_price = new_p;
            }
            ims_log_audit(ctx, "CATALOG_UPDATE", it->item_code, it->description);
            ims_save_all(ctx);
            printf("  [+] Catalog item updated.\n");
        } else if (ch == 5) {
            char code[IMS_MAX_CODE];
            if (!prompt_line("Item Code to toggle archive: ", code, sizeof(code), false)) continue;
            CatalogItem *it = ds_find_catalog_by_code(ctx, code);
            if (!it) { printf("  [!] Item not found.\n"); continue; }
            it->is_archived = !it->is_archived;
            ims_save_all(ctx);
            printf("  [+] Item '%s' is now %s.\n", it->item_code, it->is_archived ? "Archived" : "Active");
        }
    }
}

/* ============================================================================
 * FR-04, FR-05, FR-06 Invoice Lifecycle Workbench
 * ============================================================================ */

static void ui_edit_draft_invoice(IMSContext *ctx, Invoice *inv) {
    if (!inv || inv->status != INV_DRAFT || inv->is_locked) {
        printf("  [!] Only unlocked Draft invoices can be edited.\n");
        return;
    }

    for (;;) {
        view_invoice_detail(ctx, inv);
        printf("DRAFT EDITOR (%s):\n", inv->invoice_number);
        printf("1. Add Line Item from Catalog\n");
        printf("2. Add Custom Line Item\n");
        printf("3. Edit Line Item Qty/Price\n");
        printf("4. Remove Line Item\n");
        printf("5. Set Discount Amount ($)\n");
        printf("6. Set Tax Rate (%%)\n");
        printf("7. Approve & Issue Invoice (Locks figures & assigns INV-#)\n");
        printf("0. Done Editing\n");
        int ch = 0;
        if (!prompt_int("Select option: ", &ch, 0, 7) || ch == 0) return;

        char err[128];
        if (ch == 1) {
            list_catalog(ctx, false);
            char code[IMS_MAX_CODE];
            int qty = 1;
            if (!prompt_line("Enter Catalog Item Code: ", code, sizeof(code), false)) continue;
            CatalogItem *cat = ds_find_catalog_by_code(ctx, code);
            if (!cat || cat->is_archived) {
                printf("  [!] Active catalog item '%s' not found.\n", code);
                continue;
            }
            if (!prompt_int("Quantity: ", &qty, 1, 100000)) continue;
            if (ims_add_invoice_item(ctx, inv, cat->item_code, cat->description, qty, cat->unit_price, err, sizeof(err))) {
                ims_save_all(ctx);
                printf("  [+] Added '%s' x %d.\n", cat->item_code, qty);
            } else {
                printf("  [!] Error: %s\n", err);
            }
        } else if (ch == 2) {
            char desc[IMS_MAX_DESC];
            int qty = 1;
            Money price = 0;
            if (!prompt_line("Item Description: ", desc, sizeof(desc), false)) continue;
            if (!prompt_int("Quantity        : ", &qty, 1, 100000)) continue;
            if (!prompt_money("Unit Price ($)  : ", &price, true)) continue;
            if (ims_add_invoice_item(ctx, inv, "CUSTOM", desc, qty, price, err, sizeof(err))) {
                ims_save_all(ctx);
                printf("  [+] Custom item added.\n");
            } else {
                printf("  [!] Error: %s\n", err);
            }
        } else if (ch == 3) {
            int iid = 0, qty = 1;
            Money price = 0;
            if (!prompt_int("Line Item ID: ", &iid, 1, 1000000)) continue;
            if (!prompt_int("New Quantity: ", &qty, 1, 100000)) continue;
            if (!prompt_money("New Unit Price ($): ", &price, true)) continue;
            if (ims_update_invoice_item(inv, (uint32_t)iid, qty, price, err, sizeof(err))) {
                ims_save_all(ctx);
                printf("  [+] Line item updated & totals recalculated.\n");
            } else {
                printf("  [!] Error: %s\n", err);
            }
        } else if (ch == 4) {
            int iid = 0;
            if (!prompt_int("Line Item ID to remove: ", &iid, 1, 1000000)) continue;
            if (ims_remove_invoice_item(inv, (uint32_t)iid, err, sizeof(err))) {
                ims_save_all(ctx);
                printf("  [+] Line item removed & totals recalculated.\n");
            } else {
                printf("  [!] Error: %s\n", err);
            }
        } else if (ch == 5) {
            Money disc = 0;
            if (!prompt_money("Discount Amount ($): ", &disc, true)) continue;
            if (disc > inv->subtotal) {
                printf("  [!] Discount cannot exceed Subtotal.\n");
                continue;
            }
            inv->discount_amount = disc;
            ims_recalculate_invoice(inv);
            ims_save_all(ctx);
            printf("  [+] Discount applied.\n");
        } else if (ch == 6) {
            int pct = 0;
            if (!prompt_int("Tax Rate (% integer 0-100, e.g. 15 for 15%): ", &pct, 0, 100)) continue;
            inv->tax_rate_bps = pct * 100;
            ims_recalculate_invoice(inv);
            ims_save_all(ctx);
            printf("  [+] Tax rate updated.\n");
        } else if (ch == 7) {
            if (ims_approve_and_issue_invoice(ctx, inv, err, sizeof(err))) {
                ims_save_all(ctx);
                printf("  [+] Invoice Approved & Issued as %s (Figures Locked)!\n", inv->invoice_number);
                return;
            } else {
                printf("  [!] Error: %s\n", err);
            }
        }
    }
}

static void ui_invoices_workbench(IMSContext *ctx) {
    for (;;) {
        printf("\n=== INVOICE LIFECYCLE WORKBENCH ===\n");
        printf("1. List All Invoices\n");
        printf("2. Search / Filter Invoices by Status\n");
        printf("3. View Invoice Details\n");
        printf("4. Create New Draft Invoice\n");
        printf("5. Edit / Issue Draft Invoice\n");
        printf("6. Cancel Invoice (Audit Trail / Credit Note)\n");
        printf("0. Back\n");
        int ch = 0;
        if (!prompt_int("Select option: ", &ch, 0, 6) || ch == 0) return;

        if (ch == 1) {
            print_divider();
            printf("  %-4s | %-14s | %-22s | %-10s | %-13s | %-13s | %s\n",
                   "ID", "Invoice #", "Client", "Due Date", "Grand Total", "Balance Due", "Status");
            print_divider();
            for (InvoiceNode *n = ctx->invoices_head; n; n = n->next) {
                print_invoice_summary_row(ctx, &n->data);
            }
            print_divider();
        } else if (ch == 2) {
            int st = 0;
            if (!prompt_int("Filter (0=Draft,1=Sent,2=Partial,3=Paid,4=Overdue,5=Cancelled): ", &st, 0, 5)) continue;
            print_divider();
            int count = 0;
            for (InvoiceNode *n = ctx->invoices_head; n; n = n->next) {
                if ((int)n->data.status == st) {
                    print_invoice_summary_row(ctx, &n->data);
                    count++;
                }
            }
            if (count == 0) printf("  No invoices in '%s' status.\n", ims_status_name((InvoiceStatus)st));
            print_divider();
        } else if (ch == 3) {
            Invoice *inv = select_invoice_interactive(ctx, false);
            if (inv) { view_invoice_detail(ctx, inv); pause_enter(); }
        } else if (ch == 4) {
            bool show_arch = false;
            printf("\nActive Clients:\n");
            bst_inorder_clients(ctx->client_bst_root, print_client_row, &show_arch);
            int cid = 0, terms = 30, tax_pct = 15;
            Date issue_d;
            char notes[IMS_MAX_NOTE], err[128];
            if (!prompt_int("Client ID: ", &cid, 1, 1000000)) continue;
            if (!prompt_date_default("Issue Date (YYYY-MM-DD)", ctx->current_date, &issue_d)) continue;
            if (!prompt_int("Payment Terms (days, e.g. 15 or 30): ", &terms, 0, 365)) continue;
            if (!prompt_int("Default Tax Rate (% 0-100): ", &tax_pct, 0, 100)) continue;
            if (!prompt_line("Notes (optional): ", notes, sizeof(notes), true)) continue;
            Invoice *inv = ims_create_draft_invoice(ctx, (uint32_t)cid, issue_d, terms, tax_pct * 100, notes, err, sizeof(err));
            if (!inv) {
                printf("  [!] Error: %s\n", err);
                continue;
            }
            ims_save_all(ctx);
            printf("  [+] Draft created: %s (ID %u). Opening editor...\n", inv->invoice_number, inv->invoice_id);
            ui_edit_draft_invoice(ctx, inv);
        } else if (ch == 5) {
            Invoice *inv = select_invoice_interactive(ctx, false);
            if (inv) ui_edit_draft_invoice(ctx, inv);
        } else if (ch == 6) {
            Invoice *inv = select_invoice_interactive(ctx, false);
            if (!inv) continue;
            char reason[IMS_MAX_NOTE], err[128];
            Money cn = 0;
            if (!prompt_line("Cancellation Reason (audit log): ", reason, sizeof(reason), false)) continue;
            if (!prompt_money("Credit Note Adjustment ($0.00 if none): ", &cn, true)) continue;
            if (ims_cancel_invoice(ctx, inv, reason, cn, err, sizeof(err))) {
                ims_save_all(ctx);
                printf("  [+] Invoice %s marked as Cancelled (audit record preserved).\n", inv->invoice_number);
            } else {
                printf("  [!] Error: %s\n", err);
            }
        }
    }
}

/* ============================================================================
 * FR-07 Payment Recording & FR-08 PDF Export
 * ============================================================================ */

static void ui_record_payment(IMSContext *ctx) {
    printf("\n=== RECORD PAYMENT ===\n");
    Invoice *inv = select_invoice_interactive(ctx, false);
    if (!inv) return;
    view_invoice_detail(ctx, inv);

    if (inv->status == INV_DRAFT || inv->status == INV_CANCELLED || inv->status == INV_PAID) {
        printf("  [!] Payments cannot be recorded for '%s' invoices.\n", ims_status_name(inv->status));
        pause_enter();
        return;
    }

    Date pdate;
    Money amt = 0;
    int mch = 2;
    char ref[IMS_MAX_REF], err[128];
    if (!prompt_date_default("Payment Date (YYYY-MM-DD)", ctx->current_date, &pdate)) return;
    if (!prompt_money("Payment Amount ($): ", &amt, false)) return;
    if (!prompt_int("Method (1=Cash, 2=Bank Transfer, 3=Mobile Money, 4=Card): ", &mch, 1, 4)) return;
    if (!prompt_line("Transaction Reference #: ", ref, sizeof(ref), false)) return;

    PaymentNode *pay = NULL;
    if (ims_record_payment(ctx, inv, pdate, amt, (PaymentMethod)mch, ref, &pay, err, sizeof(err))) {
        ims_save_all(ctx);
        printf("  [+] Payment recorded! New status: %s.\n", ims_status_name(inv->status));

        char exp_path[300];
        snprintf(exp_path, sizeof(exp_path), "%s/REC-%04u.pdf", ctx->export_dir, pay->payment_id);
        if (pdf_export_receipt(ctx, inv, pay, exp_path, err, sizeof(err))) {
            printf("  [+] Receipt PDF generated: %s\n", exp_path);
        }
    } else {
        printf("  [!] Error: %s\n", err);
    }
    pause_enter();
}

static void ui_export_pdf(const IMSContext *ctx) {
    printf("\n=== EXPORT PDF DOCUMENT ===\n");
    printf("1. Export Finalized Invoice PDF\n");
    printf("2. Export Payment Receipt PDF\n");
    printf("0. Back\n");
    int ch = 0;
    if (!prompt_int("Select option: ", &ch, 0, 2) || ch == 0) return;

    Invoice *inv = select_invoice_interactive(ctx, true);
    if (!inv) { pause_enter(); return; }

    char err[128], out_path[320];
    if (ch == 1) {
        snprintf(out_path, sizeof(out_path), "%s/%s.pdf", ctx->export_dir, inv->invoice_number);
        if (pdf_export_invoice(ctx, inv, out_path, err, sizeof(err))) {
            printf("  [+] Exported Invoice PDF: %s\n", out_path);
        } else {
            printf("  [!] Export failed: %s\n", err);
        }
    } else if (ch == 2) {
        if (!inv->payments_head) {
            printf("  [!] No payments recorded on this invoice.\n");
            pause_enter();
            return;
        }
        view_invoice_detail(ctx, inv);
        int pid = 0;
        if (!prompt_int("Enter Payment ID for receipt: ", &pid, 1, 1000000)) return;
        PaymentNode *target = NULL;
        for (PaymentNode *p = inv->payments_head; p; p = p->next) {
            if (p->payment_id == (uint32_t)pid) { target = p; break; }
        }
        if (!target) {
            printf("  [!] Payment ID %d not found on this invoice.\n", pid);
        } else {
            snprintf(out_path, sizeof(out_path), "%s/REC-%04u.pdf", ctx->export_dir, target->payment_id);
            if (pdf_export_receipt(ctx, inv, target, out_path, err, sizeof(err))) {
                printf("  [+] Exported Receipt PDF: %s\n", out_path);
            } else {
                printf("  [!] Export failed: %s\n", err);
            }
        }
    }
    pause_enter();
}

/* ============================================================================
 * Admin-Only: User Management & Audit Trail
 * ============================================================================ */

static void ui_user_management(IMSContext *ctx) {
    for (;;) {
        printf("\n=== USER & RBAC MANAGEMENT (Administrator) ===\n");
        printf("1. List All Users\n");
        printf("2. Create New User\n");
        printf("3. Toggle User Active Status\n");
        printf("0. Back\n");
        int ch = 0;
        if (!prompt_int("Select option: ", &ch, 0, 3) || ch == 0) return;

        if (ch == 1) {
            print_divider();
            printf("  %-4s | %-24s | %-28s | %-14s | %-8s | %s\n",
                   "ID", "Full Name", "Email", "Role", "ClientID", "Status");
            print_divider();
            for (UserNode *n = ctx->users_head; n; n = n->next) {
                const User *u = &n->data;
                printf("  %-4u | %-24.24s | %-28.28s | %-14s | %-8u | %s\n",
                       u->user_id, u->full_name, u->email, ims_role_name(u->role),
                       u->linked_client_id, u->is_active ? "Active" : "Disabled");
            }
            print_divider();
        } else if (ch == 2) {
            char name[IMS_MAX_NAME], email[IMS_MAX_EMAIL], pass[64], err[128];
            int rch = 2, cid = 0;
            if (!prompt_line("Full Name: ", name, sizeof(name), false)) continue;
            if (!prompt_line("Email    : ", email, sizeof(email), false)) continue;
            if (!prompt_line("Password : ", pass, sizeof(pass), false)) continue;
            if (!prompt_int("Role (1=Admin, 2=Billing Staff, 3=Client): ", &rch, 1, 3)) continue;
            if (rch == ROLE_CLIENT) {
                if (!prompt_int("Linked Client ID: ", &cid, 1, 1000000)) continue;
            }
            User *u = ims_create_user(ctx, name, email, pass, (UserRole)rch, (uint32_t)cid, err, sizeof(err));
            if (u) {
                ims_save_all(ctx);
                printf("  [+] User '%s' created (Password stored as Salted SHA-256).\n", u->email);
            } else {
                printf("  [!] Error: %s\n", err);
            }
        } else if (ch == 3) {
            int uid = 0;
            if (!prompt_int("User ID to toggle: ", &uid, 1, 1000000)) continue;
            User *u = ds_find_user_by_id(ctx, (uint32_t)uid);
            if (!u) { printf("  [!] User not found.\n"); continue; }
            if (u->user_id == ctx->logged_in_user->user_id) {
                printf("  [!] Cannot disable your own active admin session.\n");
                continue;
            }
            u->is_active = !u->is_active;
            ims_save_all(ctx);
            printf("  [+] User '%s' is now %s.\n", u->email, u->is_active ? "Active" : "Disabled");
        }
    }
}

static void ui_audit_and_date(IMSContext *ctx) {
    printf("\n=== AUDIT TRAIL & SYSTEM DATE ===\n");
    print_divider();
    for (AuditNode *n = ctx->audit_head; n; n = n->next) {
        const AuditEntry *e = &n->data;
        char d_s[16];
        ims_format_date(e->date, d_s, sizeof(d_s));
        printf("  #%-3u | %s | %-22.22s | %-16.16s | %-14.14s | %s\n",
               e->audit_id, d_s, e->actor_email, e->action, e->target, e->details);
    }
    print_divider();
    printf("1. Simulate / Advance System Date (Tests Automatic Overdue Escalation)\n");
    printf("0. Back\n");
    int ch = 0;
    if (!prompt_int("Select option: ", &ch, 0, 1) || ch == 0) return;

    Date new_d;
    if (prompt_date_default("New System Date (YYYY-MM-DD)", ctx->current_date, &new_d)) {
        ctx->current_date = new_d;
        int esc = ims_refresh_overdue_statuses(ctx);
        ims_save_all(ctx);
        printf("  [+] System date updated. %d invoice(s) escalated to Overdue.\n", esc);
    }
    pause_enter();
}

/* ============================================================================
 * Client Portal (Strictly Restricted to Own Client ID)
 * ============================================================================ */

static void ui_client_portal(IMSContext *ctx) {
    for (;;) {
        const Client *cl = ds_find_client_by_id(ctx, ctx->logged_in_user->linked_client_id);
        printf("\n=== CLIENT PORTAL (%s) ===\n", cl ? cl->company_name : "Client");
        printf("1. View My Invoices\n");
        printf("2. Inspect Invoice Details\n");
        printf("3. Export Invoice / Payment Receipt PDF\n");
        printf("0. Logout\n");
        int ch = 0;
        if (!prompt_int("Select option: ", &ch, 0, 3) || ch == 0) return;

        if (ch == 1) {
            print_divider();
            printf("  %-4s | %-14s | %-22s | %-10s | %-13s | %-13s | %s\n",
                   "ID", "Invoice #", "Client", "Due Date", "Grand Total", "Balance Due", "Status");
            print_divider();
            int count = 0;
            for (InvoiceNode *n = ctx->invoices_head; n; n = n->next) {
                if (ims_can_access_invoice(ctx->logged_in_user, &n->data)) {
                    print_invoice_summary_row(ctx, &n->data);
                    count++;
                }
            }
            if (count == 0) printf("  No issued invoices found for your account.\n");
            print_divider();
        } else if (ch == 2) {
            Invoice *inv = select_invoice_interactive(ctx, true);
            if (inv) { view_invoice_detail(ctx, inv); pause_enter(); }
        } else if (ch == 3) {
            ui_export_pdf(ctx);
        }
    }
}

/* ============================================================================
 * Main Login & Role-Based Menu Loop
 * ============================================================================ */

static bool ui_login(IMSContext *ctx) {
    printf("\n================================================================================\n");
    printf("               INVOICE MANAGEMENT SYSTEM (IMS) — PURE C EDITION                 \n");
    printf("================================================================================\n");
    printf("Demo Accounts (Password Hashing: Salted 10,000-round SHA-256):\n");
    printf("  Admin : admin@ims.local           / admin123\n");
    printf("  Staff : staff@ims.local           / staff123\n");
    printf("  Client: client@apexlogistics.com  / client123\n");
    printf("--------------------------------------------------------------------------------\n");
    printf("Type 'exit' as email to quit.\n\n");

    char email[IMS_MAX_EMAIL], pass[64];
    for (int attempt = 0; attempt < 5; attempt++) {
        if (!prompt_line("Email   : ", email, sizeof(email), false)) return false;
        if (ims_str_icmp(email, "exit") == 0) return false;
        if (!prompt_line("Password: ", pass, sizeof(pass), false)) return false;

        User *u = ds_find_user_by_email(ctx, email);
        if (u && u->is_active && sec_verify_password(pass, u->password_hash)) {
            ctx->logged_in_user = u;
            ims_log_audit(ctx, "USER_LOGIN", u->email, ims_role_name(u->role));
            return true;
        }
        printf("  [!] Invalid email/password or inactive account.\n");
    }
    printf("  [!] Too many failed attempts.\n");
    return false;
}

void ims_run_cli(IMSContext *ctx) {
    while (ui_login(ctx)) {
        User *u = ctx->logged_in_user;
        printf("\nWelcome, %s (%s)\n", u->full_name, ims_role_name(u->role));

        if (u->role == ROLE_CLIENT) {
            ui_client_portal(ctx);
        } else {
            bool running = true;
            while (running) {
                char today_s[24];
                ims_format_date(ctx->current_date, today_s, sizeof(today_s));
                printf("\n=== MAIN MENU [%s | %s | Date: %s] ===\n",
                       u->full_name, ims_role_name(u->role), today_s);
                printf("1. Financial Dashboard & Overdue Priority Queue\n");
                printf("2. Client Directory\n");
                printf("3. Product & Service Catalog\n");
                printf("4. Invoice Lifecycle Workbench\n");
                printf("5. Record Payment\n");
                printf("6. Export PDF (Invoice / Receipt)\n");
                if (u->role == ROLE_ADMIN) {
                    printf("7. User & RBAC Management\n");
                    printf("8. Audit Trail & System Date\n");
                }
                printf("0. Logout\n");

                int max_opt = (u->role == ROLE_ADMIN) ? 8 : 6;
                int ch = 0;
                if (!prompt_int("Select option: ", &ch, 0, max_opt)) break;

                switch (ch) {
                    case 1: ui_financial_dashboard(ctx); break;
                    case 2: ui_client_directory(ctx); break;
                    case 3: ui_catalog(ctx); break;
                    case 4: ui_invoices_workbench(ctx); break;
                    case 5: ui_record_payment(ctx); break;
                    case 6: ui_export_pdf(ctx); break;
                    case 7: if (u->role == ROLE_ADMIN) ui_user_management(ctx); break;
                    case 8: if (u->role == ROLE_ADMIN) ui_audit_and_date(ctx); break;
                    case 0: running = false; break;
                }
            }
        }

        ims_save_all(ctx);
        ctx->logged_in_user = NULL;
        printf("\nLogged out cleanly.\n");
    }
}

