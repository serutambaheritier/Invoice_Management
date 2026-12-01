#ifndef DS_H
#define DS_H

#include "ims.h"

/* ============================================================================
 * 1. Linked List Nodes for Relational Entities
 * ============================================================================ */

struct UserNode {
    User data;
    struct UserNode *next;
};

struct ClientNode {
    Client data;
    struct ClientNode *next;
};

struct CatalogNode {
    CatalogItem data;
    struct CatalogNode *next;
};

struct InvoiceNode {
    Invoice data;
    struct InvoiceNode *next;
};

struct AuditNode {
    AuditEntry data;
    struct AuditNode *next;
};

/* ============================================================================
 * 2. Hash Table (Separate Chaining) for O(1) Average Entity Lookups
 * ============================================================================ */

typedef struct HashEntry {
    char *key;
    void *value;
    struct HashEntry *next;
} HashEntry;

struct HashTable {
    HashEntry **buckets;
    size_t bucket_count;
    size_t size;
};

HashTable *ht_create(size_t bucket_count);
void ht_destroy(HashTable *ht);
bool ht_put(HashTable *ht, const char *key, void *value);
void *ht_get(const HashTable *ht, const char *key);
bool ht_remove(HashTable *ht, const char *key);
void ht_uint_key(uint32_t id, char *buf, size_t sz);

/* ============================================================================
 * 3. Binary Search Tree (BST) for Sorted Client Directory Lookup
 * ============================================================================ */

struct ClientBSTNode {
    Client *client;
    struct ClientBSTNode *left;
    struct ClientBSTNode *right;
};

ClientBSTNode *bst_insert_client(ClientBSTNode *root, Client *client);
void bst_inorder_clients(const ClientBSTNode *root,
                         void (*visitor)(const Client *c, void *udata),
                         void *udata);
void bst_destroy_clients(ClientBSTNode *root);

/* ============================================================================
 * 4. Min-Heap (Priority Queue) for Overdue & Upcoming Due Date Tracking
 * ============================================================================ */

typedef struct {
    Invoice *invoice;
    int priority_date; /* YYYYMMDD: smaller date = higher urgency */
} HeapItem;

typedef struct {
    HeapItem *items;
    size_t size;
    size_t capacity;
} InvoiceMinHeap;

InvoiceMinHeap *heap_create(size_t initial_capacity);
void heap_destroy(InvoiceMinHeap *heap);
bool heap_push(InvoiceMinHeap *heap, Invoice *inv, int priority_date);
bool heap_pop(InvoiceMinHeap *heap, HeapItem *out);
bool heap_is_empty(const InvoiceMinHeap *heap);

/* ============================================================================
 * 5. Index Rebuild & Lookup Helpers
 * ============================================================================ */

void ds_append_user(IMSContext *ctx, const User *u);
void ds_append_client(IMSContext *ctx, const Client *c);
void ds_append_catalog(IMSContext *ctx, const CatalogItem *item);
void ds_append_invoice(IMSContext *ctx, const Invoice *inv);
void ds_append_audit(IMSContext *ctx, const AuditEntry *entry);

User *ds_find_user_by_email(const IMSContext *ctx, const char *email);
User *ds_find_user_by_id(const IMSContext *ctx, uint32_t user_id);
Client *ds_find_client_by_id(const IMSContext *ctx, uint32_t client_id);
CatalogItem *ds_find_catalog_by_code(const IMSContext *ctx, const char *code);
Invoice *ds_find_invoice_by_id(const IMSContext *ctx, uint32_t invoice_id);
Invoice *ds_find_invoice_by_number(const IMSContext *ctx, const char *invoice_number);

void ds_rebuild_indexes(IMSContext *ctx);
void ds_free_invoice_children(Invoice *inv);

#endif /* DS_H */

