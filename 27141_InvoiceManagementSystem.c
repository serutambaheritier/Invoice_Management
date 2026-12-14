/*
 * Student ID : 27141
 * System Name: Invoice Management System (IMS)
 * Course     : INSY 8321 - Data Structures and Algorithms (Final Practical Exam)
 *
 * Components implemented in this single menu-driven C program:
 *   a) Start-up (10 auto-loaded records), main menu, input validation & exit
 *   b) Array Register (Insert with duplicate/full checks, Display, Update, Delete)
 *   c) Singly Linked List (Priority/Follow-Up Invoices: add beg/end, traverse, delete)
 *   d) Circular Queue FIFO (Payment Processing Desk: enqueue, dequeue, % wrap)
 *   e) Searching & Sorting (Linear Search, Binary Search by ID, Bubble Sort Asc/Desc)
 *   f) Stack History & Undo (top = -1, push on Update/Delete, Undo & History)
 */

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ============================================================================
 * Capacity Constants (#define)
 * Tip for Part b) Q3: Lower MAX_CAPACITY to 11 and recompile to demo "Register is full".
 * ============================================================================ */
#define MAX_CAPACITY 20
#define MAX_QUEUE    5
#define MAX_STACK    20

/* ============================================================================
 * Data Structures
 * ============================================================================ */

/* Part b) Record structure for the Array Register */
typedef struct {
    int invoiceId;
    char invoiceNo[20];
    char clientName[50];
    char description[50];
    double amount;
    char status[20];
} InvoiceRecord;

/* Part c) Singly Linked List Node (Follow-up / Priority Invoices) */
typedef struct ListNode {
    int invoiceId;
    char invoiceNo[20];
    char clientName[50];
    double amount;
    struct ListNode *next;
} ListNode;

/* Part d) Circular Queue structures (Payment Processing Desk) */
typedef struct {
    int tokenNo;
    int invoiceId;
    char clientName[50];
    char requestType[30];
} QueueRequest;

typedef struct {
    QueueRequest items[MAX_QUEUE];
    int front;
    int rear;
    int count;
    int nextToken;
} CircularQueue;

/* Part f) Stack entry for Undo History */
typedef struct {
    InvoiceRecord oldRecord;
    char operation[12]; /* "UPDATE" or "DELETE" */
} StackEntry;

/* ============================================================================
 * Global Containers
 * ============================================================================ */
InvoiceRecord invoiceRegister[MAX_CAPACITY];
int registerCount = 0;

ListNode *listHead = NULL; /* Must start as NULL (empty list) */

CircularQueue paymentQueue = { .front = 0, .rear = -1, .count = 0, .nextToken = 1 };

StackEntry undoStack[MAX_STACK];
int top = -1; /* Empty stack indicator */

/* ============================================================================
 * Part a) Input Validation Helpers & Safe String Utilities
 * ============================================================================ */

static void trimNewline(char *s) {
    size_t len = strlen(s);
    while (len > 0 && (s[len - 1] == '\n' || s[len - 1] == '\r')) {
        s[--len] = '\0';
    }
}

static void readNonEmptyString(const char *prompt, char *buf, size_t size) {
    for (;;) {
        printf("%s", prompt);
        fflush(stdout);
        if (!fgets(buf, (int)size, stdin)) {
            buf[0] = '\0';
            return;
        }
        trimNewline(buf);

        /* Reject whitespace-only or empty input */
        int hasChar = 0;
        for (size_t i = 0; buf[i] != '\0'; i++) {
            if (!isspace((unsigned char)buf[i])) {
                hasChar = 1;
                break;
            }
        }
        if (hasChar) return;
        printf("Invalid input! Field cannot be empty.\n");
    }
}

static int readIntInRange(const char *prompt, int minVal, int maxVal) {
    char buf[64];
    for (;;) {
        printf("%s", prompt);
        fflush(stdout);
        if (!fgets(buf, sizeof(buf), stdin)) return minVal;
        trimNewline(buf);

        if (buf[0] == '\0') {
            printf("Invalid input! Value cannot be empty.\n");
            continue;
        }
        char *end = NULL;
        long val = strtol(buf, &end, 10);
        while (end && *end != '\0' && isspace((unsigned char)*end)) end++;
        if (end == buf || (end && *end != '\0')) {
            printf("Invalid input! Please enter a valid integer.\n");
            continue;
        }
        if (val < minVal || val > maxVal) {
            printf("Invalid input! Number out of range (%d to %d).\n", minVal, maxVal);
            continue;
        }
        return (int)val;
    }
}

