# Invoice Management System (IMS) — Pure C Data Structures Edition

A complete **Invoice Management System (IMS)** implemented strictly in **pure C (C11)** with zero external libraries, designed to fulfill all Functional Requirements (`FR-01`–`FR-09`), Core Calculation Logic, Database Entities, and Non-Functional Requirements from the Software Requirements Specification (SRS).

## Data Structures Used

| Data Structure | File | Purpose & Big-O Complexity |
|---|---|---|
| **Singly Linked Lists** | `include/ds.h`, `src/ds.c` | Dynamic storage of all 5 relational tables (`Users`, `Clients`, `Invoices`, `Invoice_Items`, `Payments`) plus `CatalogItems` and `AuditEntry` logs. `O(1)` tail insertion. |
| **Hash Table (Separate Chaining + FNV-1a)** | `src/ds.c` | `O(1)` average lookup for Users by email, Clients by ID, Catalog items by `item_code`, and Invoices by `invoice_id` / `invoice_number`. |
| **Binary Search Tree (BST)** | `src/ds.c` | Alphabetically sorted Client Directory maintenance & in-order traversal (`O(n)` sorted output). |
| **Min-Heap (Priority Queue)** | `src/ds.c` | Financial Dashboard overdue queue ordered by earliest `due_date` (`O(log n)` push/pop). |

## SRS Compliance Highlights

- **FR-01 Authentication & RBAC**: 3 roles (`Administrator`, `Billing Staff`, `Client`). Passwords hashed using pure-C FIPS 180-4 **SHA-256** with random 16-byte salts and 10,000 stretching rounds (`src/security.c`). Client users are strictly restricted to their own `linked_client_id`.
- **FR-02 Client Directory**: Create, update, search, alphabetically list (BST), and archive/restore clients.
- **FR-03 Product & Service Catalog**: Item codes, descriptions, exact unit prices, default tax categories (`Standard 15%`, `Reduced 5%`, `Exempt 0%`).
- **FR-04 & FR-05 Invoice Generation & Exact Calculations**: All monetary values stored as exact 64-bit integer cents (`Money` = `int64_t`, `DECIMAL(12,2)` precision) with half-up integer tax rounding—zero floating-point arithmetic.
- **FR-06 Status Management**: Full 5-stage lifecycle (`Draft`, `Sent`, `Partially Paid`, `Paid`, `Overdue`, `Cancelled`), sequential `INV-YYYY-XXXX` numbering on issuance, figure locking, and automatic overdue escalation.
- **FR-07 Payment Recording**: Partial and full payments (`Cash`, `Bank Transfer`, `Mobile Money`, `Card`) with transaction references and overpayment guards.
- **FR-08 PDF Export & Receipts**: Pure-C **PDF 1.4** generator (`src/pdf.c`) writing printable invoices and payment receipts into `exports/`.
- **FR-09 Financial Dashboard**: Total invoiced, collected revenue, outstanding balance, status breakdown, and Min-Heap sorted overdue queue.
- **Auditability & Persistence**: Finalized invoices cannot be deleted (cancelled with optional credit note + persistent audit log in `data/ims_db.dat`).

## Build & Run (Windows / MSYS2 GCC)

```bat
build.bat
ims.exe
```

## Demo Login Accounts

| Role | Email | Password |
|---|---|---|
| **Administrator** | `admin@ims.local` | `admin123` |
| **Billing Staff** | `staff@ims.local` | `staff123` |
| **Client (Apex Logistics)** | `client@apexlogistics.com` | `client123` |
| **Client (BlueSky Retail)** | `client@blueskyretail.com` | `client123` |

