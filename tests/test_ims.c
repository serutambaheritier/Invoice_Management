#include "ims.h"
#include "ds.h"
#include "security.h"
#include "pdf.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void test_money_and_calculations(void) {
    Money m = 0;
    assert(ims_parse_money("1234.56", &m) && m == 123456);
    assert(ims_parse_money("$99.5", &m) && m == 9950);
    assert(ims_parse_money("1,000", &m) && m == 100000);
    assert(!ims_parse_money("12.345", &m));
    assert(!ims_parse_money("abc", &m));

    char buf[32];
    ims_format_money(123456, buf, sizeof(buf));
    assert(strcmp(buf, "$1,234.56") == 0);

    IMSContext ctx;
    ims_init(&ctx, "test_data", "test_exports");
    char err[128];
    Client *c = ims_create_client(&ctx, "Test Corp", "Alice", "alice@test.com",
                                  "555-0100", "1 Main St", "TAX-1", err, sizeof(err));
    assert(c != NULL);

    Date d = { 2026, 12, 1 };
    Invoice *inv = ims_create_draft_invoice(&ctx, c->client_id, d, 30, 1500, "Test", err, sizeof(err));
    assert(inv != NULL);
    assert(ims_add_invoice_item(&ctx, inv, "A1", "Item A", 3, 10050, err, sizeof(err))); /* 301.50 */
    assert(ims_add_invoice_item(&ctx, inv, "B2", "Item B", 2, 4975, err, sizeof(err)));  /*  99.50 */
    inv->discount_amount = 1000; /* $10.00 discount */
    ims_recalculate_invoice(inv);

    /* Subtotal = 30150 + 9950 = 40100 ($401.00)
     * Taxable  = 40100 - 1000 = 39100 ($391.00)
     * Tax 15%  = 39100 * 1500 / 10000 = 5865 ($58.65)
     * Grand    = 39100 + 5865 = 44965 ($449.65) */
    assert(inv->subtotal == 40100);
    assert(inv->tax_total == 5865);
    assert(inv->grand_total == 44965);
    assert(inv->balance_due == 44965);

    /* Issue locks figures & assigns INV-2026-0001 */
    assert(ims_approve_and_issue_invoice(&ctx, inv, err, sizeof(err)));
    assert(inv->is_locked == true);
    assert(inv->status == INV_SENT);
    assert(strcmp(inv->invoice_number, "INV-2026-0001") == 0);
    assert(ds_find_invoice_by_number(&ctx, "INV-2026-0001") == inv);

    /* Locked invoice rejects item edits */
    assert(!ims_add_invoice_item(&ctx, inv, "C3", "Blocked", 1, 100, err, sizeof(err)));

    /* Partial payment then full payment */
    PaymentNode *p1 = NULL;
    assert(ims_record_payment(&ctx, inv, d, 20000, PAY_CARD, "TX1", &p1, err, sizeof(err)));
    assert(inv->status == INV_PARTIALLY_PAID);
    assert(inv->balance_due == 24965);

    /* Overpayment rejected */
    assert(!ims_record_payment(&ctx, inv, d, 30000, PAY_CASH, "TX2", NULL, err, sizeof(err)));

    assert(ims_record_payment(&ctx, inv, d, 24965, PAY_BANK_TRANSFER, "TX3", NULL, err, sizeof(err)));
    assert(inv->status == INV_PAID);
    assert(inv->balance_due == 0);

    ims_destroy(&ctx);
    printf("[PASS] test_money_and_calculations\n");
}