static double readPositiveAmount(const char *prompt) {
    char buf[64];
    for (;;) {
        printf("%s", prompt);
        fflush(stdout);
        if (!fgets(buf, sizeof(buf), stdin)) return 0.0;
        trimNewline(buf);

        if (buf[0] == '\0') {
            printf("Invalid input! Amount cannot be empty.\n");
            continue;
        }
        char *end = NULL;
        double val = strtod(buf, &end);
        while (end && *end != '\0' && isspace((unsigned char)*end)) end++;
        if (end == buf || (end && *end != '\0')) {
            printf("Invalid input! Please enter a valid numeric amount.\n");
            continue;
        }
        if (val <= 0.0) {
            printf("Invalid input! Amount cannot be negative or zero.\n");
            continue;
        }
        return val;
    }
}

/* ============================================================================
 * Part a) Startup Loader & Memory Cleanup
 * ============================================================================ */

static void loadInitialInvoices(void) {
    const InvoiceRecord seed[10] = {
        { 101, "INV-1001", "Apex Logistics",     "Cloud Hosting Plan",   1250.00, "Sent" },
        { 105, "INV-1002", "BlueSky Retail",     "POS Software License", 2400.50, "Overdue" },
        { 102, "INV-1003", "Crestwood Clinic",   "Annual Security Audit", 890.00, "Paid" },
        { 108, "INV-1004", "Delta Manufacturing","ERP Consulting Hours", 3150.75, "Partially Paid" },
        { 104, "INV-1005", "Evergreen Foods",    "Database Migration",   1750.00, "Sent" },
        { 110, "INV-1006", "Falcon Transport",   "Fleet GPS Setup",       620.00, "Overdue" },
        { 103, "INV-1007", "Horizon Academy",    "Staff IT Training",    1400.00, "Paid" },
        { 107, "INV-1008", "Kigali Tech Hub",    "Network Maintenance",   950.25, "Sent" },
        { 109, "INV-1009", "Metro Pharmacy",     "Backup Storage Tier",   480.00, "Draft" },
        { 106, "INV-1010", "Summit Builders",    "Billing Portal Setup", 2100.00, "Overdue" }
    };

    registerCount = 0;
    for (int i = 0; i < 10 && registerCount < MAX_CAPACITY; i++) {
        invoiceRegister[registerCount++] = seed[i];
    }

    printf("==========================================================================\n");
    printf("   INVOICE MANAGEMENT SYSTEM (IMS) - AUCA INSY 8321 Practical Exam\n");
    printf("   [OK] %d invoice records loaded automatically into the array register.\n", registerCount);
    printf("==========================================================================\n");
}

static void releaseAllMemory(void) {
    ListNode *curr = listHead;
    int freedNodes = 0;
    while (curr != NULL) {
        ListNode *nextNode = curr->next;
        free(curr);
        curr = nextNode;
        freedNodes++;
    }
    listHead = NULL;
    top = -1;
    paymentQueue.front = 0;
    paymentQueue.rear = -1;
    paymentQueue.count = 0;
    printf("\n[Cleanup] Freed %d linked-list node(s). All memory released. Goodbye.\n", freedNodes);
}

/* ============================================================================
 * Part f) Stack Operations (Declared early so Update & Delete can push)
 * ============================================================================ */

static void pushUndo(InvoiceRecord oldRec, const char *operation) {
    if (top >= MAX_STACK - 1) {
        printf("[Warning] Undo stack overflow! Cannot record more history.\n");
        return;
    }
    top++;
    undoStack[top].oldRecord = oldRec;
    snprintf(undoStack[top].operation, sizeof(undoStack[top].operation), "%s", operation);
}

