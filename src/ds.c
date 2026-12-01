#include "ds.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ============================================================================
 * Hash Table (FNV-1a 64-bit + Separate Chaining, Case-Insensitive Keys)
 * ============================================================================ */

static char *dup_lower_str(const char *s) {
    if (!s) s = "";
    size_t len = strlen(s);
    char *copy = (char *)malloc(len + 1);
    if (!copy) return NULL;
    for (size_t i = 0; i < len; i++) {
        copy[i] = (char)tolower((unsigned char)s[i]);
    }
    copy[len] = '\0';
    return copy;
}

static size_t fnv1a_hash_icase(const char *key, size_t bucket_count) {
    uint64_t h = 14695981039346656037ULL;
    for (const unsigned char *p = (const unsigned char *)key; *p; p++) {
        h ^= (uint64_t)tolower(*p);
        h *= 1099511628211ULL;
    }
    return (size_t)(h % bucket_count);
}

HashTable *ht_create(size_t bucket_count) {
    if (bucket_count < 16) bucket_count = 16;
    HashTable *ht = (HashTable *)calloc(1, sizeof(HashTable));
    if (!ht) return NULL;
    ht->buckets = (HashEntry **)calloc(bucket_count, sizeof(HashEntry *));
    if (!ht->buckets) {
        free(ht);
        return NULL;
    }
    ht->bucket_count = bucket_count;
    ht->size = 0;
    return ht;
}

void ht_destroy(HashTable *ht) {
    if (!ht) return;
    for (size_t i = 0; i < ht->bucket_count; i++) {
        HashEntry *cur = ht->buckets[i];
        while (cur) {
            HashEntry *next = cur->next;
            free(cur->key);
            free(cur);
            cur = next;
        }
    }
    free(ht->buckets);
    free(ht);
}

bool ht_put(HashTable *ht, const char *key, void *value) {
    if (!ht || !key) return false;
    size_t idx = fnv1a_hash_icase(key, ht->bucket_count);
    for (HashEntry *e = ht->buckets[idx]; e != NULL; e = e->next) {
        if (ims_str_icmp(e->key, key) == 0) {
            e->value = value;
            return true;
        }
    }
    HashEntry *node = (HashEntry *)malloc(sizeof(HashEntry));
    if (!node) return false;
    node->key = dup_lower_str(key);
    if (!node->key) {
        free(node);
        return false;
    }
    node->value = value;
    node->next = ht->buckets[idx];
    ht->buckets[idx] = node;
    ht->size++;
    return true;
}

void *ht_get(const HashTable *ht, const char *key) {
    if (!ht || !key) return NULL;
    size_t idx = fnv1a_hash_icase(key, ht->bucket_count);
    for (HashEntry *e = ht->buckets[idx]; e != NULL; e = e->next) {
        if (ims_str_icmp(e->key, key) == 0) {
            return e->value;
        }
    }
    return NULL;
}

bool ht_remove(HashTable *ht, const char *key) {
    if (!ht || !key) return false;
    size_t idx = fnv1a_hash_icase(key, ht->bucket_count);
    HashEntry *prev = NULL;
    HashEntry *cur = ht->buckets[idx];
    while (cur) {
        if (ims_str_icmp(cur->key, key) == 0) {
            if (prev) prev->next = cur->next;
            else ht->buckets[idx] = cur->next;
            free(cur->key);
            free(cur);
            ht->size--;
            return true;
        }
        prev = cur;
        cur = cur->next;
    }
    return false;
}

void ht_uint_key(uint32_t id, char *buf, size_t sz) {
    snprintf(buf, sz, "%u", id);
}

/* ============================================================================
 * Binary Search Tree (Sorted Client Directory by Company Name, Tie-Break ID)
 * ============================================================================ */

static int cmp_client_bst(const Client *a, const Client *b) {
    int cmp = ims_str_icmp(a->company_name, b->company_name);
    if (cmp != 0) return cmp;
    if (a->client_id < b->client_id) return -1;
    if (a->client_id > b->client_id) return 1;
    return 0;
}

ClientBSTNode *bst_insert_client(ClientBSTNode *root, Client *client) {
    if (!client) return root;
    if (!root) {
        ClientBSTNode *node = (ClientBSTNode *)calloc(1, sizeof(ClientBSTNode));
        if (!node) return NULL;
        node->client = client;
        return node;
    }
    int cmp = cmp_client_bst(client, root->client);
    if (cmp < 0) {
        root->left = bst_insert_client(root->left, client);
    } else if (cmp > 0) {
        root->right = bst_insert_client(root->right, client);
    } else {
        root->client = client;
    }
    return root;
}

void bst_inorder_clients(const ClientBSTNode *root,
                         void (*visitor)(const Client *c, void *udata),
                         void *udata) {
    if (!root || !visitor) return;
    bst_inorder_clients(root->left, visitor, udata);
    visitor(root->client, udata);
    bst_inorder_clients(root->right, visitor, udata);
}