static void test_security_and_rbac(void) {
    char hash[IMS_MAX_HASH_HEX];
    sec_hash_password("SuperSecret#2026", hash, sizeof(hash));
    assert(sec_verify_password("SuperSecret#2026", hash));
    assert(!sec_verify_password("WrongPassword", hash));

    IMSContext ctx;
    ims_init(&ctx, "test_data", "test_exports");
    ims_seed_defaults(&ctx);

    User *admin = ds_find_user_by_email(&ctx, "admin@ims.local");
    User *client1 = ds_find_user_by_email(&ctx, "client@apexlogistics.com");
    User *client2 = ds_find_user_by_email(&ctx, "client@blueskyretail.com");
    assert(admin && client1 && client2);
    assert(sec_verify_password("admin123", admin->password_hash));

    Invoice *inv1 = ds_find_invoice_by_id(&ctx, 1); /* Apex */
    Invoice *inv3 = ds_find_invoice_by_id(&ctx, 3); /* BlueSky */
    Invoice *inv4 = ds_find_invoice_by_id(&ctx, 4); /* Crestwood Draft */
    assert(inv1 && inv3 && inv4);

    assert(ims_can_access_invoice(admin, inv1));
    assert(ims_can_access_invoice(admin, inv4));
    assert(ims_can_access_invoice(client1, inv1));
    assert(!ims_can_access_invoice(client1, inv3)); /* Client isolation */
    assert(!ims_can_access_invoice(client1, inv4)); /* Draft hidden from client */

    ims_destroy(&ctx);
    printf("[PASS] test_security_and_rbac\n");
}

static void bst_collect_names(const Client *c, void *udata) {
    char (*names)[IMS_MAX_NAME] = (char (*)[IMS_MAX_NAME])udata;
    int *idx = (int *)names[9]; /* unused slot for count? No, use struct! */
    (void)c; (void)idx;
}

typedef struct {
    char names[10][IMS_MAX_NAME];
    int count;
} BSTCapture;

static void bst_capture_cb(const Client *c, void *udata) {
    BSTCapture *cap = (BSTCapture *)udata;
    if (cap->count < 10) {
        ims_safe_strcpy(cap->names[cap->count++], IMS_MAX_NAME, c->company_name);
    }
}

static void test_data_structures_and_overdue(void) {
    (void)bst_collect_names;
    IMSContext ctx;
    ims_init(&ctx, "test_data", "test_exports");
    char err[128];

    Client *z = ims_create_client(&ctx, "Zeta Corp", "Z", "z@z.com", "", "", "", err, sizeof(err));
    Client *a = ims_create_client(&ctx, "Alpha Corp", "A", "a@a.com", "", "", "", err, sizeof(err));
    Client *m = ims_create_client(&ctx, "Midway Corp", "M", "m@m.com", "", "", "", err, sizeof(err));
    assert(z && a && m);

    /* BST inorder traversal must yield Alpha -> Midway -> Zeta */
    BSTCapture cap;
    memset(&cap, 0, sizeof(cap));
    bst_inorder_clients(ctx.client_bst_root, bst_capture_cb, &cap);
    assert(cap.count == 3);
    assert(strcmp(cap.names[0], "Alpha Corp") == 0);
    assert(strcmp(cap.names[1], "Midway Corp") == 0);
    assert(strcmp(cap.names[2], "Zeta Corp") == 0);

    /* Overdue escalation & Min-Heap ordering */
    Date d1 = { 2026, 10, 1 };  /* due Oct 11 */
    Date d2 = { 2026, 10, 5 };  /* due Oct 15 */
    Invoice *i1 = ims_create_draft_invoice(&ctx, z->client_id, d1, 10, 0, "", err, sizeof(err));
    Invoice *i2 = ims_create_draft_invoice(&ctx, a->client_id, d2, 10, 0, "", err, sizeof(err));
    ims_add_invoice_item(&ctx, i1, "X", "Service X", 1, 5000, err, sizeof(err));
    ims_add_invoice_item(&ctx, i2, "Y", "Service Y", 1, 8000, err, sizeof(err));

    ctx.current_date = (Date){ 2026, 10, 12 };
    ims_approve_and_issue_invoice(&ctx, i1, err, sizeof(err)); /* already past Oct 11 -> Overdue */
    ims_approve_and_issue_invoice(&ctx, i2, err, sizeof(err)); /* due Oct 15 -> Sent */
    assert(i1->status == INV_OVERDUE);
    assert(i2->status == INV_SENT);

    ctx.current_date = (Date){ 2026, 10, 20 };
    int esc = ims_refresh_overdue_statuses(&ctx);
    assert(esc == 1);
    assert(i2->status == INV_OVERDUE);

    InvoiceMinHeap *heap = heap_create(4);
    heap_push(heap, i2, ims_date_to_int(i2->due_date));
    heap_push(heap, i1, ims_date_to_int(i1->due_date));
    HeapItem top;
    assert(heap_pop(heap, &top) && top.invoice == i1); /* Oct 11 before Oct 15 */
    assert(heap_pop(heap, &top) && top.invoice == i2);
    assert(heap_is_empty(heap));
    heap_destroy(heap);

    /* Cancellation preserves audit trail without deletion */
    assert(ims_cancel_invoice(&ctx, i2, "Client error", 8000, err, sizeof(err)));
    assert(i2->status == INV_CANCELLED);
    assert(ds_find_invoice_by_id(&ctx, i2->invoice_id) == i2);

    ims_destroy(&ctx);
    printf("[PASS] test_data_structures_and_overdue\n");
}