static void displayUndoHistory(void) {
    printf("\n--- UNDO HISTORY STACK (Top to Bottom, top = %d) ---\n", top);
    if (top == -1) {
        printf("History is empty (Nothing to undo).\n");
        return;
    }
    for (int i = top; i >= 0; i--) {
        printf("  [%d] %-6s | ID: %-4d | %-18.18s | $%.2f\n",
               i,
               undoStack[i].operation,
               undoStack[i].oldRecord.invoiceId,
               undoStack[i].oldRecord.clientName,
               undoStack[i].oldRecord.amount);
    }
}

static void performUndo(void) {
    if (top == -1) {
        printf("Nothing to undo.\n");
        return;
    }
    StackEntry entry = undoStack[top--];

    if (strcmp(entry.operation, "UPDATE") == 0) {
        int foundIdx = -1;
        for (int i = 0; i < registerCount; i++) {
            if (invoiceRegister[i].invoiceId == entry.oldRecord.invoiceId) {
                foundIdx = i;
                break;
            }
        }
        if (foundIdx != -1) {
            invoiceRegister[foundIdx] = entry.oldRecord;
            printf("Undo successful! UPDATE reversed; Invoice ID %d restored.\n",
                   entry.oldRecord.invoiceId);
        } else {
            printf("Undo failed: Invoice ID %d is no longer in the register.\n",
                   entry.oldRecord.invoiceId);
        }
    } else if (strcmp(entry.operation, "DELETE") == 0) {
        if (registerCount >= MAX_CAPACITY) {
            printf("Undo failed: Register is full, cannot re-insert Invoice ID %d.\n",
                   entry.oldRecord.invoiceId);
            return;
        }
        invoiceRegister[registerCount++] = entry.oldRecord;
        printf("Undo successful! DELETE reversed; Invoice ID %d restored.\n",
               entry.oldRecord.invoiceId);
    }
}

/* ============================================================================
 * Part b) Array Register Operations
 * ============================================================================ */

static int findIndexByIdLinear(int id) {
    for (int i = 0; i < registerCount; i++) {
        if (invoiceRegister[i].invoiceId == id) return i;
    }
    return -1;
}

static void printRegisterTable(const char *title) {
    printf("\n--- %s ---\n", title);
    printf("%-4s | %-6s | %-9s | %-20s | %-22s | %-10s | %-14s\n",
           "Idx", "ID", "Inv No", "Client Name", "Description", "Amount($)", "Status");
    printf("-------------------------------------------------------------------------------------------------\n");
    for (int i = 0; i < registerCount; i++) {
        printf("%-4d | %-6d | %-9.9s | %-20.20s | %-22.22s | %10.2f | %-14.14s\n",
               i,
               invoiceRegister[i].invoiceId,
               invoiceRegister[i].invoiceNo,
               invoiceRegister[i].clientName,
               invoiceRegister[i].description,
               invoiceRegister[i].amount,
               invoiceRegister[i].status);
    }
    printf("-------------------------------------------------------------------------------------------------\n");
    printf("Total records in register: %d / %d\n", registerCount, MAX_CAPACITY);
}

static void insertInvoiceRecord(void) {
    if (registerCount >= MAX_CAPACITY) {
        printf("Register is full! (Capacity = %d)\n", MAX_CAPACITY);
        return;
    }

    int id = readIntInRange("Enter new Invoice ID (1 - 9999): ", 1, 9999);
    if (findIndexByIdLinear(id) != -1) {
        printf("Duplicate ID %d rejected! An invoice with this ID already exists.\n", id);
        return;
    }

    InvoiceRecord rec;
    memset(&rec, 0, sizeof(rec));
    rec.invoiceId = id;
    snprintf(rec.invoiceNo, sizeof(rec.invoiceNo), "INV-%d", 1000 + id);
    readNonEmptyString("Enter Client Name : ", rec.clientName, sizeof(rec.clientName));
    readNonEmptyString("Enter Description : ", rec.description, sizeof(rec.description));
    rec.amount = readPositiveAmount("Enter Amount ($)  : ");
    readNonEmptyString("Enter Status (Draft/Sent/Paid/Overdue): ", rec.status, sizeof(rec.status));

    invoiceRegister[registerCount++] = rec;
    printf("Invoice ID %d (%s) added successfully.\n", rec.invoiceId, rec.invoiceNo);
}

