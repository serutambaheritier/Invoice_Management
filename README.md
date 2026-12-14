# Invoice Management System (IMS) — Pure C (C11)

**Student ID:** `27141`  
**Course:** `INSY 8321 — Data Structures and Algorithms`  
**Language:** Pure C (`-std=c11`, zero external libraries)

This repository contains **two complete implementations** of the **Invoice Management System (IMS)**:

1. **Practical Exam Single-File Edition (`27141_InvoiceManagementSystem.c`)** — Built specifically for the **AUCA INSY 8321 Final Practical Exam** rubric (`Parts a–f` in a single `.c` file).
2. **Full SRS Multi-File Edition (`src/` + `include/` → `ims.exe`)** — Built from the complete Software Requirements Specification (`FR-01`–`FR-09`, persistent database, SHA-256 auth, and PDF 1.4 export).

---

## Repository Files Overview

| File / Folder | Purpose |
|---|---|
| `27141_InvoiceManagementSystem.c` | Single-file menu-driven C program implementing all INSY 8321 exam components (`a–f`). |
| `27141_InvoiceManagementSystem.exe` | Compiled executable for the practical exam program. |
| `EXAM_STUDY_GUIDE.md` | Step-by-step exam demo script, code line references, and all **5 required flowcharts**. |
| `include/` (`ims.h`, `ds.h`, `security.h`, `pdf.h`) | Header files for the full SRS multi-file system. |
| `src/` (`main.c`, `ui.c`, `calc.c`, `ds.c`, `security.c`, `storage.c`, `pdf.c`, `utils.c`) | Implementation modules for the full SRS system. |
| `tests/test_ims.c` | Automated unit & integration tests for the full SRS system (`test_ims.exe`). |
| `build.bat` / `Makefile` | Build scripts for the full SRS system (`ims.exe` & `test_ims.exe`). |
| `data/` & `exports/` | Binary persistence database (`ims_db.dat`) and generated PDF invoices/receipts. |

---

## Part 1: All Activities Working in `27141_InvoiceManagementSystem.c` (Exam Edition)

### a) Start-up, Main Menu, Input Validation & Exit
- **Auto-Load on Startup:** Automatically loads **10 seeded invoice records** (`IDs 101–110`) into the register and prints a confirmation banner.
- **Input Validation:**
  - Rejects out-of-range menu choices (e.g. `7`) and non-numeric text (e.g. `"abc"`).
  - Rejects empty/whitespace-only text fields (`"Field cannot be empty."`).
  - Rejects negative or zero monetary amounts (`"Amount cannot be negative or zero."`).
- **Safe Exit (`0`):** Frees all dynamically allocated Singly Linked List nodes, resets structures, and prints `"All memory released. Goodbye."`.

### b) Array Register (`Menu 1`)
Fixed-capacity array (`#define MAX_CAPACITY 20`) storing `InvoiceRecord` entries (`invoiceId`, `invoiceNo`, `clientName`, `description`, `amount`, `status`):
- **Insert New Invoice (`1`):** Checks full array (`"Register is full!"`) and duplicate ID (`"Duplicate ID ... rejected!"`) before appending.
- **Show All Invoices (`2`):** Displays all records in a formatted table with `registerCount / MAX_CAPACITY`.
- **Update by ID (`3`):** Validates ID, saves the old record onto the Undo Stack (`"UPDATE"`), and updates fields.
- **Delete by ID (`4`):** Validates ID, saves the deleted record onto the Undo Stack (`"DELETE"`), and shifts trailing elements left so there is **no gap** in the array.

### c) Singly Linked List (`Menu 2` — Priority Follow-Up Invoices)
Dynamic linked list (`ListNode`, initialized with `listHead = NULL`):
- **Add at Beginning (`1`) & Add at End (`2`):** Verifies that the Invoice ID exists in the Array Register, prevents duplicates in the list, allocates with `malloc()`, checks for `NULL`, and inserts cleanly.
- **Traverse & Show List (`3`):** Walks from `listHead` to `NULL` and prints the total node count.
- **Delete Node by ID (`4`):** Handles head deletion, middle/tail deletion, empty list, and missing ID.

### d) Circular Queue FIFO (`Menu 3` — Payment Processing Desk)
Fixed circular buffer (`#define MAX_QUEUE 5`) using `front`, `rear`, `count`, and `% MAX_QUEUE` wrap-around:
- **ENQUEUE (`1`):** Validates register ID, detects `"Queue overflow!"`, wraps `rear = (rear + 1) % MAX_QUEUE`, and issues sequential tokens (`Token 1 issued...`).
- **DEQUEUE (`2`):** Detects `"Queue is empty!"`, serves the oldest request first (`FIFO`), wraps `front = (front + 1) % MAX_QUEUE`, and displays the updated queue.
- **Show Queue (`3`):** Lists all pending requests from `front` to `rear` in arrival order.