static void test_persistence_and_pdf(void) {
    IMSContext ctx;
    ims_init(&ctx, "test_data", "test_exports");
    ims_seed_defaults(&ctx);
    assert(ims_save_all(&ctx));

    size_t orig_users = ctx.user_count;
    size_t orig_clients = ctx.client_count;
    size_t orig_invoices = ctx.invoice_count;
    Invoice *orig_inv1 = ds_find_invoice_by_id(&ctx, 1);
    Money orig_bal = orig_inv1->balance_due;
    char orig_no[IMS_MAX_INV_NO];
    ims_safe_strcpy(orig_no, sizeof(orig_no), orig_inv1->invoice_number);

    char err[128];
    assert(pdf_export_invoice(&ctx, orig_inv1, "test_exports/test_inv.pdf", err, sizeof(err)));
    assert(orig_inv1->payments_head != NULL);
    assert(pdf_export_receipt(&ctx, orig_inv1, orig_inv1->payments_head,
                              "test_exports/test_rec.pdf", err, sizeof(err)));

    /* Verify PDF header and EOF trailer */
    FILE *pf = fopen("test_exports/test_inv.pdf", "rb");
    assert(pf != NULL);
    char head[16] = { 0 };
    fread(head, 1, 8, pf);
    assert(strncmp(head, "%PDF-1.4", 8) == 0);
    fseek(pf, -8, SEEK_END);
    char tail[16] = { 0 };
    fread(tail, 1, 8, pf);
    assert(strstr(tail, "%%EOF") != NULL);
    fclose(pf);

    ims_destroy(&ctx);

    /* Reload from disk and verify identical counts and lookups */
    IMSContext loaded;
    ims_init(&loaded, "test_data", "test_exports");
    assert(ims_load_all(&loaded));
    assert(loaded.user_count == orig_users);
    assert(loaded.client_count == orig_clients);
    assert(loaded.invoice_count == orig_invoices);

    Invoice *reloaded_inv1 = ds_find_invoice_by_number(&loaded, orig_no);
    assert(reloaded_inv1 != NULL);
    assert(reloaded_inv1->balance_due == orig_bal);
    assert(reloaded_inv1->item_count > 0);
    assert(reloaded_inv1->payment_count > 0);

    ims_destroy(&loaded);
    printf("[PASS] test_persistence_and_pdf\n");
}

int main(void) {
    test_money_and_calculations();
    test_security_and_rbac();
    test_data_structures_and_overdue();
    test_persistence_and_pdf();
    printf("\nALL TESTS PASSED SUCCESSFULLY.\n");
    return 0;
}