static void updateInvoiceRecord(void) {
    int id = readIntInRange("Enter Invoice ID to update (1 - 9999): ", 1, 9999);
    int idx = findIndexByIdLinear(id);
    if (idx == -1) {
        printf("Invoice ID %d not found.\n", id);
        return;
    }

    /* Save snapshot before modification for Undo */
    pushUndo(invoiceRegister[idx], "UPDATE");

    printf("Updating Invoice ID %d (%s - %s):\n",
           invoiceRegister[idx].invoiceId,
           invoiceRegister[idx].invoiceNo,
           invoiceRegister[idx].clientName);

    readNonEmptyString("New Client Name : ", invoiceRegister[idx].clientName, sizeof(invoiceRegister[idx].clientName));
    readNonEmptyString("New Description : ", invoiceRegister[idx].description, sizeof(invoiceRegister[idx].description));
    invoiceRegister[idx].amount = readPositiveAmount("New Amount ($)  : ");
    readNonEmptyString("New Status      : ", invoiceRegister[idx].status, sizeof(invoiceRegister[idx].status));

    printf("Invoice ID %d updated successfully (old version pushed to Undo stack).\n", id);
}

static void deleteInvoiceRecord(void) {
    int id = readIntInRange("Enter Invoice ID to delete (1 - 9999): ", 1, 9999);
    int idx = findIndexByIdLinear(id);
    if (idx == -1) {
        printf("Invoice ID %d not found.\n", id);
        return;
    }

    /* Save deleted record on Undo stack */
    pushUndo(invoiceRegister[idx], "DELETE");

    /* Shift left so there is no gap in the array */
    for (int i = idx; i < registerCount - 1; i++) {
        invoiceRegister[i] = invoiceRegister[i + 1];
    }
    registerCount--;
    printf("Invoice ID %d deleted successfully. Total records reduced to %d.\n", id, registerCount);
}

static void arrayRegisterMenu(void) {
    for (;;) {
        printf("\n=== PART B: ARRAY REGISTER (Capacity = %d, Count = %d) ===\n", MAX_CAPACITY, registerCount);
        printf("1. Insert New Invoice Record\n");
        printf("2. Show All Invoice Records\n");
        printf("3. Update Invoice by ID\n");
        printf("4. Delete Invoice by ID\n");
        printf("0. Back to Main Menu\n");
        int ch = readIntInRange("Select option: ", 0, 4);
        if (ch == 0) return;
        switch (ch) {
            case 1: insertInvoiceRecord(); break;
            case 2: printRegisterTable("INVOICE ARRAY REGISTER"); break;
            case 3: updateInvoiceRecord(); break;
            case 4: deleteInvoiceRecord(); break;
        }
    }
}

/* ============================================================================
 * Part c) Singly Linked List Operations (Priority / Follow-Up Invoices)
 * ============================================================================ */

static int existsInLinkedList(int id) {
    for (ListNode *curr = listHead; curr != NULL; curr = curr->next) {
        if (curr->invoiceId == id) return 1;
    }
    return 0;
}

static ListNode *createListNodeFromRegister(int id) {
    int idx = findIndexByIdLinear(id);
    if (idx == -1) {
        printf("Invoice ID %d not found in the register.\n", id);
        return NULL;
    }
    if (existsInLinkedList(id)) {
        printf("Invoice ID %d is already in the list.\n", id);
        return NULL;
    }

    ListNode *node = (ListNode *)malloc(sizeof(ListNode));
    if (node == NULL) {
        printf("Memory allocation failed (malloc returned NULL).\n");
        return NULL;
    }
    node->invoiceId = invoiceRegister[idx].invoiceId;
    snprintf(node->invoiceNo, sizeof(node->invoiceNo), "%s", invoiceRegister[idx].invoiceNo);
    snprintf(node->clientName, sizeof(node->clientName), "%s", invoiceRegister[idx].clientName);
    node->amount = invoiceRegister[idx].amount;
    node->next = NULL;
    return node;
}