### e) Searching & Sorting (`Menu 4`)
- **Linear Search (`1`):** Scans `invoiceRegister` sequentially by Invoice ID and reports position/index or `"not found"`.
- **Binary Search (`2`):** Automatically sorts the register by ID ascending, then performs Binary Search printing `low`, `mid`, and `high` at each step.
- **Bubble Sort by Amount (`3` Ascending / `4` Descending):** Prints `BEFORE` and `AFTER` tables, uses whole-record swaps so all attributes remain paired, and uses a `swapped` flag for early exit.

### f) Stack History & Undo (`Menu 5`)
Undo stack (`#define MAX_STACK 20`, `top = -1`) storing `StackEntry` (`oldRecord` + `"UPDATE"` / `"DELETE"`):
- **Show Undo History (`1`):** Prints recorded operations from `top` down to `0`.
- **Undo Last Operation (`2`):** Reverses `UPDATE` (restores previous field values) or reverses `DELETE` (re-inserts the removed record), until `"Nothing to undo."`.

### How to Compile & Run the Practical Exam Program
```powershell
$env:PATH = "C:\msys64\ucrt64\bin;" + $env:PATH
gcc -std=c11 -Wall -Wextra -Werror -O2 27141_InvoiceManagementSystem.c -o 27141_InvoiceManagementSystem.exe
.\27141_InvoiceManagementSystem.exe
```

---

## Part 2: All Activities Working in `ims.exe` (Full SRS Edition)

### Data Structures Used
| Data Structure | File | Purpose & Complexity |
|---|---|---|
| **Singly Linked Lists** | `include/ds.h`, `src/ds.c` | Stores `Users`, `Clients`, `CatalogItems`, `Invoices`, `Invoice_Items`, `Payments`, and `AuditEntry` logs (`O(1)` tail append). |
| **Hash Table (Separate Chaining + FNV-1a)** | `src/ds.c` | `O(1)` average lookup by user email, `client_id`, `item_code`, `invoice_id`, and `invoice_number`. |
| **Binary Search Tree (BST)** | `src/ds.c` | Alphabetically sorted Client Directory maintenance and in-order traversal (`O(n)`). |
| **Min-Heap (Priority Queue)** | `src/ds.c` | Overdue invoice queue ordered by earliest `due_date` (`O(log n)` push/pop). |

### Functional & Non-Functional Features
- **FR-01 Authentication & RBAC:** 3 roles (`Administrator`, `Billing Staff`, `Client`) using pure-C FIPS 180-4 **SHA-256** with random 16-byte salts and 10,000 stretching rounds (`src/security.c`). Clients can only access their own issued invoices.
- **FR-02 Client Directory:** Create, update, search, alphabetically list (BST), and archive/restore client profiles.
- **FR-03 Product & Service Catalog:** Manage billable item codes, descriptions, unit prices, and tax categories (`Standard 15%`, `Reduced 5%`, `Exempt 0%`).
- **FR-04 & FR-05 Invoice Generation & Exact Calculations:** Exact 64-bit integer cents (`Money` = `int64_t`, `DECIMAL(12,2)` precision) with half-up integer tax rounding—zero floating-point drift.
- **FR-06 Status Management:** 5-stage lifecycle (`Draft`, `Sent`, `Partially Paid`, `Paid`, `Overdue`, `Cancelled`), sequential `INV-YYYY-XXXX` numbering on issuance, figure locking, and automatic overdue escalation.
- **FR-07 Payment Recording:** Full and partial payments (`Cash`, `Bank Transfer`, `Mobile Money`, `Card`) with transaction references and overpayment checks.
- **FR-08 PDF Export & Receipts:** Pure-C **PDF 1.4** generator (`src/pdf.c`) writing printable invoices (`INV-YYYY-XXXX.pdf`) and payment receipts (`REC-XXXX.pdf`) into `exports/`.
- **FR-09 Financial Dashboard:** Total invoiced, collected revenue, outstanding balance, status counts, and Min-Heap overdue queue.
- **Auditability & Persistence:** Finalized invoices cannot be deleted (cancelled with optional credit note + audit log), persisted in `data/ims_db.dat`.

### How to Build, Test & Run the Full SRS Edition
```bat
build.bat
ims.exe
```

### Demo Login Accounts (`ims.exe`)
| Role | Email | Password |
|---|---|---|
| **Administrator** | `admin@ims.local` | `admin123` |
| **Billing Staff** | `staff@ims.local` | `staff123` |
| **Client (Apex Logistics)** | `client@apexlogistics.com` | `client123` |
| **Client (BlueSky Retail)** | `client@blueskyretail.com` | `client123` |