void bst_destroy_clients(ClientBSTNode *root) {
    if (!root) return;
    bst_destroy_clients(root->left);
    bst_destroy_clients(root->right);
    free(root);
}

/* ============================================================================
 * Min-Heap (Priority Queue) for Overdue & Upcoming Due Date Tracking
 * ============================================================================ */

InvoiceMinHeap *heap_create(size_t initial_capacity) {
    if (initial_capacity < 8) initial_capacity = 8;
    InvoiceMinHeap *h = (InvoiceMinHeap *)calloc(1, sizeof(InvoiceMinHeap));
    if (!h) return NULL;
    h->items = (HeapItem *)calloc(initial_capacity, sizeof(HeapItem));
    if (!h->items) {
        free(h);
        return NULL;
    }
    h->capacity = initial_capacity;
    h->size = 0;
    return h;
}

void heap_destroy(InvoiceMinHeap *heap) {
    if (!heap) return;
    free(heap->items);
    free(heap);
}

bool heap_push(InvoiceMinHeap *heap, Invoice *inv, int priority_date) {
    if (!heap || !inv) return false;
    if (heap->size == heap->capacity) {
        size_t new_cap = heap->capacity * 2;
        HeapItem *tmp = (HeapItem *)realloc(heap->items, new_cap * sizeof(HeapItem));
        if (!tmp) return false;
        heap->items = tmp;
        heap->capacity = new_cap;
    }

    size_t idx = heap->size++;
    heap->items[idx].invoice = inv;
    heap->items[idx].priority_date = priority_date;

    /* Sift Up */
    while (idx > 0) {
        size_t parent = (idx - 1) / 2;
        if (heap->items[parent].priority_date <= heap->items[idx].priority_date) break;
        HeapItem swap = heap->items[parent];
        heap->items[parent] = heap->items[idx];
        heap->items[idx] = swap;
        idx = parent;
    }
    return true;
}

bool heap_pop(InvoiceMinHeap *heap, HeapItem *out) {
    if (!heap || heap->size == 0) return false;
    if (out) *out = heap->items[0];
    heap->size--;
    if (heap->size > 0) {
        heap->items[0] = heap->items[heap->size];
        /* Sift Down */
        size_t idx = 0;
        for (;;) {
            size_t left = 2 * idx + 1;
            size_t right = 2 * idx + 2;
            size_t smallest = idx;
            if (left < heap->size &&
                heap->items[left].priority_date < heap->items[smallest].priority_date) {
                smallest = left;
            }
            if (right < heap->size &&
                heap->items[right].priority_date < heap->items[smallest].priority_date) {
                smallest = right;
            }
            if (smallest == idx) break;
            HeapItem swap = heap->items[idx];
            heap->items[idx] = heap->items[smallest];
            heap->items[smallest] = swap;
            idx = smallest;
        }
    }
    return true;
}

bool heap_is_empty(const InvoiceMinHeap *heap) {
    return !heap || heap->size == 0;
}

/* ============================================================================
 * Linked List Append & Index Integration
 * ============================================================================ */

void ds_append_user(IMSContext *ctx, const User *u) {
    UserNode *node = (UserNode *)calloc(1, sizeof(UserNode));
    if (!node) return;
    node->data = *u;
    if (!ctx->users_head) ctx->users_head = ctx->users_tail = node;
    else {
        ctx->users_tail->next = node;
        ctx->users_tail = node;
    }
    ctx->user_count++;
    ht_put(ctx->user_email_idx, node->data.email, &node->data);
}

void ds_append_client(IMSContext *ctx, const Client *c) {
    ClientNode *node = (ClientNode *)calloc(1, sizeof(ClientNode));
    if (!node) return;
    node->data = *c;
    if (!ctx->clients_head) ctx->clients_head = ctx->clients_tail = node;
    else {
        ctx->clients_tail->next = node;
        ctx->clients_tail = node;
    }
    ctx->client_count++;
    char key[32];
    ht_uint_key(node->data.client_id, key, sizeof(key));
    ht_put(ctx->client_id_idx, key, &node->data);
    ctx->client_bst_root = bst_insert_client(ctx->client_bst_root, &node->data);
}

void ds_append_catalog(IMSContext *ctx, const CatalogItem *item) {
    CatalogNode *node = (CatalogNode *)calloc(1, sizeof(CatalogNode));
    if (!node) return;
    node->data = *item;
    if (!ctx->catalog_head) ctx->catalog_head = ctx->catalog_tail = node;
    else {
        ctx->catalog_tail->next = node;
        ctx->catalog_tail = node;
    }
    ctx->catalog_count++;
    ht_put(ctx->catalog_code_idx, node->data.item_code, &node->data);
}