static void listAddAtBeginning(void) {
    int id = readIntInRange("Enter existing Invoice ID to add at beginning: ", 1, 9999);
    ListNode *node = createListNodeFromRegister(id);
    if (!node) return;
    node->next = listHead;
    listHead = node;
    printf("Invoice ID %d added at the beginning of the list.\n", id);
}

static void listAddAtEnd(void) {
    int id = readIntInRange("Enter existing Invoice ID to add at end: ", 1, 9999);
    ListNode *node = createListNodeFromRegister(id);
    if (!node) return;

    if (listHead == NULL) {
        listHead = node;
    } else {
        ListNode *curr = listHead;
        while (curr->next != NULL) {
            curr = curr->next;
        }
        curr->next = node;
    }
    printf("Invoice ID %d added at the end of the list.\n", id);
}

static void listTraverse(void) {
    printf("\n--- PRIORITY FOLLOW-UP LIST (Singly Linked List) ---\n");
    if (listHead == NULL) {
        printf("List is empty (head = NULL). Node count: 0\n");
        return;
    }
    int count = 0;
    ListNode *curr = listHead;
    while (curr != NULL) {
        printf("  [Node %d] ID: %-4d | %-9s | %-20s | $%.2f -> ",
               count + 1, curr->invoiceId, curr->invoiceNo, curr->clientName, curr->amount);
        printf("%s\n", curr->next ? "NEXT" : "NULL");
        curr = curr->next;
        count++;
    }
    printf("Total node count: %d\n", count);
}

static void listDeleteById(void) {
    if (listHead == NULL) {
        printf("List is empty. Nothing to remove.\n");
        return;
    }
    int id = readIntInRange("Enter Invoice ID to remove from list: ", 1, 9999);
    ListNode *curr = listHead;
    ListNode *prev = NULL;

    while (curr != NULL && curr->invoiceId != id) {
        prev = curr;
        curr = curr->next;
    }

    if (curr == NULL) {
        printf("Invoice ID %d is not in the list.\n", id);
        return;
    }

    if (prev == NULL) {
        /* Deleting head node */
        listHead = curr->next;
    } else {
        /* Deleting middle or tail node */
        prev->next = curr->next;
    }
    free(curr);
    printf("Invoice ID %d removed from the list.\n", id);
}

static void linkedListMenu(void) {
    for (;;) {
        printf("\n=== PART C: SINGLY LINKED LIST (Follow-Up Invoices) ===\n");
        printf("1. Add at Beginning\n");
        printf("2. Add at End\n");
        printf("3. Traverse & Show List (with Node Count)\n");
        printf("4. Delete Node by ID\n");
        printf("0. Back to Main Menu\n");
        int ch = readIntInRange("Select option: ", 0, 4);
        if (ch == 0) return;
        switch (ch) {
            case 1: listAddAtBeginning(); break;
            case 2: listAddAtEnd(); break;
            case 3: listTraverse(); break;
            case 4: listDeleteById(); break;
        }
    }
}

/* ============================================================================
 * Part d) Circular Queue (FIFO) Operations (Payment Processing Desk)
 * ============================================================================ */

static void displayQueue(void) {
    printf("\n--- PAYMENT DESK QUEUE (front=%d, rear=%d, count=%d/%d) ---\n",
           paymentQueue.front, paymentQueue.rear, paymentQueue.count, MAX_QUEUE);
    if (paymentQueue.count == 0) {
        printf("Queue is empty.\n");
        return;
    }
    for (int i = 0; i < paymentQueue.count; i++) {
        int idx = (paymentQueue.front + i) % MAX_QUEUE;
        QueueRequest *r = &paymentQueue.items[idx];
        printf("  Slot[%d] | Token #%d | Invoice ID: %-4d | %-18.18s | %s\n",
               idx, r->tokenNo, r->invoiceId, r->clientName, r->requestType);
    }
}

static void enqueueRequest(void) {
    if (paymentQueue.count == MAX_QUEUE) {
        printf("Queue overflow! Payment desk queue is full (%d/%d).\n",
               paymentQueue.count, MAX_QUEUE);
        return;
    }

    int id = readIntInRange("Enter Invoice ID for payment processing: ", 1, 9999);
    int regIdx = findIndexByIdLinear(id);
    if (regIdx == -1) {
        printf("Invoice ID %d not found in the register.\n", id);
        return;
    }

    char reqType[30];
    readNonEmptyString("Request Type (Payment/Receipt/Verify): ", reqType, sizeof(reqType));

    paymentQueue.rear = (paymentQueue.rear + 1) % MAX_QUEUE;
    QueueRequest *slot = &paymentQueue.items[paymentQueue.rear];
    slot->tokenNo = paymentQueue.nextToken++;
    slot->invoiceId = invoiceRegister[regIdx].invoiceId;
    snprintf(slot->clientName, sizeof(slot->clientName), "%s", invoiceRegister[regIdx].clientName);
    snprintf(slot->requestType, sizeof(slot->requestType), "%s", reqType);
    paymentQueue.count++;

    printf("Token %d issued for Invoice ID %d (%s).\n",
           slot->tokenNo, slot->invoiceId, slot->clientName);
}

static void dequeueRequest(void) {
    if (paymentQueue.count == 0) {
        printf("Queue is empty! No pending payment requests.\n");
        return;
    }

    QueueRequest served = paymentQueue.items[paymentQueue.front];
    paymentQueue.front = (paymentQueue.front + 1) % MAX_QUEUE;
    paymentQueue.count--;

    printf("Served Token %d | Invoice ID: %d (%s) - %s\n",
           served.tokenNo, served.invoiceId, served.clientName, served.requestType);
    displayQueue();
}

static void circularQueueMenu(void) {
    for (;;) {
        printf("\n=== PART D: CIRCULAR QUEUE (FIFO) (Capacity = %d) ===\n", MAX_QUEUE);
        printf("1. ENQUEUE Payment Request\n");
        printf("2. DEQUEUE (Serve Oldest Request)\n");
        printf("3. Show Queue (Front to Rear)\n");
        printf("0. Back to Main Menu\n");
        int ch = readIntInRange("Select option: ", 0, 3);
        if (ch == 0) return;
        switch (ch) {
            case 1: enqueueRequest(); break;
            case 2: dequeueRequest(); break;
            case 3: displayQueue(); break;
        }
    }
}

/* ============================================================================
 * Part e) Searching and Sorting
 * ============================================================================ */

static void runLinearSearch(void) {
    int id = readIntInRange("Enter Invoice ID for Linear Search: ", 1, 9999);
    for (int i = 0; i < registerCount; i++) {
        if (invoiceRegister[i].invoiceId == id) {
            printf("Found at position %d (index %d): %s | %s | $%.2f | %s\n",
                   i + 1, i,
                   invoiceRegister[i].invoiceNo,
                   invoiceRegister[i].clientName,
                   invoiceRegister[i].amount,
                   invoiceRegister[i].status);
            return;
        }
    }
    printf("Invoice ID %d not found.\n", id);
}

static void sortByIdAscending(void) {
    for (int i = 0; i < registerCount - 1; i++) {
        int swapped = 0;
        for (int j = 0; j < registerCount - 1 - i; j++) {
            if (invoiceRegister[j].invoiceId > invoiceRegister[j + 1].invoiceId) {
                InvoiceRecord temp = invoiceRegister[j];
                invoiceRegister[j] = invoiceRegister[j + 1];
                invoiceRegister[j + 1] = temp;
                swapped = 1;
            }
        }
        if (!swapped) break;
    }
}

static void runBinarySearch(void) {
    if (registerCount == 0) {
        printf("Register is empty.\n");
        return;
    }
    sortByIdAscending();
    printf("Register sorted by ID ascending.\n");

    int target = readIntInRange("Enter Invoice ID for Binary Search: ", 1, 9999);
    int low = 0;
    int high = registerCount - 1;
    int step = 1;

    while (low <= high) {
        int mid = low + (high - low) / 2;
        printf("  Step %d: low=%d, mid=%d (ID=%d), high=%d\n",
               step++, low, mid, invoiceRegister[mid].invoiceId, high);

        if (invoiceRegister[mid].invoiceId == target) {
            printf("Found at index %d (position %d): %s | %s | $%.2f\n",
                   mid, mid + 1,
                   invoiceRegister[mid].invoiceNo,
                   invoiceRegister[mid].clientName,
                   invoiceRegister[mid].amount);
            return;
        } else if (invoiceRegister[mid].invoiceId < target) {
            low = mid + 1;
        } else {
            high = mid - 1;
        }
    }
    printf("Invoice ID %d not found.\n", target);
}