void ds_append_invoice(IMSContext *ctx, const Invoice *inv) {
    InvoiceNode *node = (InvoiceNode *)calloc(1, sizeof(InvoiceNode));
    if (!node) return;
    node->data = *inv;
    if (!ctx->invoices_head) ctx->invoices_head = ctx->invoices_tail = node;
    else {
        ctx->invoices_tail->next = node;
        ctx->invoices_tail = node;
    }
    ctx->invoice_count++;
    char key[32];
    ht_uint_key(node->data.invoice_id, key, sizeof(key));
    ht_put(ctx->invoice_id_idx, key, &node->data);
    ht_put(ctx->invoice_no_idx, node->data.invoice_number, &node->data);
}

void ds_append_audit(IMSContext *ctx, const AuditEntry *entry) {
    AuditNode *node = (AuditNode *)calloc(1, sizeof(AuditNode));
    if (!node) return;
    node->data = *entry;
    if (!ctx->audit_head) ctx->audit_head = ctx->audit_tail = node;
    else {
        ctx->audit_tail->next = node;
        ctx->audit_tail = node;
    }
    ctx->audit_count++;
}

User *ds_find_user_by_email(const IMSContext *ctx, const char *email) {
    if (!ctx || !email) return NULL;
    return (User *)ht_get(ctx->user_email_idx, email);
}

User *ds_find_user_by_id(const IMSContext *ctx, uint32_t user_id) {
    for (UserNode *n = ctx->users_head; n != NULL; n = n->next) {
        if (n->data.user_id == user_id) return &n->data;
    }
    return NULL;
}

Client *ds_find_client_by_id(const IMSContext *ctx, uint32_t client_id) {
    if (!ctx || client_id == 0) return NULL;
    char key[32];
    ht_uint_key(client_id, key, sizeof(key));
    return (Client *)ht_get(ctx->client_id_idx, key);
}

CatalogItem *ds_find_catalog_by_code(const IMSContext *ctx, const char *code) {
    if (!ctx || !code) return NULL;
    return (CatalogItem *)ht_get(ctx->catalog_code_idx, code);
}

Invoice *ds_find_invoice_by_id(const IMSContext *ctx, uint32_t invoice_id) {
    if (!ctx || invoice_id == 0) return NULL;
    char key[32];
    ht_uint_key(invoice_id, key, sizeof(key));
    return (Invoice *)ht_get(ctx->invoice_id_idx, key);
}

Invoice *ds_find_invoice_by_number(const IMSContext *ctx, const char *invoice_number) {
    if (!ctx || !invoice_number) return NULL;
    return (Invoice *)ht_get(ctx->invoice_no_idx, invoice_number);
}

void ds_rebuild_indexes(IMSContext *ctx) {
    if (!ctx) return;
    ht_destroy(ctx->user_email_idx);
    ht_destroy(ctx->client_id_idx);
    ht_destroy(ctx->catalog_code_idx);
    ht_destroy(ctx->invoice_id_idx);
    ht_destroy(ctx->invoice_no_idx);
    bst_destroy_clients(ctx->client_bst_root);

    ctx->user_email_idx   = ht_create(64);
    ctx->client_id_idx    = ht_create(128);
    ctx->catalog_code_idx = ht_create(128);
    ctx->invoice_id_idx   = ht_create(256);
    ctx->invoice_no_idx   = ht_create(256);
    ctx->client_bst_root  = NULL;

    for (UserNode *n = ctx->users_head; n; n = n->next) {
        ht_put(ctx->user_email_idx, n->data.email, &n->data);
    }
    for (ClientNode *n = ctx->clients_head; n; n = n->next) {
        char key[32];
        ht_uint_key(n->data.client_id, key, sizeof(key));
        ht_put(ctx->client_id_idx, key, &n->data);
        ctx->client_bst_root = bst_insert_client(ctx->client_bst_root, &n->data);
    }
    for (CatalogNode *n = ctx->catalog_head; n; n = n->next) {
        ht_put(ctx->catalog_code_idx, n->data.item_code, &n->data);
    }
    for (InvoiceNode *n = ctx->invoices_head; n; n = n->next) {
        char key[32];
        ht_uint_key(n->data.invoice_id, key, sizeof(key));
        ht_put(ctx->invoice_id_idx, key, &n->data);
        ht_put(ctx->invoice_no_idx, n->data.invoice_number, &n->data);
    }
}

void ds_free_invoice_children(Invoice *inv) {
    if (!inv) return;
    InvoiceItemNode *it = inv->items_head;
    while (it) {
        InvoiceItemNode *next = it->next;
        free(it);
        it = next;
    }
    inv->items_head = inv->items_tail = NULL;
    inv->item_count = 0;

    PaymentNode *p = inv->payments_head;
    while (p) {
        PaymentNode *next = p->next;
        free(p);
        p = next;
    }
    inv->payments_head = inv->payments_tail = NULL;
    inv->payment_count = 0;
}