static void runBubbleSortByAmount(int ascending) {
    if (registerCount == 0) {
        printf("Register is empty.\n");
        return;
    }
    printRegisterTable("BEFORE BUBBLE SORT (Amount)");

    for (int i = 0; i < registerCount - 1; i++) {
        int swapped = 0;
        for (int j = 0; j < registerCount - 1 - i; j++) {
            int shouldSwap = ascending
                ? (invoiceRegister[j].amount > invoiceRegister[j + 1].amount)
                : (invoiceRegister[j].amount < invoiceRegister[j + 1].amount);
            if (shouldSwap) {
                /* Whole-record swap keeps all attributes together */
                InvoiceRecord temp = invoiceRegister[j];
                invoiceRegister[j] = invoiceRegister[j + 1];
                invoiceRegister[j + 1] = temp;
                swapped = 1;
            }
        }
        if (!swapped) break;
    }

    printRegisterTable(ascending
        ? "AFTER BUBBLE SORT (Amount ASCENDING)"
        : "AFTER BUBBLE SORT (Amount DESCENDING)");
}

static void searchAndSortMenu(void) {
    for (;;) {
        printf("\n=== PART E: SEARCHING AND SORTING ===\n");
        printf("1. Linear Search by Invoice ID\n");
        printf("2. Binary Search by Invoice ID (sorts by ID first)\n");
        printf("3. Bubble Sort by Amount (Ascending)\n");
        printf("4. Bubble Sort by Amount (Descending)\n");
        printf("0. Back to Main Menu\n");
        int ch = readIntInRange("Select option: ", 0, 4);
        if (ch == 0) return;
        switch (ch) {
            case 1: runLinearSearch(); break;
            case 2: runBinarySearch(); break;
            case 3: runBubbleSortByAmount(1); break;
            case 4: runBubbleSortByAmount(0); break;
        }
    }
}

/* ============================================================================
 * Part f) Stack Menu
 * ============================================================================ */

static void stackUndoMenu(void) {
    for (;;) {
        printf("\n=== PART F: STACK HISTORY AND UNDO (top = %d) ===\n", top);
        printf("1. Show Undo History (Top to Bottom)\n");
        printf("2. Undo Last Update/Delete\n");
        printf("0. Back to Main Menu\n");
        int ch = readIntInRange("Select option: ", 0, 2);
        if (ch == 0) return;
        switch (ch) {
            case 1: displayUndoHistory(); break;
            case 2: performUndo(); break;
        }
    }
}

/* ============================================================================
 * Main Menu Loop
 * ============================================================================ */

int main(void) {
    loadInitialInvoices();

    for (;;) {
        printf("\n================ MAIN MENU ================\n");
        printf("1. Array Register (Insert / View / Update / Delete)\n");
        printf("2. Singly Linked List (Follow-Up Invoices)\n");
        printf("3. Circular Queue (FIFO Payment Desk)\n");
        printf("4. Searching & Sorting (Linear / Binary / Bubble)\n");
        printf("5. Stack History & Undo\n");
        printf("6. Quick View All Invoices\n");
        printf("0. Exit\n");
        printf("===========================================\n");

        int choice = readIntInRange("Enter your choice (0-6): ", 0, 6);
        switch (choice) {
            case 1: arrayRegisterMenu(); break;
            case 2: linkedListMenu(); break;
            case 3: circularQueueMenu(); break;
            case 4: searchAndSortMenu(); break;
            case 5: stackUndoMenu(); break;
            case 6: printRegisterTable("CURRENT INVOICE REGISTER"); break;
            case 0:
                releaseAllMemory();
                return 0;
        }
    }
}
